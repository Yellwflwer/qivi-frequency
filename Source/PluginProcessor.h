#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_dsp/juce_dsp.h>
#include "EQBand.h"
#include "Fifo.h"
#include "SpectrumAnalyzer.h"
#include <vector>
#include <memory>
#include <atomic>

// ═══════════════════════════════════════════════════════════════════════════════
// ITU-R BS.1770 / EBU R128 K-Weighting Filter (Perceptual Loudness Filter)
// ═══════════════════════════════════════════════════════════════════════════════
class KWeightingFilter
{
public:
    void prepare(double sampleRate)
    {
        sr = sampleRate > 0.0 ? sampleRate : 48000.0;
        calcCoefficients();
        reset();
    }

    void reset()
    {
        z1_1[0] = z2_1[0] = 0.0f;
        z1_1[1] = z2_1[1] = 0.0f;
        z1_2[0] = z2_2[0] = 0.0f;
        z1_2[1] = z2_2[1] = 0.0f;
    }

    float processSample(int channel, float in) noexcept
    {
        int ch = juce::jlimit(0, 1, channel);

        // Stage 1: High shelf filter (head effect boost)
        float out1 = b0_1 * in + z1_1[ch];
        z1_1[ch] = b1_1 * in - a1_1 * out1 + z2_1[ch];
        z2_1[ch] = b2_1 * in - a2_1 * out1;

        // Stage 2: High pass filter (RLB weighting curve)
        float out2 = b0_2 * out1 + z1_2[ch];
        z1_2[ch] = b1_2 * out1 - a1_2 * out2 + z2_2[ch];
        z2_2[ch] = b2_2 * out1 - a2_2 * out2;

        return out2;
    }

private:
    void calcCoefficients()
    {
        // Stage 1: High shelf filter (f0 = 1681.97 Hz, gain = +3.9998 dB, Q = 0.707175)
        const double f0_1 = 1681.974450955533;
        const double G_1 = 3.999843853973347;
        const double Q_1 = 0.7071752369554193;

        double K_1 = std::tan(juce::MathConstants<double>::pi * f0_1 / sr);
        double Vh_1 = std::pow(10.0, G_1 / 20.0);
        double Vb_1 = std::pow(Vh_1, 0.4996667741545416);
        double a0_1 = 1.0 + K_1 / Q_1 + K_1 * K_1;

        b0_1 = static_cast<float>((Vh_1 + Vb_1 * K_1 / Q_1 + K_1 * K_1) / a0_1);
        b1_1 = static_cast<float>(2.0 * (K_1 * K_1 - Vh_1) / a0_1);
        b2_1 = static_cast<float>((Vh_1 - Vb_1 * K_1 / Q_1 + K_1 * K_1) / a0_1);
        a1_1 = static_cast<float>(2.0 * (K_1 * K_1 - 1.0) / a0_1);
        a2_1 = static_cast<float>((1.0 - K_1 / Q_1 + K_1 * K_1) / a0_1);

        // Stage 2: High pass filter (f0 = 38.135 Hz, Q = 0.500327)
        const double f0_2 = 38.13547087602444;
        const double Q_2 = 0.5003270373238773;

        double K_2 = std::tan(juce::MathConstants<double>::pi * f0_2 / sr);
        double a0_2 = 1.0 + K_2 / Q_2 + K_2 * K_2;

        b0_2 = static_cast<float>(1.0 / a0_2);
        b1_2 = static_cast<float>(-2.0 / a0_2);
        b2_2 = static_cast<float>(1.0 / a0_2);
        a1_2 = static_cast<float>(2.0 * (K_2 * K_2 - 1.0) / a0_2);
        a2_2 = static_cast<float>((1.0 - K_2 / Q_2 + K_2 * K_2) / a0_2);
    }

    double sr = 48000.0;
    float b0_1 = 1.0f, b1_1 = 0.0f, b2_1 = 0.0f, a1_1 = 0.0f, a2_1 = 0.0f;
    float b0_2 = 1.0f, b1_2 = 0.0f, b2_2 = 0.0f, a1_2 = 0.0f, a2_2 = 0.0f;

    float z1_1[2] = { 0.0f, 0.0f };
    float z2_1[2] = { 0.0f, 0.0f };
    float z1_2[2] = { 0.0f, 0.0f };
    float z2_2[2] = { 0.0f, 0.0f };
};

