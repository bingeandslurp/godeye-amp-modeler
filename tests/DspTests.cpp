#include "DspTests.h"
#include "dsp/AmpBlock.h"
#include "dsp/CabBlock.h"
#include "dsp/ChorusBlock.h"
#include "dsp/CompBlock.h"
#include "dsp/DelayBlock.h"
#include "dsp/EqBlock.h"
#include "dsp/InputBlock.h"
#include "dsp/NoiseGateBlock.h"
#include "dsp/OutputBlock.h"
#include "dsp/OverdriveBlock.h"
#include "dsp/PolyphaseResampler.h"
#include "dsp/ReverbBlock.h"
#include "dsp/TunerEngine.h"
#include "dsp/WahBlock.h"
#include "midi/MidiLearn.h"
#include "midi/MidiMapper.h"
#include "state/AssetLoader.h"
#include "state/AssetStorage.h"
#include "state/Parameters.h"
#include "state/PresetManager.h"

#include <juce_audio_processors/juce_audio_processors.h>

#include <cmath>
#include <iostream>
#include <vector>

namespace godeye::tests
{
namespace
{

constexpr float kTwoPi = 6.28318530717958647692f;

bool expect(bool condition, const char* msg)
{
    if (! condition)
    {
        std::cerr << "[FAIL] DspTests: " << msg << "\n";
        return false;
    }
    return true;
}

float computeRms(const std::vector<float>& data, int startIdx)
{
    double sumSq = 0.0;
    const int n  = static_cast<int>(data.size()) - startIdx;
    for (int i = startIdx; i < static_cast<int>(data.size()); ++i)
        sumSq += static_cast<double>(data[i]) * static_cast<double>(data[i]);
    return static_cast<float>(std::sqrt(sumSq / std::max(1, n)));
}

bool testInputRoutingAndDcBlocker()
{
    InputBlock input;
    input.prepare(48000.0, 256);

    juce::AudioBuffer<float> stereo(2, 64);
    std::vector<float> mono(64, 0.0f);

    for (int i = 0; i < 64; ++i)
    {
        stereo.setSample(0, i, 0.4f);
        stereo.setSample(1, i, -0.2f);
    }

    input.process(stereo, mono.data(), 64, 0, 0.0f);
    if (! expect(std::abs(mono[0] - 0.4f) < 0.01f, "Channel 1 routing failed"))
        return false;

    input.reset();
    input.process(stereo, mono.data(), 64, 1, 0.0f);
    if (! expect(std::abs(mono[0] - (-0.2f)) < 0.01f, "Channel 2 routing failed"))
        return false;

    input.reset();
    input.process(stereo, mono.data(), 64, 2, 0.0f);
    if (! expect(std::abs(mono[0] - 0.1f) < 0.01f, "1+2 Sum routing failed"))
        return false;

    input.prepare(48000.0, 256);
    juce::AudioBuffer<float> dcBuf(2, 256);
    std::vector<float> dcMono(256, 0.0f);
    for (int i = 0; i < 256; ++i)
    {
        dcBuf.setSample(0, i, 0.5f);
        dcBuf.setSample(1, i, 0.5f);
    }

    for (int block = 0; block < 40; ++block)
        input.process(dcBuf, dcMono.data(), 256, 0, 0.0f);

    if (! expect(std::abs(dcMono.back()) < 0.002f, "Input DC blocker failed to strip DC offset"))
        return false;

    dcBuf.setSample(0, 10, 1.0f);
    input.process(dcBuf, dcMono.data(), 256, 0, 0.0f);
    if (! expect(input.getMeters().clipped, "Input clip flag should be set"))
        return false;

    input.clearClipFlag();
    if (! expect(! input.getMeters().clipped, "Input clip flag should clear"))
        return false;

    return true;
}

bool testOutputSoftLimiter()
{
    OutputBlock output;
    output.prepare(48000.0, 64);

    if (! expect(output.getLatencySamples() == 0, "Zero-lookahead limiter must have 0 latency"))
        return false;

    juce::AudioBuffer<float> buf(2, 64);
    for (int b = 0; b < 20; ++b)
    {
        for (int i = 0; i < 64; ++i)
        {
            buf.setSample(0, i, 0.1f);
            buf.setSample(1, i, -0.1f);
        }
        output.process(buf, 64, 0.0f, true);
    }
    if (! expect(std::abs(buf.getSample(0, 63) - 0.1f) < 1e-4f, "Linear region under knee should be transparent"))
        return false;

    for (int i = 0; i < 64; ++i)
    {
        buf.setSample(0, i, 10.0f);
        buf.setSample(1, i, -10.0f);
    }
    output.process(buf, 64, 0.0f, true);

    const float ceiling = juce::Decibels::decibelsToGain(-0.5f) + 1e-4f;
    if (! expect(std::abs(buf.getSample(0, 63)) <= ceiling, "Soft limiter exceeded -0.5 dBFS ceiling"))
        return false;
    if (! expect(output.getMeters().extraDb < -10.0f, "Limiter gain reduction meter should report negative dB"))
        return false;

    return true;
}

bool testNoiseGate()
{
    NoiseGateBlock gate;
    gate.prepare(48000.0);

    GateParams params;
    params.bypass    = false;
    params.threshDb  = -40.0f;
    params.attackMs  = 1.0f;
    params.holdMs    = 10.0f;
    params.releaseMs = 20.0f;

    // Quiet -75 dB noise should close gate cleanly
    std::vector<float> quiet(4800, 0.0f);
    for (size_t i = 0; i < quiet.size(); ++i)
        quiet[i] = 0.00018f * std::sin(0.1f * static_cast<float>(i));

    gate.process(quiet.data(), static_cast<int>(quiet.size()), params);
    if (! expect(std::abs(quiet.back()) < 1e-5f, "Noise gate failed to attenuate below threshold"))
        return false;

    // Loud -14 dB guitar note should open gate quickly
    std::vector<float> loud(1024, 0.0f);
    for (size_t i = 0; i < loud.size(); ++i)
        loud[i] = 0.2f * std::sin(0.05f * static_cast<float>(i));

    gate.process(loud.data(), static_cast<int>(loud.size()), params);
    if (! expect(gate.getCurrentGain() > 0.95f, "Noise gate failed to open above threshold"))
        return false;

    // 60 Hz mains pickup hum around -43 dB should stay gated out when threshold is -46 dB
    gate.reset();
    params.threshDb = -46.0f;
    std::vector<float> hum60(9600, 0.0f);
    for (size_t i = 0; i < hum60.size(); ++i)
        hum60[i] = 0.007f * std::sin(kTwoPi * 60.0f * static_cast<float>(i) / 48000.0f);

    gate.process(hum60.data(), static_cast<int>(hum60.size()), params);
    if (! expect(gate.getCurrentGain() < 0.001f && std::abs(hum60.back()) < 1e-6f,
                 "Noise gate failed to reject 60 Hz pickup hum"))
        return false;

    return true;
}

bool testDriveOversamplingAndSafety()
{
    OverdriveBlock drive;
    drive.prepare(48000.0, 2048);

    // Measure aliasing energy with a 9.5 kHz sine into heavy drive:
    // 4x oversampling must suppress foldback aliasing at sub-fundamental frequencies (< 5 kHz)
    // far better than raw un-oversampled tanh clipping.
    constexpr int N          = 2048;
    constexpr float testFreq = 9500.0f;
    std::vector<float> signalOs(N, 0.0f);
    std::vector<float> signalRaw(N, 0.0f);

    for (int i = 0; i < N; ++i)
    {
        const float x = 0.6f * std::sin(kTwoPi * testFreq * static_cast<float>(i) / 48000.0f);
        signalOs[i]   = x;
        signalRaw[i]  = std::tanh(x * 20.0f);
    }

    DriveParams params;
    params.bypass   = false;
    params.gain     = 8.0f;
    params.tone     = 10.0f;
    params.level    = 6.0f;
    params.lowCutHz = 20.0f;
    params.midDb    = 0.0f;
    params.osChoice = 1; // 4x

    drive.process(signalOs.data(), N, params);

    // Measure low-band (< 5 kHz) alias energy via a 2nd-order 5 kHz lowpass filter
    BiquadFilter lpOs, lpRaw;
    lpOs.setLowPass(48000.0, 4500.0, 0.7071);
    lpRaw.setLowPass(48000.0, 4500.0, 0.7071);
    for (int i = 0; i < N; ++i)
    {
        signalOs[i]  = lpOs.processSample(signalOs[i]);
        signalRaw[i] = lpRaw.processSample(signalRaw[i]);
    }

    const float aliasOs  = computeRms(signalOs, 256);
    const float aliasRaw = computeRms(signalRaw, 256);
    if (! expect(aliasOs < aliasRaw * 0.25f, "Drive 4x oversampling failed to suppress foldback aliasing"))
        return false;

    for (float s : signalOs)
    {
        if (! expect(std::isfinite(s), "Drive produced non-finite output"))
            return false;
    }

    return true;
}

bool testFallbackTubeAmp()
{
    AmpBlock amp;
    amp.prepare(48000.0, 512);

    AmpParams params;
    params.bypass   = false;
    params.mode     = 1; // Tube DSP
    params.trimDb   = 12.0f;
    params.gain     = 10.0f;
    params.master   = 10.0f;
    params.outputDb = 0.0f;
    params.bright   = true;
    params.tight    = true;
    params.sag      = true;
    params.deep     = true;
    params.osChoice = 1; // 4x

    std::vector<float> buf(512, 0.0f);
    for (int i = 0; i < 512; ++i)
        buf[i] = 0.25f * std::sin(kTwoPi * 110.0f * static_cast<float>(i) / 48000.0f);

    amp.process(buf.data(), 512, params);

    const float rms = computeRms(buf, 64);
    if (! expect(rms > 0.05f, "Fallback Tube Amp produced insufficient output"))
        return false;

    for (float s : buf)
    {
        if (! expect(std::isfinite(s) && std::abs(s) <= 16.0f, "Fallback Tube Amp output out of safe bounds"))
            return false;
    }

    return true;
}

bool testEqResponse()
{
    EqBlock eq;
    eq.prepare(48000.0);

    EqParams params;
    params.bypass    = false;
    params.lowCutHz  = 20.0f;
    params.highCutHz = 20000.0f;
    for (auto& b : params.bands)
        b.gainDb = 0.0f;

    params.bands[3].freqHz = 2500.0f;
    params.bands[3].gainDb = 6.0f;
    params.bands[3].q      = 1.2f;

    const double magDb = 20.0 * std::log10(eq.getMagnitudeAtFrequency(2500.0, params));
    if (! expect(std::abs(magDb - 6.0) < 0.25, "EQ band 4 theoretical magnitude mismatch"))
        return false;

    std::vector<float> sine(2048, 0.0f);
    for (int i = 0; i < 2048; ++i)
        sine[i] = 0.1f * std::sin(kTwoPi * 2500.0f * static_cast<float>(i) / 48000.0f);

    eq.process(sine.data(), 2048, params);
    const float outRms = computeRms(sine, 512);
    const float inRms  = 0.1f / std::sqrt(2.0f);
    const float measDb = 20.0f * std::log10(outRms / inRms);

    return expect(std::abs(measDb - 6.0f) < 0.35f, "EQ measured +6 dB sine boost mismatch");
}

bool testCabConvolution()
{
    CabBlock cab;
    cab.prepare(48000.0, 128);

    std::vector<float> mono(128, 0.0f);
    mono[0] = 0.8f;
    for (int i = 1; i < 128; ++i)
        mono[i] = 0.2f * std::sin(kTwoPi * 220.0f * static_cast<float>(i) / 48000.0f);

    CabParams params;
    params.bypass  = false;
    params.roomPct = 20.0f;
    params.mixPct  = 100.0f;

    juce::AudioBuffer<float> stereo(2, 128);
    cab.process(mono.data(), stereo, 128, params);

    for (int ch = 0; ch < 2; ++ch)
        for (int i = 0; i < 128; ++i)
            if (! expect(std::isfinite(stereo.getSample(ch, i)), "Cab output non-finite"))
                return false;

    return expect(cab.getLatencySamples() >= 0, "Cab latency must be non-negative");
}

bool testPolyphaseResamplerBridge()
{
    // Native 48k -> 48k bypass
    NamRateBridge nativeBridge;
    nativeBridge.prepare(48000.0, 48000.0, 128);
    if (! expect(nativeBridge.isBypassed() && nativeBridge.getLatencySamples() == 0,
                 "Native 48k bridge should be bypassed with 0 latency"))
        return false;

    // Fractional 44.1k <-> 48k and 96k <-> 48k round-trips
    const double testHostRates[] = { 44100.0, 96000.0 };
    for (double hostSr : testHostRates)
    {
        NamRateBridge bridge;
        bridge.prepare(hostSr, 48000.0, 64);
        if (! expect(! bridge.isBypassed() && bridge.getLatencySamples() > 0,
                     "Mismatched sample rate bridge must activate and report latency"))
            return false;

        std::vector<float> outHistory;
        int sampleIdx = 0;
        for (int blk = 0; blk < 24; ++blk)
        {
            std::vector<float> block(64, 0.0f);
            for (int i = 0; i < 64; ++i)
            {
                block[static_cast<size_t>(i)] =
                    0.5f * std::sin(kTwoPi * 1000.0f * static_cast<float>(sampleIdx++) / static_cast<float>(hostSr));
            }
            bridge.process(block.data(), 64, [](float*, int) noexcept {});
            for (float s : block)
            {
                if (! expect(std::isfinite(s), "Resampler produced non-finite output"))
                    return false;
                outHistory.push_back(s);
            }
        }

        const float rms = computeRms(outHistory, 512);
        const float expectedRms = 0.5f / std::sqrt(2.0f);
        if (! expect(std::abs(rms - expectedRms) < 0.05f, "Resampler round-trip RMS deviated"))
            return false;
    }

    return true;
}

bool testNamAssetLoaderAndToneShaping()
{
    AmpBlock amp;
    amp.prepare(48000.0, 256);

    AssetLoaderThread loader(amp);

    const auto tempDir = juce::File::getSpecialLocation(juce::File::tempDirectory);
    const auto validNam = tempDir.getChildFile("godeye_test_linear_48k.nam");
    const auto altNam   = tempDir.getChildFile("godeye_test_linear_44k.nam");
    const auto badNam   = tempDir.getChildFile("godeye_test_corrupt.nam");

    const char* validJson = R"({
        "version": "0.5.4",
        "architecture": "Linear",
        "sample_rate": 48000,
        "config": { "receptive_field": 4, "bias": false },
        "weights": [1.0, 0.0, 0.0, 0.0],
        "metadata": { "input_level_dbu": 12.0, "output_level_dbu": 12.0 }
    })";

