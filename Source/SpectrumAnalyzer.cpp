#include "SpectrumAnalyzer.h"

SpectrumAnalyzer::SpectrumAnalyzer()
    : forwardFFT(fftOrder),
      window(fftSize, juce::dsp::WindowingFunction<float>::hann)
{
    postFftData.fill(0.0f);
    postCurrentMagnitudes.fill(-100.0f);
    postSmoothedMagnitudes.fill(-100.0f);
    postPeakMagnitudes.fill(-100.0f);
    postPeakHoldTimer.fill(0.0f);

    preFftData.fill(0.0f);
    preCurrentMagnitudes.fill(-100.0f);
    preSmoothedMagnitudes.fill(-100.0f);

    midFftData.fill(0.0f);
    sideFftData.fill(0.0f);
    smoothedMidPow.fill(0.0f);
    smoothedSidePow.fill(0.0f);
    lastPhaseUpdateTime = juce::Time::currentTimeMillis();

    lastUpdateTime = -1;
}

void SpectrumAnalyzer::processQueue(SPSCQueue<FFTBlock, 16>& queue,
                                    std::array<float, fftSize * 2>& fftData,
                                    std::array<float, numBins>& currentMags,
                                    std::array<float, numBins>& smoothedMags,
                                    std::array<float, numBins>* peakMags,
                                    std::array<float, numBins>* peakHoldTimers,
                                    bool& isSilentFlag,
                                    juce::int64& lastDataTime,
                                    juce::int64 now,
                                    float dt)
{
    FFTBlock block;
    bool hasNewData = false;

    while (queue.pop(block))
    {
        hasNewData = true;
    }

    // Fast O(1) idle skip when queue is empty and analyzer has already decayed to silence floor
    if (!hasNewData && isSilentFlag)
        return;

    if (hasNewData)
    {
        lastDataTime = now;

        std::copy(block.begin(), block.end(), fftData.begin());
        std::fill(fftData.begin() + fftSize, fftData.end(), 0.0f);

        window.multiplyWithWindowingTable(fftData.data(), fftSize);
        forwardFFT.performFrequencyOnlyForwardTransform(fftData.data());

        const float normFactor = 1.0f / static_cast<float>(fftSize);
        for (int i = 0; i < numBins; ++i)
        {
            float mag = fftData[static_cast<size_t>(i)] * normFactor * 2.0f;
            float db = juce::Decibels::gainToDecibels(mag, -100.0f);
            currentMags[static_cast<size_t>(i)] = db;
        }
    }
    else if ((now - lastDataTime) > 250)
    {
        // Only clear target floor after >250ms without new FFT blocks (DAW stopped),
        // safe for large DAW buffers (2048-4096 samples) and high CPU load while preventing 21Hz flicker!
        currentMags.fill(-100.0f);
    }

    // Natural gravity fall-off ballistics (fast responsive attack, smooth exponential decay)
    float decayAmount = decayRateDbPerSec * dt;
    float peakDecayAmount = 18.0f * dt; // 18 dB/sec for peak hold release
    bool anyAboveFloor = false;

    for (int i = 0; i < numBins; ++i)
    {
        float target = currentMags[static_cast<size_t>(i)];
        float& smoothed = smoothedMags[static_cast<size_t>(i)];

        if (target > smoothed)
            smoothed = smoothed + (target - smoothed) * 0.78f; // Responsive attack
        else
            smoothed = std::max(target, smoothed - decayAmount); // Gravity release

        if (smoothed > -95.0f)
            anyAboveFloor = true;

        // Peak Hold logic with 1.5s retention
        if (peakMags != nullptr && peakHoldTimers != nullptr)
        {
            float& peak = (*peakMags)[static_cast<size_t>(i)];
            float& hold = (*peakHoldTimers)[static_cast<size_t>(i)];

            if (smoothed >= peak)
            {
                peak = smoothed;
                hold = 1.5f; // Hold peak for 1.5 seconds
            }
            else
            {
                if (hold > 0.0f)
                {
                    hold -= dt;
                }
                else
                {
                    peak = std::max(smoothed, peak - peakDecayAmount);
                }
            }

            if (peak > -95.0f)
                anyAboveFloor = true;
        }
    }

    isSilentFlag = !anyAboveFloor;
}

