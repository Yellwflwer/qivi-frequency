#include "PluginProcessor.h"
#include "PluginEditor.h"

juce::AudioProcessorValueTreeState::ParameterLayout QiviFrequencyAudioProcessor::createParameterLayout()
{
    std::vector<std::unique_ptr<juce::RangedAudioParameter>> params;

    auto types = FilterType::getNames();
    auto slopes = FilterSlope::getNames();
    auto phases = PhaseMode::getNames();
    auto stereos = StereoPlacement::getNames();

    for (int i = 0; i < maxBands; ++i)
    {
        juce::String prefix = "band" + juce::String(i + 1) + "_";
        juce::String bandName = "Band " + juce::String(i + 1) + " ";

        // isUsed (band exists on graph) and isBypassed (band power toggled)
        params.push_back(std::make_unique<juce::AudioParameterBool>(
            juce::ParameterID(prefix + "used", 1),
            bandName + "Used",
            false));

        params.push_back(std::make_unique<juce::AudioParameterBool>(
            juce::ParameterID(prefix + "bypassed", 1),
            bandName + "Bypassed",
            false));

        // Legacy / DAW compatibility: enabled tracks (isUsed && !isBypassed)
        params.push_back(std::make_unique<juce::AudioParameterBool>(
            juce::ParameterID(prefix + "enabled", 1),
            bandName + "Enabled",
            false));

        params.push_back(std::make_unique<juce::AudioParameterChoice>(
            juce::ParameterID(prefix + "type", 1),
            bandName + "Type",
            types,
            FilterType::Bell));

        // Extended frequency range: 10 Hz to 30000 Hz
        params.push_back(std::make_unique<juce::AudioParameterFloat>(
            juce::ParameterID(prefix + "freq", 1),
            bandName + "Frequency",
            juce::NormalisableRange<float>(10.0f, 30000.0f, 0.1f, 0.35f),
            1000.0f,
            juce::AudioParameterFloatAttributes().withLabel("Hz")));

        // Extended gain range: -30 dB to +30 dB
        params.push_back(std::make_unique<juce::AudioParameterFloat>(
            juce::ParameterID(prefix + "gain", 1),
            bandName + "Gain",
            juce::NormalisableRange<float>(-30.0f, 30.0f, 0.1f),
            0.0f,
            juce::AudioParameterFloatAttributes().withLabel("dB")));

        params.push_back(std::make_unique<juce::AudioParameterFloat>(
            juce::ParameterID(prefix + "q", 1),
            bandName + "Q",
            juce::NormalisableRange<float>(0.05f, 30.0f, 0.01f, 0.45f),
            1.0f));

        params.push_back(std::make_unique<juce::AudioParameterChoice>(
            juce::ParameterID(prefix + "slope", 1),
            bandName + "Slope",
            slopes,
            FilterSlope::Slope12dB));

        // Stereo Placement (Stereo, Left, Right, Mid, Side)
        params.push_back(std::make_unique<juce::AudioParameterChoice>(
            juce::ParameterID(prefix + "stereo", 1),
            bandName + "Stereo Placement",
            stereos,
            StereoPlacement::Stereo));

        // Gain-Q Interaction
        params.push_back(std::make_unique<juce::AudioParameterBool>(
            juce::ParameterID(prefix + "gain_q", 1),
            bandName + "Gain-Q Interaction",
            false));
    }

    // Phase Mode: Zero Latency, Natural Phase, Linear Phase
    params.push_back(std::make_unique<juce::AudioParameterChoice>(
        juce::ParameterID("phase_mode", 1),
        "Phase Mode",
        phases,
        PhaseMode::ZeroLatency));

    // Linear Phase Resolution: Low, Medium, High, Very High, Maximum (Pro-Q 4 Manual page 31 & 32)
    params.push_back(std::make_unique<juce::AudioParameterChoice>(
        juce::ParameterID("linear_resolution", 1),
        "Linear Phase Resolution",
        LinearPhaseResolution::getNames(),
        LinearPhaseResolution::Medium));

    // Master Output Gain
    params.push_back(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID("output_gain", 1),
        "Output Gain",
        juce::NormalisableRange<float>(-30.0f, 30.0f, 0.1f),
        0.0f,
        juce::AudioParameterFloatAttributes().withLabel("dB")));

    // Display Range (3 dB, 6 dB, 12 dB, 30 dB)
    params.push_back(std::make_unique<juce::AudioParameterChoice>(
        juce::ParameterID("display_range", 1),
        "Display Range",
        juce::StringArray { "3 dB", "6 dB", "12 dB", "30 dB" },
        2)); // default 12 dB

    // Analyzer Mode (Off, Pre, Post, Pre+Post)
    params.push_back(std::make_unique<juce::AudioParameterChoice>(
        juce::ParameterID("analyzer_mode", 1),
        "Analyzer Mode",
        juce::StringArray { "Off", "Pre", "Post", "Pre+Post" },
        3));

    // Analyzer Tilt (0 dB/oct, 1.5 dB/oct, 3 dB/oct, 4.5 dB/oct, 6 dB/oct) - Default 4.5 dB/oct (Pro-Q standard)
    params.push_back(std::make_unique<juce::AudioParameterChoice>(
        juce::ParameterID("analyzer_tilt", 1),
        "Analyzer Tilt",
        juce::StringArray { "0 dB/oct", "1.5 dB/oct", "3 dB/oct", "4.5 dB/oct", "6 dB/oct" },
        3)); // default 4.5 dB/oct

    // Global Bypass
    params.push_back(std::make_unique<juce::AudioParameterBool>(
        juce::ParameterID("bypass", 1),
        "Bypass",
        false));

    // Smart Auto-Gain (Perceptual Loudness Matching)
    params.push_back(std::make_unique<juce::AudioParameterBool>(
        juce::ParameterID("auto_gain", 1),
        "Auto Gain",
        false));

    // Audition Monitor (Solo Mid, Solo Side)
    params.push_back(std::make_unique<juce::AudioParameterBool>(
        juce::ParameterID("solo_mid", 1),
        "Solo Mid",
        false));

    params.push_back(std::make_unique<juce::AudioParameterBool>(
        juce::ParameterID("solo_side", 1),
        "Solo Side",
        false));

    // Live Phase-Vision Spectrum
    params.push_back(std::make_unique<juce::AudioParameterBool>(
        juce::ParameterID("phase_vision", 1),
        "Phase Vision",
        false));

    return { params.begin(), params.end() };
}

QiviFrequencyAudioProcessor::QiviFrequencyAudioProcessor()
    : AudioProcessor(BusesProperties()
                     .withInput("Input", juce::AudioChannelSet::stereo(), true)
                     .withOutput("Output", juce::AudioChannelSet::stereo(), true)),
      juce::Thread("LinearPhaseWorker"),
      apvts(*this, nullptr, "Parameters", createParameterLayout()),
      dspBands(maxBands),
      sharedConvQueue(64),
      linearPhaseBanks { LinearPhaseBank(sharedConvQueue), LinearPhaseBank(sharedConvQueue) },
      linearPhaseFftData(static_cast<size_t>(maxLinearPhaseN * 2), 0.0f),
      linearPhaseIrLL(static_cast<size_t>(maxLinearPhaseN), 0.0f),
      linearPhaseIrRR(static_cast<size_t>(maxLinearPhaseN), 0.0f),
      linearPhaseIrLR(static_cast<size_t>(maxLinearPhaseN), 0.0f),
      linearPhaseIrRL(static_cast<size_t>(maxLinearPhaseN), 0.0f),
      linearPhaseMagLL(static_cast<size_t>(maxLinearPhaseN / 2 + 1), 1.0f),
      linearPhaseMagRR(static_cast<size_t>(maxLinearPhaseN / 2 + 1), 1.0f),
      linearPhaseMagLR(static_cast<size_t>(maxLinearPhaseN / 2 + 1), 0.0f),
      linearPhaseMagRL(static_cast<size_t>(maxLinearPhaseN / 2 + 1), 0.0f)
{
    fftPreAccum.fill(0.0f);
    fftPostAccum.fill(0.0f);
    fftPostPhaseAccum.mid.fill(0.0f);
    fftPostPhaseAccum.side.fill(0.0f);
    lastLinearParams.resize(maxBands);

    for (int i = 0; i < 5; ++i)
        linearFfts[i] = std::make_unique<juce::dsp::FFT>(LinearPhaseResolution::getFftOrder(i));

    // Cache atomic parameter pointers once for zero-allocation audio thread & UI access
    for (int i = 0; i < maxBands; ++i)
    {
        juce::String prefix = "band" + juce::String(i + 1) + "_";
        cachedParams.bands[static_cast<size_t>(i)].used = apvts.getRawParameterValue(prefix + "used");
        cachedParams.bands[static_cast<size_t>(i)].bypassed = apvts.getRawParameterValue(prefix + "bypassed");
        cachedParams.bands[static_cast<size_t>(i)].enabled = apvts.getRawParameterValue(prefix + "enabled");
        cachedParams.bands[static_cast<size_t>(i)].type = apvts.getRawParameterValue(prefix + "type");
        cachedParams.bands[static_cast<size_t>(i)].freq = apvts.getRawParameterValue(prefix + "freq");
        cachedParams.bands[static_cast<size_t>(i)].gain = apvts.getRawParameterValue(prefix + "gain");
        cachedParams.bands[static_cast<size_t>(i)].q = apvts.getRawParameterValue(prefix + "q");
        cachedParams.bands[static_cast<size_t>(i)].slope = apvts.getRawParameterValue(prefix + "slope");
        cachedParams.bands[static_cast<size_t>(i)].stereo = apvts.getRawParameterValue(prefix + "stereo");
        cachedParams.bands[static_cast<size_t>(i)].gainQ = apvts.getRawParameterValue(prefix + "gain_q");
    }
    cachedParams.bypass = apvts.getRawParameterValue("bypass");
    cachedParams.autoGain = apvts.getRawParameterValue("auto_gain");
    cachedParams.outputGain = apvts.getRawParameterValue("output_gain");
    cachedParams.phaseMode = apvts.getRawParameterValue("phase_mode");
    cachedParams.linearResolution = apvts.getRawParameterValue("linear_resolution");
    cachedParams.analyzerMode = apvts.getRawParameterValue("analyzer_mode");
    cachedParams.soloMid = apvts.getRawParameterValue("solo_mid");
    cachedParams.soloSide = apvts.getRawParameterValue("solo_side");
    cachedParams.phaseVision = apvts.getRawParameterValue("phase_vision");

    apvts.addParameterListener("phase_mode", this);
    apvts.addParameterListener("linear_resolution", this);

    stateA = apvts.copyState();
    stateB = apvts.copyState();

    // Start background thread for zero-glitch Linear Phase synthesis
    startThread(juce::Thread::Priority::normal);
}