    const char* altJson44k = R"({
        "version": "0.5.4",
        "architecture": "Linear",
        "sample_rate": 44100,
        "config": { "receptive_field": 4, "bias": false },
        "weights": [1.0, 0.0, 0.0, 0.0]
    })";

    validNam.replaceWithText(validJson);
    altNam.replaceWithText(altJson44k);
    badNam.replaceWithText("{ invalid json");

    if (! expect(loader.loadNamFileNow(validNam, 12.0f), "Valid Linear .nam failed to load"))
        return false;

    AmpParams params;
    params.bypass   = false;
    params.mode     = 0; // NAM
    params.trimDb   = 0.0f;
    params.gain     = 5.0f;
    params.master   = 0.0f;
    params.outputDb = 0.0f;
    params.bright   = false;
    params.tight    = false;

    std::vector<float> buf(256, 0.0f);
    for (int i = 0; i < 256; ++i)
        buf[static_cast<size_t>(i)] = 0.25f * std::sin(kTwoPi * 220.0f * static_cast<float>(i) / 48000.0f);

    // Run twice so 5 ms swap fade-in settles
    amp.process(buf.data(), 256, params);
    for (int i = 0; i < 256; ++i)
        buf[static_cast<size_t>(i)] = 0.25f * std::sin(kTwoPi * 220.0f * static_cast<float>(i) / 48000.0f);
    amp.process(buf.data(), 256, params);

    if (! expect(amp.hasLoadedNamModel(), "AmpBlock should report active NAM model"))
        return false;
    if (! expect(computeRms(buf, 32) > 0.1f, "NAM Linear identity pass produced too little signal"))
        return false;

    // Corrupt file must fail cleanly and NOT drop the active model
    if (! expect(! loader.loadNamFileNow(badNam, 12.0f), "Corrupt .nam should return false"))
        return false;
    if (! expect(loader.getStatus().state == NamLoadStatus::State::Failed, "Loader status should be Failed"))
        return false;
    if (! expect(amp.hasLoadedNamModel(), "Active NAM model must stay intact after failed load"))
        return false;

    // Swapping to 44.1 kHz model activates polyphase resampler & retires old model cleanly
    if (! expect(loader.loadNamFileNow(altNam, 12.0f), "44.1 kHz Linear .nam failed to load"))
        return false;

    params.trimDb = 12.0f;
    params.gain   = 10.0f;
    params.master = 10.0f;
    params.bright = true;
    params.tight  = true;
    params.sag    = true;
    params.deep   = true;
    for (int i = 0; i < 256; ++i)
        buf[static_cast<size_t>(i)] = (i == 0) ? 10.0f : 0.4f * std::sin(kTwoPi * 110.0f * static_cast<float>(i) / 48000.0f);

    amp.process(buf.data(), 256, params);
    loader.drainRetireQueue();

    if (! expect(amp.getLatencySamples(0, 1, params.master, false) > 0,
                 "44.1k NAM on 48k host with Master>0 must report non-zero latency"))
        return false;

    for (float s : buf)
    {
        if (! expect(std::isfinite(s) && std::abs(s) <= 16.0f, "Extreme NAM + Master stage produced invalid sample"))
            return false;
    }

    validNam.deleteFile();
    altNam.deleteFile();
    badNam.deleteFile();
    return true;
}

} // namespace