void SpectrumAnalyzer::updateFftData(SPSCQueue<FFTBlock, 16>& postQueue,
                                     SPSCQueue<FFTBlock, 16>& preQueue,
                                     juce::int64 nowMs)
{
    const juce::int64 now = (nowMs >= 0) ? nowMs : juce::Time::currentTimeMillis();
    const float dt = (lastUpdateTime >= 0 && now >= lastUpdateTime)
        ? juce::jlimit(0.001f, 0.1f, static_cast<float>(now - lastUpdateTime) / 1000.0f)
        : 0.016f;
    lastUpdateTime = now;

    processQueue(postQueue, postFftData, postCurrentMagnitudes, postSmoothedMagnitudes,
                 &postPeakMagnitudes, &postPeakHoldTimer, postSilent, lastPostDataTime, now, dt);
    processQueue(preQueue, preFftData, preCurrentMagnitudes, preSmoothedMagnitudes,
                 nullptr, nullptr, preSilent, lastPreDataTime, now, dt);
}

void SpectrumAnalyzer::updatePhaseData(SPSCQueue<StereoFFTBlock, 16>& phaseQueue)
{
    auto now = juce::Time::currentTimeMillis();
    float dt = (lastPhaseUpdateTime > 0) ? juce::jlimit(0.001f, 0.5f, static_cast<float>(now - lastPhaseUpdateTime) / 1000.0f) : 0.016f;
    lastPhaseUpdateTime = now;

    StereoFFTBlock block{};
    bool hasNewData = false;

    // Drain queue and retain only the latest block
    while (phaseQueue.pop(block))
    {
        hasNewData = true;
    }

    // Fast O(1) idle skip when already silent
    if (!hasNewData && phaseSilent)
        return;

    if (hasNewData)
    {
        lastPhaseDataTime = now;

        std::copy(block.mid.begin(), block.mid.end(), midFftData.begin());
        std::fill(midFftData.begin() + fftSize, midFftData.end(), 0.0f);
        window.multiplyWithWindowingTable(midFftData.data(), fftSize);
        forwardFFT.performFrequencyOnlyForwardTransform(midFftData.data());

        std::copy(block.side.begin(), block.side.end(), sideFftData.begin());
        std::fill(sideFftData.begin() + fftSize, sideFftData.end(), 0.0f);
        window.multiplyWithWindowingTable(sideFftData.data(), fftSize);
        forwardFFT.performFrequencyOnlyForwardTransform(sideFftData.data());

        const float normFactor = 1.0f / static_cast<float>(fftSize);
        // Temporal Smoothing ~500 ms (clamped safely in [0.02f, 0.25f])
        float alpha = juce::jlimit(0.02f, 0.25f, 1.0f - std::exp(-dt / 0.50f));
        bool anyPhaseActive = false;

        for (int i = 0; i < numBins; ++i)
        {
            float mMag = midFftData[static_cast<size_t>(i)] * normFactor * 2.0f;
            float sMag = sideFftData[static_cast<size_t>(i)] * normFactor * 2.0f;
            float mPow = mMag * mMag;
            float sPow = sMag * sMag;

            float& smM = smoothedMidPow[static_cast<size_t>(i)];
            float& smS = smoothedSidePow[static_cast<size_t>(i)];
            smM += (mPow - smM) * alpha;
            smS += (sPow - smS) * alpha;
            if (smM > 1e-8f || smS > 1e-8f)
                anyPhaseActive = true;
        }
        phaseSilent = !anyPhaseActive;
    }
    else if ((now - lastPhaseDataTime) > 150)
    {
        // Decay smoothly when audio stream stopped for > 150ms
        float decayAlpha = juce::jlimit(0.02f, 0.25f, 1.0f - std::exp(-dt / 0.50f));
        bool anyPhaseActive = false;
        for (int i = 0; i < numBins; ++i)
        {
            float& smM = smoothedMidPow[static_cast<size_t>(i)];
            float& smS = smoothedSidePow[static_cast<size_t>(i)];
            smM -= smM * decayAlpha;
            smS -= smS * decayAlpha;
            if (smM < 1e-9f) smM = 0.0f;
            if (smS < 1e-9f) smS = 0.0f;
            if (smM > 1e-8f || smS > 1e-8f)
                anyPhaseActive = true;
        }
        phaseSilent = !anyPhaseActive;
    }
}