QiviFrequencyAudioProcessor::~QiviFrequencyAudioProcessor()
{
    cancelPendingUpdate();
    apvts.removeParameterListener("phase_mode", this);
    apvts.removeParameterListener("linear_resolution", this);
    stopThread(2000);
}

void QiviFrequencyAudioProcessor::parameterChanged(const juce::String& parameterID, float /*newValue*/)
{
    if (parameterID == "phase_mode" || parameterID == "linear_resolution")
    {
        pendingLatencyUpdate.store(true, std::memory_order_release);
        triggerLinearPhaseUpdate();
        triggerAsyncUpdate();
    }
}

void QiviFrequencyAudioProcessor::notifyUndoRedoChangedAsync() noexcept
{
    if (juce::MessageManager::existsAndIsCurrentThread())
    {
        if (onUndoRedoChanged)
            onUndoRedoChanged();
    }
    else
    {
        pendingUndoRedoNotify.store(true, std::memory_order_release);
        triggerAsyncUpdate();
    }
}

void QiviFrequencyAudioProcessor::handleAsyncUpdate()
{
    if (pendingLatencyUpdate.exchange(false, std::memory_order_acq_rel))
        updateHostLatency();

    if (pendingUndoRedoNotify.exchange(false, std::memory_order_acq_rel))
    {
        if (onUndoRedoChanged)
            onUndoRedoChanged();
    }
}

void QiviFrequencyAudioProcessor::prepareToPlay(double sampleRate, int samplesPerBlock)
{
    const double safeSr = (sampleRate > 0.0) ? sampleRate : 48000.0;
    preparedSampleRate.store(safeSr, std::memory_order_release);
    preparedMaxBlockSize = std::max(samplesPerBlock, 1024);
    preparedNumOutputChannels = std::max(1, getTotalNumOutputChannels());

    dspBands.resize(maxBands);
    dspBandsNatural.resize(maxBands);
    dspBandsLinear.resize(maxBands);

    juce::dsp::ProcessSpec spec;
    spec.sampleRate = safeSr;
    spec.maximumBlockSize = static_cast<juce::uint32>(preparedMaxBlockSize);
    spec.numChannels = static_cast<juce::uint32>(preparedNumOutputChannels);

    for (auto& band : dspBands)
        band.prepare(spec);

    for (auto& band : dspBandsLinear)
        band.prepare(spec);

    soloDSP.prepare(spec);

    // 2x Oversampling for Natural Phase (analog magnitude + phase matching)
    oversampling = std::make_unique<juce::dsp::Oversampling<float>>(
        static_cast<size_t>(spec.numChannels), 1, juce::dsp::Oversampling<float>::filterHalfBandFIREquiripple);
    oversampling->initProcessing(static_cast<size_t>(preparedMaxBlockSize));

    // Prepare Natural Phase DSP bands at 2x sample rate for complete Nyquist decramping
    juce::dsp::ProcessSpec naturalSpec;
    naturalSpec.sampleRate = safeSr * 2.0;
    naturalSpec.maximumBlockSize = static_cast<juce::uint32>(preparedMaxBlockSize * 2);
    naturalSpec.numChannels = spec.numChannels;

    for (auto& band : dspBandsNatural)
        band.prepare(naturalSpec);

    // Synchronously prime both Linear Phase Ping-Pong banks under linearPhaseBuildLock
    // so the very first audio block has a ready, race-free convolution engine.
    {
        const juce::ScopedLock buildLock(linearPhaseBuildLock);
        linearPhaseSpec = spec;
        audioReadingLinearBank.store(-1, std::memory_order_release);
        publishedLinearBank.store(0, std::memory_order_release);
        newLinearIrPublished.store(false, std::memory_order_release);
        linearPhasePrepared.store(true, std::memory_order_release);
    }
    updateLinearPhaseIRBackground(true);
    newLinearIrPublished.store(false, std::memory_order_release);

    // Prepare Linear Phase Compensation Delay & Crossfade
    linearPhaseCompDelay.prepare(spec);
    int res = getLinearPhaseResolution();
    res = juce::jlimit(0, 4, res);
    int N = LinearPhaseResolution::getFftSize(res);
    linearPhaseCompDelay.setDelay(static_cast<float>(N / 2));
    linearPhaseCrossfade.reset(safeSr, 0.04); // 40 ms smooth crossfade
    linearPhaseCrossfade.setCurrentAndTargetValue(1.0f);
    const int safeChannels = std::max(2, preparedNumOutputChannels);
    linearScratchBuffer.setSize(safeChannels, preparedMaxBlockSize, false, false, false);
    linearCrossScratchBuffer.setSize(2, preparedMaxBlockSize, false, false, false);
    getBandParametersFast(lastAudioBandParams);
    convolutionPrimingSamplesRemaining = 0;
    lastAudioPhaseMode = getPhaseMode();

    smoothedOutputGain.reset(safeSr, 0.05);
    smoothedOutputGain.setCurrentAndTargetValue(juce::Decibels::decibelsToGain(
        cachedParams.outputGain != nullptr ? cachedParams.outputGain->load() : 0.0f));

    bypassCrossfade.reset(safeSr, 0.02); // 20 ms click-free smooth crossfade
    bool isBypassedInit = (cachedParams.bypass != nullptr && cachedParams.bypass->load() > 0.5f);
    bypassCrossfade.setCurrentAndTargetValue(isBypassedInit ? 0.0f : 1.0f);
    bypassDryBuffer.setSize(safeChannels, preparedMaxBlockSize, false, false, false);

    // Smart Auto-Gain (Measure & Lock) K-Weighting & Smoothed Gain setup
    kWeightPre.prepare(safeSr);
    kWeightPost.prepare(safeSr);
    smoothedAutoGain.reset(safeSr, 0.05); // 50ms smooth transition
    smoothedAutoGain.setCurrentAndTargetValue(1.0f);
    lockedAutoGainDb = 0.0f;
    currentAutoGainDb.store(0.0f);
    autoGainState.store(static_cast<int>(AutoGainState::Off));
    autoGainProgress.store(0.0f);
    autoGainActiveSampleCount = 0.0;
    autoGainPreSumSq = 0.0;
    autoGainPostSumSq = 0.0;
    autoGainTargetActiveSamples = 1.75 * safeSr; // 1.75s active audio
    autoGainNeedsRematch.store(false);
    wasAutoGainOn = false;
    samplesSinceLastParamChange = static_cast<uint64_t>(safeSr);
    autoGainParamSettlePending = false;

    fftPreQueue.reset();
    fftPostQueue.reset();
    fftPostPhaseQueue.reset();
    fftPrePos = 0;
    fftPostPos = 0;
    fftPreAccum.fill(0.0f);
    fftPostAccum.fill(0.0f);
    fftPostMsPos = 0;
    fftPostPhaseAccum.mid.fill(0.0f);
    fftPostPhaseAccum.side.fill(0.0f);
    lastAudioSoloBand = -1;
    soloNeedsCoeffUpdate.store(true);

    updateHostLatency();
}

void QiviFrequencyAudioProcessor::releaseResources()
{
    for (auto& band : dspBands)
        band.reset();

    for (auto& band : dspBandsNatural)
        band.reset();

    for (auto& band : dspBandsLinear)
        band.reset();

    if (oversampling)
        oversampling->reset();

    {
        const juce::ScopedLock buildLock(linearPhaseBuildLock);
        linearPhasePrepared.store(false, std::memory_order_release);
        for (auto& bank : linearPhaseBanks)
        {
            bank.convDirect.reset();
            bank.convCross.reset();
            bank.hasCrossTerms = false;
        }
    }
    linearPhaseCompDelay.reset();
    linearScratchBuffer.setSize(0, 0);
    linearCrossScratchBuffer.setSize(0, 0);
    bypassDryBuffer.setSize(0, 0);
    kWeightPre.reset();
    kWeightPost.reset();
    autoGainActiveSampleCount = 0.0;
    autoGainPreSumSq = 0.0;
    autoGainPostSumSq = 0.0;
}

bool QiviFrequencyAudioProcessor::isBusesLayoutSupported(const BusesLayout& layouts) const
{
    if (layouts.getMainOutputChannelSet() != juce::AudioChannelSet::mono()
     && layouts.getMainOutputChannelSet() != juce::AudioChannelSet::stereo())
        return false;

    if (layouts.getMainOutputChannelSet() != layouts.getMainInputChannelSet())
        return false;

    return true;
}

void QiviFrequencyAudioProcessor::getBandParametersFast(std::array<BandParameters, maxBands>& outParams) const noexcept
{
    for (int i = 0; i < maxBands; ++i)
    {
        const auto& b = cachedParams.bands[static_cast<size_t>(i)];

        bool isUsed = false;
        if (b.used != nullptr)
            isUsed = b.used->load() > 0.5f;
        else if (b.enabled != nullptr)
            isUsed = b.enabled->load() > 0.5f;

        bool isBypassed = (b.bypassed != nullptr) && (b.bypassed->load() > 0.5f);

        outParams[static_cast<size_t>(i)].isUsed = isUsed;
        outParams[static_cast<size_t>(i)].isBypassed = isBypassed;
        outParams[static_cast<size_t>(i)].enabled = isUsed && !isBypassed;

        outParams[static_cast<size_t>(i)].filterType = b.type ? static_cast<int>(b.type->load()) : FilterType::Bell;
        outParams[static_cast<size_t>(i)].frequency = b.freq ? b.freq->load() : 1000.0f;
        outParams[static_cast<size_t>(i)].gainDb = b.gain ? b.gain->load() : 0.0f;
        outParams[static_cast<size_t>(i)].q = b.q ? b.q->load() : 1.0f;
        outParams[static_cast<size_t>(i)].slope = b.slope ? static_cast<int>(b.slope->load()) : FilterSlope::Slope12dB;
        outParams[static_cast<size_t>(i)].stereoPlacement = b.stereo ? static_cast<int>(b.stereo->load()) : StereoPlacement::Stereo;
        outParams[static_cast<size_t>(i)].gainQInteraction = b.gainQ ? (b.gainQ->load() > 0.5f) : false;
    }
}

std::vector<BandParameters> QiviFrequencyAudioProcessor::getCurrentBandParameters()
{
    std::array<BandParameters, maxBands> arr;
    getBandParametersFast(arr);
    return std::vector<BandParameters>(arr.begin(), arr.end());
}

int QiviFrequencyAudioProcessor::getPhaseMode() const
{
    if (cachedParams.phaseMode != nullptr)
        return static_cast<int>(cachedParams.phaseMode->load());
    return PhaseMode::ZeroLatency;
}