bool runPhase2DspTests()
{
    return testInputRoutingAndDcBlocker() && testOutputSoftLimiter();
}

bool runPhase3DspTests()
{
    return testNoiseGate()
        && testDriveOversamplingAndSafety()
        && testFallbackTubeAmp()
        && testEqResponse()
        && testCabConvolution();
}

bool runPhase4DspTests()
{
    return testPolyphaseResamplerBridge() && testNamAssetLoaderAndToneShaping();
}

bool testPhase5AssetsAndCabCurve()
{
    const auto tempRoot = juce::File::getSpecialLocation(juce::File::tempDirectory)
                              .getChildFile("godeye_storage_test");
    tempRoot.deleteRecursively();

    AssetStorage storage(tempRoot);
    for (const auto& capId : AssetStorage::getBundledAssetIds(AssetKind::Capture))
    {
        const auto resolvedCap = storage.resolveAsset({ {}, {}, capId }, AssetKind::Capture);
        if (! expect(resolvedCap.found && resolvedCap.isBundled, "Bundled capture must resolve"))
            return false;

        AmpBlock amp;
        amp.prepare(48000.0, 256);
        AssetLoaderThread loader(amp);
        if (! expect(loader.loadNamMemoryNow(resolvedCap.binaryData, resolvedCap.binarySize, resolvedCap.displayName),
                     "Bundled capture failed to load"))
            return false;

        AmpParams ap;
        ap.bypass = false;
        ap.mode   = 0;
        ap.gain   = 6.0f;
        ap.master = 0.0f;
        ap.outputDb = 0.0f;
        std::vector<float> tone(512, 0.0f);
        for (int i = 0; i < 512; ++i)
            tone[static_cast<size_t>(i)] = 0.25f * std::sin(kTwoPi * 220.0f * static_cast<float>(i) / 48000.0f);
        amp.process(tone.data(), 512, ap);
        if (! expect(computeRms(tone, 128) > 0.01f, "Bundled capture produced silent output"))
            return false;
    }

    CabBlock cab;
    cab.prepare(48000.0, 256);
    for (const auto& irId : AssetStorage::getBundledAssetIds(AssetKind::ImpulseResponse))
    {
        const auto resolvedIr = storage.resolveAsset({ {}, {}, irId }, AssetKind::ImpulseResponse);
        if (! expect(resolvedIr.found && resolvedIr.isBundled, "Bundled IR must resolve"))
            return false;
        if (! expect(cab.loadImpulseResponseFromMemory(resolvedIr.binaryData, resolvedIr.binarySize, resolvedIr.displayName),
                     "Bundled IR failed to load into CabBlock"))
            return false;
    }

    const auto curve = cab.getIrMagnitudeCurveDb();
    for (float db : curve)
    {
        if (! expect(std::isfinite(db), "Cab IR FR curve contains non-finite value"))
            return false;
    }

    // Import an external .nam into storage, rename it, and verify SHA-256 index resolves it
    const auto extNam = tempRoot.getChildFile("external_src.nam");
    extNam.replaceWithText(R"({"version":"0.5.4","architecture":"Linear","sample_rate":48000,"config":{"receptive_field":4,"bias":false},"weights":[1.0,0.0,0.0,0.0]})");
    const auto importedRef = storage.importAsset(extNam, AssetKind::Capture);
    if (! expect(! importedRef.isEmpty() && importedRef.sha256.length() == 64, "Asset import + SHA-256 failed"))
        return false;

    const auto importedFile = storage.getRootDirectory().getChildFile(importedRef.relativePath);
    const auto renamedFile  = storage.getCapturesDirectory().getChildFile("renamed_capture.nam");
    importedFile.moveFileTo(renamedFile);
    storage.refreshHashIndex();

    const auto byHash = storage.resolveAsset({ "Captures/missing_old_name.nam", importedRef.sha256, {} },
                                             AssetKind::Capture);
    if (! expect(byHash.found && byHash.file == renamedFile, "SHA-256 hash index fallback failed"))
        return false;

    tempRoot.deleteRecursively();
    return true;
}