class QiviFrequencyAudioProcessor : public juce::AudioProcessor,
                                   private juce::Thread,
                                   private juce::AudioProcessorValueTreeState::Listener,
                                   private juce::AsyncUpdater
{
public:
    static constexpr int maxBands = 24;

    QiviFrequencyAudioProcessor();
    ~QiviFrequencyAudioProcessor() override;

    void prepareToPlay(double sampleRate, int samplesPerBlock) override;
    void releaseResources() override;

    bool isBusesLayoutSupported(const BusesLayout& layouts) const override;

    void processBlock(juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "QIVI Frequency"; }

    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram(int) override {}
    const juce::String getProgramName(int) override { return {}; }
    void changeProgramName(int, const juce::String&) override {}

    void getStateInformation(juce::MemoryBlock& destData) override;
    void setStateInformation(const void* data, int sizeInBytes) override;

    juce::AudioProcessorValueTreeState& getAPVTS() noexcept { return apvts; }
    SPSCQueue<SpectrumAnalyzer::FFTBlock, 16>& getFftPostQueue() noexcept { return fftPostQueue; }
    SPSCQueue<SpectrumAnalyzer::FFTBlock, 16>& getFftPreQueue() noexcept { return fftPreQueue; }
    SPSCQueue<SpectrumAnalyzer::StereoFFTBlock, 16>& getFftPostPhaseQueue() noexcept { return fftPostPhaseQueue; }

    std::vector<BandParameters> getCurrentBandParameters();
    void getBandParametersFast(std::array<BandParameters, maxBands>& outParams) const noexcept;
    int getPhaseMode() const;
    int getLinearPhaseResolution() const;
    void updateHostLatency();
    void triggerLinearPhaseUpdate();

    // Solo Band Audition (Pro-Q 4 Manual page 23)
    void setSolo(int bandIndex, float listeningGainDb = 0.0f);
    int getSoloBand() const noexcept { return soloBandIndex.load(); }
    float getSoloGainDb() const noexcept { return soloGainDb.load(); }

    // Output Level Metering
    float getOutputLevelL() const noexcept { return outputLevelL.load(); }
    float getOutputLevelR() const noexcept { return outputLevelR.load(); }

    int createBandAt(float freq, float gainDb, int filterType = FilterType::Bell,
                     int stereoPlacement = StereoPlacement::Stereo, float q = 1.0f,
                     int slope = FilterSlope::Slope12dB);
    int addBandAt(float freq, float gainDb, int filterType = FilterType::Bell);
    void removeBand(int bandIndex);
    int findAnotherUsedBand(int excludeIndex = -1) const;
    int splitBand(int bandIndex); // Splits band into L and R (or Mid and Side)

    void setActivelyEditing(bool editing) noexcept
    {
        bool wasEditing = isActivelyEditing.exchange(editing);
        if (wasEditing && !editing)
        {
            triggerAutoGainRematch();
        }
    }
    bool getActivelyEditing() const noexcept { return isActivelyEditing.load(); }

    // ═══════ Undo / Redo & A/B State Management (FabFilter Pro-Q 4) ═══════
    void pushUndoSnapshot();
    bool canUndo() const noexcept;
    bool canRedo() const noexcept;
    void performUndo();
    void performRedo();

    void switchAB();
    void copyAB();
    int getActiveSlot() const noexcept { return activeSlot.load(std::memory_order_acquire); } // 0 = A, 1 = B

    // ═══════ Smart Auto-Gain (Measure & Lock Mechanism) ═══════
    enum class AutoGainState
    {
        Off = 0,
        Measuring,
        Locked
    };

    void triggerAutoGainRematch() noexcept
    {
        const bool isAgOn = (cachedParams.autoGain != nullptr && cachedParams.autoGain->load(std::memory_order_relaxed) > 0.5f);
        if (!isAgOn)
        {
            autoGainNeedsRematch.store(false, std::memory_order_release);
            autoGainState.store(static_cast<int>(AutoGainState::Off), std::memory_order_release);
            autoGainProgress.store(0.0f, std::memory_order_release);
            return;
        }
        autoGainNeedsRematch.store(true, std::memory_order_release);
        autoGainProgress.store(0.0f, std::memory_order_release);
        autoGainState.store(static_cast<int>(AutoGainState::Measuring), std::memory_order_release);
    }
    AutoGainState getAutoGainState() const noexcept { return static_cast<AutoGainState>(autoGainState.load()); }
    float getAutoGainProgress() const noexcept { return autoGainProgress.load(); }
    float getCurrentAutoGainDb() const noexcept { return currentAutoGainDb.load(); }
    bool isAutoGainLocked() const noexcept { return autoGainState.load() == static_cast<int>(AutoGainState::Locked); }
    bool isAutoGainMeasuring() const noexcept { return autoGainState.load() == static_cast<int>(AutoGainState::Measuring); }

    // ═══════ Audition Monitor (Solo Mid / Solo Side) ═══════
    bool isSoloMid() const noexcept;
    bool isSoloSide() const noexcept;
    void setSoloMid(bool solo);
    void setSoloSide(bool solo);

    // ═══════ True Blind A/B Test Mode ═══════
    struct BlindResult
    {
        int chosenOption = 1;  // 1 or 2
        bool option1WasA = false;
        int winningSlot = 0;   // 0 (A) or 1 (B)
    };

    void startBlindTest();
    void setBlindOption(int option);
    int getBlindOption() const noexcept { return blindActiveOption.load(std::memory_order_acquire); }
    bool isBlindTestActive() const noexcept { return blindModeActive.load(std::memory_order_acquire); }
    BlindResult revealAndKeepBlindTest();
    void cancelBlindTest();

    std::function<void()> onUndoRedoChanged;

    static juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout();

private:
    void processSubBlock(juce::AudioBuffer<float>& buffer, int totalNumInputChannels, int totalNumOutputChannels);
    void notifyUndoRedoChangedAsync() noexcept;
    void run() override;
    void updateLinearPhaseIRBackground(bool isPrepareSync = false);
    void parameterChanged(const juce::String& parameterID, float newValue) override;
    void handleAsyncUpdate() override;

    juce::AudioProcessorValueTreeState apvts;
    std::vector<EQBandDSP> dspBands;
    std::vector<EQBandDSP> dspBandsNatural;
    std::vector<EQBandDSP> dspBandsLinear;

    // Undo / Redo & A/B States (synchronized via stateLock on non-RT threads)
    mutable juce::CriticalSection stateLock;
    std::vector<juce::ValueTree> undoStack;
    std::vector<juce::ValueTree> redoStack;
    juce::ValueTree stateA;
    juce::ValueTree stateB;
    std::atomic<int> activeSlot { 0 }; // 0 = A, 1 = B
    std::atomic<bool> isRestoringState { false };
    std::atomic<bool> pendingUndoRedoNotify { false };
    std::atomic<bool> pendingLatencyUpdate { false };

    // Solo audition DSP
    std::atomic<int> soloBandIndex { -1 };
    std::atomic<float> soloGainDb { 0.0f };
    std::atomic<bool> soloNeedsCoeffUpdate { false };
    EQBandDSP soloDSP;
    int lastAudioSoloBand = -1;
    float lastAudioSoloFreq = 1000.0f;
    float lastAudioSoloQ = 1.0f;
    int lastAudioSoloType = FilterType::Bell;
    int lastAudioSoloPlacement = StereoPlacement::Stereo;

    // 2x Oversampling for Natural Phase
    std::unique_ptr<juce::dsp::Oversampling<float>> oversampling;

    // High performance partitioned 2x2 matrix convolution for Linear Phase (Ping-Pong double-buffered)
    // sharedConvQueue MUST be declared before linearPhaseBanks so it outlives all Convolution instances.
    juce::CriticalSection linearPhaseBuildLock;
    juce::dsp::ConvolutionMessageQueue sharedConvQueue;

    struct LinearPhaseBank
    {
        explicit LinearPhaseBank(juce::dsp::ConvolutionMessageQueue& queue)
            : convDirect(juce::dsp::Convolution::NonUniform{ 512 }, queue),
              convCross(juce::dsp::Convolution::NonUniform{ 512 }, queue)
        {}

        juce::dsp::Convolution convDirect; // (H_LL, H_RR) on (L, R)
        juce::dsp::Convolution convCross;  // (H_LR, H_RL) on (R, L) when Mid/Side bands active
        bool hasCrossTerms = false;
    };

    std::array<LinearPhaseBank, 2> linearPhaseBanks;
    std::atomic<int> publishedLinearBank { 0 };
    std::atomic<int> audioReadingLinearBank { -1 };
    std::atomic<bool> newLinearIrPublished { false };
    std::atomic<bool> linearPhasePrepared { false };
    juce::dsp::ProcessSpec linearPhaseSpec { 48000.0, 1024, 2 };
    int lastAudioPhaseMode = -1;

    std::vector<BandParameters> lastLinearParams;
    int lastLinearResolution = -1;
    std::atomic<bool> linearPhaseNeedsUpdate { true };

    // Preallocated background linear phase buffers (supports up to Maximum resolution 32768)
    static constexpr int maxLinearPhaseN = 32768;
    std::unique_ptr<juce::dsp::FFT> linearFfts[5];
    std::vector<float> linearPhaseFftData;
    std::vector<float> linearPhaseIrLL;
    std::vector<float> linearPhaseIrRR;
    std::vector<float> linearPhaseIrLR;
    std::vector<float> linearPhaseIrRL;
    std::vector<float> linearPhaseMagLL;
    std::vector<float> linearPhaseMagRR;
    std::vector<float> linearPhaseMagLR;
    std::vector<float> linearPhaseMagRL;

    std::atomic<juce::uint32> lastLinearCalcTime { 0 };
    std::atomic<double> preparedSampleRate { 48000.0 };
    int preparedMaxBlockSize = 1024;
    int preparedNumOutputChannels = 2;
    uint64_t samplesSinceLastParamChange = 1000000;
    bool autoGainParamSettlePending = false;

    std::atomic<bool> isActivelyEditing { false };
    std::atomic<juce::uint32> lastParamChangeTime { 0 };
    juce::dsp::DelayLine<float, juce::dsp::DelayLineInterpolationTypes::None> linearPhaseCompDelay { maxLinearPhaseN };
    juce::SmoothedValue<float> linearPhaseCrossfade;
    juce::AudioBuffer<float> linearScratchBuffer;
    juce::AudioBuffer<float> linearCrossScratchBuffer;
    struct CachedBandParamPtrs
    {
        struct Band
        {
            std::atomic<float>* used = nullptr;
            std::atomic<float>* bypassed = nullptr;
            std::atomic<float>* enabled = nullptr;
            std::atomic<float>* type = nullptr;
            std::atomic<float>* freq = nullptr;
            std::atomic<float>* gain = nullptr;
            std::atomic<float>* q = nullptr;
            std::atomic<float>* slope = nullptr;
            std::atomic<float>* stereo = nullptr;
            std::atomic<float>* gainQ = nullptr;
        };
        std::array<Band, maxBands> bands;
        std::atomic<float>* bypass = nullptr;
        std::atomic<float>* autoGain = nullptr;
        std::atomic<float>* outputGain = nullptr;
        std::atomic<float>* phaseMode = nullptr;
        std::atomic<float>* linearResolution = nullptr;
        std::atomic<float>* analyzerMode = nullptr;
        std::atomic<float>* soloMid = nullptr;
        std::atomic<float>* soloSide = nullptr;
        std::atomic<float>* phaseVision = nullptr;
    };
    CachedBandParamPtrs cachedParams;

    std::array<BandParameters, maxBands> lastAudioBandParams;
    std::array<BandParameters, maxBands> audioThreadBandParams;
    int convolutionPrimingSamplesRemaining = 0;

    juce::SmoothedValue<float> smoothedOutputGain;
    juce::SmoothedValue<float> bypassCrossfade;
    juce::AudioBuffer<float> bypassDryBuffer;

    // FFT Pre and Post FIFO
    SPSCQueue<SpectrumAnalyzer::FFTBlock, 16> fftPreQueue;
    SPSCQueue<SpectrumAnalyzer::FFTBlock, 16> fftPostQueue;
    SPSCQueue<SpectrumAnalyzer::StereoFFTBlock, 16> fftPostPhaseQueue;

    std::array<float, SpectrumAnalyzer::fftSize> fftPreAccum;
    std::array<float, SpectrumAnalyzer::fftSize> fftPostAccum;
    SpectrumAnalyzer::StereoFFTBlock fftPostPhaseAccum{};
    size_t fftPrePos = 0;
    size_t fftPostPos = 0;
    size_t fftPostMsPos = 0;

    int lastReportedLatency = -1;

    std::atomic<float> outputLevelL { 0.0f };
    std::atomic<float> outputLevelR { 0.0f };

    // ═══════ Smart Auto-Gain (Measure & Lock) DSP Components ═══════
    KWeightingFilter kWeightPre;
    KWeightingFilter kWeightPost;
    juce::SmoothedValue<float> smoothedAutoGain;
    float lockedAutoGainDb = 0.0f;
    std::atomic<int> autoGainState { static_cast<int>(AutoGainState::Off) };
    std::atomic<float> autoGainProgress { 0.0f };
    std::atomic<float> currentAutoGainDb { 0.0f };
    std::atomic<bool> autoGainNeedsRematch { false };
    double autoGainActiveSampleCount = 0.0;
    double autoGainTargetActiveSamples = 0.0;
    double autoGainPreSumSq = 0.0;
    double autoGainPostSumSq = 0.0;
    bool wasAutoGainOn = false;

    // ═══════ True Blind A/B Mode States ═══════
    std::atomic<bool> blindModeActive { false };
    std::atomic<bool> blindOption1IsA { false };
    std::atomic<int> blindActiveOption { 1 };
    juce::ValueTree blindPreTestState;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(QiviFrequencyAudioProcessor)
};