int QiviFrequencyAudioProcessor::getLinearPhaseResolution() const
{
    if (cachedParams.linearResolution != nullptr)
        return static_cast<int>(cachedParams.linearResolution->load());
    return LinearPhaseResolution::Medium;
}

bool QiviFrequencyAudioProcessor::isSoloMid() const noexcept
{
    if (cachedParams.soloMid != nullptr)
        return cachedParams.soloMid->load() > 0.5f;
    return false;
}

bool QiviFrequencyAudioProcessor::isSoloSide() const noexcept
{
    if (cachedParams.soloSide != nullptr)
        return cachedParams.soloSide->load() > 0.5f;
    return false;
}

void QiviFrequencyAudioProcessor::setSoloMid(bool solo)
{
    if (auto* p = apvts.getParameter("solo_mid"))
        p->setValueNotifyingHost(solo ? 1.0f : 0.0f);
    if (solo)
    {
        if (auto* ps = apvts.getParameter("solo_side"))
            ps->setValueNotifyingHost(0.0f);
    }
}

void QiviFrequencyAudioProcessor::setSoloSide(bool solo)
{
    if (auto* p = apvts.getParameter("solo_side"))
        p->setValueNotifyingHost(solo ? 1.0f : 0.0f);
    if (solo)
    {
        if (auto* pm = apvts.getParameter("solo_mid"))
            pm->setValueNotifyingHost(0.0f);
    }
}

void QiviFrequencyAudioProcessor::setSolo(int bandIndex, float listeningGainDb)
{
    soloBandIndex.store(bandIndex);
    soloGainDb.store(listeningGainDb);
    soloNeedsCoeffUpdate.store(true);
}

void QiviFrequencyAudioProcessor::updateHostLatency()
{
    int mode = getPhaseMode();
    int latency = 0;

    if (mode == PhaseMode::LinearPhase)
    {
        int res = getLinearPhaseResolution();
        res = juce::jlimit(0, 4, res);
        int N = LinearPhaseResolution::getFftSize(res);
        latency = (N / 2); // Constant deterministic latency (1024, 2048, 4096, 8192, 16384)
    }
    else if (mode == PhaseMode::NaturalPhase)
    {
        latency = oversampling ? static_cast<int>(oversampling->getLatencyInSamples()) : 0;
    }
    else
    {
        latency = 0;
    }

    if (latency != lastReportedLatency)
    {
        lastReportedLatency = latency;
        setLatencySamples(latency);
    }
}

void QiviFrequencyAudioProcessor::triggerLinearPhaseUpdate()
{
    lastLinearCalcTime.store(0);
    linearPhaseNeedsUpdate.store(true);
    notify();
}

int QiviFrequencyAudioProcessor::createBandAt(float freq, float gainDb, int filterType,
                                              int stereoPlacement, float q, int slope)
{
    if (!FilterType::hasGain(filterType))
        gainDb = 0.0f;

    // Step 1: Scan 0 to maxBands - 1 for first unused slot (isUsed == false)
    int targetSlot = -1;
    for (int i = 0; i < maxBands; ++i)
    {
        juce::String prefix = "band" + juce::String(i + 1) + "_";
        auto* usedParam = apvts.getParameter(prefix + "used");
        auto* enParam = apvts.getParameter(prefix + "enabled");

        bool used = false;
        if (usedParam != nullptr)
            used = usedParam->getValue() > 0.5f;
        else if (enParam != nullptr)
            used = enParam->getValue() > 0.5f;

        if (!used)
        {
            targetSlot = i;
            break;
        }
    }

    if (targetSlot == -1)
        return -1; // No free slots

    // Step 2: Assign parameters directly to the found slot index
    juce::String prefix = "band" + juce::String(targetSlot + 1) + "_";

    if (auto* freqParam = apvts.getParameter(prefix + "freq"))
        freqParam->setValueNotifyingHost(freqParam->getNormalisableRange().convertTo0to1(freq));

    if (auto* gainParam = apvts.getParameter(prefix + "gain"))
        gainParam->setValueNotifyingHost(gainParam->getNormalisableRange().convertTo0to1(gainDb));

    if (auto* typeParam = apvts.getParameter(prefix + "type"))
        typeParam->setValueNotifyingHost(typeParam->getNormalisableRange().convertTo0to1(static_cast<float>(filterType)));

    if (auto* qParam = apvts.getParameter(prefix + "q"))
        qParam->setValueNotifyingHost(qParam->getNormalisableRange().convertTo0to1(q));

    if (auto* slopeParam = apvts.getParameter(prefix + "slope"))
        slopeParam->setValueNotifyingHost(slopeParam->getNormalisableRange().convertTo0to1(static_cast<float>(slope)));

    if (auto* stereoParam = apvts.getParameter(prefix + "stereo"))
        stereoParam->setValueNotifyingHost(stereoParam->getNormalisableRange().convertTo0to1(static_cast<float>(stereoPlacement)));

    if (auto* gqParam = apvts.getParameter(prefix + "gain_q"))
        gqParam->setValueNotifyingHost(0.0f);

    if (auto* bypassParam = apvts.getParameter(prefix + "bypassed"))
        bypassParam->setValueNotifyingHost(0.0f);

    if (auto* usedParam = apvts.getParameter(prefix + "used"))
        usedParam->setValueNotifyingHost(1.0f);

    if (auto* enParam = apvts.getParameter(prefix + "enabled"))
        enParam->setValueNotifyingHost(1.0f);

    triggerLinearPhaseUpdate();
    pushUndoSnapshot();
    triggerAutoGainRematch();

    return targetSlot;
}

int QiviFrequencyAudioProcessor::addBandAt(float freq, float gainDb, int filterType)
{
    return createBandAt(freq, gainDb, filterType);
}

void QiviFrequencyAudioProcessor::removeBand(int bandIndex)
{
    if (bandIndex >= 0 && bandIndex < maxBands)
    {
        juce::String prefix = "band" + juce::String(bandIndex + 1) + "_";

        if (auto* usedParam = apvts.getParameter(prefix + "used"))
            usedParam->setValueNotifyingHost(0.0f);

        if (auto* bypassParam = apvts.getParameter(prefix + "bypassed"))
            bypassParam->setValueNotifyingHost(0.0f);

        if (auto* enabledParam = apvts.getParameter(prefix + "enabled"))
            enabledParam->setValueNotifyingHost(0.0f);

        if (auto* gainParam = apvts.getParameter(prefix + "gain"))
            gainParam->setValueNotifyingHost(gainParam->getNormalisableRange().convertTo0to1(0.0f));

        if (auto* qParam = apvts.getParameter(prefix + "q"))
            qParam->setValueNotifyingHost(qParam->getNormalisableRange().convertTo0to1(1.0f));

        if (auto* typeParam = apvts.getParameter(prefix + "type"))
            typeParam->setValueNotifyingHost(typeParam->getNormalisableRange().convertTo0to1(static_cast<float>(FilterType::Bell)));

        if (auto* slopeParam = apvts.getParameter(prefix + "slope"))
            slopeParam->setValueNotifyingHost(slopeParam->getNormalisableRange().convertTo0to1(static_cast<float>(FilterSlope::Slope12dB)));

        if (auto* stereoParam = apvts.getParameter(prefix + "stereo"))
            stereoParam->setValueNotifyingHost(stereoParam->getNormalisableRange().convertTo0to1(static_cast<float>(StereoPlacement::Stereo)));

        if (auto* gqParam = apvts.getParameter(prefix + "gain_q"))
            gqParam->setValueNotifyingHost(0.0f);

        if (soloBandIndex.load() == bandIndex)
            setSolo(-1, 0.0f);

        triggerLinearPhaseUpdate();
        pushUndoSnapshot();
        triggerAutoGainRematch();
    }
}

int QiviFrequencyAudioProcessor::findAnotherUsedBand(int excludeIndex) const
{
    for (int i = 0; i < maxBands; ++i)
    {
        if (i == excludeIndex) continue;
        juce::String prefix = "band" + juce::String(i + 1) + "_";
        auto* usedRaw = apvts.getRawParameterValue(prefix + "used");
        auto* enRaw = apvts.getRawParameterValue(prefix + "enabled");
        bool used = false;
        if (usedRaw != nullptr)
            used = usedRaw->load() > 0.5f;
        else if (enRaw != nullptr)
            used = enRaw->load() > 0.5f;

        if (used)
            return i;
    }
    return -1;
}

int QiviFrequencyAudioProcessor::splitBand(int bandIndex)
{
    if (bandIndex < 0 || bandIndex >= maxBands)
        return -1;

    juce::String srcPrefix = "band" + juce::String(bandIndex + 1) + "_";
    float freq = apvts.getRawParameterValue(srcPrefix + "freq")->load();
    float gain = apvts.getRawParameterValue(srcPrefix + "gain")->load();
    int type = static_cast<int>(apvts.getRawParameterValue(srcPrefix + "type")->load());
    float q = apvts.getRawParameterValue(srcPrefix + "q")->load();
    int slope = static_cast<int>(apvts.getRawParameterValue(srcPrefix + "slope")->load());

    // Turn source band to Left
    if (auto* stParam = apvts.getParameter(srcPrefix + "stereo"))
        stParam->setValueNotifyingHost(stParam->getNormalisableRange().convertTo0to1(static_cast<float>(StereoPlacement::Left)));

    // Create a duplicate band for Right
    int newBand = addBandAt(freq, gain, type);
    if (newBand != -1)
    {
        juce::String newPrefix = "band" + juce::String(newBand + 1) + "_";
        if (auto* qP = apvts.getParameter(newPrefix + "q"))
            qP->setValueNotifyingHost(qP->getNormalisableRange().convertTo0to1(q));
        if (auto* slP = apvts.getParameter(newPrefix + "slope"))
            slP->setValueNotifyingHost(slP->getNormalisableRange().convertTo0to1(static_cast<float>(slope)));
        if (auto* stP = apvts.getParameter(newPrefix + "stereo"))
            stP->setValueNotifyingHost(stP->getNormalisableRange().convertTo0to1(static_cast<float>(StereoPlacement::Right)));
    }
    pushUndoSnapshot();
    return newBand;
}

void QiviFrequencyAudioProcessor::pushUndoSnapshot()
{
    if (isRestoringState.load(std::memory_order_acquire)) return;
    auto cur = apvts.copyState();
    {
        const juce::ScopedLock sl(stateLock);
        if (!undoStack.empty() && undoStack.back().isEquivalentTo(cur))
            return;
        undoStack.push_back(std::move(cur));
        if (undoStack.size() > 50)
            undoStack.erase(undoStack.begin());
        redoStack.clear();
    }
    notifyUndoRedoChangedAsync();
}

