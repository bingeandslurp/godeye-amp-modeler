#include "dsp/CabBlock.h"

#include <algorithm>
#include <cmath>
#include <complex>

namespace godeye
{
namespace
{

constexpr double kTwoPi = 6.28318530717958647692;

juce::AudioBuffer<float> buildSynthetic4x12Ir(double sampleRate)
{
    const double sr      = sampleRate > 0.0 ? sampleRate : 48000.0;
    const int numSamples = std::clamp(static_cast<int>(std::round(0.042 * sr)), 512, 4096);
    juce::AudioBuffer<float> ir(2, numSamples);
    ir.clear();

    BiquadFilter thumpResonance;
    BiquadFilter midDip;
    BiquadFilter upperPresence;
    BiquadFilter coneRollOff1;
    BiquadFilter coneRollOff2;
    BiquadFilter subCut;

    subCut.setHighPass(sr, 75.0, 0.75);
    thumpResonance.setPeak(sr, 115.0, 1.8, 5.5);
    midDip.setPeak(sr, 420.0, 1.1, -3.5);
    upperPresence.setPeak(sr, 2350.0, 1.4, 4.5);
    coneRollOff1.setLowPass(sr, 4700.0, 0.85);
    coneRollOff2.setLowPass(sr, 5600.0, 0.7071);

    const int refl1 = std::min(numSamples - 1, std::max(1, static_cast<int>(0.0011 * sr)));
    const int refl2 = std::min(numSamples - 1, std::max(2, static_cast<int>(0.0029 * sr)));
    const int refl3 = std::min(numSamples - 1, std::max(3, static_cast<int>(0.0057 * sr)));

    for (int i = 0; i < numSamples; ++i)
    {
        float impulse = (i == 0) ? 1.0f : 0.0f;
        if (i == refl1) impulse += 0.22f;
        if (i == refl2) impulse -= 0.14f;
        if (i == refl3) impulse += 0.08f;

        float y = subCut.processSample(impulse);
        y       = thumpResonance.processSample(y);
        y       = midDip.processSample(y);
        y       = upperPresence.processSample(y);
        y       = coneRollOff1.processSample(y);
        y       = coneRollOff2.processSample(y);

        const float env        = std::exp(-static_cast<float>(i) / static_cast<float>(0.008 * sr));
        const float monoSample = y * env;

        ir.setSample(0, i, monoSample);
        const int rIdx = std::min(numSamples - 1, i + (i > 4 ? 1 : 0));
        ir.setSample(1, rIdx, monoSample * 0.98f);
    }

    return ir;
}

} // namespace

CabBlock::CabBlock()
{
    irCurveDb.fill(0.0f);
}

void CabBlock::prepare(double sampleRate, int maxBlockSize)
{
    sampleRateHz        = sampleRate > 0.0 ? sampleRate : 48000.0;
    const int allocSize = std::max(64, maxBlockSize);

    dryScratch.setSize(1, allocSize, false, true, false);

    juce::dsp::ProcessSpec spec;
    spec.sampleRate       = sampleRateHz;
    spec.maximumBlockSize = static_cast<juce::uint32>(allocSize);
    spec.numChannels      = 2;

    if (! hasExplicitIr)
        loadSynthetic4x12Ir();
    convolution.prepare(spec);

    lastLowCutHz  = -1.0f;
    lastHighCutHz = -1.0f;
    lastMicType   = -1;

    reset();
}

void CabBlock::reset() noexcept
{
    convolution.reset();
    for (int ch = 0; ch < 2; ++ch)
    {
        lowCut[ch].reset();
        highCut[ch].reset();
        micLowBody[ch].reset();
        micPresence[ch].reset();
        micTopShelf[ch].reset();
    }
    roomBufL.fill(0.0f);
    roomBufR.fill(0.0f);
    roomWriteIdx = 0;
}

void CabBlock::computeIrCurveOffThread(const juce::AudioBuffer<float>& irBuffer,
                                       double irSampleRate,
                                       const juce::String& name)
{
    const int    numSamples = std::min(irBuffer.getNumSamples(), 2048);
    const double sr         = irSampleRate > 0.0 ? irSampleRate : 48000.0;
    const float* ch0        = irBuffer.getReadPointer(0);

    std::array<float, kCurvePoints> curve {};
    if (numSamples > 0 && ch0 != nullptr)
    {
        float maxMag = 1e-6f;
        std::array<float, kCurvePoints> mags {};

        for (int p = 0; p < kCurvePoints; ++p)
        {
            const double frac   = static_cast<double>(p) / static_cast<double>(kCurvePoints - 1);
            const double freqHz = 20.0 * std::pow(20000.0 / 20.0, frac);
            const double omega  = kTwoPi * freqHz / sr;

            std::complex<double> acc(0.0, 0.0);
            const std::complex<double> step = std::polar(1.0, -omega);
            std::complex<double> cur(1.0, 0.0);
            for (int n = 0; n < numSamples; ++n)
            {
                acc += static_cast<double>(ch0[n]) * cur;
                cur *= step;
            }
            const float mag = static_cast<float>(std::abs(acc));
            mags[static_cast<size_t>(p)] = mag;
            maxMag = std::max(maxMag, mag);
        }

        for (int p = 0; p < kCurvePoints; ++p)
        {
            const float normDb = juce::Decibels::gainToDecibels(mags[static_cast<size_t>(p)] / maxMag, -36.0f);
            curve[static_cast<size_t>(p)] = std::clamp(normDb, -36.0f, 6.0f);
        }
    }

    const juce::ScopedLock sl(uiCurveLock);
    irCurveDb     = curve;
    currentIrName = name;
}

std::array<float, CabBlock::kCurvePoints> CabBlock::getIrMagnitudeCurveDb() const
{
    const juce::ScopedLock sl(uiCurveLock);
    return irCurveDb;
}

juce::String CabBlock::getCurrentIrName() const
{
    const juce::ScopedLock sl(uiCurveLock);
    return currentIrName;
}

bool CabBlock::loadImpulseResponseFile(const juce::File& file)
{
    if (! file.existsAsFile() || file.getSize() <= 0 || file.getSize() > 32LL * 1024LL * 1024LL)
        return false;

    juce::AudioFormatManager mgr;
    mgr.registerBasicFormats();
    std::unique_ptr<juce::AudioFormatReader> reader(mgr.createReaderFor(file));
    if (reader == nullptr || reader->lengthInSamples <= 0)
        return false;

    const int numSamples = static_cast<int>(std::min<juce::int64>(reader->lengthInSamples, 48000 * 2));
    juce::AudioBuffer<float> irBuf(static_cast<int>(std::clamp<unsigned int>(reader->numChannels, 1, 2)), numSamples);
    reader->read(&irBuf, 0, numSamples, 0, true, irBuf.getNumChannels() > 1);
    computeIrCurveOffThread(irBuf, reader->sampleRate, file.getFileNameWithoutExtension());

    convolution.loadImpulseResponse(file,
                                    juce::dsp::Convolution::Stereo::yes,
                                    juce::dsp::Convolution::Trim::no,
                                    0,
                                    juce::dsp::Convolution::Normalise::yes);
    hasExplicitIr = true;
    return true;
}

bool CabBlock::loadImpulseResponseFromMemory(const void* data, size_t sizeBytes, const juce::String& name)
{
    if (data == nullptr || sizeBytes == 0)
        return false;

    juce::AudioFormatManager mgr;
    mgr.registerBasicFormats();
    auto stream = std::make_unique<juce::MemoryInputStream>(data, sizeBytes, false);
    std::unique_ptr<juce::AudioFormatReader> reader(mgr.createReaderFor(std::move(stream)));
    if (reader == nullptr || reader->lengthInSamples <= 0)
        return false;

    const int numSamples = static_cast<int>(std::min<juce::int64>(reader->lengthInSamples, 48000 * 2));
    juce::AudioBuffer<float> irBuf(static_cast<int>(std::clamp<unsigned int>(reader->numChannels, 1, 2)), numSamples);
    reader->read(&irBuf, 0, numSamples, 0, true, irBuf.getNumChannels() > 1);
    computeIrCurveOffThread(irBuf, reader->sampleRate, name);

    convolution.loadImpulseResponse(data,
                                    sizeBytes,
                                    juce::dsp::Convolution::Stereo::yes,
                                    juce::dsp::Convolution::Trim::no,
                                    0,
                                    juce::dsp::Convolution::Normalise::yes);
    hasExplicitIr = true;
    return true;
}

void CabBlock::loadSynthetic4x12Ir()
{
    hasExplicitIr = false;
    auto ir = buildSynthetic4x12Ir(sampleRateHz);
    computeIrCurveOffThread(ir, sampleRateHz, "Synthetic 4x12");
    convolution.loadImpulseResponse(std::move(ir),
                                    sampleRateHz,
                                    juce::dsp::Convolution::Stereo::yes,
                                    juce::dsp::Convolution::Trim::no,
                                    juce::dsp::Convolution::Normalise::yes);
}

void CabBlock::process(const float* monoIn,
                       juce::AudioBuffer<float>& stereoOut,
                       int numSamples,
                       const CabParams& params) noexcept
{
    if (numSamples <= 0 || monoIn == nullptr || stereoOut.getNumChannels() == 0)
        return;

    const int outChannels = std::min(2, stereoOut.getNumChannels());

    if (params.bypass)
    {
        for (int ch = 0; ch < outChannels; ++ch)
            std::copy(monoIn, monoIn + numSamples, stereoOut.getWritePointer(ch));
        return;
    }

    if (std::abs(params.lowCutHz - lastLowCutHz) > 0.05f)
    {
        for (int ch = 0; ch < 2; ++ch)
            lowCut[ch].setHighPass(sampleRateHz, params.lowCutHz, 0.7071);
        lastLowCutHz = params.lowCutHz;
    }

    if (std::abs(params.highCutHz - lastHighCutHz) > 0.5f)
    {
        for (int ch = 0; ch < 2; ++ch)
            highCut[ch].setLowPass(sampleRateHz, params.highCutHz, 0.7071);
        lastHighCutHz = params.highCutHz;
    }

    if (params.micType != lastMicType)
    {
        double bodyDb = 0.0, presDb = 0.0, presHz = 3200.0, topDb = 0.0, topHz = 6000.0;
        switch (params.micType)
        {
            case 0: presDb = 2.5;  presHz = 3200.0; break;                                   // Dynamic 57 On-Axis
            case 1: presDb = -1.8; presHz = 3800.0; topDb = -2.0; topHz = 5500.0; break;     // Dynamic 57 Off-Axis
            case 2: bodyDb = 2.8;  presDb = -1.5;   presHz = 2600.0; topDb = -3.5; topHz = 5200.0; break; // Ribbon 121
            case 3: bodyDb = 0.8;  presDb = 1.2;    presHz = 4200.0; topDb = 2.5;  topHz = 6800.0; break; // Condenser 414
            case 4: bodyDb = 1.6;  presDb = 1.6;    presHz = 3100.0; topDb = -0.8; topHz = 6000.0; break; // Dual 57+121
            default: break;
        }
        for (int ch = 0; ch < 2; ++ch)
        {
            micLowBody[ch].setPeak(sampleRateHz, 140.0, 1.0, bodyDb);
            micPresence[ch].setPeak(sampleRateHz, presHz, 1.2, presDb);
            micTopShelf[ch].setHighShelf(sampleRateHz, topHz, 0.7071, topDb);
        }
        lastMicType = params.micType;
    }

    const int safeCopy = std::min(numSamples, dryScratch.getNumSamples());
    float* dryPtr      = dryScratch.getWritePointer(0);
    std::copy(monoIn, monoIn + safeCopy, dryPtr);

    for (int ch = 0; ch < outChannels; ++ch)
        std::copy(monoIn, monoIn + numSamples, stereoOut.getWritePointer(ch));

    juce::dsp::AudioBlock<float> block(stereoOut.getArrayOfWritePointers(),
                                       static_cast<size_t>(outChannels),
                                       static_cast<size_t>(numSamples));
    juce::dsp::ProcessContextReplacing<float> context(block);
    convolution.process(context);

    const float mix   = std::clamp(params.mixPct * 0.01f, 0.0f, 1.0f);
    const float room  = std::clamp(params.roomPct * 0.01f, 0.0f, 1.0f) * 0.25f;
    const float level = juce::Decibels::decibelsToGain(params.levelDb);

    const int tapL1 = std::min(kRoomBufSize - 1, std::max(1, static_cast<int>(0.0073 * sampleRateHz)));
    const int tapL2 = std::min(kRoomBufSize - 1, std::max(2, static_cast<int>(0.0161 * sampleRateHz)));
    const int tapR1 = std::min(kRoomBufSize - 1, std::max(1, static_cast<int>(0.0107 * sampleRateHz)));
    const int tapR2 = std::min(kRoomBufSize - 1, std::max(2, static_cast<int>(0.0197 * sampleRateHz)));

    float* out0 = stereoOut.getWritePointer(0);
    float* out1 = outChannels > 1 ? stereoOut.getWritePointer(1) : nullptr;

    for (int i = 0; i < numSamples; ++i)
    {
        const float dry = i < safeCopy ? dryPtr[i] : 0.0f;

        float wet0 = micTopShelf[0].processSample(micPresence[0].processSample(micLowBody[0].processSample(
            highCut[0].processSample(lowCut[0].processSample(out0[i])))));
        float wet1 = out1 != nullptr
                         ? micTopShelf[1].processSample(micPresence[1].processSample(micLowBody[1].processSample(
                               highCut[1].processSample(lowCut[1].processSample(out1[i])))))
                         : wet0;

        roomBufL[roomWriteIdx] = wet0;
        roomBufR[roomWriteIdx] = wet1;

        if (room > 0.0001f)
        {
            const int idxL1 = (roomWriteIdx - tapL1 + kRoomBufSize) % kRoomBufSize;
            const int idxL2 = (roomWriteIdx - tapL2 + kRoomBufSize) % kRoomBufSize;
            const int idxR1 = (roomWriteIdx - tapR1 + kRoomBufSize) % kRoomBufSize;
            const int idxR2 = (roomWriteIdx - tapR2 + kRoomBufSize) % kRoomBufSize;

            const float ambL = 0.6f * roomBufL[idxL1] - 0.4f * roomBufR[idxL2];
            const float ambR = 0.6f * roomBufR[idxR1] - 0.4f * roomBufL[idxR2];
            wet0 += room * ambL;
            wet1 += room * ambR;
        }

        roomWriteIdx = (roomWriteIdx + 1) % kRoomBufSize;

        out0[i] = (dry * (1.0f - mix) + wet0 * mix) * level;
        if (out1 != nullptr)
            out1[i] = (dry * (1.0f - mix) + wet1 * mix) * level;
    }
}

} // namespace godeye