bool SpectrumAnalyzer::hasActiveSignal() const noexcept
{
    return !postSilent || !preSilent || (phaseVisionEnabled && !phaseSilent);
}

float SpectrumAnalyzer::getPhaseCorrelationForFreqRange(float fLow, float fHigh, float& outEnergyDb) const
{
    float nyquist = sampleRate * 0.5f;
    if (nyquist <= 0.0f)
        nyquist = 22050.0f;

    float binLowF = (fLow / nyquist) * static_cast<float>(numBins);
    float binHighF = (fHigh / nyquist) * static_cast<float>(numBins);

    int binLow = juce::jlimit(0, numBins - 1, static_cast<int>(std::floor(binLowF)));
    int binHigh = juce::jlimit(binLow, numBins - 1, static_cast<int>(std::ceil(binHighF)));

    float sumM = 0.0f;
    float sumS = 0.0f;

    for (int b = binLow; b <= binHigh; ++b)
    {
        sumM += smoothedMidPow[static_cast<size_t>(b)];
        sumS += smoothedSidePow[static_cast<size_t>(b)];
    }

    float total = sumM + sumS;
    outEnergyDb = 10.0f * std::log10(total + 1e-12f);

    // Silence anti-false-alarm rule: if energy < -72 dB, report neutral +1.0f (no red false alarms on noise floor)
    if (outEnergyDb < -72.0f)
        return 1.0f;

    return (total > 1e-12f) ? juce::jlimit(-1.0f, 1.0f, (sumM - sumS) / total) : 1.0f;
}

juce::Colour SpectrumAnalyzer::getPhaseColour(float corr, float energyDb, float freqHz)
{
    // Silence / Noise floor: Default clean Cyan
    if (energyDb < -72.0f)
        return juce::Colour(0xff38bdf8);

    // Vùng Xanh Cyan (Tight): corr >= +0.40f -> 0xff38bdf8
    if (corr >= 0.40f)
        return juce::Colour(0xff38bdf8);

    // Ngưỡng cảnh báo thích ứng theo chuẩn nhạc thương mại:
    // Dải trầm (< 250 Hz): -0.05f (bass cần mono chặt chẽ)
    // Dải trung & cao (>= 250 Hz): -0.18f (cho phép stereo/reverb rộng tự nhiên)
    const float warnThreshold = (freqHz < 250.0f) ? -0.05f : -0.18f;

    // Vùng Vàng Gold (Healthy Wide):
    // Từ warnThreshold đến +0.40f chuyển mượt giữa Vàng (0xfffbbf24) và Xanh Cyan (0xff38bdf8)
    if (corr >= warnThreshold)
    {
        float t = (corr - warnThreshold) / (0.40f - warnThreshold); // 0.0 -> Gold, 1.0 -> Cyan
        t = juce::jlimit(0.0f, 1.0f, t);
        return juce::Colour(0xfffbbf24).interpolatedWith(juce::Colour(0xff38bdf8), t);
    }

    // Vùng Đỏ Crimson (Danger):
    // Dưới warnThreshold chuyển dần từ Vàng (0xfffbbf24) sang Đỏ (0xfff43f5e), đạt đỏ đậm nhất tại -0.55f trở xuống
    const float dangerThreshold = -0.55f;
    float t = (warnThreshold - corr) / (warnThreshold - dangerThreshold); // 0.0 -> Gold, 1.0 -> Crimson Red
    t = juce::jlimit(0.0f, 1.0f, t);
    return juce::Colour(0xfffbbf24).interpolatedWith(juce::Colour(0xfff43f5e), t);
}