bool testPhase6EffectsAndTuner()
{
    WahBlock wah;
    wah.prepare(48000.0);
    std::vector<float> mono(2048, 0.0f);
    for (int i = 0; i < 2048; ++i)
        mono[static_cast<size_t>(i)] = 0.3f * std::sin(kTwoPi * 440.0f * static_cast<float>(i) / 48000.0f);

    WahParams wp;
    wp.bypass = false;
    wp.mode   = 1; // Auto
    wah.process(mono.data(), 2048, wp);

    CompBlock comp;
    comp.prepare(48000.0);
    CompParams cp;
    cp.bypass   = false;
    cp.threshDb = -30.0f;
    cp.ratio    = 8.0f;
    comp.process(mono.data(), 2048, cp);
    if (! expect(comp.getGainReductionDb() < -0.5f, "Compressor must show negative gain reduction above threshold"))
        return false;

    std::vector<float> stereoL = mono;
    std::vector<float> stereoR = mono;

    ChorusBlock chorus;
    chorus.prepare(48000.0);
    ChorusParams chp;
    chp.bypass = false;
    chorus.process(stereoL.data(), stereoR.data(), 2048, chp);

    DelayBlock delay;
    delay.prepare(48000.0);
    DelayParams dp;
    dp.bypass   = false;
    dp.sync     = true;
    dp.pingPong = true;
    dp.timeMs   = 40.0f;
    dp.mixPct   = 50.0f;
    delay.process(stereoL.data(), stereoR.data(), 2048, dp);

    ReverbBlock reverb;
    reverb.prepare(48000.0);
    ReverbParams rp;
    rp.bypass = false;
    rp.mixPct = 35.0f;
    reverb.process(stereoL.data(), stereoR.data(), 2048, rp);

    for (size_t i = 0; i < stereoL.size(); ++i)
    {
        if (! expect(std::isfinite(stereoL[i]) && std::isfinite(stereoR[i]), "FX chain produced non-finite output"))
            return false;
    }

    // YIN Pitch detection across guitar range E2 (82.41 Hz), A2 (110 Hz), E4 (329.63 Hz)
    const double testPitches[] = { 82.41, 110.0, 329.63 };
    for (double targetHz : testPitches)
    {
        std::vector<float> tone(TunerEngine::kWindowSize, 0.0f);
        for (int i = 0; i < TunerEngine::kWindowSize; ++i)
            tone[static_cast<size_t>(i)] =
                0.4f * std::sin(kTwoPi * static_cast<float>(targetHz) * static_cast<float>(i) / 48000.0f);

        const float detected = TunerEngine::detectPitchYin(tone.data(), TunerEngine::kWindowSize, 48000.0);
        if (! expect(std::abs(detected - static_cast<float>(targetHz)) < 1.0f, "YIN pitch detection inaccurate"))
            return false;
    }

    return true;
}