bool QiviFrequencyAudioProcessor::canUndo() const noexcept
{
    const juce::ScopedLock sl(stateLock);
    return !undoStack.empty();
}

bool QiviFrequencyAudioProcessor::canRedo() const noexcept
{
    const juce::ScopedLock sl(stateLock);
    return !redoStack.empty();
}

void QiviFrequencyAudioProcessor::performUndo()
{
    juce::ValueTree target;
    {
        const juce::ScopedLock sl(stateLock);
        if (undoStack.empty()) return;
        redoStack.push_back(apvts.copyState());
        target = undoStack.back().createCopy();
        undoStack.pop_back();
    }
    isRestoringState.store(true, std::memory_order_release);
    apvts.replaceState(std::move(target));
    isRestoringState.store(false, std::memory_order_release);
    triggerLinearPhaseUpdate();
    triggerAutoGainRematch();
    notifyUndoRedoChangedAsync();
}

void QiviFrequencyAudioProcessor::performRedo()
{
    juce::ValueTree target;
    {
        const juce::ScopedLock sl(stateLock);
        if (redoStack.empty()) return;
        undoStack.push_back(apvts.copyState());
        target = redoStack.back().createCopy();
        redoStack.pop_back();
    }
    isRestoringState.store(true, std::memory_order_release);
    apvts.replaceState(std::move(target));
    isRestoringState.store(false, std::memory_order_release);
    triggerLinearPhaseUpdate();
    triggerAutoGainRematch();
    notifyUndoRedoChangedAsync();
}

void QiviFrequencyAudioProcessor::switchAB()
{
    juce::ValueTree target;
    {
        const juce::ScopedLock sl(stateLock);
        auto cur = apvts.copyState();
        if (activeSlot.load(std::memory_order_acquire) == 0)
        {
            stateA = std::move(cur);
            activeSlot.store(1, std::memory_order_release);
            if (stateB.isValid())
                target = stateB.createCopy();
        }
        else
        {
            stateB = std::move(cur);
            activeSlot.store(0, std::memory_order_release);
            if (stateA.isValid())
                target = stateA.createCopy();
        }
        undoStack.clear();
        redoStack.clear();
    }

    if (target.isValid())
    {
        isRestoringState.store(true, std::memory_order_release);
        apvts.replaceState(std::move(target));
        isRestoringState.store(false, std::memory_order_release);
    }
    triggerLinearPhaseUpdate();
    triggerAutoGainRematch();
    notifyUndoRedoChangedAsync();
}

void QiviFrequencyAudioProcessor::copyAB()
{
    auto cur = apvts.copyState();
    {
        const juce::ScopedLock sl(stateLock);
        if (activeSlot.load(std::memory_order_acquire) == 0)
            stateB = std::move(cur);
        else
            stateA = std::move(cur);
    }
    notifyUndoRedoChangedAsync();
}

void QiviFrequencyAudioProcessor::startBlindTest()
{
    juce::ValueTree target;
    {
        const juce::ScopedLock sl(stateLock);
        auto cur = apvts.copyState();
        if (activeSlot.load(std::memory_order_acquire) == 0)
            stateA = cur.createCopy();
        else
            stateB = cur.createCopy();

        if (!stateA.isValid()) stateA = cur.createCopy();
        if (!stateB.isValid()) stateB = cur.createCopy();

        blindPreTestState = std::move(cur);
        bool opt1IsA = juce::Random::getSystemRandom().nextBool();
        blindOption1IsA.store(opt1IsA, std::memory_order_release);
        blindActiveOption.store(1, std::memory_order_release);
        blindModeActive.store(true, std::memory_order_release);

        target = (opt1IsA ? stateA : stateB).createCopy();
    }

    if (target.isValid())
    {
        isRestoringState.store(true, std::memory_order_release);
        apvts.replaceState(std::move(target));
        isRestoringState.store(false, std::memory_order_release);
    }
    triggerLinearPhaseUpdate();
    notifyUndoRedoChangedAsync();
}

void QiviFrequencyAudioProcessor::setBlindOption(int option)
{
    if (!blindModeActive.load(std::memory_order_acquire)) return;
    int newOpt = (option == 2) ? 2 : 1;
    blindActiveOption.store(newOpt, std::memory_order_release);
    bool opt1IsA = blindOption1IsA.load(std::memory_order_acquire);
    bool wantA = (newOpt == 1) ? opt1IsA : !opt1IsA;

    juce::ValueTree target;
    {
        const juce::ScopedLock sl(stateLock);
        target = (wantA ? stateA : stateB).createCopy();
    }

    if (target.isValid())
    {
        isRestoringState.store(true, std::memory_order_release);
        apvts.replaceState(std::move(target));
        isRestoringState.store(false, std::memory_order_release);
    }
    triggerLinearPhaseUpdate();
    notifyUndoRedoChangedAsync();
}

QiviFrequencyAudioProcessor::BlindResult QiviFrequencyAudioProcessor::revealAndKeepBlindTest()
{
    BlindResult res;
    res.chosenOption = blindActiveOption.load(std::memory_order_acquire);
    res.option1WasA = blindOption1IsA.load(std::memory_order_acquire);
    bool wonA = (res.chosenOption == 1) ? res.option1WasA : !res.option1WasA;
    res.winningSlot = wonA ? 0 : 1;

    activeSlot.store(res.winningSlot, std::memory_order_release);
    blindModeActive.store(false, std::memory_order_release);
    triggerLinearPhaseUpdate();
    notifyUndoRedoChangedAsync();
    return res;
}

void QiviFrequencyAudioProcessor::cancelBlindTest()
{
    if (!blindModeActive.load(std::memory_order_acquire)) return;
    blindModeActive.store(false, std::memory_order_release);

    juce::ValueTree restoreTree;
    {
        const juce::ScopedLock sl(stateLock);
        if (blindPreTestState.isValid())
            restoreTree = blindPreTestState.createCopy();
    }

    if (restoreTree.isValid())
    {
        isRestoringState.store(true, std::memory_order_release);
        apvts.replaceState(std::move(restoreTree));
        isRestoringState.store(false, std::memory_order_release);
    }
    triggerLinearPhaseUpdate();
    notifyUndoRedoChangedAsync();
}

void QiviFrequencyAudioProcessor::run()
{
    while (!threadShouldExit())
    {
        wait(30);
        if (threadShouldExit()) break;

        if (getPhaseMode() == PhaseMode::LinearPhase)
        {
            // If the user is actively dragging in UI, NEVER recalculate or reload FIR yet!
            if (isActivelyEditing.load())
                continue;

            // Ensure parameter movement has stopped for at least 250ms
            auto now = juce::Time::getMillisecondCounter();
            if ((now - lastParamChangeTime.load()) < 250)
                continue;

            int curRes = getLinearPhaseResolution();
            std::array<BandParameters, maxBands> curParams;
            getBandParametersFast(curParams);
            bool diff = (curRes != lastLinearResolution) || linearPhaseNeedsUpdate.load();
            if (!diff)
            {
                for (size_t i = 0; i < maxBands; ++i)
                {
                    if (curParams[i].enabled != lastLinearParams[i].enabled ||
                        std::abs(curParams[i].frequency - lastLinearParams[i].frequency) > 0.01f ||
                        std::abs(curParams[i].gainDb - lastLinearParams[i].gainDb) > 0.01f ||
                        std::abs(curParams[i].q - lastLinearParams[i].q) > 0.001f ||
                        curParams[i].filterType != lastLinearParams[i].filterType ||
                        curParams[i].slope != lastLinearParams[i].slope ||
                        curParams[i].stereoPlacement != lastLinearParams[i].stereoPlacement ||
                        curParams[i].gainQInteraction != lastLinearParams[i].gainQInteraction)
                    {
                        diff = true;
                        break;
                    }
                }
            }

            if (diff)
            {
                linearPhaseNeedsUpdate.store(false);
                updateLinearPhaseIRBackground();
                lastLinearCalcTime.store(juce::Time::getMillisecondCounter());
            }
        }
    }
}