float SpectrumAnalyzer::interpolateLevel(const std::array<float, numBins>& mags, float freqHz) const
{
    if (freqHz <= 0.0f || sampleRate <= 0.0f)
        return -100.0f;

    const float nyquist = sampleRate * 0.5f;
    // Any frequency at or above Nyquist has no audio signal in digital domain
    if (freqHz >= nyquist)
        return -100.0f;

    float bin = (freqHz / nyquist) * static_cast<float>(numBins);
    int lowerBin = juce::jlimit(0, numBins - 2, static_cast<int>(bin));
    float fraction = juce::jlimit(0.0f, 1.0f, bin - static_cast<float>(lowerBin));

    float val1 = mags[static_cast<size_t>(lowerBin)];
    float val2 = mags[static_cast<size_t>(lowerBin + 1)];

    float rawDb = val1 + fraction * (val2 - val1);

    // Apply spectrum tilt slope only to actual audio signals above the noise floor
    if (tiltSlopeDbPerOct != 0.0f && freqHz > 0.0f)
    {
        if (rawDb > -88.0f)
        {
            float octaves = std::log2(std::max(10.0f, freqHz) / 1000.0f);
            float tiltAmount = tiltSlopeDbPerOct * octaves;
            // Smoothly fade in tilt above noise floor (-88 dB to -75 dB) so silence remains perfectly flat at bottom
            float signalWeight = juce::jlimit(0.0f, 1.0f, (rawDb - (-88.0f)) / 13.0f);
            rawDb += tiltAmount * signalWeight;
        }
    }

    // Near Nyquist (top 5%), smoothly taper to -100 dB to prevent boundary jump
    if (freqHz > nyquist * 0.95f)
    {
        float taper = (nyquist - freqHz) / (nyquist * 0.05f);
        taper = juce::jlimit(0.0f, 1.0f, taper);
        rawDb = -100.0f + (rawDb - (-100.0f)) * taper;
    }

    return juce::jlimit(-120.0f, 30.0f, rawDb);
}

float SpectrumAnalyzer::getPostLevelAtFrequency(float freqHz) const
{
    return interpolateLevel(postSmoothedMagnitudes, freqHz);
}

float SpectrumAnalyzer::getPostPeakLevelAtFrequency(float freqHz) const
{
    return interpolateLevel(postPeakMagnitudes, freqHz);
}

float SpectrumAnalyzer::getPreLevelAtFrequency(float freqHz) const
{
    return interpolateLevel(preSmoothedMagnitudes, freqHz);
}

float SpectrumAnalyzer::interpolateLevelIndexed(const std::array<float, numBins>& mags, int index) const
{
    int lowerBin = cachedLowerBin[static_cast<size_t>(index)];
    float fraction = cachedFrac[static_cast<size_t>(index)];

    float val1 = mags[static_cast<size_t>(lowerBin)];
    float val2 = mags[static_cast<size_t>(lowerBin + 1)];

    float rawDb = val1 + fraction * (val2 - val1);

    if (tiltSlopeDbPerOct != 0.0f && rawDb > -88.0f)
    {
        float octaves = cachedOctaves[static_cast<size_t>(index)];
        float tiltAmount = tiltSlopeDbPerOct * octaves;
        float signalWeight = juce::jlimit(0.0f, 1.0f, (rawDb - (-88.0f)) / 13.0f);
        rawDb += tiltAmount * signalWeight;
    }

    float taper = cachedNyquistTaper[static_cast<size_t>(index)];
    if (taper < 1.0f)
    {
        rawDb = -100.0f + (rawDb - (-100.0f)) * taper;
    }

    return juce::jlimit(-120.0f, 30.0f, rawDb);
}

float SpectrumAnalyzer::getPostLevelAtIndex(int index) const
{
    return interpolateLevelIndexed(postSmoothedMagnitudes, index);
}