bool testPhase8MidiMapper()
{
    MidiMapper mapper;
    juce::MidiBuffer midi;
    midi.addEvent(juce::MidiMessage::controllerEvent(1, 11, 127), 0); // Expression -> Wah 1.0
    midi.addEvent(juce::MidiMessage::controllerEvent(1, 20, 127), 1); // Scene A
    midi.addEvent(juce::MidiMessage::controllerEvent(1, 30, 127), 2); // Toggle Wah bypass
    midi.addEvent(juce::MidiMessage::programChange(1, 3), 3);

    mapper.processMidi(midi);

    if (! expect(mapper.hasActiveWahOverride() && std::abs(mapper.getWahOverrideValue() - 1.0f) < 1e-4f,
                 "MIDI CC 11 Wah expression override failed"))
        return false;

    std::array<MidiAction, 16> actions {};
    const int n = mapper.popActions(actions.data(), 16);
    return expect(n == 3, "Expected 3 discrete MIDI actions queued")
        && expect(actions[0].type == MidiActionType::SelectScene && actions[0].value == 0, "Scene A action mismatch")
        && expect(actions[1].type == MidiActionType::ToggleBypass && actions[1].value == 0, "ToggleBypass action mismatch")
        && expect(actions[2].type == MidiActionType::ProgramChange && actions[2].value == 3, "ProgramChange mismatch");
}

bool runPhase5To8Tests()
{
    return testPhase5AssetsAndCabCurve()
        && testPhase6EffectsAndTuner()
        && testPhase8MidiMapper();
}

} // namespace godeye::tests
