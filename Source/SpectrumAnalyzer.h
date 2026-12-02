#pragma once

#include <juce_dsp/juce_dsp.h>
#include <juce_gui_basics/juce_gui_basics.h>
#include <array>
#include <vector>
#include "Fifo.h"

class SpectrumAnalyzer
{
public:
    static constexpr int fftOrder = 11; // 2048 points
    static constexpr int fftSize = 1 << fftOrder;
    static constexpr int numBins = fftSize / 2;

    using FFTBlock = std::array<float, fftSize>;
    struct StereoFFTBlock {
        FFTBlock mid;
        FFTBlock side;
    };

    SpectrumAnalyzer();

    void updateFftData(SPSCQueue<FFTBlock, 16>& postQueue, SPSCQueue<FFTBlock, 16>& preQueue, juce::int64 nowMs = -1);
    void updatePhaseData(SPSCQueue<StereoFFTBlock, 16>& phaseQueue);

    bool hasActiveSignal() const noexcept;

    float getPostLevelAtFrequency(float freqHz) const;
    float getPostPeakLevelAtFrequency(float freqHz) const;
    float getPreLevelAtFrequency(float freqHz) const;
    float getPhaseCorrelationForFreqRange(float fLow, float fHigh, float& outEnergyDb) const;
    static juce::Colour getPhaseColour(float corr, float energyDb, float freqHz = 1000.0f);

    void drawSpectrum(juce::Graphics& g, juce::Rectangle<float> bounds,
                      float minHz, float maxHz,
                      float minDb, float maxDb,
                      bool showPre, bool showPost);

    void setDecayRate(float dbPerSecond) { decayRateDbPerSec = dbPerSecond; }
    void setTiltSlope(float dbPerOctave) { tiltSlopeDbPerOct = dbPerOctave; }
    float getTiltSlope() const noexcept { return tiltSlopeDbPerOct; }
    void setSampleRate(float sr) { if (sr > 0.0f) sampleRate = sr; }
    float getSampleRate() const noexcept { return sampleRate; }

    void setPhaseVisionEnabled(bool enabled) noexcept { phaseVisionEnabled = enabled; }
    bool isPhaseVisionEnabled() const noexcept { return phaseVisionEnabled; }

private:
    void processQueue(SPSCQueue<FFTBlock, 16>& queue,
                      std::array<float, fftSize * 2>& fftData,
                      std::array<float, numBins>& currentMags,
                      std::array<float, numBins>& smoothedMags,
                      std::array<float, numBins>* peakMags,
                      std::array<float, numBins>* peakHoldTimers,
                      bool& isSilentFlag,
                      juce::int64& lastDataTime,
                      juce::int64 now,
                      float dt);

    float interpolateLevel(const std::array<float, numBins>& mags, float freqHz) const;

    juce::dsp::FFT forwardFFT;
    juce::dsp::WindowingFunction<float> window;

    std::array<float, fftSize * 2> postFftData;
    std::array<float, numBins> postCurrentMagnitudes;
    std::array<float, numBins> postSmoothedMagnitudes;
    std::array<float, numBins> postPeakMagnitudes;
    std::array<float, numBins> postPeakHoldTimer;

    std::array<float, fftSize * 2> preFftData;
    std::array<float, numBins> preCurrentMagnitudes;
    std::array<float, numBins> preSmoothedMagnitudes;

    // Live Phase-Vision Spectrum members
    bool phaseVisionEnabled = false;
    bool postSilent = true;
    bool preSilent = true;
    bool phaseSilent = true;
    std::array<float, fftSize * 2> midFftData{};
    std::array<float, fftSize * 2> sideFftData{};
    std::array<float, numBins> smoothedMidPow{};
    std::array<float, numBins> smoothedSidePow{};
    juce::int64 lastPhaseUpdateTime = 0;
    juce::int64 lastPhaseDataTime = 0;
    juce::int64 lastPostDataTime = 0;
    juce::int64 lastPreDataTime = 0;

    static constexpr int numPhaseStops = 26;
    std::array<float, numPhaseStops> cachedPhaseFreqs{};
    std::array<int, numPhaseStops> cachedPhaseBinLow{};
    std::array<int, numPhaseStops> cachedPhaseBinHigh{};
    std::array<float, numPhaseStops> cachedPhaseProp{};

    juce::ColourGradient phaseGrad;
    juce::ColourGradient phaseFillGrad;
    juce::ColourGradient phaseGlowGrad;

    float sampleRate = 44100.0f;
    float decayRateDbPerSec = 30.0f; // Smooth natural gravity decay (FabFilter ballistics)
    float tiltSlopeDbPerOct = 4.5f;
    juce::int64 lastUpdateTime = -1;

    // UI Render Caches (Zero-allocation path and frequency caches)
    static constexpr int numDisplayPoints = 160;
    std::array<float, numDisplayPoints + 1> cachedFreqs{};
    std::array<int, numDisplayPoints + 1> cachedLowerBin{};
    std::array<float, numDisplayPoints + 1> cachedFrac{};
    std::array<float, numDisplayPoints + 1> cachedOctaves{};
    std::array<float, numDisplayPoints + 1> cachedNyquistTaper{};
    float cachedMinHz = -1.0f;
    float cachedMaxHz = -1.0f;
    float cachedSampleRate = -1.0f;

    juce::ColourGradient cachedPostGrad;
    juce::Rectangle<float> cachedPostGradBounds;

    float getPreLevelAtIndex(int index) const;
    float getPostLevelAtIndex(int index) const;
    float getPostPeakLevelAtIndex(int index) const;
    float interpolateLevelIndexed(const std::array<float, numBins>& mags, int index) const;

    juce::Path prePath;
    juce::Path postPath;
    juce::Path fillPath;
    juce::Path peakPath;
};