void QiviFrequencyAudioProcessor::updateLinearPhaseIRBackground(bool isPrepareSync)
{
    const juce::ScopedLock buildLock(linearPhaseBuildLock);
    if (!linearPhasePrepared.load(std::memory_order_acquire))
        return;

    int res = getLinearPhaseResolution();
    res = juce::jlimit(0, 4, res);
    const int N = LinearPhaseResolution::getFftSize(res);
    const int halfN = N / 2;

    std::array<BandParameters, maxBands> currentParams;
    getBandParametersFast(currentParams);
    double sr = preparedSampleRate.load(std::memory_order_acquire);
    if (sr <= 0.0) sr = 48000.0;

    std::vector<BandParameters> activeBands;
    activeBands.reserve(maxBands);
    bool hasMidSide = false;
    bool hasLeftRight = false;
    for (const auto& bp : currentParams)
    {
        if (bp.enabled)
        {
            activeBands.push_back(bp);
            if (bp.stereoPlacement == StereoPlacement::Mid || bp.stereoPlacement == StereoPlacement::Side)
                hasMidSide = true;
            else if (bp.stereoPlacement == StereoPlacement::Left || bp.stereoPlacement == StereoPlacement::Right)
                hasLeftRight = true;
        }
    }

    const double binFreqStep = (sr * 0.5) / static_cast<double>(halfN);

    auto synthesizeIrFromSpectrum = [&](const std::vector<float>& realBins, std::vector<float>& outIr)
    {
        std::fill(linearPhaseFftData.begin(), linearPhaseFftData.begin() + (N * 2), 0.0f);
        for (int k = 0; k <= halfN; ++k)
        {
            linearPhaseFftData[static_cast<size_t>(2 * k)] = realBins[static_cast<size_t>(k)];
            linearPhaseFftData[static_cast<size_t>(2 * k + 1)] = 0.0f; // Pure Zero Phase!
        }

        linearFfts[res]->performRealOnlyInverseTransform(linearPhaseFftData.data());

        // Shift by halfN to center the zero-phase impulse at sample halfN
        for (int i = 0; i < N; ++i)
        {
            int srcIdx = (i - halfN + N) % N;
            outIr[static_cast<size_t>(i)] = linearPhaseFftData[static_cast<size_t>(srcIdx)];
        }

        // Strictly symmetric Tukey window (alpha = 0.35) around center sample halfN
        // Guarantees exact h[halfN - k] == h[halfN + k] (true zero-phase symmetry)
        constexpr float alpha = 0.35f;
        const int edge = static_cast<int>(alpha * N * 0.5f);
        outIr[0] = 0.0f;
        for (int i = 1; i <= edge && (N - i) < N; ++i)
        {
            float w = 0.5f * (1.0f - std::cos(juce::MathConstants<float>::pi * static_cast<float>(i) / static_cast<float>(edge)));
            outIr[static_cast<size_t>(i)] *= w;
            outIr[static_cast<size_t>(N - i)] *= w;
        }
    };

    const bool isStereoBus = (linearPhaseSpec.numChannels > 1);
    bool needCross = false;

    if (!isStereoBus)
    {
        // Mono Bus: Stereo, Left, and Mid bands shape channel 0; Right & Side leave Mono untouched
        for (int k = 0; k <= halfN; ++k)
        {
            const double freq = k * binFreqStep;
            double mag = 1.0;
            for (const auto& bp : activeBands)
            {
                if (bp.stereoPlacement == StereoPlacement::Stereo ||
                    bp.stereoPlacement == StereoPlacement::Left ||
                    bp.stereoPlacement == StereoPlacement::Mid)
                {
                    mag *= static_cast<double>(EQBandDSP::calculateAnalogMagnitude(freq, bp));
                }
            }
            linearPhaseMagLL[static_cast<size_t>(k)] = static_cast<float>(juce::jlimit(0.0, 100.0, mag));
        }
        synthesizeIrFromSpectrum(linearPhaseMagLL, linearPhaseIrLL);
        needCross = false;
    }
    else if (!hasMidSide && !hasLeftRight)
    {
        // Fast path 1: Pure Stereo EQ -> single IFFT shared across both channels (0 cross terms)
        for (int k = 0; k <= halfN; ++k)
        {
            const double freq = k * binFreqStep;
            double mag = 1.0;
            for (const auto& bp : activeBands)
                mag *= static_cast<double>(EQBandDSP::calculateAnalogMagnitude(freq, bp));
            linearPhaseMagLL[static_cast<size_t>(k)] = static_cast<float>(juce::jlimit(0.0, 100.0, mag));
        }
        synthesizeIrFromSpectrum(linearPhaseMagLL, linearPhaseIrLL);
        std::copy(linearPhaseIrLL.begin(), linearPhaseIrLL.begin() + N, linearPhaseIrRR.begin());
        needCross = false;
    }
    else if (!hasMidSide)
    {
        // Fast path 2: Stereo + Left/Right only -> diagonal 2-channel FIR (0 cross terms)
        for (int k = 0; k <= halfN; ++k)
        {
            const double freq = k * binFreqStep;
            double magL = 1.0;
            double magR = 1.0;
            for (const auto& bp : activeBands)
            {
                const double h = static_cast<double>(EQBandDSP::calculateAnalogMagnitude(freq, bp));
                if (bp.stereoPlacement == StereoPlacement::Stereo || bp.stereoPlacement == StereoPlacement::Left)
                    magL *= h;
                if (bp.stereoPlacement == StereoPlacement::Stereo || bp.stereoPlacement == StereoPlacement::Right)
                    magR *= h;
            }
            linearPhaseMagLL[static_cast<size_t>(k)] = static_cast<float>(juce::jlimit(0.0, 100.0, magL));
            linearPhaseMagRR[static_cast<size_t>(k)] = static_cast<float>(juce::jlimit(0.0, 100.0, magR));
        }
        synthesizeIrFromSpectrum(linearPhaseMagLL, linearPhaseIrLL);
        synthesizeIrFromSpectrum(linearPhaseMagRR, linearPhaseIrRR);
        needCross = false;
    }
    else
    {
        // Full 2x2 FIR Matrix: supports Mid, Side, Left, Right, and Stereo SIMULTANEOUSLY!
        // L_out = H_LL * L + H_LR * R
        // R_out = H_RL * L + H_RR * R
        for (int k = 0; k <= halfN; ++k)
        {
            const double freq = k * binFreqStep;
            double tLL = 1.0, tLR = 0.0;
            double tRL = 0.0, tRR = 1.0;

            for (const auto& bp : activeBands)
            {
                const double h = juce::jlimit(0.0, 100.0, static_cast<double>(EQBandDSP::calculateAnalogMagnitude(freq, bp)));
                switch (bp.stereoPlacement)
                {
                    case StereoPlacement::Left:
                        tLL *= h;
                        tLR *= h;
                        break;

                    case StereoPlacement::Right:
                        tRL *= h;
                        tRR *= h;
                        break;

                    case StereoPlacement::Mid:
                    {
                        const double a = 0.5 * (h + 1.0);
                        const double c = 0.5 * (h - 1.0);
                        const double nLL = a * tLL + c * tRL;
                        const double nRL = c * tLL + a * tRL;
                        const double nLR = a * tLR + c * tRR;
                        const double nRR = c * tLR + a * tRR;
                        tLL = nLL; tRL = nRL; tLR = nLR; tRR = nRR;
                        break;
                    }

                    case StereoPlacement::Side:
                    {
                        const double a = 0.5 * (1.0 + h);
                        const double c = 0.5 * (1.0 - h);
                        const double nLL = a * tLL + c * tRL;
                        const double nRL = c * tLL + a * tRL;
                        const double nLR = a * tLR + c * tRR;
                        const double nRR = c * tLR + a * tRR;
                        tLL = nLL; tRL = nRL; tLR = nLR; tRR = nRR;
                        break;
                    }

                    case StereoPlacement::Stereo:
                    default:
                        tLL *= h; tLR *= h;
                        tRL *= h; tRR *= h;
                        break;
                }
            }

            linearPhaseMagLL[static_cast<size_t>(k)] = static_cast<float>(juce::jlimit(-100.0, 100.0, tLL));
            linearPhaseMagRR[static_cast<size_t>(k)] = static_cast<float>(juce::jlimit(-100.0, 100.0, tRR));
            linearPhaseMagLR[static_cast<size_t>(k)] = static_cast<float>(juce::jlimit(-100.0, 100.0, tLR));
            linearPhaseMagRL[static_cast<size_t>(k)] = static_cast<float>(juce::jlimit(-100.0, 100.0, tRL));
        }

        if (!hasLeftRight)
        {
            // Pure Mid/Side + Stereo: matrix is symmetric (H_LL == H_RR and H_LR == H_RL) -> only 2 IFFTs needed
            synthesizeIrFromSpectrum(linearPhaseMagLL, linearPhaseIrLL);
            std::copy(linearPhaseIrLL.begin(), linearPhaseIrLL.begin() + N, linearPhaseIrRR.begin());
            synthesizeIrFromSpectrum(linearPhaseMagLR, linearPhaseIrLR);
            std::copy(linearPhaseIrLR.begin(), linearPhaseIrLR.begin() + N, linearPhaseIrRL.begin());
        }
        else
        {
            synthesizeIrFromSpectrum(linearPhaseMagLL, linearPhaseIrLL);
            synthesizeIrFromSpectrum(linearPhaseMagRR, linearPhaseIrRR);
            synthesizeIrFromSpectrum(linearPhaseMagLR, linearPhaseIrLR);
            synthesizeIrFromSpectrum(linearPhaseMagRL, linearPhaseIrRL);
        }
        needCross = true;
    }

    auto loadIntoBank = [&](LinearPhaseBank& bank)
    {
        if (isStereoBus)
        {
            juce::AudioBuffer<float> irDirect(2, N);
            irDirect.copyFrom(0, 0, linearPhaseIrLL.data(), N);
            irDirect.copyFrom(1, 0, linearPhaseIrRR.data(), N);
            bank.convDirect.loadImpulseResponse(std::move(irDirect), sr,
                                                juce::dsp::Convolution::Stereo::yes,
                                                juce::dsp::Convolution::Trim::no,
                                                juce::dsp::Convolution::Normalise::no);
            bank.convDirect.prepare(linearPhaseSpec);

            if (needCross)
            {
                juce::AudioBuffer<float> irCross(2, N);
                irCross.copyFrom(0, 0, linearPhaseIrLR.data(), N);
                irCross.copyFrom(1, 0, linearPhaseIrRL.data(), N);
                bank.convCross.loadImpulseResponse(std::move(irCross), sr,
                                                   juce::dsp::Convolution::Stereo::yes,
                                                   juce::dsp::Convolution::Trim::no,
                                                   juce::dsp::Convolution::Normalise::no);
                bank.convCross.prepare(linearPhaseSpec);
            }
            else if (isPrepareSync)
            {
                juce::AudioBuffer<float> zeroCross(2, 1);
                zeroCross.clear();
                bank.convCross.loadImpulseResponse(std::move(zeroCross), sr,
                                                   juce::dsp::Convolution::Stereo::yes,
                                                   juce::dsp::Convolution::Trim::no,
                                                   juce::dsp::Convolution::Normalise::no);
                bank.convCross.prepare(linearPhaseSpec);
            }
        }
        else
        {
            juce::AudioBuffer<float> irMono(1, N);
            irMono.copyFrom(0, 0, linearPhaseIrLL.data(), N);
            bank.convDirect.loadImpulseResponse(std::move(irMono), sr,
                                                juce::dsp::Convolution::Stereo::no,
                                                juce::dsp::Convolution::Trim::no,
                                                juce::dsp::Convolution::Normalise::no);
            bank.convDirect.prepare(linearPhaseSpec);
        }

        bank.hasCrossTerms = needCross;
    };

    if (isPrepareSync)
    {
        loadIntoBank(linearPhaseBanks[0]);
        loadIntoBank(linearPhaseBanks[1]);
        publishedLinearBank.store(0, std::memory_order_seq_cst);
    }
    else
    {
        const int curPub = publishedLinearBank.load(std::memory_order_acquire);
        const int target = 1 - curPub;

        // Wait on background thread if audio thread is still finishing a block on the target bank
        while (audioReadingLinearBank.load(std::memory_order_seq_cst) == target && !threadShouldExit())
            wait(1);

        if (threadShouldExit())
            return;

        loadIntoBank(linearPhaseBanks[static_cast<size_t>(target)]);
        publishedLinearBank.store(target, std::memory_order_seq_cst);
        newLinearIrPublished.store(true, std::memory_order_release);
    }

    for (size_t i = 0; i < maxBands; ++i)
        lastLinearParams[i] = currentParams[i];
    lastLinearResolution = res;
}

void QiviFrequencyAudioProcessor::processBlock(juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;
    const int totalNumInputChannels = getTotalNumInputChannels();
    const int totalNumOutputChannels = getTotalNumOutputChannels();
    const int totalNumSamples = buffer.getNumSamples();

    if (totalNumSamples <= 0 || totalNumOutputChannels <= 0)
        return;

    const int maxChunk = std::max(1, preparedMaxBlockSize);
    if (totalNumSamples <= maxChunk)
    {
        processSubBlock(buffer, totalNumInputChannels, totalNumOutputChannels);
        return;
    }

    // Variable / oversized buffer safety (e.g. FL Studio): chunk cleanly on stack with 0 allocations
    const int numCh = std::min(buffer.getNumChannels(), 8);
    float* chanPtrs[8]{};
    int offset = 0;
    while (offset < totalNumSamples)
    {
        const int chunk = std::min(maxChunk, totalNumSamples - offset);
        for (int ch = 0; ch < numCh; ++ch)
            chanPtrs[ch] = buffer.getWritePointer(ch, offset);

        juce::AudioBuffer<float> subBuffer(chanPtrs, numCh, chunk);
        processSubBlock(subBuffer, totalNumInputChannels, totalNumOutputChannels);
        offset += chunk;
    }
}

