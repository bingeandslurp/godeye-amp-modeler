#pragma once

#include "dsp/BiquadFilter.h"
#include <array>
#include <juce_audio_basics/juce_audio_basics.h>
#include <juce_audio_formats/juce_audio_formats.h>
#include <juce_dsp/juce_dsp.h>

namespace godeye
{

struct CabParams
{
    bool  bypass    = false;
    int   micType   = 0;      // 0: 57 On-Axis, 1: 57 Off-Axis, 2: Ribbon 121, 3: Condenser 414, 4: Dual 57+121
    float lowCutHz  = 80.0f;
    float highCutHz = 8200.0f;
    float roomPct   = 15.0f;  // 0..100
    float mixPct    = 100.0f; // 0..100
    float levelDb   = 0.0f;   // -12..+12
};

class CabBlock
{
public:
    static constexpr int kCurvePoints = 64;

    CabBlock();

    void prepare(double sampleRate, int maxBlockSize);
    void reset() noexcept;

    /** Mono in -> stereo out through Convolution (NonUniform{128}), cuts, room ambience, mix and level. */
    void process(const float* monoIn,
                 juce::AudioBuffer<float>& stereoOut,
                 int numSamples,
                 const CabParams& params) noexcept;

    int getLatencySamples() const noexcept { return convolution.getLatency(); }

    /** Loads an external IR file via juce::dsp::Convolution and updates off-thread FR curve. */
    bool loadImpulseResponseFile(const juce::File& file);

    /** Loads an embedded BinaryData IR buffer via juce::dsp::Convolution and updates FR curve. */
    bool loadImpulseResponseFromMemory(const void* data, size_t sizeBytes, const juce::String& name);

    /** Reloads the built-in synthetic 4x12 IR (used on startup and missing-asset fallback). */
    void loadSynthetic4x12Ir();

    /** Thread-safe UI getter returning 64 log-spaced magnitude points (20 Hz..20 kHz) in dB. */
    std::array<float, kCurvePoints> getIrMagnitudeCurveDb() const;
    juce::String getCurrentIrName() const;

private:
    void computeIrCurveOffThread(const juce::AudioBuffer<float>& irBuffer, double irSampleRate, const juce::String& name);

    double sampleRateHz = 48000.0;

    juce::dsp::Convolution convolution { juce::dsp::Convolution::NonUniform { 128 } };
    juce::AudioBuffer<float> dryScratch;

    std::array<BiquadFilter, 2> lowCut;
    std::array<BiquadFilter, 2> highCut;
    std::array<BiquadFilter, 2> micLowBody;
    std::array<BiquadFilter, 2> micPresence;
    std::array<BiquadFilter, 2> micTopShelf;

    static constexpr int kRoomBufSize = 2048;
    std::array<float, kRoomBufSize> roomBufL {};
    std::array<float, kRoomBufSize> roomBufR {};
    int roomWriteIdx = 0;

    float lastLowCutHz  = -1.0f;
    float lastHighCutHz = -1.0f;
    int   lastMicType   = -1;

    // UI-only IR metadata & FR curve (never touched by audio thread)
    mutable juce::CriticalSection    uiCurveLock;
    std::array<float, kCurvePoints>  irCurveDb {};
    juce::String                     currentIrName { "Synthetic 4x12" };
    bool                             hasExplicitIr = false;
};

} // namespace godeye