float SpectrumAnalyzer::getPostPeakLevelAtIndex(int index) const
{
    return interpolateLevelIndexed(postPeakMagnitudes, index);
}

float SpectrumAnalyzer::getPreLevelAtIndex(int index) const
{
    return interpolateLevelIndexed(preSmoothedMagnitudes, index);
}

void SpectrumAnalyzer::drawSpectrum(juce::Graphics& g, juce::Rectangle<float> bounds,
                                    float minHz, float maxHz,
                                    float minDb, float maxDb,
                                    bool showPre, bool showPost)
{
    if (minHz != cachedMinHz || maxHz != cachedMaxHz || sampleRate != cachedSampleRate)
    {
        cachedMinHz = minHz;
        cachedMaxHz = maxHz;
        cachedSampleRate = sampleRate;
        float nyquist = sampleRate * 0.5f;

        for (int i = 0; i <= numDisplayPoints; ++i)
        {
            float normX = static_cast<float>(i) / static_cast<float>(numDisplayPoints);
            float freqHz = minHz * std::pow(maxHz / minHz, normX);
            cachedFreqs[static_cast<size_t>(i)] = freqHz;

            if (freqHz >= nyquist)
            {
                cachedLowerBin[static_cast<size_t>(i)] = numBins - 2;
                cachedFrac[static_cast<size_t>(i)] = 1.0f;
                cachedOctaves[static_cast<size_t>(i)] = 0.0f;
                cachedNyquistTaper[static_cast<size_t>(i)] = 0.0f;
            }
            else
            {
                float bin = (freqHz / nyquist) * static_cast<float>(numBins);
                int lower = juce::jlimit(0, numBins - 2, static_cast<int>(bin));
                cachedLowerBin[static_cast<size_t>(i)] = lower;
                cachedFrac[static_cast<size_t>(i)] = juce::jlimit(0.0f, 1.0f, bin - static_cast<float>(lower));
                cachedOctaves[static_cast<size_t>(i)] = std::log2(std::max(10.0f, freqHz) / 1000.0f);
                if (freqHz > nyquist * 0.95f)
                    cachedNyquistTaper[static_cast<size_t>(i)] = juce::jlimit(0.0f, 1.0f, (nyquist - freqHz) / (nyquist * 0.05f));
                else
                    cachedNyquistTaper[static_cast<size_t>(i)] = 1.0f;
            }
        }

        // Precompute Phase-Vision lookup stops
        const float stepProp = 1.0f / static_cast<float>(numPhaseStops - 1);
        for (int s = 0; s < numPhaseStops; ++s)
        {
            float prop = static_cast<float>(s) * stepProp;
            cachedPhaseProp[static_cast<size_t>(s)] = prop;
            float fc = minHz * std::pow(maxHz / minHz, prop);
            cachedPhaseFreqs[static_cast<size_t>(s)] = fc;
            float fLow = fc * 0.74f;
            float fHigh = fc * 1.35f;
            float binLowF = (fLow / nyquist) * static_cast<float>(numBins);
            float binHighF = (fHigh / nyquist) * static_cast<float>(numBins);
            int bLow = juce::jlimit(0, numBins - 1, static_cast<int>(std::floor(binLowF)));
            cachedPhaseBinLow[static_cast<size_t>(s)] = bLow;
            cachedPhaseBinHigh[static_cast<size_t>(s)] = juce::jlimit(bLow, numBins - 1, static_cast<int>(std::ceil(binHighF)));
        }
    }

    const int numPoints = numDisplayPoints;
    float bottomY = bounds.getBottom();

    // 1. Draw Pre-EQ Spectrum if enabled (subtle purple/slate line)
    if (showPre)
    {
        prePath.clear();
        bool started = false;
        float maxPreDb = minDb;

        for (int i = 0; i <= numPoints; ++i)
        {
            float normX = static_cast<float>(i) / static_cast<float>(numPoints);
            float x = bounds.getX() + normX * bounds.getWidth();
            float db = getPreLevelAtIndex(i);
            if (db > maxPreDb)
                maxPreDb = db;

            float normY = juce::jmap(db, minDb, maxDb, bounds.getBottom(), bounds.getY());
            float y = juce::jlimit(bounds.getY(), bounds.getBottom(), normY);

            if (!started)
            {
                prePath.startNewSubPath(x, y);
                started = true;
            }
            else
            {
                prePath.lineTo(x, y);
            }
        }

        // Only draw if signal exceeds baseline floor to avoid artificial horizontal baseline when silent
        if (started && maxPreDb > minDb + 0.5f)
        {
            // Pre-EQ: soft purple-indigo line (subtle, behind post)
            g.setColour(juce::Colour(0x706366f1)); // indigo-purple
            g.strokePath(prePath, juce::PathStrokeType(1.0f, juce::PathStrokeType::beveled, juce::PathStrokeType::rounded));
        }
    }

    // 2. Draw Post-EQ Spectrum if enabled (glowing cyan fill and line)
    if (showPost)
    {
        postPath.clear();
        fillPath.clear();
        bool started = false;
        float prevX = bounds.getX();
        float maxPostDb = minDb;

        for (int i = 0; i <= numPoints; ++i)
        {
            float normX = static_cast<float>(i) / static_cast<float>(numPoints);
            float x = bounds.getX() + normX * bounds.getWidth();
            float db = getPostLevelAtIndex(i);
            if (db > maxPostDb)
                maxPostDb = db;

            float normY = juce::jmap(db, minDb, maxDb, bounds.getBottom(), bounds.getY());
            float y = juce::jlimit(bounds.getY(), bounds.getBottom(), normY);

            if (!started)
            {
                postPath.startNewSubPath(x, y);
                fillPath.startNewSubPath(x, bottomY);
                fillPath.lineTo(x, y);
                started = true;
            }
            else
            {
                postPath.lineTo(x, y);
                fillPath.lineTo(x, y);
            }
            prevX = x;
        }

        // Only draw if signal exceeds baseline floor to avoid artificial horizontal baseline when silent
        if (started && maxPostDb > minDb + 0.5f)
        {
            fillPath.lineTo(prevX, bottomY);
            fillPath.closeSubPath();

            if (phaseVisionEnabled)
            {
                // Live Phase-Vision wide perceptual window (~0.85 octave) with 26 smooth stops
                phaseGrad.point1 = { bounds.getX(), 0.0f };
                phaseGrad.point2 = { bounds.getRight(), 0.0f };
                phaseGrad.isRadial = false;
                phaseGrad.clearColours();

                phaseFillGrad.point1 = { bounds.getX(), 0.0f };
                phaseFillGrad.point2 = { bounds.getRight(), 0.0f };
                phaseFillGrad.isRadial = false;
                phaseFillGrad.clearColours();

                phaseGlowGrad.point1 = { bounds.getX(), 0.0f };
                phaseGlowGrad.point2 = { bounds.getRight(), 0.0f };
                phaseGlowGrad.isRadial = false;
                phaseGlowGrad.clearColours();

                for (int s = 0; s < numPhaseStops; ++s)
                {
                    float prop = cachedPhaseProp[static_cast<size_t>(s)];
                    float fc = cachedPhaseFreqs[static_cast<size_t>(s)];
                    int bLow = cachedPhaseBinLow[static_cast<size_t>(s)];
                    int bHigh = cachedPhaseBinHigh[static_cast<size_t>(s)];

                    float sumM = 0.0f;
                    float sumS = 0.0f;
                    for (int b = bLow; b <= bHigh; ++b)
                    {
                        sumM += smoothedMidPow[static_cast<size_t>(b)];
                        sumS += smoothedSidePow[static_cast<size_t>(b)];
                    }
                    float total = sumM + sumS;
                    float sliceEnergyDb = 10.0f * std::log10(total + 1e-12f);
                    float corr = 1.0f;
                    if (sliceEnergyDb >= -72.0f && total > 1e-12f)
                    {
                        corr = juce::jlimit(-1.0f, 1.0f, (sumM - sumS) / total);
                    }
                    juce::Colour col = getPhaseColour(corr, sliceEnergyDb, fc);

                    phaseGrad.addColour(prop, col);
                    phaseFillGrad.addColour(prop, col.withAlpha(0.22f));
                    phaseGlowGrad.addColour(prop, col.withAlpha(0.25f));
                }

                // 1. Fill spectrum area with translucent Phase-Vision gradient
                g.setGradientFill(phaseFillGrad);
                g.fillPath(fillPath);

                // 2. Soft outer glow stroke (thickness 3.0f, alpha 0.25f)
                g.setGradientFill(phaseGlowGrad);
                g.strokePath(postPath, juce::PathStrokeType(3.0f, juce::PathStrokeType::beveled, juce::PathStrokeType::rounded));

                // 3. Crisp phase-colored curve stroke (thickness 1.6f)
                g.setGradientFill(phaseGrad);
                g.strokePath(postPath, juce::PathStrokeType(1.6f, juce::PathStrokeType::beveled, juce::PathStrokeType::rounded));

                // 4. Phase Ribbon: continuous heatmap band (height 4.0px, rounded corners) along bottom edge of bounds
                float ribbonH = 4.0f;
                auto ribbonRect = juce::Rectangle<float>(bounds.getX(), bottomY - ribbonH - 1.0f, bounds.getWidth(), ribbonH);
                g.setGradientFill(phaseGrad);
                g.fillRoundedRectangle(ribbonRect, 2.0f);
            }
            else
            {
                // Post-EQ: electric cyan fill (SOLIDSPHERE palette)
                if (bounds != cachedPostGradBounds)
                {
                    cachedPostGradBounds = bounds;
                    juce::Colour fillCol(0xff00cfff); // bright electric cyan
                    cachedPostGrad = juce::ColourGradient(fillCol.withAlpha(0.22f), 0.0f, bounds.getY(),
                                                          fillCol.withAlpha(0.00f), 0.0f, bounds.getBottom(), false);
                }
                g.setGradientFill(cachedPostGrad);
                g.fillPath(fillPath);

                // Soft outer glow
                juce::Colour fillCol(0xff00cfff);
                g.setColour(fillCol.withAlpha(0.20f));
                g.strokePath(postPath, juce::PathStrokeType(3.0f, juce::PathStrokeType::beveled, juce::PathStrokeType::rounded));

                // Bright icy cyan line
                g.setColour(juce::Colour(0xff5de5ff)); // icy cyan line
                g.strokePath(postPath, juce::PathStrokeType(1.1f, juce::PathStrokeType::beveled, juce::PathStrokeType::rounded));
            }
        }

        // Peak Hold line (FabFilter style subtle glowing peak trace)
        peakPath.clear();
        bool peakStarted = false;
        float maxPeakDb = minDb;
        for (int i = 0; i <= numPoints; ++i)
        {
            float normX = static_cast<float>(i) / static_cast<float>(numPoints);
            float x = bounds.getX() + normX * bounds.getWidth();
            float db = getPostPeakLevelAtIndex(i);
            if (db > maxPeakDb)
                maxPeakDb = db;

            float normY = juce::jmap(db, minDb, maxDb, bounds.getBottom(), bounds.getY());
            float y = juce::jlimit(bounds.getY(), bounds.getBottom(), normY);

            if (!peakStarted)
            {
                peakPath.startNewSubPath(x, y);
                peakStarted = true;
            }
            else
            {
                peakPath.lineTo(x, y);
            }
        }

        if (peakStarted && maxPeakDb > minDb + 0.5f)
        {
            g.setColour(juce::Colour(0x6080e8ff)); // Subtle translucent cyan peak hold
            g.strokePath(peakPath, juce::PathStrokeType(1.0f, juce::PathStrokeType::beveled, juce::PathStrokeType::rounded));
        }
    }
}