void QiviFrequencyAudioProcessor::processSubBlock(juce::AudioBuffer<float>& buffer,
                                                  int totalNumInputChannels,
                                                  int totalNumOutputChannels)
{
    const int numSamples = buffer.getNumSamples();
    const double sr = preparedSampleRate.load(std::memory_order_relaxed);

    for (int i = totalNumInputChannels; i < totalNumOutputChannels; ++i)
        buffer.clear(i, 0, numSamples);

    // Global Bypass handling with click-free smooth crossfade
    bool isBypassed = (cachedParams.bypass != nullptr) && (cachedParams.bypass->load(std::memory_order_relaxed) > 0.5f);
    bypassCrossfade.setTargetValue(isBypassed ? 0.0f : 1.0f);
    bool fullyBypassed = (bypassCrossfade.getCurrentValue() <= 0.0001f && !bypassCrossfade.isSmoothing());
    int soloBand = soloBandIndex.load(std::memory_order_relaxed);
    bool isAutoGainOn = (cachedParams.autoGain != nullptr) && (cachedParams.autoGain->load(std::memory_order_relaxed) > 0.5f);

    if (bypassCrossfade.isSmoothing())
    {
        const int drySamples = std::min(numSamples, bypassDryBuffer.getNumSamples());
        const int dryChans = std::min(totalNumInputChannels, bypassDryBuffer.getNumChannels());
        for (int ch = 0; ch < dryChans; ++ch)
            bypassDryBuffer.copyFrom(ch, 0, buffer, ch, 0, drySamples);
    }

    // Analyzer mode check to avoid unnecessary FFT accumulation
    int analyzerMode = cachedParams.analyzerMode != nullptr ? static_cast<int>(cachedParams.analyzerMode->load(std::memory_order_relaxed)) : 3;
    bool showPre = (analyzerMode == 1 || analyzerMode == 3);
    bool showPost = (analyzerMode == 2 || analyzerMode == 3);

    // Capture Pre-EQ samples for Spectrum Analyzer (Vectorized block copy)
    if (showPre && totalNumInputChannels > 0)
    {
        const float* readPtr = buffer.getReadPointer(0);
        int rem = numSamples;
        int srcOffset = 0;
        while (rem > 0)
        {
            size_t space = static_cast<size_t>(SpectrumAnalyzer::fftSize) - fftPrePos;
            size_t n = std::min(static_cast<size_t>(rem), space);
            std::memcpy(fftPreAccum.data() + fftPrePos, readPtr + srcOffset, n * sizeof(float));
            fftPrePos += n;
            srcOffset += static_cast<int>(n);
            rem -= static_cast<int>(n);
            if (fftPrePos >= static_cast<size_t>(SpectrumAnalyzer::fftSize))
            {
                fftPreQueue.push(fftPreAccum);
                fftPrePos = 0;
            }
        }
    }

    // Read band parameters & update sample-accurate settle counter BEFORE Auto-Gain K-Weighting
    getBandParametersFast(audioThreadBandParams);
    const auto& currentParams = audioThreadBandParams;
    int currentPhaseMode = getPhaseMode();

    bool anyBandChanged = false;
    for (size_t i = 0; i < maxBands; ++i)
    {
        if (currentParams[i].enabled != lastAudioBandParams[i].enabled ||
            std::abs(currentParams[i].frequency - lastAudioBandParams[i].frequency) > 0.01f ||
            std::abs(currentParams[i].gainDb - lastAudioBandParams[i].gainDb) > 0.01f ||
            std::abs(currentParams[i].q - lastAudioBandParams[i].q) > 0.001f ||
            currentParams[i].filterType != lastAudioBandParams[i].filterType ||
            currentParams[i].slope != lastAudioBandParams[i].slope ||
            currentParams[i].stereoPlacement != lastAudioBandParams[i].stereoPlacement ||
            currentParams[i].gainQInteraction != lastAudioBandParams[i].gainQInteraction)
        {
            anyBandChanged = true;
            lastAudioBandParams = currentParams;
            break;
        }
    }

    if (anyBandChanged)
    {
        lastParamChangeTime.store(juce::Time::getMillisecondCounter(), std::memory_order_relaxed);
        samplesSinceLastParamChange = 0;
        autoGainParamSettlePending = true;
    }
    else
    {
        samplesSinceLastParamChange += static_cast<uint64_t>(numSamples);
    }

    // Sample-accurate parameter settle detection BEFORE K-Weighting measurement starts
    if (autoGainParamSettlePending && samplesSinceLastParamChange > static_cast<uint64_t>(sr * 0.20))
    {
        autoGainParamSettlePending = false;
        if (isAutoGainOn)
            autoGainNeedsRematch.store(true, std::memory_order_release);
    }

    // Smart Auto-Gain state transition & K-Weighting reset BEFORE measuring block 1 Pre/Post!
    if (!isAutoGainOn || fullyBypassed || soloBand >= 0)
    {
        if (wasAutoGainOn)
        {
            autoGainState.store(static_cast<int>(AutoGainState::Off), std::memory_order_release);
            autoGainProgress.store(0.0f, std::memory_order_release);
            currentAutoGainDb.store(0.0f, std::memory_order_release);
            lockedAutoGainDb = 0.0f;
            smoothedAutoGain.setTargetValue(1.0f);
            wasAutoGainOn = false;
        }
    }
    else if (!wasAutoGainOn || autoGainNeedsRematch.exchange(false, std::memory_order_acq_rel))
    {
        kWeightPre.reset();
        kWeightPost.reset();
        autoGainState.store(static_cast<int>(AutoGainState::Measuring), std::memory_order_release);
        autoGainActiveSampleCount = 0.0;
        autoGainPreSumSq = 0.0;
        autoGainPostSumSq = 0.0;
        autoGainProgress.store(0.0f, std::memory_order_release);
        wasAutoGainOn = true;
    }

    // Smart Auto-Gain: Pre-EQ K-Weighting energy measurement (Gated: only when measuring!)
    const bool needsAutoGainMeasure = isAutoGainOn && !fullyBypassed && soloBand < 0 &&
                                      (autoGainState.load(std::memory_order_relaxed) == static_cast<int>(AutoGainState::Measuring));

    float preSumSq = 0.0f;
    if (needsAutoGainMeasure)
    {
        for (int ch = 0; ch < totalNumInputChannels; ++ch)
        {
            const float* inPtr = buffer.getReadPointer(ch);
            for (int s = 0; s < numSamples; ++s)
            {
                float kSample = kWeightPre.processSample(ch, inPtr[s]);
                preSumSq += kSample * kSample;
            }
        }
    }

    // Flush compensation delay line cleanly when switching INTO Linear Phase mode
    if (currentPhaseMode != lastAudioPhaseMode)
    {
        if (currentPhaseMode == PhaseMode::LinearPhase)
        {
            linearPhaseCompDelay.reset();
            linearPhaseCrossfade.setCurrentAndTargetValue(0.0f);
            convolutionPrimingSamplesRemaining = static_cast<int>(sr * 0.06);
        }
        lastAudioPhaseMode = currentPhaseMode;
    }

    if (newLinearIrPublished.exchange(false, std::memory_order_acq_rel))
    {
        // Give new ping-pong convolution bank ~60ms to fill overlap-add pipeline before crossfading
        convolutionPrimingSamplesRemaining = static_cast<int>(sr * 0.06);
    }
    else if (convolutionPrimingSamplesRemaining > 0)
    {
        convolutionPrimingSamplesRemaining = std::max(0, convolutionPrimingSamplesRemaining - numSamples);
    }

    const bool activelyEditing = isActivelyEditing.load(std::memory_order_relaxed) ||
                                 (samplesSinceLastParamChange < static_cast<uint64_t>(sr * 0.28));

    if (activelyEditing || convolutionPrimingSamplesRemaining > 0)
    {
        linearPhaseCrossfade.setTargetValue(0.0f); // Route to Delayed IIR
    }
    else
    {
        linearPhaseCrossfade.setTargetValue(1.0f); // Route to Linear Phase FIR
    }

    soloBand = soloBandIndex.load(std::memory_order_relaxed);
    if (soloBand >= 0 && soloBand < maxBands)
    {
        const auto& sp = currentParams[static_cast<size_t>(soloBand)];
        if (soloNeedsCoeffUpdate.exchange(false) ||
            soloBand != lastAudioSoloBand ||
            sp.filterType != lastAudioSoloType ||
            std::abs(sp.frequency - lastAudioSoloFreq) > 0.01f ||
            std::abs(sp.q - lastAudioSoloQ) > 0.001f ||
            sp.stereoPlacement != lastAudioSoloPlacement)
        {
            lastAudioSoloBand = soloBand;
            lastAudioSoloType = sp.filterType;
            lastAudioSoloFreq = sp.frequency;
            lastAudioSoloQ = sp.q;
            lastAudioSoloPlacement = sp.stereoPlacement;

            BandParameters soloParams;
            soloParams.isUsed = true;
            soloParams.isBypassed = false;
            soloParams.enabled = true;
            soloParams.frequency = sp.frequency;
            soloParams.q = juce::jlimit(0.1f, 30.0f, sp.q);
            soloParams.slope = FilterSlope::Slope12dB;
            soloParams.stereoPlacement = sp.stereoPlacement;
            soloParams.gainDb = 0.0f;

            if (sp.filterType == FilterType::LowCut)
            {
                soloParams.filterType = FilterType::HighCut;
                soloParams.q = 0.7071f;
            }
            else if (sp.filterType == FilterType::HighCut)
            {
                soloParams.filterType = FilterType::LowCut;
                soloParams.q = 0.7071f;
            }
            else
            {
                soloParams.filterType = FilterType::BandPass;
            }

            soloDSP.updateCoefficients(soloParams);
        }
    }
    else
    {
        lastAudioSoloBand = -1;
    }

    if (soloBand >= 0 && !fullyBypassed)
    {
        // Solo audition mode active (Pro-Q 4 Manual page 23)
        // processSolo isolates Mid/Side/L/R with zero inverted crosstalk
        juce::dsp::AudioBlock<float> block(buffer);
        juce::dsp::ProcessContextReplacing<float> context(block);
        soloDSP.processSolo(context);

        float soloGain = juce::Decibels::decibelsToGain(soloGainDb.load(std::memory_order_relaxed));
        buffer.applyGain(soloGain);
    }
    else if (!fullyBypassed)
    {
        if (currentPhaseMode == PhaseMode::LinearPhase)
        {
            int res = getLinearPhaseResolution();
            res = juce::jlimit(0, 4, res);
            int N = LinearPhaseResolution::getFftSize(res);
            linearPhaseCompDelay.setDelay(static_cast<float>(N / 2));

            const int procChannels = std::min(buffer.getNumChannels(), preparedNumOutputChannels);
            const int blockSamples = std::min(numSamples, linearScratchBuffer.getNumSamples());
            const int blockChannels = std::min(procChannels, linearScratchBuffer.getNumChannels());

            // ALWAYS clear scratch buffer before copying to guarantee NO uninitialized memory
            linearScratchBuffer.clear(0, blockSamples);

            for (int ch = 0; ch < blockChannels; ++ch)
                linearScratchBuffer.copyFrom(ch, 0, buffer, ch, 0, blockSamples);

            // Construct iirBlock with EXACTLY blockChannels & blockSamples
            if (blockChannels > 0 && blockSamples > 0)
            {
                juce::dsp::AudioBlock<float> iirBlock(linearScratchBuffer.getArrayOfWritePointers(),
                                                      static_cast<size_t>(blockChannels),
                                                      0,
                                                      static_cast<size_t>(blockSamples));
                juce::dsp::ProcessContextReplacing<float> iirContext(iirBlock);

                for (size_t i = 0; i < dspBandsLinear.size(); ++i)
                    dspBandsLinear[i].updateCoefficients(currentParams[i]);

                for (auto& band : dspBandsLinear)
                    band.process(iirContext);

                // Sanitize scratch buffer BEFORE passing to delay line to prevent NaN/Inf ringbuffer poisoning
                for (int ch = 0; ch < blockChannels; ++ch)
                {
                    float* sPtr = linearScratchBuffer.getWritePointer(ch);
                    for (int s = 0; s < blockSamples; ++s)
                    {
                        float v = sPtr[s];
                        if (std::isnan(v) || std::isinf(v)) sPtr[s] = 0.0f;
                        else if (v > 15.85f) sPtr[s] = 15.85f;
                        else if (v < -15.85f) sPtr[s] = -15.85f;
                    }
                }

                linearPhaseCompDelay.process(iirContext);
            }

            // Lock-free acquisition of currently published Linear Phase Ping-Pong bank
            if (procChannels > 0 && linearPhasePrepared.load(std::memory_order_acquire))
            {
                int bankIdx = publishedLinearBank.load(std::memory_order_acquire);
                audioReadingLinearBank.store(bankIdx, std::memory_order_seq_cst);
                int verifyIdx = publishedLinearBank.load(std::memory_order_seq_cst);
                if (verifyIdx != bankIdx)
                {
                    bankIdx = verifyIdx;
                    audioReadingLinearBank.store(bankIdx, std::memory_order_seq_cst);
                }

                auto& bank = linearPhaseBanks[static_cast<size_t>(bankIdx)];
                const int convSamples = std::min(numSamples, linearCrossScratchBuffer.getNumSamples());

                if (bank.hasCrossTerms && procChannels >= 2 && convSamples > 0)
                {
                    // 2x2 Matrix FIR: L_out = H_LL*L + H_LR*R, R_out = H_RL*L + H_RR*R
                    linearCrossScratchBuffer.copyFrom(0, 0, buffer, 1, 0, convSamples); // R -> ch0
                    linearCrossScratchBuffer.copyFrom(1, 0, buffer, 0, 0, convSamples); // L -> ch1

                    juce::dsp::AudioBlock<float> directBlock(buffer.getArrayOfWritePointers(),
                                                             2, 0, static_cast<size_t>(convSamples));
                    juce::dsp::ProcessContextReplacing<float> directContext(directBlock);
                    bank.convDirect.process(directContext);

                    juce::dsp::AudioBlock<float> crossBlock(linearCrossScratchBuffer.getArrayOfWritePointers(),
                                                            2, 0, static_cast<size_t>(convSamples));
                    juce::dsp::ProcessContextReplacing<float> crossContext(crossBlock);
                    bank.convCross.process(crossContext);

                    buffer.addFrom(0, 0, linearCrossScratchBuffer, 0, 0, convSamples);
                    buffer.addFrom(1, 0, linearCrossScratchBuffer, 1, 0, convSamples);
                }
                else
                {
                    juce::dsp::AudioBlock<float> firBlock(buffer.getArrayOfWritePointers(),
                                                          static_cast<size_t>(procChannels),
                                                          0,
                                                          static_cast<size_t>(numSamples));
                    juce::dsp::ProcessContextReplacing<float> firContext(firBlock);
                    bank.convDirect.process(firContext);
                }

                audioReadingLinearBank.store(-1, std::memory_order_release);
            }

            // Sanitize FIR convolution output
            for (int ch = 0; ch < procChannels; ++ch)
            {
                float* fPtr = buffer.getWritePointer(ch);
                for (int s = 0; s < numSamples; ++s)
                {
                    float v = fPtr[s];
                    if (std::isnan(v) || std::isinf(v)) fPtr[s] = 0.0f;
                    else if (v > 15.85f) fPtr[s] = 15.85f;
                    else if (v < -15.85f) fPtr[s] = -15.85f;
                }
            }

            // Seamless crossfade between Delayed IIR (0.0) and Linear Phase FIR (1.0)
            if (linearPhaseCrossfade.isSmoothing() || linearPhaseCrossfade.getCurrentValue() < 0.999f)
            {
                for (int s = 0; s < blockSamples; ++s)
                {
                    float firGain = linearPhaseCrossfade.getNextValue();
                    float iirGain = 1.0f - firGain;
                    for (int ch = 0; ch < blockChannels; ++ch)
                    {
                        float firSample = buffer.getSample(ch, s);
                        float iirSample = linearScratchBuffer.getSample(ch, s);
                        buffer.setSample(ch, s, firSample * firGain + iirSample * iirGain);
                    }
                }
            }
            else
            {
                linearPhaseCrossfade.skip(numSamples);
            }

            // AllPass filters introduce phase adjustments only (magnitude is 1.0 everywhere).
            // In Linear Phase mode, process AllPass bands via direct IIR so phase shift is correctly applied!
            for (size_t b = 0; b < dspBands.size(); ++b)
            {
                if (currentParams[b].enabled && currentParams[b].filterType == FilterType::AllPass && procChannels > 0)
                {
                    dspBands[b].updateCoefficients(currentParams[b]);
                    juce::dsp::AudioBlock<float> apBlock(buffer.getArrayOfWritePointers(),
                                                         static_cast<size_t>(procChannels),
                                                         0,
                                                         static_cast<size_t>(numSamples));
                    juce::dsp::ProcessContextReplacing<float> apContext(apBlock);
                    dspBands[b].process(apContext);
                }
            }
        }
        else if (currentPhaseMode == PhaseMode::NaturalPhase && oversampling != nullptr)
        {
            // Natural Phase: 2x Oversampling with dedicated 2x sample rate filters
            const int procChannels = std::min(buffer.getNumChannels(), preparedNumOutputChannels);
            if (procChannels > 0)
            {
                for (size_t i = 0; i < dspBandsNatural.size(); ++i)
                    dspBandsNatural[i].updateCoefficients(currentParams[i]);

                juce::dsp::AudioBlock<float> block(buffer.getArrayOfWritePointers(),
                                                   static_cast<size_t>(procChannels),
                                                   0,
                                                   static_cast<size_t>(numSamples));
                auto oversampledBlock = oversampling->processSamplesUp(block);
                juce::dsp::ProcessContextReplacing<float> context(oversampledBlock);

                for (auto& band : dspBandsNatural)
                    band.process(context);

                oversampling->processSamplesDown(block);
            }
        }
        else // Zero Latency mode: Direct IIR minimum-phase biquads, 0 latency, ultra low CPU
        {
            for (size_t i = 0; i < dspBands.size(); ++i)
                dspBands[i].updateCoefficients(currentParams[i]);

            juce::dsp::AudioBlock<float> block(buffer);
            juce::dsp::ProcessContextReplacing<float> context(block);

            for (auto& band : dspBands)
                band.process(context);
        }
    }

    // Seamless crossfade between Dry and Wet when toggling Bypass (Zero Clicks / Pops)
    if (bypassCrossfade.isSmoothing())
    {
        const int drySamples = std::min(numSamples, bypassDryBuffer.getNumSamples());
        const int dryChans = std::min(totalNumInputChannels, bypassDryBuffer.getNumChannels());
        for (int s = 0; s < drySamples; ++s)
        {
            float wetGain = bypassCrossfade.getNextValue();
            float dryGain = 1.0f - wetGain;
            for (int ch = 0; ch < dryChans; ++ch)
            {
                float wetSample = buffer.getSample(ch, s);
                float drySample = bypassDryBuffer.getSample(ch, s);
                buffer.setSample(ch, s, wetSample * wetGain + drySample * dryGain);
            }
        }
    }
    else
    {
        bypassCrossfade.skip(numSamples);
    }

    // Smart Auto-Gain: Post-EQ K-Weighting energy measurement (Gated: only when measuring!)
    float postSumSq = 0.0f;
    if (needsAutoGainMeasure)
    {
        for (int ch = 0; ch < totalNumInputChannels; ++ch)
        {
            const float* postPtr = buffer.getReadPointer(ch);
            for (int s = 0; s < numSamples; ++s)
            {
                float kSample = kWeightPost.processSample(ch, postPtr[s]);
                postSumSq += kSample * kSample;
            }
        }
    }

    int totalChannelSamples = numSamples * std::max(1, totalNumInputChannels);
    float blockPreMS = preSumSq / static_cast<float>(totalChannelSamples);
    float blockPostMS = postSumSq / static_cast<float>(totalChannelSamples);

    if (isAutoGainOn && !fullyBypassed && soloBand < 0)
    {
        auto currentState = static_cast<AutoGainState>(autoGainState.load(std::memory_order_relaxed));
        if (currentState == AutoGainState::Measuring)
        {
            // Active block detection: accumulate blocks where signal > -56 dBFS (2.5e-6f MS energy)
            constexpr float activeThresholdMS = 2.5e-6f;
            if (blockPreMS >= activeThresholdMS || blockPostMS >= activeThresholdMS)
            {
                autoGainPreSumSq += static_cast<double>(preSumSq);
                autoGainPostSumSq += static_cast<double>(postSumSq);
                autoGainActiveSampleCount += static_cast<double>(totalChannelSamples);

                double targetTotalSamples = autoGainTargetActiveSamples * std::max(1, totalNumInputChannels);
                float progress = static_cast<float>(autoGainActiveSampleCount / targetTotalSamples);
                autoGainProgress.store(juce::jlimit(0.0f, 1.0f, progress), std::memory_order_release);

                if (autoGainActiveSampleCount >= targetTotalSamples)
                {
                    // 1.75s active measurement completed!
                    double avgPreMS = autoGainPreSumSq / autoGainActiveSampleCount;
                    double avgPostMS = autoGainPostSumSq / autoGainActiveSampleCount;
                    double lPre = 10.0 * std::log10(avgPreMS + 1e-12);
                    double lPost = 10.0 * std::log10(avgPostMS + 1e-12);
                    double deltaDb = lPre - lPost;
                    lockedAutoGainDb = juce::jlimit(-18.0f, 18.0f, static_cast<float>(deltaDb));

                    // LOCK!
                    autoGainState.store(static_cast<int>(AutoGainState::Locked), std::memory_order_release);
                    autoGainProgress.store(1.0f, std::memory_order_release);
                    currentAutoGainDb.store(lockedAutoGainDb, std::memory_order_release);
                    smoothedAutoGain.setTargetValue(juce::Decibels::decibelsToGain(lockedAutoGainDb));
                }
            }
        }
        else if (currentState == AutoGainState::Locked)
        {
            // Static Locked state: target is completely frozen. Zero dynamic modulation, 100% dynamics preserved!
            smoothedAutoGain.setTargetValue(juce::Decibels::decibelsToGain(lockedAutoGainDb));
            currentAutoGainDb.store(lockedAutoGainDb, std::memory_order_release);
        }
    }

    // Audition Monitor: Solo Mid or Solo Side (Pro-Q 4 Audition feature)
    bool soloM = cachedParams.soloMid != nullptr && cachedParams.soloMid->load(std::memory_order_relaxed) > 0.5f;
    bool soloS = cachedParams.soloSide != nullptr && cachedParams.soloSide->load(std::memory_order_relaxed) > 0.5f;
    if (totalNumInputChannels > 1 && (soloM || soloS))
    {
        for (int s = 0; s < numSamples; ++s)
        {
            float l = buffer.getSample(0, s);
            float r = buffer.getSample(1, s);
            if (soloM)
            {
                float mid = 0.5f * (l + r);
                buffer.setSample(0, s, mid);
                buffer.setSample(1, s, mid);
            }
            else if (soloS)
            {
                float side = 0.5f * (l - r);
                buffer.setSample(0, s, side);
                buffer.setSample(1, s, side);
            }
        }
    }
    else if (totalNumInputChannels == 1 && soloS)
    {
        // Mono signal contains zero Side component
        buffer.clear(0, 0, numSamples);
    }

    // Apply master output gain and smart auto-gain
    float targetGain = juce::Decibels::decibelsToGain(cachedParams.outputGain != nullptr ? cachedParams.outputGain->load(std::memory_order_relaxed) : 0.0f);
    smoothedOutputGain.setTargetValue(targetGain);

    const int numChannels = buffer.getNumChannels();
    if (numChannels > 0)
    {
        if (!smoothedOutputGain.isSmoothing() && !smoothedAutoGain.isSmoothing())
        {
            float totalGain = smoothedOutputGain.getCurrentValue() * smoothedAutoGain.getCurrentValue();
            if (std::abs(totalGain - 1.0f) > 0.00001f)
            {
                buffer.applyGain(totalGain);
            }
        }
        else
        {
            for (int sample = 0; sample < numSamples; ++sample)
            {
                float mGain = smoothedOutputGain.getNextValue();
                float aGain = smoothedAutoGain.getNextValue();
                float totalGain = mGain * aGain;
                for (int ch = 0; ch < numChannels; ++ch)
                {
                    buffer.setSample(ch, sample, buffer.getSample(ch, sample) * totalGain);
                }
            }
        }
    }

    // =========================================================================
    // ABSOLUTE AUDIO SAFETY GUARD & BRICKWALL PROTECTION
    // Guarantees zero NaNs, zero infinities, and hard clamps output to safe headroom (+24 dBFS)
    // =========================================================================
    constexpr float maxHeadroomLinear = 15.85f; // +24 dBFS
    for (int ch = 0; ch < numChannels; ++ch)
    {
        float* channelData = buffer.getWritePointer(ch);
        for (int s = 0; s < numSamples; ++s)
        {
            float val = channelData[s];
            if (std::isnan(val) || std::isinf(val))
            {
                val = 0.0f;
            }
            else if (val > maxHeadroomLinear)
            {
                val = maxHeadroomLinear;
            }
            else if (val < -maxHeadroomLinear)
            {
                val = -maxHeadroomLinear;
            }
            channelData[s] = val;
        }
    }

    // Capture Post-EQ samples for Spectrum Analyzer (Vectorized block copy)
    if (showPost && numChannels > 0)
    {
        const float* readPtr = buffer.getReadPointer(0);
        int rem = numSamples;
        int srcOffset = 0;
        while (rem > 0)
        {
            size_t space = static_cast<size_t>(SpectrumAnalyzer::fftSize) - fftPostPos;
            size_t n = std::min(static_cast<size_t>(rem), space);
            std::memcpy(fftPostAccum.data() + fftPostPos, readPtr + srcOffset, n * sizeof(float));
            fftPostPos += n;
            srcOffset += static_cast<int>(n);
            rem -= static_cast<int>(n);
            if (fftPostPos >= static_cast<size_t>(SpectrumAnalyzer::fftSize))
            {
                fftPostQueue.push(fftPostAccum);
                fftPostPos = 0;
            }
        }
    }

    // Capture Mid/Side Post-EQ samples for Live Phase-Vision Spectrum (Mono & Stereo safe, 0 heap alloc)
    bool isPhaseVisionOn = (cachedParams.phaseVision != nullptr && cachedParams.phaseVision->load(std::memory_order_relaxed) > 0.5f);
    if (isPhaseVisionOn && showPost && numChannels >= 1)
    {
        const float* lPtr = buffer.getReadPointer(0);
        const float* rPtr = (numChannels >= 2) ? buffer.getReadPointer(1) : nullptr;
        for (int s = 0; s < numSamples; ++s)
        {
            float l = lPtr[s];
            if (rPtr != nullptr)
            {
                float r = rPtr[s];
                fftPostPhaseAccum.mid[fftPostMsPos] = 0.5f * (l + r);
                fftPostPhaseAccum.side[fftPostMsPos] = 0.5f * (l - r);
            }
            else
            {
                fftPostPhaseAccum.mid[fftPostMsPos] = l;
                fftPostPhaseAccum.side[fftPostMsPos] = 0.0f;
            }
            fftPostMsPos++;
            if (fftPostMsPos >= static_cast<size_t>(SpectrumAnalyzer::fftSize))
            {
                fftPostPhaseQueue.push(fftPostPhaseAccum);
                fftPostMsPos = 0;
            }
        }
    }

    // Measure output levels for meter display
    float maxL = 0.0f, maxR = 0.0f;
    if (numChannels > 0)
    {
        maxL = buffer.getMagnitude(0, 0, numSamples);
        maxR = (numChannels > 1) ? buffer.getMagnitude(1, 0, numSamples) : maxL;
    }
    outputLevelL.store(maxL, std::memory_order_relaxed);
    outputLevelR.store(maxR, std::memory_order_relaxed);
}

juce::AudioProcessorEditor* QiviFrequencyAudioProcessor::createEditor()
{
    return new QiviFrequencyAudioProcessorEditor(*this);
}

void QiviFrequencyAudioProcessor::getStateInformation(juce::MemoryBlock& destData)
{
    auto state = apvts.copyState();
    juce::ValueTree copyA, copyB;
    int slot = activeSlot.load(std::memory_order_acquire);
    {
        const juce::ScopedLock sl(stateLock);
        if (slot == 0) stateA = state.createCopy();
        else           stateB = state.createCopy();
        if (stateA.isValid()) copyA = stateA.createCopy();
        if (stateB.isValid()) copyB = stateB.createCopy();
    }

    state.setProperty("qivi_activeSlot", slot, nullptr);

    std::unique_ptr<juce::XmlElement> xml(state.createXml());
    if (xml == nullptr)
        return;

    if (copyA.isValid())
    {
        std::unique_ptr<juce::XmlElement> xmlA(copyA.createXml());
        if (xmlA != nullptr)
        {
            xmlA->setTagName("QIVI_StateA");
            xml->addChildElement(xmlA.release());
        }
    }
    if (copyB.isValid())
    {
        std::unique_ptr<juce::XmlElement> xmlB(copyB.createXml());
        if (xmlB != nullptr)
        {
            xmlB->setTagName("QIVI_StateB");
            xml->addChildElement(xmlB.release());
        }
    }
    copyXmlToBinary(*xml, destData);
}

void QiviFrequencyAudioProcessor::setStateInformation(const void* data, int sizeInBytes)
{
    std::unique_ptr<juce::XmlElement> xmlState(getXmlFromBinary(data, sizeInBytes));
    if (xmlState != nullptr && xmlState->hasTagName(apvts.state.getType()))
    {
        int restoredSlot = xmlState->getIntAttribute("qivi_activeSlot", 0);
        juce::ValueTree newStateA, newStateB;

        if (auto* xmlA = xmlState->getChildByName("QIVI_StateA"))
        {
            xmlA->setTagName(apvts.state.getType().toString());
            newStateA = juce::ValueTree::fromXml(*xmlA);
            xmlState->removeChildElement(xmlA, true);
        }

        if (auto* xmlB = xmlState->getChildByName("QIVI_StateB"))
        {
            xmlB->setTagName(apvts.state.getType().toString());
            newStateB = juce::ValueTree::fromXml(*xmlB);
            xmlState->removeChildElement(xmlB, true);
        }

        auto mainState = juce::ValueTree::fromXml(*xmlState);
        if (!newStateA.isValid()) newStateA = mainState.createCopy();
        if (!newStateB.isValid()) newStateB = mainState.createCopy();

        {
            const juce::ScopedLock sl(stateLock);
            stateA = std::move(newStateA);
            stateB = std::move(newStateB);
            undoStack.clear();
            redoStack.clear();
        }

        blindModeActive.store(false, std::memory_order_release);
        activeSlot.store(restoredSlot, std::memory_order_release);

        isRestoringState.store(true, std::memory_order_release);
        apvts.replaceState(std::move(mainState));
        isRestoringState.store(false, std::memory_order_release);

        triggerLinearPhaseUpdate();
        triggerAutoGainRematch();
        notifyUndoRedoChangedAsync();
    }
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new QiviFrequencyAudioProcessor();
}
