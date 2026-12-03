#include "EQCurveComponent.h"
#include "PluginProcessor.h"
#include "CustomLookAndFeel.h"
#include <cmath>

NoteInfo EQCurveComponent::frequencyToNote(float freq)
{
    if (freq <= 0.0f) return { "-", 0 };
    double midiNoteFloat = 69.0 + 12.0 * std::log2(freq / 440.0);
    int midiNote = juce::roundToInt(midiNoteFloat);
    int cents = juce::roundToInt((midiNoteFloat - midiNote) * 100.0);

    static const char* noteNames[] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
    int noteIndex = (midiNote % 12 + 12) % 12;
    int octave = (midiNote / 12) - 1;

    return { juce::String(noteNames[noteIndex]) + juce::String(octave), cents };
}

EQCurveComponent::EQCurveComponent(QiviFrequencyAudioProcessor& p, SpectrumAnalyzer& specAnalyzer)
    : processor(p), apvts(processor.getAPVTS()), analyzer(specAnalyzer)
{
    setOpaque(true);
    setWantsKeyboardFocus(true);
    setMouseCursor(juce::MouseCursor::NormalCursor);

    // Direct parameter value inline editor on hover card
    addChildComponent(inlineEditor);
    inlineEditor.setColour(juce::TextEditor::backgroundColourId, juce::Colour(0xf8080d1a));
    inlineEditor.setColour(juce::TextEditor::textColourId, juce::Colours::white);
    inlineEditor.setColour(juce::TextEditor::outlineColourId, juce::Colour(0xff5de5ff));
    inlineEditor.setColour(juce::TextEditor::focusedOutlineColourId, juce::Colour(0xff5de5ff));
    inlineEditor.setFont(MontserratFont::getFont(11.5f, true));
    inlineEditor.setJustification(juce::Justification::centred);
    inlineEditor.setSelectAllWhenFocused(true);
    inlineEditor.setEscapeAndReturnKeysConsumed(true);
    inlineEditor.onReturnKey = [this]() { applyInlineEditing(); };
    inlineEditor.onEscapeKey = [this]() {
        inlineEditor.setVisible(false);
        currentEditingParam = ParamToEdit::None;
        editingBand = -1;
        repaint();
    };
    inlineEditor.onFocusLost = [this]() { applyInlineEditing(); };

    // Precompute 120-note MIDI frequency table once (zero std::pow calls per frame in Piano Roll)
    const double halfSemitoneDown = std::pow(2.0, -0.5 / 12.0);
    const double halfSemitoneUp = std::pow(2.0, 0.5 / 12.0);
    for (int i = 0; i < numMidiNotes; ++i)
    {
        int n = midiNoteMin + i;
        int noteInOct = n % 12;
        double f = 440.0 * std::pow(2.0, (n - 69.0) / 12.0);
        auto& entry = midiNoteTable[static_cast<size_t>(i)];
        entry.freq = static_cast<float>(f);
        entry.fLow = static_cast<float>(f * halfSemitoneDown);
        entry.fHigh = static_cast<float>(f * halfSemitoneUp);
        entry.isBlack = (noteInOct == 1 || noteInOct == 3 || noteInOct == 6 || noteInOct == 8 || noteInOct == 10);
        entry.noteInOctave = noteInOct;
        entry.octave = (n / 12) - 1;
    }

    // Cache atomic parameter pointers once for zero string lookups in 60Hz loop
    cachedDisplayRangeParam = apvts.getRawParameterValue("display_range");
    cachedBypassParam = apvts.getRawParameterValue("bypass");
    cachedPhaseVisionParam = apvts.getRawParameterValue("phase_vision");
}

juce::Colour EQCurveComponent::getBandColour(int bandIndex) const
{
    if (bandIndex >= 0 && bandIndex < static_cast<int>(bandParams.size()))
    {
        return StereoPlacement::getPlacementColour(bandParams[static_cast<size_t>(bandIndex)].stereoPlacement);
    }
    return StereoPlacement::getPlacementColour(StereoPlacement::Stereo);
}

void EQCurveComponent::beginDragGestures(const std::vector<int>& bands)
{
    endDragGestures();
    for (int b : bands)
    {
        if (b >= 0 && b < maxBands)
        {
            juce::String prefix = "band" + juce::String(b + 1) + "_";
            if (auto* p = apvts.getParameter(prefix + "freq"))
            {
                p->beginChangeGesture();
                activeDraggingParams.push_back(p);
            }
            if (auto* p = apvts.getParameter(prefix + "gain"))
            {
                p->beginChangeGesture();
                activeDraggingParams.push_back(p);
            }
            if (auto* p = apvts.getParameter(prefix + "q"))
            {
                p->beginChangeGesture();
                activeDraggingParams.push_back(p);
            }
        }
    }
}

void EQCurveComponent::endDragGestures()
{
    for (auto* p : activeDraggingParams)
    {
        if (p != nullptr)
            p->endChangeGesture();
    }
    activeDraggingParams.clear();
}

void EQCurveComponent::rebuildBaseFreqCache()
{
    if (plotBounds.getWidth() <= 0.0f)
        return;

    const float ratio = maxFreq / minFreq;
    for (int i = 0; i <= numCurvePoints; ++i)
    {
        float normX = static_cast<float>(i) / static_cast<float>(numCurvePoints);
        cachedBaseXCoords[static_cast<size_t>(i)] = plotBounds.getX() + normX * plotBounds.getWidth();
        cachedBaseFreqs[static_cast<size_t>(i)] = minFreq * std::pow(ratio, normX);
    }
}

void EQCurveComponent::resized()
{
    auto bounds = getLocalBounds().toFloat();

    // Dedicated right-side Stereo Output Level Meter (FabFilter Pro-Q 4 style)
    meterBounds = bounds.removeFromRight(15.0f);
    bounds.removeFromRight(2.0f);

    // Right-edge dual dB scales (gain scale + spectrum scale with widened gap)
    rightScaleBounds = bounds.removeFromRight(70.0f);

    if (showPianoRoll)
    {
        pianoRollBounds = bounds.removeFromBottom(22.0f);
        bounds.removeFromBottom(2.0f);
    }
    else
    {
        pianoRollBounds = {};
    }

    // Frequency scale at bottom for horizontal zooming/panning
    freqScaleBounds = bounds.removeFromBottom(18.0f);

    plotBounds = bounds.reduced(4.0f, 6.0f);
    rebuildBaseFreqCache();

    if (!meterBounds.isEmpty())
    {
        cachedMeterGrad = juce::ColourGradient(juce::Colour(0xffef4444), meterBounds.getX(), meterBounds.getY(),
                                               juce::Colour(0xff38bdf8), meterBounds.getX(), meterBounds.getBottom(), false);
        cachedMeterGrad.addColour(0.20, juce::Colour(0xfff97316)); // Orange at 0 dB
        cachedMeterGrad.addColour(0.40, juce::Colour(0xfffacc15)); // Yellow
        cachedMeterGrad.addColour(0.70, juce::Colour(0xff2dd4bf)); // Teal
    }

    staticBgDirty = true;
    curvesNeedRebuild = true;
}

void EQCurveComponent::renderStaticBackground()
{
    int w = getWidth();
    int h = getHeight();
    if (w <= 0 || h <= 0) return;

    if (!cachedStaticBgImage.isValid() || cachedStaticBgImage.getWidth() != w || cachedStaticBgImage.getHeight() != h)
    {
        cachedStaticBgImage = juce::Image(juce::Image::RGB, w, h, false);
    }
    else
    {
        cachedStaticBgImage.clear(cachedStaticBgImage.getBounds());
    }

    juce::Graphics g(cachedStaticBgImage);
    auto bounds = getLocalBounds().toFloat();
    float cx = bounds.getCentreX();
    float cy = bounds.getCentreY();

    cachedBgGrad = juce::ColourGradient(juce::Colour(0xff0c0f1e), cx, cy - 60.0f,
                                        juce::Colour(0xff080b16), 0.0f, bounds.getBottom(), true);
    cachedGlowGrad = juce::ColourGradient(juce::Colour(0xff1a2050).withAlpha(0.45f), cx, cy,
                                          juce::Colour(0x000a0d1a), cx + bounds.getWidth() * 0.5f, cy, true);

    g.setGradientFill(cachedBgGrad);
    g.fillRect(bounds);

    g.setGradientFill(cachedGlowGrad);
    g.fillRect(bounds);

    drawGrid(g, plotBounds);
    drawDbScales(g, rightScaleBounds);

    staticBgDirty = false;
}

float EQCurveComponent::freqToX(float freq) const
{
    float f = juce::jlimit(minFreq, maxFreq, freq);
    float norm = std::log10(f / minFreq) / std::log10(maxFreq / minFreq);
    return plotBounds.getX() + norm * plotBounds.getWidth();
}

float EQCurveComponent::xToFreq(float x) const
{
    float norm = juce::jlimit(0.0f, 1.0f, (x - plotBounds.getX()) / plotBounds.getWidth());
    return minFreq * std::pow(maxFreq / minFreq, norm);
}

float EQCurveComponent::gainToY(float gainDb) const
{
    float norm = (juce::jlimit(-currentDbRange, currentDbRange, gainDb) - (-currentDbRange)) / (currentDbRange * 2.0f);
    return plotBounds.getBottom() - norm * plotBounds.getHeight();
}

float EQCurveComponent::gainToYUnclamped(float gainDb) const
{
    float norm = (gainDb - (-currentDbRange)) / (currentDbRange * 2.0f);
    float y = plotBounds.getBottom() - norm * plotBounds.getHeight();
    return juce::jlimit(plotBounds.getY() - 500.0f, plotBounds.getBottom() + 500.0f, y);
}

float EQCurveComponent::yToGain(float y) const
{
    float norm = 1.0f - juce::jlimit(0.0f, 1.0f, (y - plotBounds.getY()) / plotBounds.getHeight());
    return -currentDbRange + norm * (currentDbRange * 2.0f);
}

int EQCurveComponent::getContextSensitiveTypeAt(float freq, float /*gain*/) const
{
    if (freq <= 60.0f)    return FilterType::LowShelf;
    if (freq >= 18000.0f) return FilterType::HighShelf;
    return FilterType::Bell;
}

float EQCurveComponent::getCurveYAtX(float x) const
{
    float freq = xToFreq(x);
    if (bandParams.empty() || currentSampleRate <= 0.0)
        return gainToY(0.0f);

    float totalMag = 1.0f;
    for (size_t i = 0; i < bandParams.size() && i < static_cast<size_t>(maxBands); ++i)
    {
        if (animatedBands[i].enabledWeight > 0.001f)
        {
            BandParameters bp;
            bp.enabled = true;
            bp.frequency = animatedBands[i].frequency;
            bp.gainDb = animatedBands[i].gainDb;
            bp.q = animatedBands[i].q;
            bp.filterType = animatedBands[i].filterType;
            bp.slope = animatedBands[i].slope;
            bp.stereoPlacement = animatedBands[i].stereoPlacement;

            float mag = EQBandDSP::calculateAnalogMagnitude(freq, bp);
            if (animatedBands[i].enabledWeight < 0.999f)
                mag = std::pow(mag, animatedBands[i].enabledWeight);
            totalMag *= mag;
        }
    }
    float totalDb = juce::Decibels::gainToDecibels(totalMag, -100.0f);
    return gainToY(totalDb);
}

juce::Point<float> EQCurveComponent::getBandNodePos(int bandIndex) const
{
    if (bandIndex < 0 || bandIndex >= static_cast<int>(bandParams.size()))
        return { 0.0f, 0.0f };

    float freq = bandParams[static_cast<size_t>(bandIndex)].frequency;
    float gain = bandParams[static_cast<size_t>(bandIndex)].gainDb;
    int type = bandParams[static_cast<size_t>(bandIndex)].filterType;

    if (bandIndex < maxBands && animatedBands[static_cast<size_t>(bandIndex)].isInitialized && bandIndex != draggingBand)
    {
        freq = animatedBands[static_cast<size_t>(bandIndex)].frequency;
        gain = animatedBands[static_cast<size_t>(bandIndex)].gainDb;
        type = animatedBands[static_cast<size_t>(bandIndex)].filterType;
    }

    float x = freqToX(freq);
    if (type == FilterType::AllPass)
        gain = 0.0f;

    float y = gainToY(gain);
    return { x, y };
}

int EQCurveComponent::findBandNodeAt(juce::Point<float> pos, float radius) const
{
    for (int i = 0; i < maxBands; ++i)
    {
        if (i < static_cast<int>(bandParams.size()) && bandParams[static_cast<size_t>(i)].isUsed)
        {
            auto nodePos = getBandNodePos(i);
            if (nodePos.getDistanceFrom(pos) <= radius)
                return i;
        }
    }
    return -1;
}

void EQCurveComponent::setSelectedBand(int bandIndex)
{
    if (bandIndex != selectedBand)
    {
        selectedBand = bandIndex;
        selectedBands.clear();
        if (selectedBand >= 0)
            selectedBands.push_back(selectedBand);

        if (onBandSelected)
            onBandSelected(selectedBand);

        repaint();
    }
}

void EQCurveComponent::updateCurves(const std::vector<BandParameters>& bands, double sampleRate)
{
    std::array<BandParameters, maxBands> arr{};
    for (size_t i = 0; i < bands.size() && i < static_cast<size_t>(maxBands); ++i)
        arr[i] = bands[i];
    updateCurves(arr, sampleRate);
}

void EQCurveComponent::updateCurves(const std::array<BandParameters, maxBands>& bands, double sampleRate)
{
    bool changed = false;
    if (std::abs(sampleRate - currentSampleRate) > 0.1)
    {
        currentSampleRate = sampleRate;
        changed = true;
    }

    for (size_t i = 0; i < static_cast<size_t>(maxBands); ++i)
    {
        if (bands[i].isUsed != bandParams[i].isUsed ||
            bands[i].isBypassed != bandParams[i].isBypassed ||
            bands[i].enabled != bandParams[i].enabled ||
            bands[i].filterType != bandParams[i].filterType ||
            std::abs(bands[i].frequency - bandParams[i].frequency) > 0.01f ||
            std::abs(bands[i].gainDb - bandParams[i].gainDb) > 0.01f ||
            std::abs(bands[i].q - bandParams[i].q) > 0.001f ||
            bands[i].slope != bandParams[i].slope ||
            bands[i].stereoPlacement != bandParams[i].stereoPlacement)
        {
            changed = true;
        }
    }

    bandParams = bands;

    bool toastActive = false;
    if (revealToastTimer > 0)
    {
        --revealToastTimer;
        toastActive = true;
    }

    // Sync display range from APVTS state (Requirement 1 & 2)
    if (cachedDisplayRangeParam != nullptr)
    {
        int drIdx = static_cast<int>(cachedDisplayRangeParam->load());
        float targetR = 12.0f;
        if (drIdx == 0) targetR = 3.0f;
        else if (drIdx == 1) targetR = 6.0f;
        else if (drIdx == 2) targetR = 12.0f;
        else if (drIdx == 3) targetR = 30.0f;
        if (std::abs(currentDbRange - targetR) > 0.1f)
        {
            currentDbRange = targetR;
            changed = true;
            staticBgDirty = true;
        }
    }

    // 60Hz Stereo Output Level Meter physics (strictly time-consistent, decoupled from paint() rate)
    {
        float curL = processor.getOutputLevelL();
        float curR = processor.getOutputLevelR();

        if (curL > smoothedMeterL) smoothedMeterL = curL;
        else smoothedMeterL = smoothedMeterL * 0.86f + curL * 0.14f;
        if (smoothedMeterL < 0.0004f) smoothedMeterL = 0.0f;

        if (curR > smoothedMeterR) smoothedMeterR = curR;
        else smoothedMeterR = smoothedMeterR * 0.86f + curR * 0.14f;
        if (smoothedMeterR < 0.0004f) smoothedMeterR = 0.0f;

        if (curL >= peakHoldL) { peakHoldL = curL; peakHoldTimerL = 45; }
        else if (--peakHoldTimerL <= 0) { peakHoldL = (peakHoldL < 0.0004f) ? 0.0f : peakHoldL * 0.95f; }

        if (curR >= peakHoldR) { peakHoldR = curR; peakHoldTimerR = 45; }
        else if (--peakHoldTimerR <= 0) { peakHoldR = (peakHoldR < 0.0004f) ? 0.0f : peakHoldR * 0.95f; }
    }

    // Smooth UI Curve & Node Animation interpolation (80-120ms exponential morphing)
    bool isStillAnimating = false;
    for (size_t i = 0; i < static_cast<size_t>(maxBands); ++i)
    {
        const auto& target = bands[i];
        auto& anim = animatedBands[i];

        anim.isUsed = target.isUsed;
        anim.isBypassed = target.isBypassed;

        if (!anim.isInitialized)
        {
            anim.frequency = target.frequency;
            anim.gainDb = target.gainDb;
            anim.q = target.q;
            anim.filterType = target.filterType;
            anim.slope = target.slope;
            anim.stereoPlacement = target.stereoPlacement;
            anim.enabledWeight = target.isActive() ? 1.0f : 0.0f;
            anim.nodeScale = 1.0f;
            anim.isInitialized = true;
        }

        float targetWeight = target.isActive() ? 1.0f : 0.0f;

        // If user is directly dragging this band (single or multi-band selection) or dragging its tooltip,
        // keep anim in sync with zero latency!
        const int idxInt = static_cast<int>(i);
        const bool isBeingDragged = (draggingBand >= 0 &&
                                     (idxInt == draggingBand ||
                                      std::find(selectedBands.begin(), selectedBands.end(), idxInt) != selectedBands.end()));
        const bool isTooltipDragged = (activeTooltipDrag != TooltipDragParam::None && idxInt == tooltipDragBand);

        if (isBeingDragged || isTooltipDragged)
        {
            anim.frequency = target.frequency;
            anim.gainDb = target.gainDb;
            anim.q = target.q;
            anim.enabledWeight = targetWeight;
            anim.filterType = target.filterType;
            anim.slope = target.slope;
            anim.stereoPlacement = target.stereoPlacement;
            anim.nodeScale = 1.0f;
        }
        else
        {
            // Exponential smoothing over ~80-120ms (factor 0.30 at 60fps)
            float prevWeight = anim.enabledWeight;
            anim.enabledWeight += (targetWeight - anim.enabledWeight) * 0.30f;
            if (std::abs(targetWeight - anim.enabledWeight) < 0.003f)
                anim.enabledWeight = targetWeight;

            if (std::abs(anim.enabledWeight - prevWeight) > 0.001f)
                isStillAnimating = true;

            // Frequency smoothing
            float prevFreq = anim.frequency;
            anim.frequency += (target.frequency - anim.frequency) * 0.35f;
            if (std::abs(target.frequency - anim.frequency) < 0.1f)
                anim.frequency = target.frequency;
            if (std::abs(anim.frequency - prevFreq) > 0.1f)
                isStillAnimating = true;

            // Gain smoothing
            float prevGain = anim.gainDb;
            anim.gainDb += (target.gainDb - anim.gainDb) * 0.35f;
            if (std::abs(target.gainDb - anim.gainDb) < 0.02f)
                anim.gainDb = target.gainDb;
            if (std::abs(anim.gainDb - prevGain) > 0.02f)
                isStillAnimating = true;

            // Q smoothing
            float prevQ = anim.q;
            anim.q += (target.q - anim.q) * 0.35f;
            if (std::abs(target.q - anim.q) < 0.005f)
                anim.q = target.q;
            if (std::abs(anim.q - prevQ) > 0.005f)
                isStillAnimating = true;

            // Node scale pop-in animation
            float prevScale = anim.nodeScale;
            anim.nodeScale += (1.0f - anim.nodeScale) * 0.28f;
            if (std::abs(1.0f - anim.nodeScale) < 0.01f)
                anim.nodeScale = 1.0f;
            if (std::abs(anim.nodeScale - prevScale) > 0.005f)
                isStillAnimating = true;

            anim.filterType = target.filterType;
            anim.slope = target.slope;
            anim.stereoPlacement = target.stereoPlacement;
        }
    }

    // Floating card position & alpha smoothing
    // Keep card visible and position-frozen during tooltip parameter dragging or inline value editing!
    int targetBand = (activeTooltipDrag != TooltipDragParam::None && tooltipDragBand >= 0) ? tooltipDragBand
                   : ((currentEditingParam != ParamToEdit::None && editingBand >= 0) ? editingBand
                   : ((hoveredBand != -1) ? hoveredBand : selectedBand));
    bool shouldShowCard = (targetBand >= 0 && targetBand < maxBands &&
                           targetBand < static_cast<int>(bandParams.size()) &&
                           bandParams[static_cast<size_t>(targetBand)].isUsed &&
                           draggingBand < 0 && !isMarqueeSelecting);
    bool freezeCardPos = (activeTooltipDrag != TooltipDragParam::None || currentEditingParam != ParamToEdit::None);

    constexpr float cardW = 162.0f;
    constexpr float cardH = 94.0f;
    constexpr float arrowH = 8.0f;

    if (shouldShowCard)
    {
        lastTargetBand = targetBand;
        if (!freezeCardPos || cardAnimationAlpha < 0.02f)
        {
            auto nodePos = getBandNodePos(targetBand);
            bool hasBadge = (targetBand >= 0 && targetBand < static_cast<int>(bandParams.size()) &&
                             bandParams[static_cast<size_t>(targetBand)].stereoPlacement != StereoPlacement::Stereo);

            float gapAbove = hasBadge ? 28.0f : 18.0f;
            float targetX = juce::jlimit(plotBounds.getX() + 6.0f, plotBounds.getRight() - cardW - 6.0f, nodePos.x - cardW * 0.5f);
            float targetY = nodePos.y - cardH - arrowH - gapAbove;
            if (targetY < plotBounds.getY() + 10.0f)
            {
                targetY = nodePos.y + 18.0f + 6.0f;
            }
            targetY = juce::jlimit(plotBounds.getY() + 6.0f, plotBounds.getBottom() - cardH - 6.0f, targetY);

            if (cardAnimationAlpha < 0.02f)
            {
                currentCardPos = { targetX, targetY };
            }

            if (std::abs(targetX - currentCardPos.x) > 0.25f || std::abs(targetY - currentCardPos.y) > 0.25f)
            {
                currentCardPos.x += (targetX - currentCardPos.x) * 0.35f;
                currentCardPos.y += (targetY - currentCardPos.y) * 0.35f;
                isStillAnimating = true;
            }
            else
            {
                currentCardPos = { targetX, targetY };
            }
        }

        if (cardAnimationAlpha < 1.0f)
        {
            cardAnimationAlpha += (1.0f - cardAnimationAlpha) * 0.30f;
            if (cardAnimationAlpha > 0.99f)
                cardAnimationAlpha = 1.0f;
            else
                isStillAnimating = true;
        }
    }
    else
    {
        if (cardAnimationAlpha > 0.0f)
        {
            cardAnimationAlpha += (0.0f - cardAnimationAlpha) * 0.30f;
            if (cardAnimationAlpha < 0.01f)
                cardAnimationAlpha = 0.0f;
            else
                isStillAnimating = true;
        }
    }

    if (wheelHighlightTimer > 0)
    {
        if (--wheelHighlightTimer == 0)
        {
            if (wheelUndoPending)
            {
                wheelUndoPending = false;
                processor.triggerLinearPhaseUpdate();
                processor.pushUndoSnapshot();
                processor.triggerAutoGainRematch();
            }
            else
            {
                processor.triggerAutoGainRematch();
            }
        }
        isStillAnimating = true;
    }

    if (changed || isStillAnimating)
        curvesNeedRebuild = true;

    bool needsRepaint = changed || isStillAnimating || curvesNeedRebuild ||
                        (analyzerMode > 0 && analyzer.hasActiveSignal()) ||
                        (processor.getOutputLevelL() > 0.001f || processor.getOutputLevelR() > 0.001f) ||
                        (smoothedMeterL > 0.0005f || smoothedMeterR > 0.0005f || peakHoldL > 0.0005f || peakHoldR > 0.0005f) ||
                        toastActive ||
                        (draggingBand >= 0 || isMarqueeSelecting || showHoverPreview || wheelHighlightTimer > 0);
    if (needsRepaint || dragRepaintPending)
    {
        dragRepaintPending = false;
        repaint();
    }
}

void EQCurveComponent::checkAutoExpandRange(float gainDb)
{
    if (std::abs(gainDb) > currentDbRange)
    {
        currentDbRange = 30.0f;
        staticBgDirty = true;
        curvesNeedRebuild = true;
        if (auto* param = apvts.getParameter("display_range"))
            param->setValueNotifyingHost(param->getNormalisableRange().convertTo0to1(3.0f)); // 30 dB

        if (onRangeAutoExpanded)
            onRangeAutoExpanded(30.0f);

        repaint();
    }
}

void EQCurveComponent::paint(juce::Graphics& g)
{
    auto bounds = getLocalBounds().toFloat();

    if (staticBgDirty || !cachedStaticBgImage.isValid() ||
        cachedStaticBgImage.getWidth() != getWidth() || cachedStaticBgImage.getHeight() != getHeight())
    {
        renderStaticBackground();
    }

    g.drawImageAt(cachedStaticBgImage, 0, 0);

    // Dynamic Range Badge highlight if hovered
    if (rangeBadgeRect.contains(getMouseXYRelative().toFloat()))
    {
        g.setColour(juce::Colour(0x22ffffff));
        g.fillRoundedRectangle(rangeBadgeRect, 4.0f);
        g.setColour(juce::Colour(0x405de5ff));
        g.drawRoundedRectangle(rangeBadgeRect, 4.0f, 0.8f);

        g.setFont(MontserratFont::getFont(10.5f, true));
        g.setColour(juce::Colours::white);
        g.drawText(juce::String(static_cast<int>(currentDbRange)) + " dB", rangeBadgeRect.reduced(2.0f, 0.0f), juce::Justification::centred);

        juce::Path badgeArrow;
        float bx = rangeBadgeRect.getRight() - 6.0f;
        float by = rangeBadgeRect.getCentreY();
        badgeArrow.startNewSubPath(bx - 2.5f, by - 1.0f);
        badgeArrow.lineTo(bx, by + 1.5f);
        badgeArrow.lineTo(bx + 2.5f, by - 1.0f);
        g.setColour(juce::Colour(0x705de5ff));
        g.strokePath(badgeArrow, juce::PathStrokeType(1.2f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    }

    // 3b. Right edge Stereo Output Level Meter
    drawLevelMeter(g, meterBounds);

    // 4. Real-time Spectrum Analyzer
    if (analyzerMode > 0)
    {
        bool showPre = (analyzerMode == 1 || analyzerMode == 3);
        bool showPost = (analyzerMode == 2 || analyzerMode == 3);
        analyzer.drawSpectrum(g, plotBounds, minFreq, maxFreq, -90.0f, 0.0f, showPre, showPost);
    }

    // 4b. Solo Audition Frequency Range Curtain (Pro-Q 4 style)
    int activeSolo = (soloingBand >= 0) ? soloingBand : processor.getSoloBand();
    if (activeSolo >= 0)
    {
        drawSoloRangeBand(g, plotBounds);
    }

    // 5. Composite & Channel-specific EQ Curves / Blind Test Overlay
    if (processor.isBlindTestActive())
    {
        drawBlindTestOverlay(g, plotBounds);
    }
    else
    {
        drawCurves(g, plotBounds);

        // 6. Interactive Band Nodes
        drawNodes(g);

        // 6b. Live Phase-Vision Pill Button
        drawPhaseVisionPill(g, plotBounds);

        // 7. Hover Curve Preview (Auto-EQ Sketch preview)
        if (showHoverPreview && draggingBand == -1 && !isMarqueeSelecting)
        {
            drawPreviewCurve(g, plotBounds);
        }

        // 8. Marquee Selection Box
        if (isMarqueeSelecting)
        {
            drawMarqueeSelection(g);
        }

        // 9. Piano Roll (if enabled)
        if (showPianoRoll && !pianoRollBounds.isEmpty())
        {
            drawPianoRoll(g, pianoRollBounds);
        }

        // 10. Floating Hover / Parameter Card (Smooth fade + slide + auto-clamping)
        if (cardAnimationAlpha > 0.01f && lastTargetBand >= 0 && lastTargetBand < maxBands &&
            lastTargetBand < static_cast<int>(bandParams.size()))
        {
            float slideOffset = (1.0f - cardAnimationAlpha) * 5.0f;
            drawHoverCard(g, lastTargetBand, currentCardPos.x, currentCardPos.y + slideOffset, cardAnimationAlpha);
        }
        else
        {
            cardBounds = {};
        }
    }

    // ═══════ Toast Notification Banner (Reveal Result) ═══════
    if (revealToastTimer > 0)
    {
        float bannerW = 520.0f;
        float bannerH = 36.0f;
        auto bannerRect = juce::Rectangle<float>(plotBounds.getCentreX() - bannerW * 0.5f, plotBounds.getY() + 16.0f, bannerW, bannerH);
        float alpha = juce::jlimit(0.0f, 1.0f, static_cast<float>(revealToastTimer) / 15.0f);

        g.setColour(juce::Colour(0xf00b1424).withAlpha(0.96f * alpha));
        g.fillRoundedRectangle(bannerRect, 6.0f);
        g.setColour(juce::Colour(0xff10b981).withAlpha(0.90f * alpha)); // Emerald green border
        g.drawRoundedRectangle(bannerRect.reduced(0.5f), 6.0f, 1.2f);

        g.setFont(MontserratFont::getFont(12.5f, true));
        g.setColour(juce::Colour(0xffecfdf5).withAlpha(alpha));
        g.drawText(revealToastText, bannerRect, juce::Justification::centred);
    }

    // Border
    g.setColour(juce::Colour(0xff1e2340));
    g.drawRect(bounds, 1.0f);
}

namespace
{
    static constexpr float dbTicks3[] = { 3.0f, 2.0f, 1.0f, 0.0f, -1.0f, -2.0f, -3.0f };
    static constexpr float dbTicks6[] = { 6.0f, 4.0f, 2.0f, 0.0f, -2.0f, -4.0f, -6.0f };
    static constexpr float dbTicks12[] = { 12.0f, 9.0f, 6.0f, 3.0f, 0.0f, -3.0f, -6.0f, -9.0f, -12.0f };
    static constexpr float dbTicks30[] = { 30.0f, 20.0f, 10.0f, 0.0f, -10.0f, -20.0f, -30.0f };
}

void EQCurveComponent::drawGrid(juce::Graphics& g, juce::Rectangle<float> bounds)
{
    static const float freqs[] = {
        20.0f, 30.0f, 40.0f, 50.0f, 60.0f, 70.0f, 80.0f, 90.0f,
        100.0f, 200.0f, 300.0f, 400.0f, 500.0f, 1000.0f, 2000.0f, 3000.0f, 5000.0f,
        10000.0f, 20000.0f, 30000.0f
    };

    g.setFont(MontserratFont::getFont(10.0f, false));

    for (float f : freqs)
    {
        if (f < minFreq || f > maxFreq) continue;
        float x = freqToX(f);
        bool isMajor = (f == 20.0f || f == 50.0f || f == 100.0f || f == 200.0f || f == 500.0f ||
                        f == 1000.0f || f == 2000.0f || f == 5000.0f || f == 10000.0f || f == 20000.0f);

        g.setColour(isMajor ? juce::Colour(0x22a5b8ff) : juce::Colour(0x0ea5b8ff));
        g.drawVerticalLine(juce::roundToInt(x), bounds.getY(), bounds.getBottom());

        if (isMajor && !showPianoRoll)
        {
            juce::String label = (f >= 1000.0f) ? juce::String(static_cast<int>(f / 1000.0f)) + "k" : juce::String(static_cast<int>(f));
            g.setColour(juce::Colour(0x65c0d8ff));
            g.drawText(label, juce::roundToInt(x - 18.0f), juce::roundToInt(bounds.getBottom() - 14.0f), 36, 14, juce::Justification::centred);
        }
    }

    // Symmetrical, evenly divided horizontal dB lines (Requirement 2 & 5)
    const float* ticks = dbTicks12;
    size_t numTicks = std::size(dbTicks12);
    if (currentDbRange <= 3.5f) { ticks = dbTicks3; numTicks = std::size(dbTicks3); }
    else if (currentDbRange <= 7.0f) { ticks = dbTicks6; numTicks = std::size(dbTicks6); }
    else if (currentDbRange <= 15.0f) { ticks = dbTicks12; numTicks = std::size(dbTicks12); }
    else { ticks = dbTicks30; numTicks = std::size(dbTicks30); }

    for (size_t i = 0; i < numTicks; ++i)
    {
        float db = ticks[i];
        float y = gainToY(db);
        bool isZero = (std::abs(db) < 0.1f);

        if (isZero)
        {
            // Requirement 5: Reduced 0 dB line opacity to ~0.35 so EQ curve stands out
            g.setColour(juce::Colour(0xffe8f0ff).withAlpha(0.35f));
            g.drawHorizontalLine(juce::roundToInt(y), bounds.getX(), bounds.getRight());
            g.setColour(juce::Colour(0x5de5ff).withAlpha(0.08f));
            g.drawHorizontalLine(juce::roundToInt(y) - 1, bounds.getX(), bounds.getRight());
            g.drawHorizontalLine(juce::roundToInt(y) + 1, bounds.getX(), bounds.getRight());
        }
        else
        {
            g.setColour(juce::Colour(0x0da0b8d0));
            g.drawHorizontalLine(juce::roundToInt(y), bounds.getX(), bounds.getRight());
        }
    }
}

void EQCurveComponent::drawDbScales(juce::Graphics& g, juce::Rectangle<float> bounds)
{
    float topY = plotBounds.getY();
    float bottomY = plotBounds.getBottom();
    float height = bottomY - topY;

    // 1. Single dB Range Selector badge on top of right scale (Requirement 1)
    rangeBadgeRect = juce::Rectangle<float>(bounds.getX() + 6.0f, topY + 4.0f, 50.0f, 20.0f);
    bool badgeHov = rangeBadgeRect.contains(getMouseXYRelative().toFloat());

    // Modern dark flat/glass styling
    g.setColour(badgeHov ? juce::Colour(0x22ffffff) : juce::Colour(0x12ffffff));
    g.fillRoundedRectangle(rangeBadgeRect, 4.0f);
    g.setColour(badgeHov ? juce::Colour(0x405de5ff) : juce::Colour(0x18ffffff));
    g.drawRoundedRectangle(rangeBadgeRect, 4.0f, 0.8f);

    g.setFont(MontserratFont::getFont(10.5f, true));
    g.setColour(badgeHov ? juce::Colours::white : juce::Colour(0xffe2e8f0));
    g.drawText(juce::String(static_cast<int>(currentDbRange)) + " dB", rangeBadgeRect.reduced(2.0f, 0.0f), juce::Justification::centred);

    // Downward arrow indicator
    juce::Path badgeArrow;
    float bx = rangeBadgeRect.getRight() - 6.0f;
    float by = rangeBadgeRect.getCentreY();
    badgeArrow.startNewSubPath(bx - 2.5f, by - 1.0f);
    badgeArrow.lineTo(bx, by + 1.5f);
    badgeArrow.lineTo(bx + 2.5f, by - 1.0f);
    g.setColour(juce::Colour(0x705de5ff));
    g.strokePath(badgeArrow, juce::PathStrokeType(1.2f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

    // 2. Inner column: Standardized Symmetric EQ dB numbers (Requirement 2)
    const float* ticks = dbTicks12;
    size_t numTicks = std::size(dbTicks12);
    if (currentDbRange <= 3.5f) { ticks = dbTicks3; numTicks = std::size(dbTicks3); }
    else if (currentDbRange <= 7.0f) { ticks = dbTicks6; numTicks = std::size(dbTicks6); }
    else if (currentDbRange <= 15.0f) { ticks = dbTicks12; numTicks = std::size(dbTicks12); }
    else { ticks = dbTicks30; numTicks = std::size(dbTicks30); }

    // Uniform font and color tone across all dB numbers (Requirement 2)
    g.setFont(MontserratFont::getFont(10.0f, false));

    for (size_t i = 0; i < numTicks; ++i)
    {
        float db = ticks[i];

        // Skip topmost tick so it doesn't overlap the range badge
        if (db >= currentDbRange - 0.1f)
            continue;

        float y = gainToY(db);
        int intDb = juce::roundToInt(db);
        juce::String label = (intDb > 0 ? "+" : "") + juce::String(intDb);
        bool isZero = (std::abs(db) < 0.1f);

        // Uniform elegant silver-blue color tone for all values
        g.setColour(isZero ? juce::Colour(0xfff0f4fa) : juce::Colour(0xffc2cde0));
        g.drawText(label, juce::roundToInt(bounds.getX() + 2.0f), juce::roundToInt(y - 7.0f), 26, 14, juce::Justification::centredRight);
    }

    // 3. Outer column: Spectrum Analyzer dB numbers (-10 to -90) with widened gap and enhanced contrast (Requirement 2)
    static const int specDbs[] = { 0, -10, -20, -30, -40, -50, -60, -70, -80, -90 };
    g.setFont(MontserratFont::getFont(9.5f, false));
    g.setColour(juce::Colour(0x608ea4c0)); // Increased contrast for clarity

    for (int specDb : specDbs)
    {
        // Skip 0 dB mark or any mark overlapping rangeBadgeRect so it doesn't get clipped above the range selector button
        if (specDb == 0)
            continue;

        float norm = static_cast<float>(-specDb) / 90.0f;
        float y = topY + norm * height;

        if (y < rangeBadgeRect.getBottom() + 4.0f)
            continue;

        juce::String label = juce::String(specDb);
        // Widened X coordinate with 5px extra horizontal padding (+45.0f) so -12 and -90 never crowd together
        g.drawText(label, juce::roundToInt(bounds.getX() + 45.0f), juce::roundToInt(y - 6.0f), 24, 12, juce::Justification::centredLeft);
    }
}

void EQCurveComponent::drawPianoRoll(juce::Graphics& g, juce::Rectangle<float> bounds)
{
    // 1. Piano Roll Background & Base Frame
    g.setColour(juce::Colour(0xff090c16));
    g.fillRect(bounds);

    // Sleek top separator line with soft cyan-blue glow
    juce::ColourGradient topSep(juce::Colour(0x003b5fd9), bounds.getX(), bounds.getY(),
                                juce::Colour(0x003b5fd9), bounds.getRight(), bounds.getY(), false);
    topSep.addColour(0.1, juce::Colour(0x505de5ff));
    topSep.addColour(0.5, juce::Colour(0x905de5ff));
    topSep.addColour(0.9, juce::Colour(0x505de5ff));
    g.setGradientFill(topSep);
    g.fillRect(bounds.getX(), bounds.getY(), bounds.getWidth(), 1.0f);

    int activeB = (hoveredBand != -1) ? hoveredBand : selectedBand;
    bool hasActiveBand = (activeB >= 0 && activeB < static_cast<int>(bandParams.size()) && bandParams[static_cast<size_t>(activeB)].isUsed);
    float activeBandFreq = hasActiveBand ? bandParams[static_cast<size_t>(activeB)].frequency : -1.0f;
    juce::Colour highlightCol = hasActiveBand ? getBandColour(activeB) : juce::Colour(0xff5de5ff);

    // First Pass: Render all White Keys using precomputed MIDI table (0 std::pow calls/frame)
    for (const auto& entry : midiNoteTable)
    {
        if (entry.isBlack) continue;
        if (entry.fHigh < minFreq || entry.fLow > maxFreq) continue;

        float x1 = freqToX(entry.fLow);
        float x2 = freqToX(entry.fHigh);
        float w = std::max(1.0f, x2 - x1);

        bool isHighlighted = (hasActiveBand && activeBandFreq >= entry.fLow && activeBandFreq <= entry.fHigh);

        auto keyRect = juce::Rectangle<float>(x1, bounds.getY() + 1.0f, w, bounds.getHeight() - 1.0f);

        if (isHighlighted)
        {
            // Illuminated white key in active band color
            juce::ColourGradient hlGrad(highlightCol.withAlpha(0.85f), x1, bounds.getY(),
                                        highlightCol.withAlpha(0.40f), x1, bounds.getBottom(), false);
            g.setGradientFill(hlGrad);
            g.fillRect(keyRect);

            g.setColour(highlightCol);
            g.drawRect(keyRect, 1.0f);
        }
        else
        {
            // Modern ivory-silver key gradient: clear, distinct, easy to read
            juce::ColourGradient keyGrad(juce::Colour(0xffdbe2ec), x1, bounds.getY(),
                                         juce::Colour(0xffa4b0c2), x1, bounds.getBottom(), false);
            g.setGradientFill(keyGrad);
            g.fillRect(keyRect);

            // Subtle dark separator between keys
            g.setColour(juce::Colour(0xff182030));
            g.drawRect(keyRect, 0.5f);
        }

        // Octave C Labels (e.g. C1, C2, C3, C4, C5, C6, C7, C8)
        if (entry.noteInOctave == 0 && w >= 6.0f)
        {
            juce::String octLabel = "C" + juce::String(entry.octave);

            g.setFont(MontserratFont::getFont(w >= 10.0f ? 8.5f : 7.0f, true));
            g.setColour(isHighlighted ? juce::Colour(0xffffffff) : juce::Colour(0xff0d131f));

            auto labelRect = keyRect.withTrimmedTop(keyRect.getHeight() * 0.52f);
            g.drawFittedText(octLabel, labelRect.toNearestInt(), juce::Justification::centred, 1);
        }
    }

    // Second Pass: Render all Black Keys on top
    float blackKeyHeight = (bounds.getHeight() - 1.0f) * 0.60f;
    for (const auto& entry : midiNoteTable)
    {
        if (!entry.isBlack) continue;
        if (entry.fHigh < minFreq || entry.fLow > maxFreq) continue;

        float x1 = freqToX(entry.fLow);
        float x2 = freqToX(entry.fHigh);
        float w = std::max(1.5f, x2 - x1);

        bool isHighlighted = (hasActiveBand && activeBandFreq >= entry.fLow && activeBandFreq <= entry.fHigh);

        auto keyRect = juce::Rectangle<float>(x1, bounds.getY() + 1.0f, w, blackKeyHeight);

        if (isHighlighted)
        {
            // Illuminated black key with glowing color
            g.setColour(highlightCol);
            g.fillRoundedRectangle(keyRect, 1.5f);

            // Bright top edge highlight
            g.setColour(juce::Colours::white.withAlpha(0.7f));
            g.fillRect(keyRect.getX(), keyRect.getY(), keyRect.getWidth(), 1.0f);
        }
        else
        {
            // Modern obsidian matte black key with subtle top bevel
            juce::ColourGradient bGrad(juce::Colour(0xff1f273a), x1, keyRect.getY(),
                                       juce::Colour(0xff090d16), x1, keyRect.getBottom(), false);
            g.setGradientFill(bGrad);
            g.fillRoundedRectangle(keyRect, 1.5f);

            // Specular top highlight
            g.setColour(juce::Colour(0x408ca0c0));
            g.fillRect(keyRect.getX(), keyRect.getY(), keyRect.getWidth(), 1.0f);

            // Dark outline
            g.setColour(juce::Colour(0xff05070d));
            g.drawRoundedRectangle(keyRect, 1.5f, 0.6f);
        }
    }

    // Third Pass: Active Band Exact Pitch Indicator Pip
    if (hasActiveBand && activeBandFreq >= minFreq && activeBandFreq <= maxFreq)
    {
        float pipX = freqToX(activeBandFreq);
        g.setColour(highlightCol.withAlpha(0.4f));
        g.fillEllipse(pipX - 4.0f, bounds.getY(), 8.0f, 6.0f);

        g.setColour(highlightCol);
        g.fillEllipse(pipX - 2.5f, bounds.getY() + 0.5f, 5.0f, 4.0f);

        g.setColour(juce::Colours::white);
        g.fillEllipse(pipX - 1.0f, bounds.getY() + 1.5f, 2.0f, 2.0f);
    }
}

float EQCurveComponent::getPianoRollNoteFreq(juce::Point<float> pos) const
{
    if (pianoRollBounds.isEmpty() || !pianoRollBounds.contains(pos))
        return xToFreq(pos.x);

    float blackKeyHeight = (pianoRollBounds.getHeight() - 1.0f) * 0.60f;
    bool inBlackKeyZone = (pos.y <= pianoRollBounds.getY() + 1.0f + blackKeyHeight);

    // 1. In top 60% of piano roll height, check black keys first
    if (inBlackKeyZone)
    {
        for (const auto& entry : midiNoteTable)
        {
            if (!entry.isBlack) continue;
            if (entry.fHigh < minFreq || entry.fLow > maxFreq) continue;

            float x1 = freqToX(entry.fLow);
            float x2 = freqToX(entry.fHigh);
            float w = std::max(1.5f, x2 - x1);

            auto keyRect = juce::Rectangle<float>(x1, pianoRollBounds.getY() + 1.0f, w, blackKeyHeight);
            if (keyRect.contains(pos))
                return entry.freq;
        }
    }

    // 2. Check white keys
    for (const auto& entry : midiNoteTable)
    {
        if (entry.isBlack) continue;
        if (entry.fHigh < minFreq || entry.fLow > maxFreq) continue;

        float x1 = freqToX(entry.fLow);
        float x2 = freqToX(entry.fHigh);
        float w = std::max(1.0f, x2 - x1);

        auto keyRect = juce::Rectangle<float>(x1, pianoRollBounds.getY() + 1.0f, w, pianoRollBounds.getHeight() - 1.0f);
        if (keyRect.contains(pos))
            return entry.freq;
    }

    return xToFreq(pos.x);
}

void EQCurveComponent::rebuildCurves(juce::Rectangle<float> bounds)
{
    cachedCompositeCurve.clear();
    cachedFillPath.clear();
    cachedStereoCurve.clear();
    cachedStereoFill.clear();
    cachedMidBranches.clear();
    cachedSideBranches.clear();
    cachedLeftBranches.clear();
    cachedRightBranches.clear();
    cachedBandIndividualFills.clear();
    focusCurve.clear();
    focusFill.clear();
    cachedAllPassPaths.clear();

    hasStereoBands = false;
    hasMidBands = false;
    hasSideBands = false;
    hasLeftBands = false;
    hasRightBands = false;

    auto buildBypassedPreviews = [&]()
    {
        juce::uint32 bypassedMask = 0;
        for (int b = 0; b < maxBands && b < static_cast<int>(bandParams.size()); ++b)
        {
            const auto& bp = bandParams[static_cast<size_t>(b)];
            if (!bp.isUsed || bp.filterType == FilterType::AllPass)
                continue;
            if (animatedBands[static_cast<size_t>(b)].enabledWeight > 0.001f)
                continue;

            bool isHov = (b == hoveredBand);
            bool isSel = (std::find(selectedBands.begin(), selectedBands.end(), b) != selectedBands.end());
            if (isHov || isSel)
                bypassedMask |= (1u << b);
        }

        lastBypassedPreviewMask = bypassedMask;
        if (bypassedMask == 0 || currentSampleRate <= 0.0)
            return;

        float zY = gainToY(0.0f);
        for (int b = 0; b < maxBands && b < static_cast<int>(bandParams.size()); ++b)
        {
            if ((bypassedMask & (1u << b)) == 0)
                continue;

            BandParameters bp = bandParams[static_cast<size_t>(b)];
            bp.enabled = true;
            bp.frequency = animatedBands[static_cast<size_t>(b)].frequency;
            bp.gainDb = animatedBands[static_cast<size_t>(b)].gainDb;
            bp.q = animatedBands[static_cast<size_t>(b)].q;
            bp.filterType = animatedBands[static_cast<size_t>(b)].filterType;
            bp.slope = animatedBands[static_cast<size_t>(b)].slope;

            focusPoints.clear();
            focusPoints.reserve(numCurvePoints + 2);
            for (int i = 0; i <= numCurvePoints; ++i)
                focusPoints.emplace_back(cachedBaseXCoords[static_cast<size_t>(i)], cachedBaseFreqs[static_cast<size_t>(i)]);
            float bx = freqToX(bp.frequency);
            if (bx >= bounds.getX() && bx <= bounds.getRight())
                focusPoints.emplace_back(bx, bp.frequency);
            std::sort(focusPoints.begin(), focusPoints.end(),
                      [](const std::pair<float, float>& a, const std::pair<float, float>& bPt) { return a.first < bPt.first; });
            focusPoints.erase(std::unique(focusPoints.begin(), focusPoints.end(),
                      [](const std::pair<float, float>& a, const std::pair<float, float>& bPt) { return std::abs(a.first - bPt.first) < 0.35f; }),
                      focusPoints.end());

            BandIndividualVisual vis;
            vis.bandIndex = b;
            vis.placement = bp.stereoPlacement;
            vis.isBypassed = true;

            bool bStarted = false;
            float bPrevX = bounds.getX();
            for (const auto& pt : focusPoints)
            {
                float mag = EQBandDSP::calculateAnalogMagnitude(pt.second, bp);
                float y = gainToYUnclamped(juce::Decibels::gainToDecibels(mag, -100.0f));
                if (!bStarted)
                {
                    vis.curve.startNewSubPath(pt.first, y);
                    vis.fill.startNewSubPath(pt.first, zY);
                    vis.fill.lineTo(pt.first, y);
                    bStarted = true;
                }
                else
                {
                    vis.curve.lineTo(pt.first, y);
                    vis.fill.lineTo(pt.first, y);
                }
                bPrevX = pt.first;
            }
            if (bStarted)
            {
                vis.fill.lineTo(bPrevX, zY);
                vis.fill.closeSubPath();
                cachedBandIndividualFills.push_back(std::move(vis));
            }
        }
    };

    struct ActiveBandItem
    {
        int index = 0;
        BandParameters bp;
        float enabledWeight = 1.0f;
        double f0 = 1000.0;
        double invF0 = 0.001;
        int filterType = FilterType::Bell;
        int stereoPlacement = StereoPlacement::Stereo;
        bool isBell = false;
        bool isFlatGain = false;
        double A2 = 1.0;
        double A_invQ_sq = 1.0;
        double invQ_over_A_sq = 1.0;
    };

    std::vector<ActiveBandItem> activeBands;
    activeBands.reserve(maxBands);

    for (int b = 0; b < maxBands; ++b)
    {
        if (animatedBands[b].enabledWeight > 0.001f)
        {
            ActiveBandItem item;
            item.index = b;
            item.bp.enabled = true;
            item.bp.frequency = animatedBands[b].frequency;
            item.bp.gainDb = animatedBands[b].gainDb;
            item.bp.q = animatedBands[b].q;
            item.bp.filterType = animatedBands[b].filterType;
            item.bp.slope = animatedBands[b].slope;
            item.bp.stereoPlacement = animatedBands[b].stereoPlacement;
            item.bp.gainQInteraction = bandParams[static_cast<size_t>(b)].gainQInteraction;
            item.enabledWeight = animatedBands[b].enabledWeight;
            item.f0 = juce::jlimit(5.0, 40000.0, static_cast<double>(item.bp.frequency));
            item.invF0 = 1.0 / item.f0;
            item.filterType = item.bp.filterType;
            item.stereoPlacement = item.bp.stereoPlacement;

            if (item.filterType == FilterType::Bell)
            {
                item.isBell = true;
                if (std::abs(item.bp.gainDb) < 0.001f)
                {
                    item.isFlatGain = true;
                }
                else
                {
                    item.isFlatGain = false;
                    double qVal = juce::jlimit(0.05, 30.0, static_cast<double>(item.bp.q));
                    if (item.bp.gainQInteraction)
                        qVal *= (1.0 + 0.02 * std::abs(static_cast<double>(item.bp.gainDb)));

                    item.A2 = std::pow(10.0, item.bp.gainDb / 20.0);
                    double A = std::sqrt(item.A2);
                    double invQ = 1.0 / qVal;
                    double termA = A * invQ;
                    double termInvA = invQ / A;
                    item.A_invQ_sq = termA * termA;
                    item.invQ_over_A_sq = termInvA * termInvA;
                }
            }

            activeBands.push_back(item);

            if (item.stereoPlacement == StereoPlacement::Stereo)
                hasStereoBands = true;
            else if (item.stereoPlacement == StereoPlacement::Mid)
                hasMidBands = true;
            else if (item.stereoPlacement == StereoPlacement::Side)
                hasSideBands = true;
            else if (item.stereoPlacement == StereoPlacement::Left)
                hasLeftBands = true;
            else if (item.stereoPlacement == StereoPlacement::Right)
                hasRightBands = true;
        }
    }

    if (activeBands.empty() || currentSampleRate <= 0.0)
    {
        lastCachedFocusBand = -1;
        buildBypassedPreviews();
        return;
    }

    float zeroY = gainToY(0.0f);

    auto calcMag = [](double freq, const ActiveBandItem& item) -> float
    {
        if (item.isBell)
        {
            if (item.isFlatGain) return 1.0f;
            double w = freq * item.invF0;
            double w2 = w * w;
            double term1 = 1.0 - w2;
            double term1Sq = term1 * term1;
            double num = term1Sq + w2 * item.A_invQ_sq;
            double den = term1Sq + w2 * item.invQ_over_A_sq;
            if (den <= 1e-12) return static_cast<float>(item.A2);
            double val = std::sqrt(num / den);
            if (std::isnan(val) || std::isinf(val)) return 1.0f;
            return static_cast<float>(juce::jlimit(1e-7, 100.0, val));
        }
        return EQBandDSP::calculateAnalogMagnitude(freq, item.bp);
    };

    // Build dense list of horizontal (x, freq) pairs using precomputed base lookup tables
    // (0 std::pow calls per curve rebuild!) + exact band center frequencies so peaks are never clipped
    cachedRebuildPoints.clear();
    cachedRebuildPoints.reserve(static_cast<size_t>(numCurvePoints + 1 + activeBands.size()));

    for (int i = 0; i <= numCurvePoints; ++i)
    {
        cachedRebuildPoints.emplace_back(cachedBaseXCoords[static_cast<size_t>(i)],
                                         cachedBaseFreqs[static_cast<size_t>(i)]);
    }

    for (const auto& item : activeBands)
    {
        float bx = freqToX(item.bp.frequency);
        if (bx >= bounds.getX() && bx <= bounds.getRight())
        {
            cachedRebuildPoints.emplace_back(bx, item.bp.frequency);
        }
    }

    std::sort(cachedRebuildPoints.begin(), cachedRebuildPoints.end(),
              [](const std::pair<float, float>& a, const std::pair<float, float>& b) { return a.first < b.first; });
    cachedRebuildPoints.erase(std::unique(cachedRebuildPoints.begin(), cachedRebuildPoints.end(),
              [](const std::pair<float, float>& a, const std::pair<float, float>& b) {
                  return std::abs(a.first - b.first) < 0.35f;
              }), cachedRebuildPoints.end());

    // Pre-register individual curve & fill caches for all active bands (built in same single pass!)
    cachedBandIndividualFills.reserve(activeBands.size() + 4);
    std::vector<int> activeToVisualIdx(activeBands.size(), -1);
    for (size_t k = 0; k < activeBands.size(); ++k)
    {
        if (activeBands[k].filterType != FilterType::AllPass)
        {
            BandIndividualVisual vis;
            vis.bandIndex = activeBands[k].index;
            vis.placement = activeBands[k].stereoPlacement;
            vis.isBypassed = false;
            cachedBandIndividualFills.push_back(std::move(vis));
            activeToVisualIdx[k] = static_cast<int>(cachedBandIndividualFills.size() - 1);
        }
    }

    struct BranchBuilder
    {
        BranchedChannelPaths* target = nullptr;
        bool hasPrev = false;
        float prevX = 0.0f;
        float prevY = 0.0f;
        float prevStereoY = 0.0f;
        float prevDiffDb = 0.0f;
        int lastTier = -1;

        void pushPoint(float x, float y, float stereoY, float diffDb, bool useBranching)
        {
            if (target == nullptr)
                return;

            if (!useBranching)
            {
                if (!hasPrev)
                {
                    target->full.startNewSubPath(x, y);
                    hasPrev = true;
                }
                else
                {
                    target->full.lineTo(x, y);
                }
                return;
            }

            if (!hasPrev)
            {
                prevX = x;
                prevY = y;
                prevStereoY = stereoY;
                prevDiffDb = diffDb;
                hasPrev = true;
                return;
            }

            constexpr float minDiff = 0.04f;
            constexpr float fullDiff = 0.60f;
            float maxDiff = std::max(prevDiffDb, diffDb);
            if (maxDiff <= minDiff)
            {
                lastTier = -1;
            }
            else
            {
                // Anchor entry/exit endpoints directly onto the Stereo spine for seamless branching
                float startY = (prevDiffDb <= minDiff) ? prevStereoY : prevY;
                float endY   = (diffDb <= minDiff)     ? stereoY     : y;

                float avgDiff = 0.5f * (prevDiffDb + diffDb);
                float t = juce::jlimit(0.0f, 1.0f, (avgDiff - minDiff) / (fullDiff - minDiff));
                float s = t * t * (3.0f - 2.0f * t);

                int tier = (s < 0.25f) ? 1 : (s < 0.55f ? 2 : (s < 0.85f ? 3 : 4));
                juce::Path* dst = (tier == 1) ? &target->fade1
                                : ((tier == 2) ? &target->fade2
                                : ((tier == 3) ? &target->fade3 : &target->solid));

                if (lastTier == tier)
                {
                    dst->lineTo(x, endY);
                }
                else
                {
                    dst->startNewSubPath(prevX, startY);
                    dst->lineTo(x, endY);
                }
                lastTier = tier;
            }

            prevX = x;
            prevY = y;
            prevStereoY = stereoY;
            prevDiffDb = diffDb;
        }
    };

    BranchBuilder midBuilder   { &cachedMidBranches };
    BranchBuilder sideBuilder  { &cachedSideBranches };
    BranchBuilder leftBuilder  { &cachedLeftBranches };
    BranchBuilder rightBuilder { &cachedRightBranches };

    bool started = false;
    float prevX = bounds.getX();

    for (const auto& pt : cachedRebuildPoints)
    {
        float x = pt.first;
        float freq = pt.second;

        float totalMag = 1.0f;
        float totalMagStereo = 1.0f;
        float totalMagMid = 1.0f;
        float totalMagSide = 1.0f;
        float totalMagLeft = 1.0f;
        float totalMagRight = 1.0f;

        for (size_t k = 0; k < activeBands.size(); ++k)
        {
            const auto& item = activeBands[k];
            float mag = calcMag(freq, item);
            if (item.enabledWeight < 0.999f)
            {
                mag = std::pow(mag, item.enabledWeight);
            }
            totalMag *= mag;

            if (hasStereoBands && item.stereoPlacement == StereoPlacement::Stereo)
                totalMagStereo *= mag;

            if (hasMidBands && (item.stereoPlacement == StereoPlacement::Stereo || item.stereoPlacement == StereoPlacement::Mid))
                totalMagMid *= mag;

            if (hasSideBands && (item.stereoPlacement == StereoPlacement::Stereo || item.stereoPlacement == StereoPlacement::Side))
                totalMagSide *= mag;

            if (hasLeftBands && (item.stereoPlacement == StereoPlacement::Stereo || item.stereoPlacement == StereoPlacement::Left))
                totalMagLeft *= mag;

            if (hasRightBands && (item.stereoPlacement == StereoPlacement::Stereo || item.stereoPlacement == StereoPlacement::Right))
                totalMagRight *= mag;

            int visIdx = activeToVisualIdx[k];
            if (visIdx >= 0)
            {
                float bandDb = juce::Decibels::gainToDecibels(mag, -100.0f);
                float bandY = gainToYUnclamped(bandDb);
                auto& vis = cachedBandIndividualFills[static_cast<size_t>(visIdx)];
                if (!started)
                {
                    vis.curve.startNewSubPath(x, bandY);
                    vis.fill.startNewSubPath(x, zeroY);
                    vis.fill.lineTo(x, bandY);
                }
                else
                {
                    vis.curve.lineTo(x, bandY);
                    vis.fill.lineTo(x, bandY);
                }
            }
        }

        float totalDb = juce::Decibels::gainToDecibels(totalMag, -100.0f);
        float y = gainToYUnclamped(totalDb);

        float stereoDb = 0.0f;
        float stereoY = zeroY;
        if (hasStereoBands)
        {
            stereoDb = juce::Decibels::gainToDecibels(totalMagStereo, -100.0f);
            stereoY = gainToYUnclamped(stereoDb);
        }

        if (!started)
        {
            cachedCompositeCurve.startNewSubPath(x, y);
            cachedFillPath.startNewSubPath(x, zeroY);
            cachedFillPath.lineTo(x, y);

            if (hasStereoBands)
            {
                cachedStereoCurve.startNewSubPath(x, stereoY);
                cachedStereoFill.startNewSubPath(x, zeroY);
                cachedStereoFill.lineTo(x, stereoY);
            }

            started = true;
        }
        else
        {
            cachedCompositeCurve.lineTo(x, y);
            cachedFillPath.lineTo(x, y);

            if (hasStereoBands)
            {
                cachedStereoCurve.lineTo(x, stereoY);
                cachedStereoFill.lineTo(x, stereoY);
            }
        }

        if (hasMidBands)
        {
            float midDb = juce::Decibels::gainToDecibels(totalMagMid, -100.0f);
            float midY = gainToYUnclamped(midDb);
            midBuilder.pushPoint(x, midY, stereoY, std::abs(midDb - stereoDb), hasStereoBands);
        }

        if (hasSideBands)
        {
            float sideDb = juce::Decibels::gainToDecibels(totalMagSide, -100.0f);
            float sideY = gainToYUnclamped(sideDb);
            sideBuilder.pushPoint(x, sideY, stereoY, std::abs(sideDb - stereoDb), hasStereoBands);
        }

        if (hasLeftBands)
        {
            float leftDb = juce::Decibels::gainToDecibels(totalMagLeft, -100.0f);
            float leftY = gainToYUnclamped(leftDb);
            leftBuilder.pushPoint(x, leftY, stereoY, std::abs(leftDb - stereoDb), hasStereoBands);
        }

        if (hasRightBands)
        {
            float rightDb = juce::Decibels::gainToDecibels(totalMagRight, -100.0f);
            float rightY = gainToYUnclamped(rightDb);
            rightBuilder.pushPoint(x, rightY, stereoY, std::abs(rightDb - stereoDb), hasStereoBands);
        }

        prevX = x;
    }

    if (started)
    {
        cachedFillPath.lineTo(prevX, zeroY);
        cachedFillPath.closeSubPath();

        if (hasStereoBands)
        {
            cachedStereoFill.lineTo(prevX, zeroY);
            cachedStereoFill.closeSubPath();
        }

        for (auto& vis : cachedBandIndividualFills)
        {
            vis.fill.lineTo(prevX, zeroY);
            vis.fill.closeSubPath();
        }
    }

    // Also cache selected/hovered bypassed band individual previews (if any)
    buildBypassedPreviews();

    // Pre-build focus curve and focus fill for the actively interacted band
    int soloBand = processor.getSoloBand();
    int activeInteractingBand = (draggingBand >= 0) ? draggingBand : (wheelHighlightTimer > 0 ? wheelHighlightBand : (soloBand >= 0 ? soloBand : -1));
    lastCachedFocusBand = activeInteractingBand;

    if (activeInteractingBand >= 0 && activeInteractingBand < maxBands &&
        activeInteractingBand < static_cast<int>(bandParams.size()) &&
        bandParams[static_cast<size_t>(activeInteractingBand)].isUsed)
    {
        BandParameters activeBp = bandParams[static_cast<size_t>(activeInteractingBand)];
        activeBp.frequency = animatedBands[static_cast<size_t>(activeInteractingBand)].frequency;
        activeBp.gainDb = animatedBands[static_cast<size_t>(activeInteractingBand)].gainDb;
        activeBp.q = animatedBands[static_cast<size_t>(activeInteractingBand)].q;
        activeBp.filterType = animatedBands[static_cast<size_t>(activeInteractingBand)].filterType;
        activeBp.slope = animatedBands[static_cast<size_t>(activeInteractingBand)].slope;

        bool focusStarted = false;
        float focusPrevX = bounds.getX();

        focusPoints.clear();
        focusPoints.reserve(numCurvePoints + 2);
        for (int i = 0; i <= numCurvePoints; ++i)
        {
            focusPoints.emplace_back(cachedBaseXCoords[static_cast<size_t>(i)],
                                     cachedBaseFreqs[static_cast<size_t>(i)]);
        }
        float activeBx = freqToX(activeBp.frequency);
        if (activeBx >= bounds.getX() && activeBx <= bounds.getRight())
            focusPoints.emplace_back(activeBx, activeBp.frequency);
        std::sort(focusPoints.begin(), focusPoints.end(),
                  [](const std::pair<float, float>& a, const std::pair<float, float>& b) { return a.first < b.first; });
        focusPoints.erase(std::unique(focusPoints.begin(), focusPoints.end(),
                  [](const std::pair<float, float>& a, const std::pair<float, float>& b) {
                      return std::abs(a.first - b.first) < 0.35f;
                  }), focusPoints.end());

        for (const auto& pt : focusPoints)
        {
            float x = pt.first;
            float freq = pt.second;
            float mag = EQBandDSP::calculateAnalogMagnitude(freq, activeBp);
            float db = juce::Decibels::gainToDecibels(mag, -100.0f);
            float y = gainToYUnclamped(db);

            if (!focusStarted)
            {
                focusCurve.startNewSubPath(x, y);
                focusFill.startNewSubPath(x, zeroY);
                focusFill.lineTo(x, y);
                focusStarted = true;
            }
            else
            {
                focusCurve.lineTo(x, y);
                focusFill.lineTo(x, y);
            }
            focusPrevX = x;
        }

        if (focusStarted)
        {
            focusFill.lineTo(focusPrevX, zeroY);
            focusFill.closeSubPath();
        }
    }

    // Pre-build AllPass phase dashed paths (using cached base X/Freq lookup tables and exact slope stage count)
    for (size_t b = 0; b < bandParams.size(); ++b)
    {
        const auto& bp = bandParams[b];
        if (!bp.enabled || bp.filterType != FilterType::AllPass)
            continue;

        bool isActive = (static_cast<int>(b) == selectedBand || static_cast<int>(b) == hoveredBand);
        float alpha = isActive ? 0.90f : 0.45f;
        auto bandCol = getBandColour(static_cast<int>(b)).withAlpha(alpha);

        juce::Path phasePath;
        bool phaseStarted = false;
        double f0 = std::max(10.0, static_cast<double>(bp.frequency));
        double q = std::max(0.05, static_cast<double>(bp.q));
        const int numStages = EQBandDSP::getAllPassStageCount(bp.slope);
        const double centerRad = juce::MathConstants<double>::pi * static_cast<double>(numStages);

        for (int i = 0; i <= numCurvePoints; ++i)
        {
            float x = cachedBaseXCoords[static_cast<size_t>(i)];
            double freq = static_cast<double>(cachedBaseFreqs[static_cast<size_t>(i)]);

            double w = freq / f0;
            double w2 = w * w;
            double num = w / q;
            double den = 1.0 - w2;
            double phaseRad = -2.0 * std::atan2(num, den) * static_cast<double>(numStages);
            float virtualDb = static_cast<float>((-phaseRad - centerRad) / juce::MathConstants<double>::pi * (currentDbRange * 0.45));
            float y = gainToYUnclamped(virtualDb);

            if (!phaseStarted)
            {
                phasePath.startNewSubPath(x, y);
                phaseStarted = true;
            }
            else
            {
                phasePath.lineTo(x, y);
            }
        }

        float dashLengths[2] = { 6.0f, 4.0f };
        AllPassPhasePath item;
        item.colour = bandCol;
        item.strokeWidth = isActive ? 2.0f : 1.2f;
        juce::PathStrokeType(item.strokeWidth).createDashedStroke(item.dashedPhase, phasePath, dashLengths, 2);
        cachedAllPassPaths.push_back(std::move(item));
    }
}

void EQCurveComponent::drawCurves(juce::Graphics& g, juce::Rectangle<float> bounds)
{
    bool isGlobalBypassed = (cachedBypassParam != nullptr ? cachedBypassParam->load() > 0.5f : false);
    int soloBand = processor.getSoloBand();

    int activeInteractingBand = (draggingBand >= 0) ? draggingBand : (wheelHighlightTimer > 0 ? wheelHighlightBand : (soloBand >= 0 ? soloBand : -1));
    bool focusBandChanged = (activeInteractingBand != lastCachedFocusBand);

    juce::uint32 bypassedPreviewMask = 0;
    for (int b = 0; b < maxBands && b < static_cast<int>(bandParams.size()); ++b)
    {
        const auto& bp = bandParams[static_cast<size_t>(b)];
        if (!bp.isUsed || bp.filterType == FilterType::AllPass)
            continue;
        if (animatedBands[static_cast<size_t>(b)].enabledWeight > 0.001f)
            continue;

        bool isHov = (b == hoveredBand);
        bool isSel = (std::find(selectedBands.begin(), selectedBands.end(), b) != selectedBands.end());
        if (isHov || isSel)
            bypassedPreviewMask |= (1u << b);
    }
    bool bypassedMaskChanged = (bypassedPreviewMask != lastBypassedPreviewMask);

    bool boundsChanged = (bounds != lastCachedBounds);
    bool rangeChanged = (currentDbRange != lastCachedDbRange || minFreq != lastCachedMinFreq || maxFreq != lastCachedMaxFreq);

    if (curvesNeedRebuild || boundsChanged || rangeChanged || focusBandChanged || bypassedMaskChanged)
    {
        if (boundsChanged || minFreq != lastCachedMinFreq || maxFreq != lastCachedMaxFreq)
            rebuildBaseFreqCache();
        rebuildCurves(bounds);
        lastCachedBounds = bounds;
        lastCachedDbRange = currentDbRange;
        lastCachedMinFreq = minFreq;
        lastCachedMaxFreq = maxFreq;
        curvesNeedRebuild = false;
    }

    if (cachedCompositeCurve.isEmpty() && cachedStereoCurve.isEmpty() &&
        cachedMidBranches.isEmpty() && cachedSideBranches.isEmpty() &&
        cachedLeftBranches.isEmpty() && cachedRightBranches.isEmpty() &&
        focusCurve.isEmpty() && cachedBandIndividualFills.empty() &&
        cachedAllPassPaths.empty())
        return;

    float zeroY = gainToY(0.0f);

    bool isFocusMode = (activeInteractingBand >= 0 && activeInteractingBand < maxBands &&
                        activeInteractingBand < static_cast<int>(bandParams.size()) &&
                        bandParams[static_cast<size_t>(activeInteractingBand)].isUsed);

    int focusBand = activeInteractingBand;
    if (focusBand < 0)
    {
        if (hoveredBand >= 0 && hoveredBand < maxBands &&
            hoveredBand < static_cast<int>(bandParams.size()) &&
            bandParams[static_cast<size_t>(hoveredBand)].isUsed)
            focusBand = hoveredBand;
        else if (selectedBand >= 0 && selectedBand < maxBands &&
                 selectedBand < static_cast<int>(bandParams.size()) &&
                 bandParams[static_cast<size_t>(selectedBand)].isUsed)
            focusBand = selectedBand;
    }

    int focusPlacement = (focusBand >= 0 && focusBand < maxBands &&
                          focusBand < static_cast<int>(bandParams.size()) &&
                          bandParams[static_cast<size_t>(focusBand)].isUsed)
                       ? bandParams[static_cast<size_t>(focusBand)].stereoPlacement
                       : -1;

    // When bypassed or in focus/solo mode, softly dim background composite curve to concentrate visual focus
    float compositeAlpha = (soloBand >= 0) ? 0.20f : (isGlobalBypassed ? 0.28f : (isFocusMode ? 0.42f : 1.0f));

    bool hasNonStereo = (hasMidBands || hasSideBands || hasLeftBands || hasRightBands);

    // Clip curve rendering smoothly to plot bounds so Low Cut/High Cut plunge off-screen without bending horizontally
    g.saveState();
    g.reduceClipRegion(bounds.toNearestInt());

    // ── Layer 1: Subtle per-band tinted fill for all active bands (eliminates floating node feel) ──
    for (const auto& entry : cachedBandIndividualFills)
    {
        if (entry.isBypassed || entry.fill.isEmpty())
            continue;

        float channelDim = 1.0f;
        if (hasNonStereo && focusPlacement >= 0 && entry.placement != focusPlacement)
            channelDim = (entry.placement == StereoPlacement::Stereo) ? 0.45f : 0.30f;

        float globalFactor = (soloBand >= 0) ? 0.25f : (isGlobalBypassed ? 0.35f : 1.0f);
        g.setColour(getBandColour(entry.bandIndex).withAlpha(0.06f * channelDim * globalFactor));
        g.fillPath(entry.fill);
    }

    // ── Layer 2A: Highlighted vertical gradient fill for selected / hovered bands ──
    for (const auto& entry : cachedBandIndividualFills)
    {
        if (isFocusMode && entry.bandIndex == activeInteractingBand)
            continue;

        bool isSel = (std::find(selectedBands.begin(), selectedBands.end(), entry.bandIndex) != selectedBands.end());
        bool isHov = (entry.bandIndex == hoveredBand);
        if (!(isSel || isHov) || entry.fill.isEmpty())
            continue;

        auto selCol = getBandColour(entry.bandIndex);
        float selAlphaScale = (isGlobalBypassed || entry.isBypassed) ? 0.45f : 1.0f;

        juce::ColourGradient selFillGradUp(selCol.withAlpha(0.22f * selAlphaScale), 0.0f, bounds.getY() + 10.0f,
                                           selCol.withAlpha(0.01f), 0.0f, zeroY, false);
        g.setGradientFill(selFillGradUp);
        g.fillPath(entry.fill);

        juce::ColourGradient selFillGradDown(selCol.withAlpha(0.20f * selAlphaScale), 0.0f, zeroY,
                                             selCol.withAlpha(0.01f), 0.0f, bounds.getBottom(), false);
        g.setGradientFill(selFillGradDown);
        g.fillPath(entry.fill);
    }

    // ── Layer 3: Channel Result Curves with Smooth Alpha Branching & Focus Hierarchy ──
    if (!hasNonStereo)
    {
        // All bands are Stereo: Draw signature Cyan composite curve & fill
        if (!cachedFillPath.isEmpty())
        {
            juce::ColourGradient fillGradUp(juce::Colour(0xff38bdf8).withAlpha(0.20f * compositeAlpha), 0.0f, bounds.getY() + 10.0f,
                                            juce::Colour(0xff0284c7).withAlpha(0.01f), 0.0f, zeroY, false);
            g.setGradientFill(fillGradUp);
            g.fillPath(cachedFillPath);

            juce::ColourGradient fillGradDown(juce::Colour(0xff0369a1).withAlpha(0.15f * compositeAlpha), 0.0f, zeroY,
                                              juce::Colour(0xff082f49).withAlpha(0.01f), 0.0f, bounds.getBottom(), false);
            g.setGradientFill(fillGradDown);
            g.fillPath(cachedFillPath);
        }

        if (!cachedCompositeCurve.isEmpty())
        {
            // Soft Cyan outer glow
            g.setColour(juce::Colour(0xff0284c7).withAlpha(0.35f * compositeAlpha));
            g.strokePath(cachedCompositeCurve, juce::PathStrokeType(4.5f, juce::PathStrokeType::beveled, juce::PathStrokeType::rounded));

            // Mid Cyan glow
            g.setColour(juce::Colour(0xff38bdf8).withAlpha(0.35f * compositeAlpha));
            g.strokePath(cachedCompositeCurve, juce::PathStrokeType(2.6f, juce::PathStrokeType::beveled, juce::PathStrokeType::rounded));

            // Bright Cyan-White curve line
            g.setColour(juce::Colour(0xfff0f9ff).withAlpha(compositeAlpha));
            g.strokePath(cachedCompositeCurve, juce::PathStrokeType(1.8f, juce::PathStrokeType::beveled, juce::PathStrokeType::rounded));
        }
    }
    else
    {
        // Mixed / Non-Stereo routing: Stereo acts as spine, sub-channels branch smoothly
        if (hasStereoBands && !cachedStereoCurve.isEmpty() && !cachedStereoFill.isEmpty())
        {
            float stereoFillDim = (focusPlacement >= 0 && focusPlacement != StereoPlacement::Stereo) ? 0.45f : 1.0f;
            float stereoFillAlpha = compositeAlpha * stereoFillDim;

            juce::ColourGradient stereoFillUp(juce::Colour(0xff38bdf8).withAlpha(0.12f * stereoFillAlpha), 0.0f, bounds.getY() + 10.0f,
                                              juce::Colour(0xff0284c7).withAlpha(0.01f), 0.0f, zeroY, false);
            g.setGradientFill(stereoFillUp);
            g.fillPath(cachedStereoFill);

            juce::ColourGradient stereoFillDown(juce::Colour(0xff0369a1).withAlpha(0.08f * stereoFillAlpha), 0.0f, zeroY,
                                                juce::Colour(0xff082f49).withAlpha(0.01f), 0.0f, bounds.getBottom(), false);
            g.setGradientFill(stereoFillDown);
            g.fillPath(cachedStereoFill);
        }

        auto strokeBranchedChannel = [&](const BranchedChannelPaths& paths, juce::Colour col,
                                         float baseAlpha, float strokeW, bool withGlow)
        {
            const juce::PathStrokeType mainStroke(strokeW, juce::PathStrokeType::beveled, juce::PathStrokeType::rounded);
            const juce::PathStrokeType glowStroke(3.4f, juce::PathStrokeType::beveled, juce::PathStrokeType::rounded);

            auto strokeTier = [&](const juce::Path& p, float tierMul)
            {
                if (p.isEmpty())
                    return;

                float a = baseAlpha * tierMul;
                if (withGlow)
                {
                    g.setColour(col.withAlpha(0.24f * a));
                    g.strokePath(p, glowStroke);
                }
                g.setColour(col.withAlpha(a));
                g.strokePath(p, mainStroke);
            };

            if (!hasStereoBands)
            {
                strokeTier(paths.full, 1.0f);
            }
            else
            {
                strokeTier(paths.fade1, 0.22f);
                strokeTier(paths.fade2, 0.50f);
                strokeTier(paths.fade3, 0.78f);
                strokeTier(paths.solid, 1.00f);
            }
        };

        auto drawChannelStroke = [&](int placement)
        {
            bool isChannelFocused = (focusPlacement == placement);
            bool isOtherFocused = (focusPlacement >= 0 && focusPlacement != placement);

            switch (placement)
            {
                case StereoPlacement::Stereo:
                    if (hasStereoBands && !cachedStereoCurve.isEmpty())
                    {
                        float alpha = (isOtherFocused ? 0.45f : 1.0f) * compositeAlpha;
                        float strokeW = isOtherFocused ? 1.6f : 1.8f;

                        g.setColour(juce::Colour(0xff38bdf8).withAlpha((isOtherFocused ? 0.10f : 0.24f) * compositeAlpha));
                        g.strokePath(cachedStereoCurve, juce::PathStrokeType(3.4f, juce::PathStrokeType::beveled, juce::PathStrokeType::rounded));

                        g.setColour(juce::Colour(0xff38bdf8).withAlpha(alpha));
                        g.strokePath(cachedStereoCurve, juce::PathStrokeType(strokeW, juce::PathStrokeType::beveled, juce::PathStrokeType::rounded));

                        if (!isOtherFocused)
                        {
                            g.setColour(juce::Colour(0xfff0f9ff).withAlpha(alpha * 0.65f));
                            g.strokePath(cachedStereoCurve, juce::PathStrokeType(0.8f, juce::PathStrokeType::beveled, juce::PathStrokeType::rounded));
                        }
                    }
                    break;

                case StereoPlacement::Mid:
                    if (hasMidBands && !cachedMidBranches.isEmpty())
                    {
                        float alpha = (isChannelFocused ? 1.0f : (isOtherFocused ? 0.22f : 0.88f)) * compositeAlpha;
                        float strokeW = isChannelFocused ? 1.8f : 1.3f;
                        strokeBranchedChannel(cachedMidBranches, juce::Colour(0xfff87171), alpha, strokeW, isChannelFocused);
                    }
                    break;

                case StereoPlacement::Side:
                    if (hasSideBands && !cachedSideBranches.isEmpty())
                    {
                        float alpha = (isChannelFocused ? 1.0f : (isOtherFocused ? 0.22f : 0.88f)) * compositeAlpha;
                        float strokeW = isChannelFocused ? 1.8f : 1.3f;
                        strokeBranchedChannel(cachedSideBranches, juce::Colour(0xfffbbf24), alpha, strokeW, isChannelFocused);
                    }
                    break;

                case StereoPlacement::Left:
                    if (hasLeftBands && !cachedLeftBranches.isEmpty())
                    {
                        float alpha = (isChannelFocused ? 1.0f : (isOtherFocused ? 0.22f : 0.88f)) * compositeAlpha;
                        float strokeW = isChannelFocused ? 1.8f : 1.3f;
                        strokeBranchedChannel(cachedLeftBranches, juce::Colour(0xfff8fafc), alpha, strokeW, isChannelFocused);
                    }
                    break;

                case StereoPlacement::Right:
                    if (hasRightBands && !cachedRightBranches.isEmpty())
                    {
                        float alpha = (isChannelFocused ? 1.0f : (isOtherFocused ? 0.22f : 0.88f)) * compositeAlpha;
                        float strokeW = isChannelFocused ? 1.8f : 1.3f;
                        strokeBranchedChannel(cachedRightBranches, juce::Colour(0xffa78bfa), alpha, strokeW, isChannelFocused);
                    }
                    break;

                default:
                    break;
            }
        };

        const int drawOrder[] = {
            StereoPlacement::Stereo,
            StereoPlacement::Mid,
            StereoPlacement::Side,
            StereoPlacement::Left,
            StereoPlacement::Right
        };

        // Draw non-focused channels first (starting with Stereo spine)
        for (int placement : drawOrder)
        {
            if (placement != focusPlacement)
                drawChannelStroke(placement);
        }

        // Draw focused channel curve last so it sits cleanly on top
        if (focusPlacement >= 0)
            drawChannelStroke(focusPlacement);
    }

    // ── Layer 2B: Thin individual contour passing through selected / hovered band nodes ──
    for (const auto& entry : cachedBandIndividualFills)
    {
        if (isFocusMode && entry.bandIndex == activeInteractingBand)
            continue;

        bool isSel = (std::find(selectedBands.begin(), selectedBands.end(), entry.bandIndex) != selectedBands.end());
        bool isHov = (entry.bandIndex == hoveredBand);
        if (!(isSel || isHov) || entry.curve.isEmpty())
            continue;

        auto selCol = getBandColour(entry.bandIndex);
        float selAlphaScale = (isGlobalBypassed || entry.isBypassed) ? 0.45f : 1.0f;

        g.setColour(selCol.withAlpha(0.70f * selAlphaScale));
        g.strokePath(entry.curve, juce::PathStrokeType(1.1f, juce::PathStrokeType::beveled, juce::PathStrokeType::rounded));
    }

    // Highlight actively dragged/adjusted band with vibrant curve & fill gradient (FabFilter micro-interaction)
    if (isFocusMode && !focusCurve.isEmpty())
    {
        auto activeCol = getBandColour(activeInteractingBand);

        // Rich glowing fill gradient for the actively focused band
        juce::ColourGradient focusFillGrad(activeCol.withAlpha(0.36f), 0.0f, bounds.getY() + 10.0f,
                                            activeCol.withAlpha(0.01f), 0.0f, zeroY, false);
        g.setGradientFill(focusFillGrad);
        g.fillPath(focusFill);

        // Glowing outer halo stroke
        g.setColour(activeCol.withAlpha(0.50f));
        g.strokePath(focusCurve, juce::PathStrokeType(5.0f, juce::PathStrokeType::beveled, juce::PathStrokeType::rounded));

        // Core colored stroke
        g.setColour(activeCol.withAlpha(0.92f));
        g.strokePath(focusCurve, juce::PathStrokeType(2.5f, juce::PathStrokeType::beveled, juce::PathStrokeType::rounded));

        // Bright white crest highlight
        g.setColour(juce::Colours::white);
        g.strokePath(focusCurve, juce::PathStrokeType(1.4f, juce::PathStrokeType::beveled, juce::PathStrokeType::rounded));
    }

    // Draw Phase Response curve for AllPass bands (Pro-Q 4 All Pass visualization)
    for (const auto& app : cachedAllPassPaths)
    {
        g.setColour(app.colour);
        g.strokePath(app.dashedPhase, juce::PathStrokeType(app.strokeWidth));
    }

    // Draw active AllPass text label if selected/hovered
    for (size_t b = 0; b < bandParams.size(); ++b)
    {
        const auto& bp = bandParams[b];
        if (!bp.enabled || bp.filterType != FilterType::AllPass)
            continue;

        bool isActive = (static_cast<int>(b) == selectedBand || static_cast<int>(b) == hoveredBand);
        if (isActive)
        {
            auto bandCol = getBandColour(static_cast<int>(b));
            float cx = freqToX(bp.frequency);
            int totalDeg = EQBandDSP::getAllPassStageCount(bp.slope) * 180;
            g.setFont(MontserratFont::getFont(9.5f, true));
            g.setColour(bandCol);
            g.drawText(juce::String(totalDeg) + " deg All-Pass Phase", juce::roundToInt(cx - 60.0f), juce::roundToInt(zeroY - 20.0f), 120, 14, juce::Justification::centred);
        }
    }

    g.restoreState();

    // Top Banner Badge if Global Bypass is active
    if (isGlobalBypassed)
    {
        auto bypassBadge = juce::Rectangle<float>((bounds.getWidth() - 170.0f) * 0.5f + bounds.getX(), bounds.getY() + 8.0f, 170.0f, 22.0f);
        g.setColour(juce::Colour(0xdd101428));
        g.fillRoundedRectangle(bypassBadge, 11.0f);
        g.setColour(juce::Colour(0x88ef4444));
        g.drawRoundedRectangle(bypassBadge, 11.0f, 1.0f);

        g.setFont(MontserratFont::getFont(10.5f, true));
        g.setColour(juce::Colour(0xfff87171));
        g.drawText("GLOBAL EQ BYPASS", bypassBadge, juce::Justification::centred);
    }

    // Draw Auto Legend in top-left corner of graph when non-stereo bands exist
    if (hasNonStereo)
    {
        drawAutoLegend(g, bounds);
    }
}

void EQCurveComponent::drawAutoLegend(juce::Graphics& g, juce::Rectangle<float> bounds)
{
    struct LegendItem
    {
        const char* label;
        juce::Colour colour;
    };
    std::array<LegendItem, 5> items{};
    int numItems = 0;

    if (hasStereoBands) items[static_cast<size_t>(numItems++)] = { "Stereo", StereoPlacement::getPlacementColour(StereoPlacement::Stereo) };
    if (hasMidBands)    items[static_cast<size_t>(numItems++)] = { "Mid",    StereoPlacement::getPlacementColour(StereoPlacement::Mid) };
    if (hasSideBands)   items[static_cast<size_t>(numItems++)] = { "Side",   StereoPlacement::getPlacementColour(StereoPlacement::Side) };
    if (hasLeftBands)   items[static_cast<size_t>(numItems++)] = { "Left",   StereoPlacement::getPlacementColour(StereoPlacement::Left) };
    if (hasRightBands)  items[static_cast<size_t>(numItems++)] = { "Right",  StereoPlacement::getPlacementColour(StereoPlacement::Right) };

    if (numItems == 0)
        return;

    auto font = MontserratFont::getFont(10.5f, true);
    g.setFont(font);

    float itemPad = 12.0f;
    float dotRadius = 3.0f;
    float dotTextGap = 5.0f;
    float pillPadX = 10.0f;
    float pillH = 22.0f;

    float totalItemsWidth = 0.0f;
    for (int i = 0; i < numItems; ++i)
    {
        float textW = juce::GlyphArrangement::getStringWidth(font, items[static_cast<size_t>(i)].label);
        float itemW = (dotRadius * 2.0f) + dotTextGap + textW;
        totalItemsWidth += itemW;
        if (i + 1 < numItems)
            totalItemsWidth += itemPad;
    }

    float pillW = totalItemsWidth + pillPadX * 2.0f;
    float pillX = bounds.getX() + 12.0f;
    float pillY = bounds.getY() + 10.0f;
    auto pillRect = juce::Rectangle<float>(pillX, pillY, pillW, pillH);

    // Translucent dark glass pill chassis
    g.setColour(juce::Colour(0xcc080d1a));
    g.fillRoundedRectangle(pillRect, pillH * 0.5f);

    g.setColour(juce::Colour(0x28ffffff));
    g.drawRoundedRectangle(pillRect.reduced(0.5f), pillH * 0.5f, 0.8f);

    float curX = pillX + pillPadX;
    float centerY = pillRect.getCentreY();

    for (int i = 0; i < numItems; ++i)
    {
        const auto& it = items[static_cast<size_t>(i)];
        // Draw colored dot (vector circle)
        g.setColour(it.colour);
        g.fillEllipse(curX, centerY - dotRadius, dotRadius * 2.0f, dotRadius * 2.0f);

        curX += dotRadius * 2.0f + dotTextGap;
        float textW = juce::GlyphArrangement::getStringWidth(font, it.label);
        auto textRect = juce::Rectangle<float>(curX, pillY, textW + 1.0f, pillH);

        g.setColour(it.colour);
        g.drawText(it.label, textRect, juce::Justification::centredLeft);

        curX += textW + itemPad;
    }
}

void EQCurveComponent::drawPhaseVisionPill(juce::Graphics& g, juce::Rectangle<float> bounds)
{
    bool pvOn = (cachedPhaseVisionParam != nullptr && cachedPhaseVisionParam->load() > 0.5f);

    if (!pvOn)
    {
        phasePillRect = {};
        return;
    }

    float pillH = 22.0f;
    float pillW = 162.0f;
    float pillX = bounds.getRight() - pillW - 12.0f;
    float pillY = bounds.getY() + 10.0f;
    phasePillRect = { pillX, pillY, pillW, pillH };

    bool isHovered = phasePillRect.contains(getMouseXYRelative().toFloat());

    // Outer subtle cyan glow
    g.setColour(juce::Colour(0x1838bdf8));
    g.fillRoundedRectangle(phasePillRect.expanded(2.0f), (pillH + 4.0f) * 0.5f);

    // Chassis background
    g.setColour(isHovered ? juce::Colour(0xee08111e) : juce::Colour(0xdd080d1a));
    g.fillRoundedRectangle(phasePillRect, pillH * 0.5f);

    // Glowing Cyan border
    g.setColour(isHovered ? juce::Colour(0xcc38bdf8) : juce::Colour(0x8838bdf8));
    g.drawRoundedRectangle(phasePillRect.reduced(0.5f), pillH * 0.5f, 1.0f);

    auto font = MontserratFont::getFont(10.5f, true);
    g.setFont(font);

    float curX = pillX + 11.0f;
    float centerY = phasePillRect.getCentreY();
    float dotRadius = 3.0f;

    // Tight: Cyan dot + label
    g.setColour(juce::Colour(0xff38bdf8));
    g.fillEllipse(curX, centerY - dotRadius, dotRadius * 2.0f, dotRadius * 2.0f);
    curX += dotRadius * 2.0f + 4.5f;
    g.setColour(juce::Colour(0xffcbd5e1));
    float tightW = juce::GlyphArrangement::getStringWidth(font, "Tight");
    g.drawText("Tight", juce::Rectangle<float>(curX, pillY, tightW + 1.0f, pillH), juce::Justification::centredLeft);
    curX += tightW + 9.0f;

    // Wide: Gold dot + label
    g.setColour(juce::Colour(0xfffbbf24));
    g.fillEllipse(curX, centerY - dotRadius, dotRadius * 2.0f, dotRadius * 2.0f);
    curX += dotRadius * 2.0f + 4.5f;
    g.setColour(juce::Colour(0xffcbd5e1));
    float wideW = juce::GlyphArrangement::getStringWidth(font, "Wide");
    g.drawText("Wide", juce::Rectangle<float>(curX, pillY, wideW + 1.0f, pillH), juce::Justification::centredLeft);
    curX += wideW + 9.0f;

    // Danger: Crimson Red dot + label
    g.setColour(juce::Colour(0xfff43f5e));
    g.fillEllipse(curX, centerY - dotRadius, dotRadius * 2.0f, dotRadius * 2.0f);
    curX += dotRadius * 2.0f + 4.5f;
    g.setColour(juce::Colour(0xfff87171));
    float dangerW = juce::GlyphArrangement::getStringWidth(font, "Danger");
    g.drawText("Danger", juce::Rectangle<float>(curX, pillY, dangerW + 1.0f, pillH), juce::Justification::centredLeft);
}

void EQCurveComponent::applyPhaseFixAt(float freq)
{
    float targetGain = 0.0f;
    int filterType = FilterType::LowCut;
    float qVal = 0.707f;
    int slopeVal = FilterSlope::Slope12dB;

    if (freq <= 180.0f)
    {
        filterType = FilterType::LowCut;
        targetGain = 0.0f;
        slopeVal = FilterSlope::Slope12dB;
        qVal = 0.707f;
    }
    else
    {
        filterType = FilterType::Bell;
        targetGain = -3.0f;
        qVal = 1.8f;
        slopeVal = FilterSlope::Slope12dB;
    }

    int newBand = processor.createBandAt(freq, targetGain, filterType, StereoPlacement::Side, qVal, slopeVal);
    if (newBand != -1)
    {
        setSelectedBand(newBand);

        auto& anim = animatedBands[static_cast<size_t>(newBand)];
        anim.frequency = freq;
        anim.gainDb = targetGain;
        anim.filterType = filterType;
        anim.slope = slopeVal;
        anim.stereoPlacement = StereoPlacement::Side;
        anim.isUsed = true;
        anim.isBypassed = false;
        anim.nodeScale = 0.15f;
        anim.enabledWeight = 1.0f;
        anim.isInitialized = true;

        curvesNeedRebuild = true;
        repaint();
    }
}

void EQCurveComponent::drawSoloRangeBand(juce::Graphics& g, juce::Rectangle<float> bounds)
{
    int activeSolo = (soloingBand >= 0) ? soloingBand : processor.getSoloBand();
    if (activeSolo < 0 || activeSolo >= maxBands || 
        activeSolo >= static_cast<int>(bandParams.size()) || 
        !bandParams[static_cast<size_t>(activeSolo)].enabled)
        return;

    const auto& b = bandParams[static_cast<size_t>(activeSolo)];
    float fLow = minFreq;
    float fHigh = maxFreq;

    if (b.filterType == FilterType::LowCut)
    {
        // Low Cut cuts away sub-bass frequencies below cutoff
        fLow = minFreq;
        fHigh = b.frequency;
    }
    else if (b.filterType == FilterType::HighCut)
    {
        // High Cut cuts away treble frequencies above cutoff
        fLow = b.frequency;
        fHigh = maxFreq;
    }
    else if (b.filterType == FilterType::LowShelf)
    {
        fLow = minFreq;
        fHigh = b.frequency;
    }
    else if (b.filterType == FilterType::HighShelf)
    {
        fLow = b.frequency;
        fHigh = maxFreq;
    }
    else
    {
        // Bell, Notch, BandPass: standard -3 dB bandwidth derived from Q
        float q = juce::jlimit(0.1f, 30.0f, b.q);
        float term = 1.0f / (2.0f * q);
        float sqrtTerm = std::sqrt(1.0f + term * term);
        fLow = b.frequency * (sqrtTerm - term);
        fHigh = b.frequency * (sqrtTerm + term);
    }

    fLow = juce::jlimit(minFreq, maxFreq, fLow);
    fHigh = juce::jlimit(minFreq, maxFreq, fHigh);
    if (fLow > fHigh)
        std::swap(fLow, fHigh);

    float xLow = freqToX(fLow);
    float xHigh = freqToX(fHigh);
    xLow = juce::jlimit(bounds.getX(), bounds.getRight(), xLow);
    xHigh = juce::jlimit(bounds.getX(), bounds.getRight(), xHigh);

    // 1. Dark curtain outside the active solo range
    juce::Colour curtainColour(0xd0070a14); // Rich deep dark tint dimming outside spectrum and grid

    // Left curtain
    if (xLow > bounds.getX())
    {
        g.setColour(curtainColour);
        g.fillRect(juce::Rectangle<float>(bounds.getX(), bounds.getY(), xLow - bounds.getX(), bounds.getHeight()));
    }

    // Right curtain
    if (xHigh < bounds.getRight())
    {
        g.setColour(curtainColour);
        g.fillRect(juce::Rectangle<float>(xHigh, bounds.getY(), bounds.getRight() - xHigh, bounds.getHeight()));
    }

    // 2. Soft illuminated tint inside the active solo range
    if (xHigh > xLow)
    {
        auto rangeRect = juce::Rectangle<float>(xLow, bounds.getY(), xHigh - xLow, bounds.getHeight());
        juce::ColourGradient lightTint(juce::Colour(0x18ffffff), xLow, bounds.getY(),
                                       juce::Colour(0x06ffffff), xLow, bounds.getBottom(), false);
        g.setGradientFill(lightTint);
        g.fillRect(rangeRect);
    }

    // 3. Crisp vertical boundary lines at xLow and xHigh
    g.setColour(juce::Colour(0x90a5b4fc)); // Subtle clean boundary line
    if (xLow > bounds.getX() && xLow < bounds.getRight())
    {
        g.drawLine(xLow, bounds.getY(), xLow, bounds.getBottom(), 1.2f);
    }
    if (xHigh > bounds.getX() && xHigh < bounds.getRight())
    {
        g.drawLine(xHigh, bounds.getY(), xHigh, bounds.getBottom(), 1.2f);
    }
}

void EQCurveComponent::drawNodes(juce::Graphics& g)
{
    g.setFont(MontserratFont::getFont(10.5f, true));
    bool isGlobalBypassed = (cachedBypassParam != nullptr ? cachedBypassParam->load() > 0.5f : false);

    bool hasNonStereo = (hasMidBands || hasSideBands || hasLeftBands || hasRightBands);
    int soloBand = processor.getSoloBand();
    int focusBand = (draggingBand >= 0) ? draggingBand
                  : (wheelHighlightTimer > 0 ? wheelHighlightBand
                  : (soloBand >= 0 ? soloBand
                  : (hoveredBand >= 0 ? hoveredBand : selectedBand)));
    int focusPlacement = (focusBand >= 0 && focusBand < maxBands &&
                          focusBand < static_cast<int>(bandParams.size()) &&
                          bandParams[static_cast<size_t>(focusBand)].isUsed)
                       ? bandParams[static_cast<size_t>(focusBand)].stereoPlacement
                       : -1;

    for (int i = 0; i < maxBands; ++i)
    {
        if (i >= static_cast<int>(bandParams.size()))
            continue;

        const auto& bp = bandParams[static_cast<size_t>(i)];
        if (!bp.isUsed)
            continue;

        auto pos = getBandNodePos(i);
        auto col = getBandColour(i);
        bool isSelected = (std::find(selectedBands.begin(), selectedBands.end(), i) != selectedBands.end());
        bool isHovered = (i == hoveredBand);

        // When bypassed (globally or per-band), dim the nodes noticeably;
        // when focusing a specific channel in mixed routing, dim non-focused channel nodes subtly.
        bool isDimmed = isGlobalBypassed || bp.isBypassed;
        bool isChannelDimmed = (hasNonStereo && focusPlacement >= 0 &&
                                bp.stereoPlacement != focusPlacement &&
                                !isSelected && !isHovered);
        float alpha = isDimmed ? 0.35f : (isChannelDimmed ? 0.55f : 1.0f);

        // Pop-in scale animation and subtle hover radius expansion (Requirement 2)
        float scale = animatedBands[static_cast<size_t>(i)].isInitialized ? animatedBands[static_cast<size_t>(i)].nodeScale : 1.0f;
        float baseRadius = isSelected ? 8.6f : (isHovered ? 8.2f : 7.0f);
        float radius = baseRadius * scale;
        auto nodeRect = juce::Rectangle<float>(pos.x - radius, pos.y - radius, radius * 2.0f, radius * 2.0f);

        // Hover glowing halo micro-interaction (Requirement 2)
        if (isHovered && !isDimmed)
        {
            g.setColour(col.withAlpha(0.22f));
            g.fillEllipse(nodeRect.expanded(5.0f));
            g.setColour(col.withAlpha(0.55f));
            g.drawEllipse(nodeRect.expanded(2.8f), 1.2f);
        }

        if (isDimmed)
        {
            // Dimmed/Hollow node for Bypassed state (easy to distinguish Bypass and On!)
            g.setColour(juce::Colour(0xbb0c0f1e));
            g.fillEllipse(nodeRect);
            g.setColour(col.withAlpha(0.40f));
            g.drawEllipse(nodeRect, 1.2f);
        }
        else
        {
            // Solid active band handle dot
            g.setColour(col.withAlpha(alpha));
            g.fillEllipse(nodeRect);

            // Crisp white border
            g.setColour(juce::Colours::white.withAlpha(alpha));
            g.drawEllipse(nodeRect, 1.5f);
        }

        // Sleek selection ring (clean thin white circle)
        if (isSelected)
        {
            g.setColour(juce::Colour(0xffffffff).withAlpha(alpha));
            g.drawEllipse(nodeRect.expanded(3.0f), 1.2f);
        }
        else if (isHovered)
        {
            g.setColour(col.withAlpha(isDimmed ? 0.35f : 0.7f));
            g.drawEllipse(nodeRect.expanded(2.0f), 1.0f);
        }

        // Channel Routing small badge: M, S, L, R (hide if default ST for cleanliness)
        int placement = bandParams[static_cast<size_t>(i)].stereoPlacement;
        if (placement != StereoPlacement::Stereo)
        {
            juce::String badgeText = StereoPlacement::getBadgeLetter(placement);
            juce::Colour badgeCol = StereoPlacement::getPlacementColour(placement);

            if (badgeText.isNotEmpty())
            {
                float badgeW = 19.0f;
                float badgeH = 16.0f;
                float badgeX = pos.x - badgeW * 0.5f;
                float badgeY = pos.y - radius - badgeH - 4.5f;
                auto badgeRect = juce::Rectangle<float>(badgeX, badgeY, badgeW, badgeH);

                g.setColour(juce::Colour(0xee080b16).withAlpha(alpha * 0.95f));
                g.fillRoundedRectangle(badgeRect, 4.0f);
                g.setColour(badgeCol.withAlpha(alpha * 0.85f));
                g.drawRoundedRectangle(badgeRect, 4.0f, 1.1f);

                g.setFont(MontserratFont::getFont(11.0f, true));
                g.setColour(badgeCol.withAlpha(alpha));
                g.drawText(badgeText, badgeRect, juce::Justification::centred);
            }
        }
    }
}

void EQCurveComponent::drawPreviewCurve(juce::Graphics& g, juce::Rectangle<float> bounds)
{
    BandParameters bp;
    bp.enabled = true;
    bp.frequency = previewFreq;
    bp.gainDb = previewGain;
    bp.filterType = previewType;
    bp.q = 1.0f;

    g.saveState();
    g.reduceClipRegion(bounds.toNearestInt());

    juce::Path prevPath;
    bool started = false;
    for (int i = 0; i <= 120; ++i)
    {
        float normX = static_cast<float>(i) / 120.0f;
        float x = bounds.getX() + normX * bounds.getWidth();
        float freq = minFreq * std::pow(maxFreq / minFreq, normX);

        float mag = EQBandDSP::calculateAnalogMagnitude(freq, bp);
        float y = gainToYUnclamped(juce::Decibels::gainToDecibels(mag, -100.0f));

        if (!started) { prevPath.startNewSubPath(x, y); started = true; }
        else prevPath.lineTo(x, y);
    }

    // Subtle dashed preview curve (Auto-EQ Sketch)
    float dashPattern[2] = { 4.0f, 4.0f };
    juce::Path dashed;
    juce::PathStrokeType(1.2f).createDashedStroke(dashed, prevPath, dashPattern, 2);
    g.setColour(juce::Colour(0x555de5ff));
    g.strokePath(dashed, juce::PathStrokeType(1.2f));

    g.restoreState();
}

void EQCurveComponent::drawMarqueeSelection(juce::Graphics& g)
{
    g.setColour(juce::Colour(0x203b5fd9));
    g.fillRect(marqueeRect);
    g.setColour(juce::Colour(0x805de5ff));
    g.drawRect(marqueeRect, 1.0f);
}

void EQCurveComponent::drawLevelMeter(juce::Graphics& g, juce::Rectangle<float> bounds)
{
    if (bounds.getWidth() < 4.0f || bounds.getHeight() < 20.0f)
        return;

    // Meter area styling: dark trough with subtle border (physics updated at 60Hz in updateCurves())
    g.setColour(juce::Colour(0xff090c18));
    g.fillRoundedRectangle(bounds, 3.0f);
    g.setColour(juce::Colour(0xff18223c));
    g.drawRoundedRectangle(bounds, 3.0f, 1.0f);

    // Range: -70 dB up to +6 dB (0 dBFS = 1.0f)
    auto gainToMeterY = [&](float gain) -> float
    {
        if (gain <= 0.0001f) return bounds.getBottom() - 4.0f;
        float db = juce::Decibels::gainToDecibels(gain, -70.0f);
        float norm = (juce::jlimit(-70.0f, 6.0f, db) - (-70.0f)) / 76.0f;
        return bounds.getBottom() - 4.0f - norm * (bounds.getHeight() - 10.0f);
    };

    float zeroDbY = gainToMeterY(1.0f); // 0 dB line

    // Divide bounds into Left and Right channel bars
    float barW = (bounds.getWidth() - 5.0f) * 0.5f;
    auto barRectL = juce::Rectangle<float>(bounds.getX() + 2.0f, bounds.getY() + 3.0f, barW, bounds.getHeight() - 6.0f);
    auto barRectR = juce::Rectangle<float>(barRectL.getRight() + 1.0f, bounds.getY() + 3.0f, barW, bounds.getHeight() - 6.0f);

    auto drawChannel = [&](juce::Rectangle<float> bar, float level, float peak)
    {
        // Dark track background
        g.setColour(juce::Colour(0xff0e1322));
        g.fillRect(bar);

        float levelY = gainToMeterY(level);
        float fillTop = juce::jlimit(bar.getY(), bar.getBottom(), levelY);
        float fillH = bar.getBottom() - fillTop;

        if (fillH > 0.0f)
        {
            auto fillRect = juce::Rectangle<float>(bar.getX(), fillTop, bar.getWidth(), fillH);
            g.setGradientFill(cachedMeterGrad);
            g.fillRect(fillRect);
        }

        // Peak hold tick mark
        float peakY = gainToMeterY(peak);
        if (peakY >= bar.getY() && peakY <= bar.getBottom())
        {
            g.setColour(peak >= 1.0f ? juce::Colour(0xffff4444) : juce::Colour(0xffe2e8f0));
            g.fillRect(bar.getX(), peakY - 1.0f, bar.getWidth(), 1.5f);
        }

        // Top clip LED
        auto clipRect = juce::Rectangle<float>(bar.getX(), bar.getY(), bar.getWidth(), 3.0f);
        bool isClipping = (level >= 1.0f || peak >= 1.0f);
        g.setColour(isClipping ? juce::Colour(0xffff2222) : juce::Colour(0x30303850));
        g.fillRect(clipRect);
    };

    drawChannel(barRectL, smoothedMeterL, peakHoldL);
    drawChannel(barRectR, smoothedMeterR, peakHoldR);

    // Subtle 0 dB marker line across both channels
    g.setColour(juce::Colour(0x60ffffff));
    g.fillRect(bounds.getX() + 1.0f, zeroDbY, bounds.getWidth() - 2.0f, 1.0f);
}

void EQCurveComponent::drawHoverCard(juce::Graphics& g, int bandIndex, float cardX, float cardY, float animAlpha)
{
    const auto& p = bandParams[static_cast<size_t>(bandIndex)];
    auto nodePos = getBandNodePos(bandIndex);
    auto col = getBandColour(bandIndex);

    // 5-7% larger as requested (162 x 94 px)
    float cardW = 162.0f;
    float cardH = 94.0f;

    cardBounds = juce::Rectangle<float>(cardX, cardY, cardW, cardH);
    bool cardIsAbove = (cardBounds.getY() < nodePos.y);

    // Pointer arrow auto-anchored towards the band handle
    juce::Path arrowPath;
    float arrowX = juce::jlimit(cardBounds.getX() + 14.0f, cardBounds.getRight() - 14.0f, nodePos.x);
    if (cardIsAbove)
    {
        float tipY = nodePos.y - 7.0f; // Clean 7px gap above the node dot
        arrowPath.startNewSubPath(arrowX - 7.0f, cardBounds.getBottom());
        arrowPath.lineTo(arrowX, tipY);
        arrowPath.lineTo(arrowX + 7.0f, cardBounds.getBottom());
        arrowPath.closeSubPath();
    }
    else
    {
        float tipY = nodePos.y + 7.0f;
        arrowPath.startNewSubPath(arrowX - 7.0f, cardBounds.getY());
        arrowPath.lineTo(arrowX, tipY);
        arrowPath.lineTo(arrowX + 7.0f, cardBounds.getY());
        arrowPath.closeSubPath();
    }

    // When a band is disabled, the card remains visible but dimmed (Request 1)
    bool isBandEnabled = p.enabled;
    float cardAlpha = (isBandEnabled ? 1.0f : 0.58f) * animAlpha;

    // Background Shadow
    g.setColour(juce::Colour(0xa0000510).withAlpha(0.6f * cardAlpha));
    g.fillRoundedRectangle(cardBounds.translated(2.0f, 3.0f), 8.0f);

    // Chassis background — modern obsidian dark glass (alpha ~0.92, Requirement 2)
    g.setColour(juce::Colour(0xee0b1020).withAlpha(0.92f * cardAlpha));
    g.fillRoundedRectangle(cardBounds, 8.0f);
    if (!arrowPath.isEmpty())
        g.fillPath(arrowPath);

    juce::ColourGradient cardSheen(juce::Colour(0x18ffffff).withAlpha(0.18f * cardAlpha), cardBounds.getX(), cardBounds.getY(),
                                   juce::Colour(0x00000000), cardBounds.getX(), cardBounds.getY() + cardH * 0.5f, false);
    g.setGradientFill(cardSheen);
    g.fillRoundedRectangle(cardBounds, 8.0f);

    // Ultra-thin translucent white/silver border (~0.10 opacity, 0.8px stroke)
    g.setColour(juce::Colour(0x18ffffff).withAlpha(animAlpha));
    g.drawRoundedRectangle(cardBounds.reduced(0.5f), 8.0f, 0.8f);

    // Sleek accent bar at top edge in band color (Requirement 2)
    juce::Path cardAccent;
    cardAccent.addRoundedRectangle(cardBounds.getX() + 12.0f, cardBounds.getY() + 1.0f, cardBounds.getWidth() - 24.0f, 1.8f, 0.9f);
    g.setColour(col.withAlpha(0.85f * animAlpha));
    g.fillPath(cardAccent);

    auto r = cardBounds.reduced(9.5f, 7.5f);

    // Row 1: Power, Freq, Solo, Close
    auto row1 = r.removeFromTop(21.0f);

    cardPowerRect = row1.removeFromLeft(17.0f);
    {
        float pcx = cardPowerRect.getCentreX(), pcy = cardPowerRect.getCentreY();
        float pr = 5.2f;
        juce::Path pwr;
        pwr.addCentredArc(pcx, pcy, pr, pr, 0.0f, 0.6f, juce::MathConstants<float>::twoPi - 0.6f, true);
        pwr.startNewSubPath(pcx, pcy - pr - 1.5f);
        pwr.lineTo(pcx, pcy - 1.0f);

        // Power icon stands out with vivid color (cyan if enabled, bright red if bypassed so user easily clicks to turn back on!)
        bool isOff = p.isBypassed || !p.isUsed;
        auto pwrCol = isOff ? juce::Colour(0xffef4444) : juce::Colour(0xff5de5ff);
        g.setColour(pwrCol.withAlpha(cardAlpha));
        g.strokePath(pwr, juce::PathStrokeType(1.5f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    }

    row1.removeFromLeft(5.0f);

    cardCloseRect = row1.removeFromRight(17.0f);
    g.setColour(juce::Colour(0x20ffffff).withAlpha(0.20f * cardAlpha));
    g.fillRoundedRectangle(cardCloseRect, 3.0f);
    {
        float ccx = cardCloseRect.getCentreX(), ccy = cardCloseRect.getCentreY();
        float cs = 3.5f;
        juce::Path xp;
        xp.startNewSubPath(ccx - cs, ccy - cs);
        xp.lineTo(ccx + cs, ccy + cs);
        xp.startNewSubPath(ccx + cs, ccy - cs);
        xp.lineTo(ccx - cs, ccy + cs);
        g.setColour(juce::Colour(0xa0e0f0ff).withAlpha(0.75f * cardAlpha));
        g.strokePath(xp, juce::PathStrokeType(1.3f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    }

    row1.removeFromRight(4.0f);

    cardSoloRect = row1.removeFromRight(19.0f);
    int activeSolo = (soloingBand >= 0) ? soloingBand : processor.getSoloBand();
    bool isSoloActive = (activeSolo == bandIndex);
    if (isSoloActive)
    {
        g.setColour(juce::Colour(0xffef4444)); // Vibrant coral-red like FabFilter Pro-Q
        g.fillRoundedRectangle(cardSoloRect.expanded(1.5f), 4.0f);
    }
    else
    {
        g.setColour(juce::Colour(0x20ffffff).withAlpha(0.20f * cardAlpha));
        g.fillRoundedRectangle(cardSoloRect, 3.0f);
    }

    {
        float scx = cardSoloRect.getCentreX(), scy = cardSoloRect.getCentreY();
        float sr = 4.8f;
        juce::Path hp;
        hp.addCentredArc(scx, scy - 1.0f, sr, sr, 0.0f, -juce::MathConstants<float>::halfPi - 0.7f,
                         juce::MathConstants<float>::halfPi + 0.7f, true);
        g.setColour(isSoloActive ? juce::Colour(0xffffffff) : juce::Colour(0xff5de5ff).withAlpha(cardAlpha));
        g.strokePath(hp, juce::PathStrokeType(1.4f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        g.fillRect(scx - sr - 1.0f, scy - 2.0f, 2.0f, 4.0f);
        g.fillRect(scx + sr - 1.0f, scy - 2.0f, 2.0f, 4.0f);
    }

    // Channel Routing Badge anchored cleanly to fixed right edge of row1 (zero horizontal jitter!)
    if (p.stereoPlacement != StereoPlacement::Stereo)
    {
        juce::String bTxt = StereoPlacement::getBadgeLetter(p.stereoPlacement);
        juce::Colour bCol = StereoPlacement::getPlacementColour(p.stereoPlacement);
        if (bTxt.isNotEmpty())
        {
            row1.removeFromRight(3.0f);
            auto badgeSlot = row1.removeFromRight(16.0f);
            auto badgeR = badgeSlot.withSizeKeepingCentre(16.0f, 15.0f);
            g.setColour(bCol.withAlpha(0.25f * cardAlpha));
            g.fillRoundedRectangle(badgeR, 3.0f);
            g.setColour(bCol.withAlpha(0.85f * cardAlpha));
            g.drawRoundedRectangle(badgeR, 3.0f, 1.0f);
            g.setFont(MontserratFont::getFont(9.5f, true));
            g.setColour(bCol.withAlpha(cardAlpha));
            g.drawText(bTxt, badgeR, juce::Justification::centred);
            row1.removeFromRight(3.0f);
        }
    }

    cardFreqRect = row1;
    juce::String freqStr = (p.frequency >= 1000.0f) ? juce::String(p.frequency / 1000.0f, 2) + " kHz" : juce::String(p.frequency, 1) + " Hz";
    auto fontFreq = MontserratFont::getFont(13.2f, true);
    g.setFont(fontFreq);

    bool isFreqActive = (tooltipHoveredParam == 1 || activeTooltipDrag == TooltipDragParam::Frequency);
    auto freqCol = isFreqActive ? juce::Colour(0xffffffff) : juce::Colour(0xffe8f4ff);
    g.setColour(freqCol.withAlpha(cardAlpha));
    g.drawText(freqStr, row1, juce::Justification::centredLeft);

    // Row 2: Note
    auto note = frequencyToNote(p.frequency);
    auto row2 = r.removeFromTop(18.0f);
    g.setFont(MontserratFont::getFont(12.0f, false));
    g.setColour(juce::Colour(0xb0c8e0ff).withAlpha(cardAlpha));
    g.drawText(note.getFormatted(), row2, juce::Justification::centred);

    // Row 3: Gain (Active for Bell, Shelving, Flat Tilt, Low Cut, High Cut)
    auto row3 = r.removeFromTop(19.0f);
    cardGainRect = row3.expanded(0.0f, 3.0f);
    bool hasGain = FilterType::hasGain(p.filterType);
    bool isGainActive = (tooltipHoveredParam == 2 || activeTooltipDrag == TooltipDragParam::Gain);

    juce::String gainStr;
    if (isSoloActive)
    {
        float sg = processor.getSoloGainDb();
        if (std::abs(sg) < 0.05f) sg = 0.0f;
        gainStr = juce::String("Solo: ") + (sg >= 0.0f ? "+" : "") + juce::String(sg, 1) + " dB";
        g.setColour(juce::Colour(0xff38bdf8));
    }
    else if (hasGain)
    {
        float dispGain = (std::abs(p.gainDb) < 0.005f) ? 0.0f : p.gainDb;
        gainStr = (dispGain >= 0.0f ? "+" : "") + juce::String(dispGain, 2) + " dB";
        if (isGainActive)
        {
            g.setColour(juce::Colour(0xffffffff).withAlpha(cardAlpha));
        }
        else if (std::abs(dispGain) < 0.05f)
        {
            g.setColour(juce::Colour(0xffe2e8f4).withAlpha(cardAlpha));
        }
        else
        {
            // Crisp, high-contrast typography synchronized with current band color (bright pastel-white / radiant gold)
            auto brightGainCol = col.interpolatedWith(juce::Colour(0xfffffbeb), 0.55f);
            g.setColour(brightGainCol.withAlpha(cardAlpha));
        }
    }
    else
    {
        if (p.filterType == FilterType::BandPass)
            gainStr = "Band Pass (Locked)";
        else if (p.filterType == FilterType::AllPass)
            gainStr = "All Pass (0 dB)";
        else if (p.filterType == FilterType::Notch)
            gainStr = juce::String(juce::CharPointer_UTF8("Notch (-\xe2\x88\x9e dB)"));
        else
            gainStr = FilterSlope::getNames()[p.slope];
        g.setColour(juce::Colour(0x90c8d8ff).withAlpha(cardAlpha));
    }
    g.setFont(MontserratFont::getFont(12.5f, hasGain || isGainActive));
    g.drawText(gainStr, row3, juce::Justification::centred);

    // Row 4: Shape icon, Q, Ctrl (Sleek, compact & modern like Pro-Q 4)
    auto row4 = r.removeFromTop(19.0f);

    float btnW = 15.0f;
    float btnH = 14.0f;
    float btnY = row4.getY() + (row4.getHeight() - btnH) * 0.5f;
    cardShapeRect = juce::Rectangle<float>(row4.getX(), btnY, btnW, btnH);
    row4.removeFromLeft(btnW + 6.0f);

    // Interactive shape button background: dark translucent glass with soft accent border
    g.setColour(juce::Colour(0x20ffffff).withAlpha(0.20f * cardAlpha));
    g.fillRoundedRectangle(cardShapeRect, 2.5f);
    g.setColour(col.withAlpha(0.45f * cardAlpha));
    g.drawRoundedRectangle(cardShapeRect, 2.5f, 0.9f);

    // Draw vector icon for current shape (neatly fitted within 9x7.5 px)
    {
        auto iconArea = cardShapeRect.reduced(2.5f, 2.5f);
        float sx = iconArea.getX();
        float sy = iconArea.getY();
        float sw = iconArea.getWidth();
        float sh = iconArea.getHeight();
        float scx = iconArea.getCentreX();
        float scy = iconArea.getCentreY();

        juce::Path sp;
        g.setColour(juce::Colour(0xff5de5ff).withAlpha(cardAlpha));

        switch (p.filterType)
        {
            case FilterType::Bell:
                sp.startNewSubPath(sx, sy + sh);
                sp.quadraticTo(scx, sy + 0.5f, sx + sw, sy + sh);
                break;
            case FilterType::LowCut:
                sp.startNewSubPath(sx, sy + sh);
                sp.quadraticTo(scx - 0.5f, sy + 1.2f, sx + sw, sy + 1.2f);
                break;
            case FilterType::HighCut:
                sp.startNewSubPath(sx, sy + 1.2f);
                sp.quadraticTo(scx + 0.5f, sy + 1.2f, sx + sw, sy + sh);
                break;
            case FilterType::LowShelf:
                sp.startNewSubPath(sx, sy + sh - 0.5f);
                sp.cubicTo(scx - 1.0f, sy + sh - 0.5f, scx + 1.0f, sy + 1.2f, sx + sw, sy + 1.2f);
                break;
            case FilterType::HighShelf:
                sp.startNewSubPath(sx, sy + 1.2f);
                sp.cubicTo(scx - 1.0f, sy + 1.2f, scx + 1.0f, sy + sh - 0.5f, sx + sw, sy + sh - 0.5f);
                break;
            case FilterType::Notch:
                sp.startNewSubPath(sx, sy + 1.0f);
                sp.lineTo(scx, sy + sh);
                sp.lineTo(sx + sw, sy + 1.0f);
                break;
            case FilterType::BandPass:
                sp.startNewSubPath(sx, sy + sh);
                sp.lineTo(scx, sy + 0.5f);
                sp.lineTo(sx + sw, sy + sh);
                break;
            case FilterType::TiltShelf:
                sp.startNewSubPath(sx, sy + sh - 0.5f);
                sp.cubicTo(scx - 1.0f, sy + sh - 0.5f, scx + 1.0f, sy + 1.0f, sx + sw, sy + 1.0f);
                break;
            case FilterType::FlatTilt:
                sp.startNewSubPath(sx, sy + sh - 0.5f);
                sp.lineTo(sx + sw, sy + 1.0f);
                break;
            case FilterType::AllPass:
                sp.addEllipse(scx - 2.5f, scy - 2.5f, 5.0f, 5.0f);
                break;
            default:
                sp.startNewSubPath(sx, sy + sh);
                sp.quadraticTo(scx, sy + 0.5f, sx + sw, sy + sh);
                break;
        }
        g.strokePath(sp, juce::PathStrokeType(1.2f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    }

    auto chevRect = row4.removeFromRight(12.0f);
    cardChevronRect = chevRect.expanded(3.0f);
    {
        float vx = chevRect.getCentreX(), vy = chevRect.getCentreY();
        juce::Path ch;
        ch.startNewSubPath(vx - 2.5f, vy - 1.0f);
        ch.lineTo(vx, vy + 1.5f);
        ch.lineTo(vx + 2.5f, vy - 1.0f);
        g.setColour(juce::Colour(0x90a0c0ff).withAlpha(animAlpha));
        g.strokePath(ch, juce::PathStrokeType(1.2f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    }

    auto ctrlRect = row4.removeFromRight(24.0f);
    cardCtrlRect = ctrlRect.expanded(2.0f);
    g.setFont(MontserratFont::getFont(9.5f, false));
    g.setColour(juce::Colour(0xb0d0e8ff).withAlpha(animAlpha)); // Brightened to match Q text contrast (Requirement 3)
    g.drawText("Ctrl", ctrlRect, juce::Justification::centred);

    cardQRect = row4;
    bool isCut = (p.filterType == FilterType::LowCut || p.filterType == FilterType::HighCut);
    juce::String qStr = isCut ? FilterSlope::getNames()[p.slope] : ("Q: " + juce::String(p.q, 3));
    bool isQActive = (tooltipHoveredParam == 3 || activeTooltipDrag == TooltipDragParam::Q);
    g.setFont(MontserratFont::getFont(11.0f, isQActive));
    auto qCol = isQActive ? juce::Colour(0xffffffff) : juce::Colour(0xb0d0e8ff);
    g.setColour(qCol.withAlpha(cardAlpha));
    g.drawText(qStr, row4, juce::Justification::centredLeft);
}

bool EQCurveComponent::handleCardClick(juce::Point<float> pos)
{
    if (cardAnimationAlpha < 0.25f || cardBounds.isEmpty() || !cardBounds.contains(pos))
        return false;

    int targetBand = (hoveredBand != -1) ? hoveredBand : selectedBand;
    if (targetBand < 0 || targetBand >= maxBands || !bandParams[static_cast<size_t>(targetBand)].isUsed)
        return false;

    juce::String prefix = "band" + juce::String(targetBand + 1) + "_";

    // 1. Solo button (Headphone icon) - Press and hold to audition band
    if (cardSoloRect.expanded(3.0f).contains(pos))
    {
        soloingBand = targetBand;
        isHoldingSolo = true;
        soloDragStartPos = pos;
        soloStartFreq = bandParams[static_cast<size_t>(targetBand)].frequency;
        soloListeningGain = 0.0f;
        processor.setSolo(soloingBand, 0.0f);
        curvesNeedRebuild = true;
        repaint();
        return true;
    }

    // 2. Close / Delete band: Delete ALL selected bands (or targetBand)
    if (cardCloseRect.expanded(3.0f).contains(pos))
    {
        std::vector<int> bandsToDelete = selectedBands;
        if (bandsToDelete.empty() || std::find(bandsToDelete.begin(), bandsToDelete.end(), targetBand) == bandsToDelete.end())
            bandsToDelete.push_back(targetBand);

        for (int b : bandsToDelete)
        {
            if (b >= 0 && b < maxBands)
            {
                processor.removeBand(b);
            }
        }
        selectedBands.clear();
        int nextBand = processor.findAnotherUsedBand(targetBand);
        setSelectedBand(nextBand);
        hoveredBand = -1;
        curvesNeedRebuild = true;
        repaint();
        return true;
    }

    // 3. Power / Bypass band
    if (cardPowerRect.expanded(3.0f).contains(pos))
    {
        auto* byParam = apvts.getParameter(prefix + "bypassed");
        auto* enParam = apvts.getParameter(prefix + "enabled");
        auto* usedParam = apvts.getParameter(prefix + "used");
        if (usedParam != nullptr) usedParam->setValueNotifyingHost(1.0f);

        bool curBypassed = (byParam != nullptr && byParam->getValue() > 0.5f);
        bool newBypassed = !curBypassed;
        if (byParam != nullptr) byParam->setValueNotifyingHost(newBypassed ? 1.0f : 0.0f);
        if (enParam != nullptr) enParam->setValueNotifyingHost(newBypassed ? 0.0f : 1.0f);

        curvesNeedRebuild = true;
        processor.triggerLinearPhaseUpdate();
        processor.pushUndoSnapshot();
        processor.triggerAutoGainRematch();
        repaint();
        return true;
    }

    // 4. Shape Selection Menu (Click shape icon button on left)
    if (cardShapeRect.expanded(3.0f).contains(pos))
    {
        showShapeMenu(targetBand);
        return true;
    }

    // 5. Band Options Menu (Click dropdown chevron or Ctrl text on right, as in Image 2)
    if (cardChevronRect.expanded(3.0f).contains(pos) || cardCtrlRect.expanded(3.0f).contains(pos))
    {
        showBandOptionsMenu(targetBand);
        return true;
    }

    // 6. Interactive Vertical Mouse Drag on Freq, Gain, Q
    if (cardFreqRect.contains(pos))
    {
        activeTooltipDrag = TooltipDragParam::Frequency;
        tooltipDragBand = targetBand;
        tooltipDragStartPos = pos;
        tooltipDragStartFreq = bandParams[static_cast<size_t>(targetBand)].frequency;
        beginDragGestures({ targetBand });
        processor.setActivelyEditing(true);
        repaint();
        return true;
    }
    if (cardGainRect.contains(pos))
    {
        activeTooltipDrag = TooltipDragParam::Gain;
        tooltipDragBand = targetBand;
        tooltipDragStartPos = pos;
        tooltipDragStartGain = bandParams[static_cast<size_t>(targetBand)].gainDb;
        beginDragGestures({ targetBand });
        processor.setActivelyEditing(true);
        repaint();
        return true;
    }
    if (cardQRect.contains(pos))
    {
        int type = bandParams[static_cast<size_t>(targetBand)].filterType;
        bool isCut = (type == FilterType::LowCut || type == FilterType::HighCut);
        if (isCut)
        {
            showSlopeMenu(targetBand);
            return true;
        }

        activeTooltipDrag = TooltipDragParam::Q;
        tooltipDragBand = targetBand;
        tooltipDragStartPos = pos;
        tooltipDragStartQ = bandParams[static_cast<size_t>(targetBand)].q;
        beginDragGestures({ targetBand });
        processor.setActivelyEditing(true);
        repaint();
        return true;
    }

    return true;
}

void EQCurveComponent::showShapeMenu(int bandIndex)
{
    if (bandIndex < 0 || bandIndex >= maxBands || !bandParams[static_cast<size_t>(bandIndex)].isUsed)
        return;

    juce::PopupMenu m;
    auto types = FilterType::getNames();
    int currentType = bandParams[static_cast<size_t>(bandIndex)].filterType;

    for (int i = 0; i < types.size(); ++i)
    {
        m.addItem(i + 1, types[i], true, i == currentType);
    }

    juce::String prefix = "band" + juce::String(bandIndex + 1) + "_";
    m.setLookAndFeel(&getLookAndFeel());
    auto targetArea = localAreaToGlobal(cardShapeRect.toNearestInt());
    juce::Component::SafePointer<EQCurveComponent> safeThis(this);
    m.showMenuAsync(juce::PopupMenu::Options().withTargetComponent(this).withParentComponent(getTopLevelComponent()).withTargetScreenArea(targetArea),
        [safeThis, bandIndex, prefix](int result)
        {
            if (safeThis == nullptr) return;
            if (result >= 1 && result <= FilterType::NumTypes)
            {
                int newType = result - 1;
                if (auto* p = safeThis->apvts.getParameter(prefix + "type"))
                {
                    p->setValueNotifyingHost(p->getNormalisableRange().convertTo0to1(static_cast<float>(newType)));
                    if (!FilterType::hasGain(newType))
                    {
                        if (auto* gp = safeThis->apvts.getParameter(prefix + "gain"))
                            gp->setValueNotifyingHost(gp->getNormalisableRange().convertTo0to1(0.0f));
                    }
                    safeThis->curvesNeedRebuild = true;
                    safeThis->processor.triggerLinearPhaseUpdate();
                    safeThis->processor.pushUndoSnapshot();
                    safeThis->processor.triggerAutoGainRematch();
                    safeThis->repaint();
                }
            }
        });
}

void EQCurveComponent::showSlopeMenu(int bandIndex)
{
    if (bandIndex < 0 || bandIndex >= maxBands || !bandParams[static_cast<size_t>(bandIndex)].isUsed)
        return;

    juce::PopupMenu m;
    auto slopes = FilterSlope::getNames();
    int currentSlope = bandParams[static_cast<size_t>(bandIndex)].slope;

    for (int i = 0; i < slopes.size(); ++i)
    {
        m.addItem(i + 1, slopes[i], true, i == currentSlope);
    }

    juce::String prefix = "band" + juce::String(bandIndex + 1) + "_";
    m.setLookAndFeel(&getLookAndFeel());
    auto targetArea = localAreaToGlobal(cardQRect.toNearestInt());
    juce::Component::SafePointer<EQCurveComponent> safeThis(this);
    m.showMenuAsync(juce::PopupMenu::Options().withTargetComponent(this).withParentComponent(getTopLevelComponent()).withTargetScreenArea(targetArea),
        [safeThis, bandIndex, prefix](int result)
        {
            if (safeThis == nullptr) return;
            if (result >= 1 && result <= FilterSlope::NumSlopes)
            {
                int newSlope = result - 1;
                if (auto* p = safeThis->apvts.getParameter(prefix + "slope"))
                {
                    p->setValueNotifyingHost(p->getNormalisableRange().convertTo0to1(static_cast<float>(newSlope)));
                    safeThis->curvesNeedRebuild = true;
                    safeThis->processor.triggerLinearPhaseUpdate();
                    safeThis->processor.pushUndoSnapshot();
                    safeThis->processor.triggerAutoGainRematch();
                    safeThis->repaint();
                }
            }
        });
}

void EQCurveComponent::showBandOptionsMenu(int bandIndex)
{
    if (bandIndex < 0 || bandIndex >= maxBands || !bandParams[static_cast<size_t>(bandIndex)].isUsed)
        return;

    const auto& b = bandParams[static_cast<size_t>(bandIndex)];
    juce::String prefix = "band" + juce::String(bandIndex + 1) + "_";

    juce::PopupMenu menu;

    // 1. Disable / Enable
    bool isBypassed = b.isBypassed;
    menu.addItem(1, isBypassed ? "Enable Band" : "Bypass Band");

    // 2. Invert Gain
    bool hasGain = FilterType::hasGain(b.filterType);
    menu.addItem(2, "Invert Gain", hasGain);

    menu.addSeparator();

    // 3. Shape Submenu (all 10 shapes)
    juce::PopupMenu shapeMenu;
    shapeMenu.setLookAndFeel(&getLookAndFeel());
    auto types = FilterType::getNames();
    for (int i = 0; i < types.size(); ++i)
        shapeMenu.addItem(100 + i, types[i], true, i == b.filterType);
    menu.addSubMenu("Shape", shapeMenu);

    // 4. Slope Submenu
    juce::PopupMenu slopeMenu;
    slopeMenu.setLookAndFeel(&getLookAndFeel());
    auto slopes = FilterSlope::getNames();
    for (int i = 0; i < slopes.size(); ++i)
        slopeMenu.addItem(200 + i, slopes[i], true, i == b.slope);
    menu.addSubMenu("Slope", slopeMenu);

    // 4b. Stereo Placement Submenu
    juce::PopupMenu placementMenu;
    placementMenu.setLookAndFeel(&getLookAndFeel());
    placementMenu.addItem(300, "Stereo", true, b.stereoPlacement == StereoPlacement::Stereo);
    placementMenu.addItem(301, "Mid",    true, b.stereoPlacement == StereoPlacement::Mid);
    placementMenu.addItem(302, "Side",   true, b.stereoPlacement == StereoPlacement::Side);
    placementMenu.addItem(303, "Left",   true, b.stereoPlacement == StereoPlacement::Left);
    placementMenu.addItem(304, "Right",  true, b.stereoPlacement == StereoPlacement::Right);
    menu.addSubMenu("Stereo Placement", placementMenu);

    menu.addSeparator();

    // 5. Delete
    menu.addItem(3, "Delete");

    menu.setLookAndFeel(&getLookAndFeel());
    auto targetArea = localAreaToGlobal(cardCtrlRect.toNearestInt());
    juce::Component::SafePointer<EQCurveComponent> safeThis(this);
    menu.showMenuAsync(juce::PopupMenu::Options().withTargetComponent(this).withParentComponent(getTopLevelComponent()).withTargetScreenArea(targetArea),
        [safeThis, bandIndex, prefix, b](int result)
        {
            if (safeThis == nullptr) return;
            if (result == 1) // Bypass / Enable
            {
                auto* byParam = safeThis->apvts.getParameter(prefix + "bypassed");
                auto* enParam = safeThis->apvts.getParameter(prefix + "enabled");
                auto* usedParam = safeThis->apvts.getParameter(prefix + "used");
                if (usedParam != nullptr) usedParam->setValueNotifyingHost(1.0f);

                bool curBypassed = (byParam != nullptr && byParam->getValue() > 0.5f);
                bool newBypassed = !curBypassed;
                if (byParam != nullptr) byParam->setValueNotifyingHost(newBypassed ? 1.0f : 0.0f);
                if (enParam != nullptr) enParam->setValueNotifyingHost(newBypassed ? 0.0f : 1.0f);
                safeThis->processor.triggerLinearPhaseUpdate();
                safeThis->processor.pushUndoSnapshot();
                safeThis->processor.triggerAutoGainRematch();
                safeThis->curvesNeedRebuild = true;
            }
            else if (result == 2) // Invert Gain
            {
                if (auto* p = safeThis->apvts.getParameter(prefix + "gain"))
                {
                    float currentGain = b.gainDb;
                    float invertedGain = -currentGain;
                    p->setValueNotifyingHost(p->getNormalisableRange().convertTo0to1(invertedGain));
                    safeThis->processor.triggerLinearPhaseUpdate();
                    safeThis->processor.pushUndoSnapshot();
                    safeThis->processor.triggerAutoGainRematch();
                    safeThis->curvesNeedRebuild = true;
                }
            }
            else if (result == 3) // Delete
            {
                std::vector<int> toDel = safeThis->selectedBands;
                if (toDel.empty() || std::find(toDel.begin(), toDel.end(), bandIndex) == toDel.end())
                    toDel.push_back(bandIndex);

                for (int idx : toDel)
                {
                    if (idx >= 0 && idx < maxBands)
                    {
                        safeThis->processor.removeBand(idx);
                    }
                }
                safeThis->selectedBands.clear();
                int nextBand = safeThis->processor.findAnotherUsedBand(bandIndex);
                safeThis->setSelectedBand(nextBand);
                safeThis->hoveredBand = -1;
                safeThis->curvesNeedRebuild = true;
            }
            else if (result >= 100 && result < 150) // Shape
            {
                int newType = result - 100;
                if (auto* p = safeThis->apvts.getParameter(prefix + "type"))
                {
                    p->setValueNotifyingHost(p->getNormalisableRange().convertTo0to1(static_cast<float>(newType)));
                    if (!FilterType::hasGain(newType))
                    {
                        if (auto* gp = safeThis->apvts.getParameter(prefix + "gain"))
                            gp->setValueNotifyingHost(gp->getNormalisableRange().convertTo0to1(0.0f));
                    }
                    safeThis->processor.triggerLinearPhaseUpdate();
                    safeThis->processor.pushUndoSnapshot();
                    safeThis->processor.triggerAutoGainRematch();
                    safeThis->curvesNeedRebuild = true;
                }
            }
            else if (result >= 200 && result < 250) // Slope
            {
                int newSlope = result - 200;
                if (auto* p = safeThis->apvts.getParameter(prefix + "slope"))
                {
                    p->setValueNotifyingHost(p->getNormalisableRange().convertTo0to1(static_cast<float>(newSlope)));
                    safeThis->processor.triggerLinearPhaseUpdate();
                    safeThis->processor.pushUndoSnapshot();
                    safeThis->processor.triggerAutoGainRematch();
                    safeThis->curvesNeedRebuild = true;
                }
            }
            else if (result >= 300 && result <= 304) // Stereo Placement
            {
                int placement = result - 300;
                if (auto* p = safeThis->apvts.getParameter(prefix + "stereo"))
                {
                    p->setValueNotifyingHost(p->getNormalisableRange().convertTo0to1(static_cast<float>(placement)));
                    safeThis->processor.triggerLinearPhaseUpdate();
                    safeThis->processor.triggerAutoGainRematch();
                    safeThis->processor.pushUndoSnapshot();
                    safeThis->curvesNeedRebuild = true;
                }
            }
            safeThis->repaint();
        });
}

void EQCurveComponent::startInlineEditing(int band, ParamToEdit param, juce::Rectangle<float> area)
{
    if (band < 0 || band >= maxBands || !bandParams[static_cast<size_t>(band)].isUsed)
        return;

    const auto& b = bandParams[static_cast<size_t>(band)];
    juce::String initText;
    if (param == ParamToEdit::Frequency)
    {
        initText = (b.frequency >= 1000.0f) ? juce::String(b.frequency / 1000.0f, 2) + "k" : juce::String(b.frequency, 1);
    }
    else if (param == ParamToEdit::Gain)
    {
        if (!FilterType::hasGain(b.filterType))
            return;
        initText = juce::String(b.gainDb, 2);
    }
    else if (param == ParamToEdit::Q)
    {
        initText = juce::String(b.q, 3);
    }

    editingBand = band;
    currentEditingParam = param;

    juce::Rectangle<int> editBounds;
    if (cardBounds.isEmpty() || area.isEmpty())
    {
        // Fallback right above the band node when double-clicked before Hover Card appeared
        auto nodePos = getBandNodePos(band);
        editBounds = juce::Rectangle<int>(juce::roundToInt(nodePos.x - 42.0f),
                                          juce::roundToInt(nodePos.y - 38.0f),
                                          84, 22).constrainedWithin(plotBounds.toNearestInt());
    }
    else
    {
        editBounds = area.toNearestInt().expanded(4, 2).constrainedWithin(cardBounds.toNearestInt());
    }

    inlineEditor.setBounds(editBounds);
    inlineEditor.setText(initText, false);
    inlineEditor.setVisible(true);
    inlineEditor.toFront(true);
    inlineEditor.grabKeyboardFocus();
    inlineEditor.selectAll();
}

void EQCurveComponent::applyInlineEditing()
{
    if (!inlineEditor.isVisible() || editingBand < 0 || editingBand >= maxBands)
        return;

    inlineEditor.setVisible(false);
    auto text = inlineEditor.getText().trim();
    juce::String prefix = "band" + juce::String(editingBand + 1) + "_";

    if (currentEditingParam == ParamToEdit::Frequency)
    {
        double fallbackFreq = (editingBand >= 0 && editingBand < maxBands) ? bandParams[static_cast<size_t>(editingBand)].frequency : 1000.0;
        double freqVal = parseNoteOrFrequency(text, fallbackFreq);
        if (auto* p = apvts.getParameter(prefix + "freq"))
            p->setValueNotifyingHost(p->getNormalisableRange().convertTo0to1(static_cast<float>(freqVal)));
    }
    else if (currentEditingParam == ParamToEdit::Gain)
    {
        auto t = text.toLowerCase();
        if (t.endsWith("db")) t = t.dropLastCharacters(2).trim();
        double gainVal = juce::jlimit(-30.0, 30.0, t.getDoubleValue());
        checkAutoExpandRange(static_cast<float>(gainVal));
        if (auto* p = apvts.getParameter(prefix + "gain"))
            p->setValueNotifyingHost(p->getNormalisableRange().convertTo0to1(static_cast<float>(gainVal)));
    }
    else if (currentEditingParam == ParamToEdit::Q)
    {
        double qVal = juce::jlimit(0.05, 30.0, text.getDoubleValue());
        if (auto* p = apvts.getParameter(prefix + "q"))
            p->setValueNotifyingHost(p->getNormalisableRange().convertTo0to1(static_cast<float>(qVal)));
    }

    currentEditingParam = ParamToEdit::None;
    editingBand = -1;
    curvesNeedRebuild = true;
    processor.triggerLinearPhaseUpdate();
    processor.triggerAutoGainRematch();
    processor.pushUndoSnapshot();
    repaint();
}

void EQCurveComponent::showNodeContextMenu(int bandIndex)
{
    if (bandIndex < 0 || bandIndex >= maxBands || !bandParams[static_cast<size_t>(bandIndex)].isUsed)
        return;

    juce::PopupMenu menu;
    juce::String prefix = "band" + juce::String(bandIndex + 1) + "_";

    // Shape submenu
    juce::PopupMenu shapeMenu;
    shapeMenu.setLookAndFeel(&getLookAndFeel());
    auto types = FilterType::getNames();
    int currentType = bandParams[static_cast<size_t>(bandIndex)].filterType;
    for (int i = 0; i < types.size(); ++i)
        shapeMenu.addItem(100 + i, types[i], true, i == currentType);
    menu.addSubMenu("Shape", shapeMenu);

    // Slope submenu
    juce::PopupMenu slopeMenu;
    slopeMenu.setLookAndFeel(&getLookAndFeel());
    auto slopes = FilterSlope::getNames();
    int currentSlope = bandParams[static_cast<size_t>(bandIndex)].slope;
    for (int i = 0; i < slopes.size(); ++i)
        slopeMenu.addItem(200 + i, slopes[i], true, i == currentSlope);
    menu.addSubMenu("Slope", slopeMenu);

    // Stereo Placement submenu
    juce::PopupMenu placementMenu;
    placementMenu.setLookAndFeel(&getLookAndFeel());
    int currentPlacement = static_cast<int>(bandParams[static_cast<size_t>(bandIndex)].stereoPlacement);
    placementMenu.addItem(300, "Stereo", true, currentPlacement == StereoPlacement::Stereo);
    placementMenu.addItem(301, "Mid",    true, currentPlacement == StereoPlacement::Mid);
    placementMenu.addItem(302, "Side",   true, currentPlacement == StereoPlacement::Side);
    placementMenu.addItem(303, "Left",   true, currentPlacement == StereoPlacement::Left);
    placementMenu.addItem(304, "Right",  true, currentPlacement == StereoPlacement::Right);
    menu.addSubMenu("Stereo Placement", placementMenu);

    menu.addSeparator();

    bool isBypassed = bandParams[static_cast<size_t>(bandIndex)].isBypassed;
    menu.addItem(1, isBypassed ? "Enable Band" : "Bypass Band");
    menu.addItem(3, "Delete Band");

    menu.setLookAndFeel(&getLookAndFeel());
    auto nodePos = getBandNodePos(bandIndex);
    auto targetArea = localAreaToGlobal(juce::Rectangle<int>(static_cast<int>(nodePos.x) - 4, static_cast<int>(nodePos.y) - 4, 8, 8));
    juce::Component::SafePointer<EQCurveComponent> safeThis(this);
    menu.showMenuAsync(juce::PopupMenu::Options().withTargetComponent(this).withParentComponent(getTopLevelComponent()).withTargetScreenArea(targetArea),
        [safeThis, bandIndex, prefix](int result)
        {
            if (safeThis == nullptr) return;
            if (result == 1) // Bypass / Enable
            {
                auto* byParam = safeThis->apvts.getParameter(prefix + "bypassed");
                auto* enParam = safeThis->apvts.getParameter(prefix + "enabled");
                auto* usedParam = safeThis->apvts.getParameter(prefix + "used");
                if (usedParam != nullptr) usedParam->setValueNotifyingHost(1.0f);

                bool curBypassed = (byParam != nullptr && byParam->getValue() > 0.5f);
                bool newBypassed = !curBypassed;
                if (byParam != nullptr) byParam->setValueNotifyingHost(newBypassed ? 1.0f : 0.0f);
                if (enParam != nullptr) enParam->setValueNotifyingHost(newBypassed ? 0.0f : 1.0f);
                safeThis->processor.triggerLinearPhaseUpdate();
                safeThis->processor.pushUndoSnapshot();
                safeThis->processor.triggerAutoGainRematch();
                safeThis->curvesNeedRebuild = true;
            }
            else if (result == 3) // Delete
            {
                std::vector<int> bandsToDelete = safeThis->selectedBands;
                if (bandsToDelete.empty() || std::find(bandsToDelete.begin(), bandsToDelete.end(), bandIndex) == bandsToDelete.end())
                    bandsToDelete.push_back(bandIndex);

                for (int b : bandsToDelete)
                {
                    if (b >= 0 && b < maxBands)
                    {
                        safeThis->processor.removeBand(b);
                    }
                }
                safeThis->selectedBands.clear();
                int nextBand = safeThis->processor.findAnotherUsedBand(bandIndex);
                safeThis->setSelectedBand(nextBand);
                safeThis->curvesNeedRebuild = true;
            }
            else if (result >= 100 && result < 150) // Shape
            {
                int newType = result - 100;
                if (auto* p = safeThis->apvts.getParameter(prefix + "type"))
                {
                    p->setValueNotifyingHost(p->getNormalisableRange().convertTo0to1(static_cast<float>(newType)));
                    if (!FilterType::hasGain(newType))
                    {
                        if (auto* gp = safeThis->apvts.getParameter(prefix + "gain"))
                            gp->setValueNotifyingHost(gp->getNormalisableRange().convertTo0to1(0.0f));
                    }
                    safeThis->processor.triggerLinearPhaseUpdate();
                    safeThis->processor.pushUndoSnapshot();
                    safeThis->processor.triggerAutoGainRematch();
                    safeThis->curvesNeedRebuild = true;
                }
            }
            else if (result >= 200 && result < 250) // Slope
            {
                if (auto* p = safeThis->apvts.getParameter(prefix + "slope"))
                {
                    p->setValueNotifyingHost(p->getNormalisableRange().convertTo0to1(static_cast<float>(result - 200)));
                    safeThis->processor.triggerLinearPhaseUpdate();
                    safeThis->processor.pushUndoSnapshot();
                    safeThis->processor.triggerAutoGainRematch();
                    safeThis->curvesNeedRebuild = true;
                }
            }
            else if (result >= 300 && result <= 304) // Stereo Placement
            {
                int placement = result - 300;
                if (auto* p = safeThis->apvts.getParameter(prefix + "stereo"))
                {
                    p->setValueNotifyingHost(p->getNormalisableRange().convertTo0to1(static_cast<float>(placement)));
                    safeThis->processor.triggerLinearPhaseUpdate();
                    safeThis->processor.triggerAutoGainRematch();
                    safeThis->processor.pushUndoSnapshot();
                    safeThis->curvesNeedRebuild = true;
                }
            }
            safeThis->repaint();
        });
}

void EQCurveComponent::showRangeMenu()
{
    juce::PopupMenu m;
    m.setLookAndFeel(&getLookAndFeel());

    m.addItem(1, "3 dB", true, std::abs(currentDbRange - 3.0f) < 0.5f);
    m.addItem(2, "6 dB", true, std::abs(currentDbRange - 6.0f) < 0.5f);
    m.addItem(3, "12 dB", true, std::abs(currentDbRange - 12.0f) < 0.5f);
    m.addItem(4, "30 dB", true, std::abs(currentDbRange - 30.0f) < 0.5f);

    auto targetArea = localAreaToGlobal(rangeBadgeRect.toNearestInt());
    juce::Component::SafePointer<EQCurveComponent> safeThis(this);
    m.showMenuAsync(juce::PopupMenu::Options().withTargetComponent(this).withParentComponent(getTopLevelComponent()).withTargetScreenArea(targetArea),
        [safeThis](int result)
        {
            if (safeThis == nullptr) return;
            float r = safeThis->currentDbRange;
            if (result == 1)      r = 3.0f;
            else if (result == 2) r = 6.0f;
            else if (result == 3) r = 12.0f;
            else if (result == 4) r = 30.0f;

            if (result >= 1 && result <= 4)
            {
                safeThis->setDbRange(r);
                if (auto* p = safeThis->apvts.getParameter("display_range"))
                    p->setValueNotifyingHost(p->getNormalisableRange().convertTo0to1(static_cast<float>(result - 1)));
                safeThis->curvesNeedRebuild = true;
                safeThis->repaint();
            }
        });
}

void EQCurveComponent::mouseDown(const juce::MouseEvent& e)
{
    grabKeyboardFocus();
    draggingBand = -1;
    dragInitialFreqGain.clear();

    // 0a. Blind Test interactions
    if (processor.isBlindTestActive())
    {
        if (!blindOpt1Rect.isEmpty() && blindOpt1Rect.contains(e.position))
        {
            processor.setBlindOption(1);
            repaint();
            return;
        }
        if (!blindOpt2Rect.isEmpty() && blindOpt2Rect.contains(e.position))
        {
            processor.setBlindOption(2);
            repaint();
            return;
        }
        if (!blindRevealRect.isEmpty() && blindRevealRect.contains(e.position))
        {
            auto res = processor.revealAndKeepBlindTest();
            revealToastText = "Preference Confirmed! You chose Option " + juce::String(res.chosenOption)
                            + " (which was Preset " + (res.winningSlot == 0 ? "A" : "B") + ")! Winning state applied.";
            revealToastTimer = 90; // ~3 seconds at 30 fps
            repaint();
            return;
        }
        if (!blindCancelRect.isEmpty() && blindCancelRect.contains(e.position))
        {
            processor.cancelBlindTest();
            repaint();
            return;
        }
        return; // Absorb any other click inside canvas during blind test
    }

    // 0b. Live Phase-Vision Pill Button Click
    if (!phasePillRect.isEmpty() && phasePillRect.contains(e.position))
    {
        if (auto* pvParam = apvts.getParameter("phase_vision"))
        {
            float curVal = pvParam->getValue();
            pvParam->setValueNotifyingHost(curVal > 0.5f ? 0.0f : 1.0f);
        }
        repaint();
        return;
    }

    // 0. Range selector badge click on right scale ruler (Requirement 1)
    if (!rangeBadgeRect.isEmpty() && rangeBadgeRect.contains(e.position))
    {
        showRangeMenu();
        return;
    }

    // 1. Check card click
    if (handleCardClick(e.position))
        return;

    // 2. Frequency Scale click (Horizontal Zooming & Panning, Manual page 10)
    if (freqScaleBounds.contains(e.position))
    {
        isZoomingFreq = true;
        zoomStartPos = e.position;
        zoomStartMinFreq = minFreq;
        zoomStartMaxFreq = maxFreq;
        return;
    }

    // 3. Piano roll click (Single-click snaps selected band to note; NEVER creates band)
    if (showPianoRoll && pianoRollBounds.contains(e.position))
    {
        if (e.getNumberOfClicks() >= 2)
            return;

        if (selectedBand >= 0 && selectedBand < maxBands && bandParams[static_cast<size_t>(selectedBand)].isUsed)
        {
            pianoRollLastSnappedBand = selectedBand;
            pianoRollPreSnapFreq = bandParams[static_cast<size_t>(selectedBand)].frequency;
            pianoRollSnapTimeMs = juce::Time::getMillisecondCounter();

            float noteFreq = getPianoRollNoteFreq(e.position);
            juce::String prefix = "band" + juce::String(selectedBand + 1) + "_";
            if (auto* freqParam = apvts.getParameter(prefix + "freq"))
            {
                freqParam->setValueNotifyingHost(freqParam->getNormalisableRange().convertTo0to1(noteFreq));
                curvesNeedRebuild = true;
                processor.triggerLinearPhaseUpdate();
                processor.pushUndoSnapshot();
                processor.triggerAutoGainRematch();
            }
        }
        repaint();
        return;
    }
    else
    {
        pianoRollLastSnappedBand = -1;
    }

    // 4. Band Node Click
    int hitBand = findBandNodeAt(e.position, 20.0f);
    if (hitBand != -1)
    {
        // Right-click: Context Menu
        if (e.mods.isRightButtonDown())
        {
            setSelectedBand(hitBand);
            showNodeContextMenu(hitBand);
            return;
        }

        // Alt-click: Toggle bypass (Manual page 10)
        if (e.mods.isAltDown() && !e.mods.isShiftDown() && !e.mods.isCtrlDown())
        {
            juce::String prefix = "band" + juce::String(hitBand + 1) + "_";
            auto* byParam = apvts.getParameter(prefix + "bypassed");
            auto* enParam = apvts.getParameter(prefix + "enabled");
            auto* usedParam = apvts.getParameter(prefix + "used");
            if (usedParam != nullptr) usedParam->setValueNotifyingHost(1.0f);

            bool curBypassed = (byParam != nullptr && byParam->getValue() > 0.5f);
            bool newBypassed = !curBypassed;
            if (byParam != nullptr) byParam->setValueNotifyingHost(newBypassed ? 1.0f : 0.0f);
            if (enParam != nullptr) enParam->setValueNotifyingHost(newBypassed ? 0.0f : 1.0f);
            curvesNeedRebuild = true;
            processor.triggerLinearPhaseUpdate();
            processor.pushUndoSnapshot();
            processor.triggerAutoGainRematch();
            repaint();
            return;
        }

        // Ctrl+Alt-click: Cycle shape (Manual page 10)
        if (e.mods.isAltDown() && (e.mods.isCtrlDown() || e.mods.isCommandDown()))
        {
            juce::String prefix = "band" + juce::String(hitBand + 1) + "_";
            if (auto* p = apvts.getParameter(prefix + "type"))
            {
                int cur = bandParams[static_cast<size_t>(hitBand)].filterType;
                int nextType = (cur + 1) % FilterType::NumTypes;
                p->setValueNotifyingHost(p->getNormalisableRange().convertTo0to1(static_cast<float>(nextType)));
                if (!FilterType::hasGain(nextType))
                {
                    if (auto* gp = apvts.getParameter(prefix + "gain"))
                        gp->setValueNotifyingHost(gp->getNormalisableRange().convertTo0to1(0.0f));
                }
                curvesNeedRebuild = true;
                processor.triggerLinearPhaseUpdate();
                processor.pushUndoSnapshot();
                processor.triggerAutoGainRematch();
            }
            repaint();
            return;
        }

        // Alt+Shift-click: Cycle slope (Manual page 10)
        if (e.mods.isAltDown() && e.mods.isShiftDown())
        {
            juce::String prefix = "band" + juce::String(hitBand + 1) + "_";
            if (auto* p = apvts.getParameter(prefix + "slope"))
            {
                int cur = bandParams[static_cast<size_t>(hitBand)].slope;
                p->setValueNotifyingHost(p->getNormalisableRange().convertTo0to1(static_cast<float>((cur + 1) % FilterSlope::NumSlopes)));
                curvesNeedRebuild = true;
                processor.triggerLinearPhaseUpdate();
                processor.pushUndoSnapshot();
                processor.triggerAutoGainRematch();
            }
            repaint();
            return;
        }

        // Ctrl-click: Toggle multi-selection (Manual page 9)
        if (e.mods.isCtrlDown() || e.mods.isCommandDown())
        {
            auto it = std::find(selectedBands.begin(), selectedBands.end(), hitBand);
            if (it != selectedBands.end()) selectedBands.erase(it);
            else selectedBands.push_back(hitBand);
            selectedBand = selectedBands.empty() ? -1 : selectedBands.back();
            if (onBandSelected) onBandSelected(selectedBand);
            repaint();
            return;
        }

        // Normal click: Select band & prepare drag
        if (std::find(selectedBands.begin(), selectedBands.end(), hitBand) == selectedBands.end())
        {
            setSelectedBand(hitBand);
        }

        draggingBand = hitBand;
        dragStartPos = e.position;
        dragInitialFreqGain.clear();
        for (int b : selectedBands)
        {
            if (b >= 0 && b < maxBands)
                dragInitialFreqGain.push_back({ bandParams[static_cast<size_t>(b)].frequency, bandParams[static_cast<size_t>(b)].gainDb });
        }
        beginDragGestures(selectedBands);
        dragIsConstrainedHoriz = false;
        dragIsConstrainedVert = false;
        processor.setActivelyEditing(true);
        repaint();
        return;
    }

    if (e.getNumberOfClicks() >= 2)
    {
        pendingCurveDrag = false;
        return; // Let mouseDoubleClick handle band creation cleanly
    }

    // 5. Clicking on/near Overall Curve prepares drag-to-create (Manual page 9)
    // Do NOT add band immediately on mouseDown so double-click works cleanly!
    float curveY = getCurveYAtX(e.position.x);
    if (std::abs(e.position.y - curveY) <= 18.0f)
    {
        pendingCurveDrag = true;
        pendingDragStartPos = e.position;
        repaint();
        return;
    }

    // 5b. Right-click on empty canvas: Context menu (Phase Fix / Create Band)
    if (e.mods.isRightButtonDown())
    {
        bool pvOn = (cachedPhaseVisionParam != nullptr ? cachedPhaseVisionParam->load() > 0.5f : false);

        float clickFreq = xToFreq(e.position.x);
        float clickGain = yToGain(e.position.y);

        juce::PopupMenu m;
        m.setLookAndFeel(&getLookAndFeel());
        if (pvOn)
        {
            m.addItem(101, "Fix Phase Here (Side Cut / Dip)");
            m.addSeparator();
        }
        m.addItem(1, "Create Band Here", true, false);

        auto targetArea = juce::Rectangle<int>(e.getScreenX(), e.getScreenY(), 1, 1);
        juce::Component::SafePointer<EQCurveComponent> safeThis(this);
        m.showMenuAsync(juce::PopupMenu::Options().withTargetComponent(this).withParentComponent(getTopLevelComponent()).withTargetScreenArea(targetArea),
            [safeThis, clickFreq, clickGain](int result)
            {
                if (safeThis == nullptr) return;
                if (result == 101)
                {
                    safeThis->applyPhaseFixAt(clickFreq);
                }
                else if (result == 1)
                {
                    int filterType = safeThis->getContextSensitiveTypeAt(clickFreq, clickGain);
                    int newBand = safeThis->processor.createBandAt(clickFreq, clickGain, filterType);
                    if (newBand != -1)
                    {
                        safeThis->setSelectedBand(newBand);
                        safeThis->curvesNeedRebuild = true;
                        safeThis->repaint();
                    }
                }
            });
        return;
    }

    // 6. Click on empty canvas: Start Marquee selection (Manual page 9)
    setSelectedBand(-1);
    isMarqueeSelecting = true;
    marqueeStartPos = e.position;
    marqueeRect = {};
    repaint();
}

void EQCurveComponent::mouseDrag(const juce::MouseEvent& e)
{
    // 0a. Tooltip Parameter Dragging (Freq, Gain, Q) — 0-lag direct sync to bandParams & animatedBands
    if (activeTooltipDrag != TooltipDragParam::None && tooltipDragBand >= 0 && tooltipDragBand < maxBands)
    {
        float dy = tooltipDragStartPos.y - e.position.y;
        float speed = e.mods.isShiftDown() ? 0.2f : 1.0f;
        juce::String prefix = "band" + juce::String(tooltipDragBand + 1) + "_";
        const size_t tbIdx = static_cast<size_t>(tooltipDragBand);

        if (activeTooltipDrag == TooltipDragParam::Frequency)
        {
            float octaves = (dy / 140.0f) * speed;
            float newFreq = juce::jlimit(10.0f, 30000.0f, tooltipDragStartFreq * std::pow(2.0f, octaves));
            if (auto* p = apvts.getParameter(prefix + "freq"))
                p->setValueNotifyingHost(p->getNormalisableRange().convertTo0to1(newFreq));
            bandParams[tbIdx].frequency = newFreq;
            animatedBands[tbIdx].frequency = newFreq;
        }
        else if (activeTooltipDrag == TooltipDragParam::Gain)
        {
            if (FilterType::hasGain(bandParams[tbIdx].filterType))
            {
                float newGain = juce::jlimit(-30.0f, 30.0f, tooltipDragStartGain + (dy * 0.15f * speed));
                checkAutoExpandRange(newGain);
                if (auto* p = apvts.getParameter(prefix + "gain"))
                    p->setValueNotifyingHost(p->getNormalisableRange().convertTo0to1(newGain));
                bandParams[tbIdx].gainDb = newGain;
                animatedBands[tbIdx].gainDb = newGain;
            }
        }
        else if (activeTooltipDrag == TooltipDragParam::Q)
        {
            float octavesQ = (dy / 100.0f) * speed;
            float newQ = juce::jlimit(0.05f, 30.0f, tooltipDragStartQ * std::pow(2.0f, octavesQ));
            if (auto* p = apvts.getParameter(prefix + "q"))
                p->setValueNotifyingHost(p->getNormalisableRange().convertTo0to1(newQ));
            bandParams[tbIdx].q = newQ;
            animatedBands[tbIdx].q = newQ;
        }

        curvesNeedRebuild = true;
        dragRepaintPending = true;
        repaint();
        return;
    }

    // 0. Solo Dragging (Pro-Q 4 Manual page 23: horizontal=frequency, volume remains rock-solid)
    if (soloingBand >= 0 && soloingBand < maxBands)
    {
        float deltaX = e.position.x - soloDragStartPos.x;
        float newFreq = juce::jlimit(10.0f, 30000.0f, soloStartFreq * std::pow(2.0f, deltaX / 140.0f));
        juce::String prefix = "band" + juce::String(soloingBand + 1) + "_";
        if (auto* freqParam = apvts.getParameter(prefix + "freq"))
            freqParam->setValueNotifyingHost(freqParam->getNormalisableRange().convertTo0to1(newFreq));

        soloListeningGain = 0.0f;
        processor.setSolo(soloingBand, 0.0f);
        curvesNeedRebuild = true;
        repaint();
        return;
    }

    // 1. Horizontal Zooming / Panning (Manual page 10)
    if (isZoomingFreq)
    {
        float dy = e.position.y - zoomStartPos.y;
        float dx = e.position.x - zoomStartPos.x;

        // Vertical drag zooms in/out
        float zoomFactor = std::pow(1.01f, -dy);
        float centerFreq = xToFreq(zoomStartPos.x);

        float newMin = centerFreq / std::pow(centerFreq / zoomStartMinFreq, 1.0f / zoomFactor);
        float newMax = centerFreq * std::pow(zoomStartMaxFreq / centerFreq, 1.0f / zoomFactor);

        // Horizontal drag pans
        float panRatio = std::pow(1.005f, -dx);
        newMin *= panRatio;
        newMax *= panRatio;

        minFreq = juce::jlimit(5.0f, 1000.0f, newMin);
        maxFreq = juce::jlimit(2000.0f, 40000.0f, newMax);
        rebuildBaseFreqCache();
        staticBgDirty = true;
        curvesNeedRebuild = true;
        repaint();
        return;
    }

    // 2. Marquee Selection
    if (isMarqueeSelecting)
    {
        marqueeRect = juce::Rectangle<float>::leftTopRightBottom(
            std::min(marqueeStartPos.x, e.position.x),
            std::min(marqueeStartPos.y, e.position.y),
            std::max(marqueeStartPos.x, e.position.x),
            std::max(marqueeStartPos.y, e.position.y));

        selectedBands.clear();
        for (int i = 0; i < maxBands; ++i)
        {
            if (i < static_cast<int>(bandParams.size()) && bandParams[static_cast<size_t>(i)].enabled)
            {
                auto p = getBandNodePos(i);
                if (marqueeRect.contains(p))
                    selectedBands.push_back(i);
            }
        }
        selectedBand = selectedBands.empty() ? -1 : selectedBands.back();
        if (onBandSelected) onBandSelected(selectedBand);
        repaint();
        return;
    }

    // 2b. Dragging from curve to create new band (Pro-Q 4 Manual page 9)
    if (pendingCurveDrag)
    {
        if (e.getDistanceFromDragStart() > 4.0f)
        {
            pendingCurveDrag = false;
            float freq = xToFreq(pendingDragStartPos.x);
            float gain = yToGain(e.position.y);
            int autoType = getContextSensitiveTypeAt(freq, gain);
            int newBand = processor.createBandAt(freq, gain, autoType);
            if (newBand != -1)
            {
                setSelectedBand(newBand);
                auto& anim = animatedBands[static_cast<size_t>(newBand)];
                anim.frequency = freq;
                anim.gainDb = gain;
                anim.filterType = autoType;
                anim.isUsed = true;
                anim.isBypassed = false;
                anim.nodeScale = 0.15f;
                anim.enabledWeight = 1.0f;
                anim.isInitialized = true;
                draggingBand = newBand;
                dragStartPos = e.position;
                dragInitialFreqGain.clear();
                dragInitialFreqGain.emplace_back(freq, gain);
                selectedBands.clear();
                selectedBands.push_back(newBand);
                beginDragGestures({ newBand });
                dragIsConstrainedHoriz = false;
                dragIsConstrainedVert = false;
            }
            repaint();
            return;
        }
        return;
    }

    // 3. Dragging Band(s)
    if (draggingBand >= 0 && draggingBand < maxBands)
    {
        processor.setActivelyEditing(true);
        auto delta = e.position - dragStartPos;

        // Shift key: Fine tuning mode (Manual page 10)
        if (e.mods.isShiftDown())
            delta *= 0.15f;

        // Alt key: Constrain to horizontal or vertical (Manual page 10)
        if (e.mods.isAltDown())
        {
            if (!dragIsConstrainedHoriz && !dragIsConstrainedVert)
            {
                if (std::abs(delta.x) > std::abs(delta.y)) dragIsConstrainedHoriz = true;
                else dragIsConstrainedVert = true;
            }
            if (dragIsConstrainedHoriz) delta.y = 0.0f;
            else delta.x = 0.0f;
        }

        // Apply changes to all selected bands in parallel
        for (size_t idx = 0; idx < selectedBands.size(); ++idx)
        {
            int b = selectedBands[idx];
            if (b < 0 || b >= maxBands || idx >= dragInitialFreqGain.size()) continue;

            float initFreq = dragInitialFreqGain[idx].first;
            float initGain = dragInitialFreqGain[idx].second;

            // Frequency moves logarithmically
            float currentPosStartX = freqToX(initFreq);
            float newFreq = xToFreq(currentPosStartX + delta.x);

            // Gain moves linearly
            float currentPosStartY = gainToY(initGain);
            float newGain = yToGain(currentPosStartY + delta.y);

            juce::String prefix = "band" + juce::String(b + 1) + "_";

            if (auto* freqParam = apvts.getParameter(prefix + "freq"))
                freqParam->setValueNotifyingHost(freqParam->getNormalisableRange().convertTo0to1(newFreq));

            int type = bandParams[static_cast<size_t>(b)].filterType;
            if (FilterType::hasGain(type))
            {
                if (auto* gainParam = apvts.getParameter(prefix + "gain"))
                    gainParam->setValueNotifyingHost(gainParam->getNormalisableRange().convertTo0to1(newGain));

                // Auto-expand display range if dragged outside current range (Manual page 10)
                checkAutoExpandRange(newGain);
            }

            // Immediately update local bandParams & animatedBands so dragging feels 100% responsive and lag-free!
            bandParams[static_cast<size_t>(b)].frequency = newFreq;
            animatedBands[static_cast<size_t>(b)].frequency = newFreq;
            if (FilterType::hasGain(type))
            {
                bandParams[static_cast<size_t>(b)].gainDb = newGain;
                animatedBands[static_cast<size_t>(b)].gainDb = newGain;
            }
        }
        curvesNeedRebuild = true;
        dragRepaintPending = true;
    }
}

void EQCurveComponent::mouseUp(const juce::MouseEvent&)
{
    endDragGestures();
    processor.setActivelyEditing(false);
    pendingCurveDrag = false;
    if (activeTooltipDrag != TooltipDragParam::None)
    {
        activeTooltipDrag = TooltipDragParam::None;
        tooltipDragBand = -1;
        processor.triggerLinearPhaseUpdate();
        processor.pushUndoSnapshot();
        processor.triggerAutoGainRematch();
    }
    if (soloingBand >= 0 || isHoldingSolo)
    {
        processor.setSolo(-1, 0.0f);
        soloingBand = -1;
        isHoldingSolo = false;
        curvesNeedRebuild = true;
    }
    if (draggingBand != -1)
    {
        processor.triggerLinearPhaseUpdate();
        processor.pushUndoSnapshot();
        processor.triggerAutoGainRematch();
    }
    isZoomingFreq = false;
    isMarqueeSelecting = false;
    draggingBand = -1;
    marqueeRect = {};
    repaint();
}

void EQCurveComponent::mouseWheelMove(const juce::MouseEvent& e, const juce::MouseWheelDetails& wheel)
{
    // 0. Tooltip parameter wheel adjustment (works for both active and bypassed used bands)
    if (cardAnimationAlpha > 0.25f && !cardBounds.isEmpty() && cardBounds.contains(e.position))
    {
        int targetBand = (hoveredBand != -1) ? hoveredBand : selectedBand;
        if (targetBand >= 0 && targetBand < maxBands && bandParams[static_cast<size_t>(targetBand)].isUsed)
        {
            juce::String prefix = "band" + juce::String(targetBand + 1) + "_";
            if (cardFreqRect.contains(e.position))
            {
                float stepMultiplier = e.mods.isShiftDown() ? 1.01f : 1.05f;
                float factor = (wheel.deltaY > 0.0f) ? stepMultiplier : (wheel.deltaY < 0.0f ? (1.0f / stepMultiplier) : 1.0f);
                float curFreq = bandParams[static_cast<size_t>(targetBand)].frequency;
                float newFreq = juce::jlimit(10.0f, 30000.0f, curFreq * factor);
                if (auto* p = apvts.getParameter(prefix + "freq"))
                    p->setValueNotifyingHost(p->getNormalisableRange().convertTo0to1(newFreq));
                wheelHighlightBand = targetBand;
                wheelHighlightTimer = 25;
                wheelUndoPending = true;
                curvesNeedRebuild = true;
                repaint();
                return;
            }
            if (cardGainRect.contains(e.position))
            {
                if (FilterType::hasGain(bandParams[static_cast<size_t>(targetBand)].filterType))
                {
                    float step = e.mods.isShiftDown() ? 0.1f : 0.5f;
                    float delta = (wheel.deltaY > 0.0f) ? step : (wheel.deltaY < 0.0f ? -step : 0.0f);
                    float curGain = bandParams[static_cast<size_t>(targetBand)].gainDb;
                    float newGain = juce::jlimit(-30.0f, 30.0f, curGain + delta);
                    checkAutoExpandRange(newGain);
                    if (auto* p = apvts.getParameter(prefix + "gain"))
                        p->setValueNotifyingHost(p->getNormalisableRange().convertTo0to1(newGain));
                    wheelHighlightBand = targetBand;
                    wheelHighlightTimer = 25;
                    wheelUndoPending = true;
                    curvesNeedRebuild = true;
                    repaint();
                }
                return;
            }
            if (cardQRect.contains(e.position))
            {
                int type = bandParams[static_cast<size_t>(targetBand)].filterType;
                bool isCut = (type == FilterType::LowCut || type == FilterType::HighCut);
                if (isCut)
                {
                    int curSlope = bandParams[static_cast<size_t>(targetBand)].slope;
                    int delta = (wheel.deltaY > 0.0f) ? 1 : (wheel.deltaY < 0.0f ? -1 : 0);
                    int newSlope = juce::jlimit(0, FilterSlope::NumSlopes - 1, curSlope + delta);
                    if (newSlope != curSlope)
                    {
                        if (auto* p = apvts.getParameter(prefix + "slope"))
                        {
                            p->setValueNotifyingHost(p->getNormalisableRange().convertTo0to1(static_cast<float>(newSlope)));
                            wheelHighlightBand = targetBand;
                            wheelHighlightTimer = 25;
                            wheelUndoPending = true;
                            curvesNeedRebuild = true;
                            repaint();
                        }
                    }
                    return;
                }

                float stepMultiplier = e.mods.isShiftDown() ? 1.02f : 1.08f;
                float factor = (wheel.deltaY > 0.0f) ? stepMultiplier : (wheel.deltaY < 0.0f ? (1.0f / stepMultiplier) : 1.0f);
                float curQ = bandParams[static_cast<size_t>(targetBand)].q;
                float newQ = juce::jlimit(0.05f, 30.0f, curQ * factor);
                if (auto* p = apvts.getParameter(prefix + "q"))
                    p->setValueNotifyingHost(p->getNormalisableRange().convertTo0to1(newQ));
                wheelHighlightBand = targetBand;
                wheelHighlightTimer = 25;
                wheelUndoPending = true;
                curvesNeedRebuild = true;
                repaint();
                return;
            }
        }
    }

    // Solo Q adjustment
    if (soloingBand >= 0 && soloingBand < maxBands)
    {
        juce::String prefix = "band" + juce::String(soloingBand + 1) + "_";
        if (auto* qParam = apvts.getParameter(prefix + "q"))
        {
            float currentQ = bandParams[static_cast<size_t>(soloingBand)].q;
            float stepMultiplier = e.mods.isShiftDown() ? 1.02f : 1.08f;
            float factor = (wheel.deltaY > 0.0f) ? stepMultiplier : (wheel.deltaY < 0.0f ? (1.0f / stepMultiplier) : 1.0f);
            float newQ = juce::jlimit(0.05f, 30.0f, currentQ * factor);

            qParam->setValueNotifyingHost(qParam->getNormalisableRange().convertTo0to1(newQ));
            processor.setSolo(soloingBand, 0.0f);
            wheelHighlightBand = soloingBand;
            wheelHighlightTimer = 25;
            wheelUndoPending = true;
            repaint();
            return;
        }
    }

    int band = findBandNodeAt(e.position, 28.0f);
    if (band == -1 && selectedBand >= 0)
        band = selectedBand;

    if (band >= 0 && band < maxBands && bandParams[static_cast<size_t>(band)].isUsed)
    {
        // Visual focus highlight during Q/slope wheel adjustment (Requirement 2)
        wheelHighlightBand = band;
        wheelHighlightTimer = 25; // keep illuminated for ~400ms
        wheelUndoPending = true;

        juce::String prefix = "band" + juce::String(band + 1) + "_";
        int filterType = bandParams[static_cast<size_t>(band)].filterType;

        // Low Cut & High Cut: Adjust slope via mouse wheel (Manual page 10)
        if (filterType == FilterType::LowCut || filterType == FilterType::HighCut)
        {
            if (auto* slopeParam = apvts.getParameter(prefix + "slope"))
            {
                int curSlope = bandParams[static_cast<size_t>(band)].slope;
                int step = (wheel.deltaY > 0.0f) ? 1 : (wheel.deltaY < 0.0f ? -1 : 0);
                int nextSlope = juce::jlimit(0, static_cast<int>(FilterSlope::NumSlopes - 1), curSlope + step);

                if (nextSlope != curSlope)
                {
                    slopeParam->setValueNotifyingHost(slopeParam->getNormalisableRange().convertTo0to1(static_cast<float>(nextSlope)));
                    curvesNeedRebuild = true;
                    repaint();
                }
            }
        }
        else // Bell, Shelves, Notch, Tilt -> Adjust Q factor
        {
            if (auto* qParam = apvts.getParameter(prefix + "q"))
            {
                float currentQ = bandParams[static_cast<size_t>(band)].q;
                float stepMultiplier = e.mods.isShiftDown() ? 1.02f : 1.08f;
                float factor = (wheel.deltaY > 0.0f) ? stepMultiplier : (wheel.deltaY < 0.0f ? (1.0f / stepMultiplier) : 1.0f);
                float newQ = juce::jlimit(0.05f, 30.0f, currentQ * factor);

                qParam->setValueNotifyingHost(qParam->getNormalisableRange().convertTo0to1(newQ));
                curvesNeedRebuild = true;
                repaint();
            }
        }
    }
}

void EQCurveComponent::mouseDoubleClick(const juce::MouseEvent& e)
{
    pendingCurveDrag = false;

    // Double click on frequency scale resets horizontal zoom (Manual page 10)
    if (freqScaleBounds.contains(e.position))
    {
        minFreq = 10.0f;
        maxFreq = 30000.0f;
        rebuildBaseFreqCache();
        staticBgDirty = true;
        curvesNeedRebuild = true;
        repaint();
        return;
    }

    // Double click on Piano Roll creates a new band at exact note frequency, gain = 0 dB
    if (showPianoRoll && pianoRollBounds.contains(e.position))
    {
        float noteFreq = getPianoRollNoteFreq(e.position);

        // If click 1 snapped an existing band, restore its original frequency
        if (pianoRollLastSnappedBand >= 0 && pianoRollLastSnappedBand < maxBands
            && bandParams[static_cast<size_t>(pianoRollLastSnappedBand)].isUsed
            && (juce::Time::getMillisecondCounter() - pianoRollSnapTimeMs) < 600)
        {
            juce::String prefix = "band" + juce::String(pianoRollLastSnappedBand + 1) + "_";
            if (auto* freqParam = apvts.getParameter(prefix + "freq"))
            {
                freqParam->setValueNotifyingHost(freqParam->getNormalisableRange().convertTo0to1(pianoRollPreSnapFreq));
                processor.triggerLinearPhaseUpdate();
                processor.triggerAutoGainRematch();
            }
            pianoRollLastSnappedBand = -1;
        }

        int filterType = getContextSensitiveTypeAt(noteFreq, 0.0f);
        int newBand = processor.createBandAt(noteFreq, 0.0f, filterType);
        if (newBand != -1)
        {
            setSelectedBand(newBand);
            auto& anim = animatedBands[static_cast<size_t>(newBand)];
            anim.frequency = noteFreq;
            anim.gainDb = 0.0f;
            anim.filterType = filterType;
            anim.isUsed = true;
            anim.isBypassed = false;
            anim.nodeScale = 0.15f;
            anim.enabledWeight = 1.0f;
            anim.isInitialized = true;
        }

        curvesNeedRebuild = true;
        repaint();
        return;
    }

    // 1. Double click on hover card: Edit value! (Frequency, Gain, or Q)
    if (!cardBounds.isEmpty() && cardBounds.contains(e.position))
    {
        int targetBand = (hoveredBand != -1) ? hoveredBand : selectedBand;
        if (targetBand >= 0 && targetBand < maxBands && bandParams[static_cast<size_t>(targetBand)].isUsed)
        {
            if (cardFreqRect.expanded(4.0f, 2.0f).contains(e.position) || e.position.y < cardBounds.getY() + 25.0f)
            {
                startInlineEditing(targetBand, ParamToEdit::Frequency, cardFreqRect);
                return;
            }
            if (cardGainRect.expanded(4.0f, 4.0f).contains(e.position) || (e.position.y >= cardBounds.getY() + 25.0f && e.position.y < cardBounds.getY() + 62.0f))
            {
                startInlineEditing(targetBand, ParamToEdit::Gain, cardGainRect);
                return;
            }
            if (cardQRect.expanded(4.0f, 2.0f).contains(e.position) || e.position.y >= cardBounds.getY() + 62.0f)
            {
                int type = bandParams[static_cast<size_t>(targetBand)].filterType;
                bool isCut = (type == FilterType::LowCut || type == FilterType::HighCut);
                if (isCut)
                {
                    showSlopeMenu(targetBand);
                    return;
                }
                startInlineEditing(targetBand, ParamToEdit::Q, cardQRect);
                return;
            }
        }
        return;
    }

    int hitBand = findBandNodeAt(e.position, 20.0f);
    if (hitBand != -1)
    {
        // Double-clicking an existing node in Pro-Q 4 opens inline editing on Frequency (Manual page 10)
        startInlineEditing(hitBand, ParamToEdit::Frequency, cardFreqRect);
        return;
    }
    else
    {
        bool pvOn = (cachedPhaseVisionParam != nullptr ? cachedPhaseVisionParam->load() > 0.5f : false);

        if (e.mods.isShiftDown() && pvOn)
        {
            float freq = xToFreq(e.position.x);
            applyPhaseFixAt(freq);
            return;
        }

        // Guard against accidental double-clicks outside the plot canvas (e.g. dB ruler, meter)
        if (!plotBounds.contains(e.position))
            return;

        // Double-clicking in empty space creates a new band!
        // <= 60 Hz -> Low Cut (starts flat at 0 dB)
        // >= 18000 Hz -> High Cut (starts flat at 0 dB)
        // Otherwise -> Bell
        float freq = xToFreq(e.position.x);
        float gain = yToGain(e.position.y);
        int filterType = FilterType::Bell;

        if (freq <= 60.0f)
        {
            filterType = FilterType::LowCut;
            gain = 0.0f;
        }
        else if (freq >= 18000.0f)
        {
            filterType = FilterType::HighCut;
            gain = 0.0f;
        }
        else
        {
            filterType = FilterType::Bell;
        }

        int newBand = processor.createBandAt(freq, gain, filterType);
        if (newBand != -1)
        {
            setSelectedBand(newBand);
            // Pop-in scale animation (0.15 -> 1.0) and smooth bloom from 0 dB (Requirement 1 & 2)
            auto& anim = animatedBands[static_cast<size_t>(newBand)];
            anim.frequency = freq;
            anim.gainDb = gain;
            anim.filterType = filterType;
            anim.isUsed = true;
            anim.isBypassed = false;
            anim.nodeScale = 0.15f;
            anim.enabledWeight = 1.0f;
            anim.isInitialized = true;
        }

        curvesNeedRebuild = true;
        repaint();
    }
}

void EQCurveComponent::mouseMove(const juce::MouseEvent& e)
{
    if (processor.isBlindTestActive())
    {
        bool overBlindBtn = (!blindOpt1Rect.isEmpty() && blindOpt1Rect.contains(e.position))
                         || (!blindOpt2Rect.isEmpty() && blindOpt2Rect.contains(e.position))
                         || (!blindRevealRect.isEmpty() && blindRevealRect.contains(e.position))
                         || (!blindCancelRect.isEmpty() && blindCancelRect.contains(e.position));
        setMouseCursor(overBlindBtn ? juce::MouseCursor::PointingHandCursor : juce::MouseCursor::NormalCursor);
        repaint();
        return;
    }

    // Interactive tooltip hover check
    int newHoveredParam = 0;
    if (cardAnimationAlpha > 0.25f && !cardBounds.isEmpty() && cardBounds.contains(e.position))
    {
        if (cardFreqRect.contains(e.position))
            newHoveredParam = 1;
        else if (cardGainRect.contains(e.position))
            newHoveredParam = 2;
        else if (cardQRect.contains(e.position))
            newHoveredParam = 3;
    }

    if (newHoveredParam != tooltipHoveredParam)
    {
        tooltipHoveredParam = newHoveredParam;
        repaint();
    }

    if (tooltipHoveredParam > 0)
    {
        int targetBand = (hoveredBand != -1) ? hoveredBand : selectedBand;
        if (tooltipHoveredParam == 3 && targetBand >= 0 && targetBand < maxBands)
        {
            int type = bandParams[static_cast<size_t>(targetBand)].filterType;
            if (type == FilterType::LowCut || type == FilterType::HighCut)
            {
                setMouseCursor(juce::MouseCursor::PointingHandCursor);
                return;
            }
        }
        setMouseCursor(juce::MouseCursor::UpDownResizeCursor);
        return;
    }

    int hit = findBandNodeAt(e.position, 28.0f);
    bool overBadge = !rangeBadgeRect.isEmpty() && rangeBadgeRect.contains(e.position);
    bool overPhasePill = !phasePillRect.isEmpty() && phasePillRect.contains(e.position);
    bool hoverStateChanged = (hit != hoveredBand) || (overBadge != wasOverBadge) || (overPhasePill != wasOverPhasePill);
    wasOverBadge = overBadge;
    wasOverPhasePill = overPhasePill;

    if (hit != hoveredBand)
    {
        hoveredBand = hit;
    }

    if (hoverStateChanged)
    {
        repaint();
    }

    if (hoveredBand != -1 || overBadge || overPhasePill)
        setMouseCursor(juce::MouseCursor::PointingHandCursor);
    else
        setMouseCursor(juce::MouseCursor::NormalCursor);

    if (showHoverPreview)
    {
        showHoverPreview = false;
        repaint();
    }
}

bool EQCurveComponent::keyPressed(const juce::KeyPress& key)
{
    if (key == juce::KeyPress::deleteKey || key == juce::KeyPress::backspaceKey)
    {
        std::vector<int> toDelete = selectedBands;
        if (toDelete.empty() && selectedBand >= 0)
            toDelete.push_back(selectedBand);

        for (int b : toDelete)
        {
            if (b >= 0 && b < maxBands)
            {
                processor.removeBand(b);
            }
        }
        selectedBands.clear();
        int nextBand = processor.findAnotherUsedBand(selectedBand);
        setSelectedBand(nextBand);
        hoveredBand = -1;
        curvesNeedRebuild = true;
        repaint();
        return true;
    }
    return false;
}

void EQCurveComponent::drawBlindTestOverlay(juce::Graphics& g, juce::Rectangle<float> bounds)
{
    // 1. Semi-transparent dark glass curtain over the EQ canvas (spectrum analyzer remains visible underneath)
    g.setColour(juce::Colour(0xd0080c18));
    g.fillRect(bounds);

    // 2. Central Blind Test Card (500 x 246) - perfectly centered, symmetrical, and proportional
    float cardW = 500.0f;
    float cardH = 246.0f;
    auto cardRect = juce::Rectangle<float>(bounds.getCentreX() - cardW * 0.5f,
                                            bounds.getCentreY() - cardH * 0.5f,
                                            cardW, cardH);

    // Drop shadow
    g.setColour(juce::Colour(0x95000000));
    g.fillRoundedRectangle(cardRect.translated(0.0f, 6.0f), 14.0f);

    // Obsidian Dark Glass chassis
    juce::ColourGradient bgGrad(juce::Colour(0xf60d1424), cardRect.getCentreX(), cardRect.getY(),
                                juce::Colour(0xfa070a14), cardRect.getCentreX(), cardRect.getBottom(), false);
    g.setGradientFill(bgGrad);
    g.fillRoundedRectangle(cardRect, 14.0f);

    // Ultra-thin white/silver border
    g.setColour(juce::Colour(0x22ffffff));
    g.drawRoundedRectangle(cardRect.reduced(0.5f), 14.0f, 0.8f);

    // Glowing top accent bar in warm gold
    g.setColour(juce::Colour(0xfff59e0b)); // Radiant warm amber
    g.fillRoundedRectangle(cardRect.getX() + 36.0f, cardRect.getY() + 1.0f, cardRect.getWidth() - 72.0f, 2.5f, 1.2f);

    // Header: Title & Subtitle (Clean ASCII to guarantee zero Windows encoding mojibake)
    auto titleRect = juce::Rectangle<float>(cardRect.getX(), cardRect.getY() + 22.0f, cardRect.getWidth(), 22.0f);
    g.setFont(MontserratFont::getFont(15.5f, true));
    g.setColour(juce::Colour(0xfff8fafc));
    g.drawText("TRUE BLIND A/B AUDITION", titleRect, juce::Justification::centred);

    auto subtitleRect = juce::Rectangle<float>(cardRect.getX(), cardRect.getY() + 47.0f, cardRect.getWidth(), 18.0f);
    g.setFont(MontserratFont::getFont(11.5f, false));
    g.setColour(juce::Colour(0xff94a3b8));
    g.drawText("Visual bias removed - listen carefully and choose which sounds better", subtitleRect, juce::Justification::centred);

    // Middle: Two large option buttons [ Option 1 ] and [ Option 2 ]
    int activeOpt = processor.getBlindOption();
    float btnW = 212.0f;
    float btnH = 76.0f;
    float gap = 24.0f;
    float totalBtnW = btnW * 2.0f + gap; // 448px total width, leaving 26px margins inside 500px card
    float startX = cardRect.getCentreX() - totalBtnW * 0.5f;
    float startY = cardRect.getY() + 80.0f;

    blindOpt1Rect = juce::Rectangle<float>(startX, startY, btnW, btnH);
    blindOpt2Rect = juce::Rectangle<float>(startX + btnW + gap, startY, btnW, btnH);

    auto drawOptionButton = [&](juce::Rectangle<float> rect, int optNum, const juce::String& title)
    {
        bool isActive = (activeOpt == optNum);
        bool isHover = rect.contains(getMouseXYRelative().toFloat());

        if (isActive)
        {
            // Active option: radiant amber/gold glow & fill
            juce::ColourGradient actGrad(juce::Colour(0x35f59e0b), rect.getX(), rect.getY(),
                                         juce::Colour(0x18f59e0b), rect.getX(), rect.getBottom(), false);
            g.setGradientFill(actGrad);
            g.fillRoundedRectangle(rect, 10.0f);

            g.setColour(juce::Colour(0xfff59e0b));
            g.drawRoundedRectangle(rect.reduced(0.5f), 10.0f, 1.6f);
        }
        else
        {
            g.setColour(isHover ? juce::Colour(0x18ffffff) : juce::Colour(0x0dffffff));
            g.fillRoundedRectangle(rect, 10.0f);

            g.setColour(isHover ? juce::Colour(0x405de5ff) : juce::Colour(0x16ffffff));
            g.drawRoundedRectangle(rect.reduced(0.5f), 10.0f, 0.8f);
        }

        // Title: "Option 1" / "Option 2"
        auto titleR = juce::Rectangle<float>(rect.getX(), rect.getY() + 13.0f, rect.getWidth(), 22.0f);
        g.setFont(MontserratFont::getFont(15.5f, true));
        g.setColour(isActive ? juce::Colour(0xffffffff) : (isHover ? juce::Colour(0xfff1f5f9) : juce::Colour(0xffcbd5e1)));
        g.drawText(title, titleR, juce::Justification::centred);

        // Status pill badge: exactly centered vertically and horizontally
        float pillH = 22.0f;
        float pillY = rect.getY() + 42.0f;

        if (isActive)
        {
            // Vector glowing dot + clean ASCII "NOW AUDITIONING" inside a sleek cyan badge
            auto font = MontserratFont::getFont(10.5f, true);
            g.setFont(font);
            juce::String statusText = "NOW AUDITIONING";
            float textW = juce::GlyphArrangement::getStringWidth(font, statusText);
            float dotRadius = 3.5f;
            float dotHaloRadius = 6.0f;
            float spacing = 7.0f;
            float pillPadX = 12.0f;
            float pillW = (dotHaloRadius * 2.0f) + spacing + textW + pillPadX * 2.0f;
            float pillX = rect.getCentreX() - pillW * 0.5f;
            auto pillRect = juce::Rectangle<float>(pillX, pillY, pillW, pillH);

            // Pill Chassis
            g.setColour(juce::Colour(0x2838bdf8));
            g.fillRoundedRectangle(pillRect, pillH * 0.5f);
            g.setColour(juce::Colour(0x6038bdf8));
            g.drawRoundedRectangle(pillRect.reduced(0.5f), pillH * 0.5f, 1.0f);

            float dotCenterX = pillX + pillPadX + dotHaloRadius;
            float dotCenterY = pillRect.getCentreY();

            // Halo glow
            g.setColour(juce::Colour(0x4038bdf8));
            g.fillEllipse(dotCenterX - dotHaloRadius, dotCenterY - dotHaloRadius,
                          dotHaloRadius * 2.0f, dotHaloRadius * 2.0f);

            // Core dot
            g.setColour(juce::Colour(0xff38bdf8));
            g.fillEllipse(dotCenterX - dotRadius, dotCenterY - dotRadius,
                          dotRadius * 2.0f, dotRadius * 2.0f);

            // Text
            g.setColour(juce::Colour(0xff38bdf8));
            float textX = dotCenterX + dotHaloRadius + spacing;
            g.drawText(statusText,
                       juce::Rectangle<float>(textX, pillY, textW + 6.0f, pillH),
                       juce::Justification::centredLeft);
        }
        else
        {
            auto font = MontserratFont::getFont(11.0f, false);
            g.setFont(font);
            juce::String hintText = "Click to audition (Key " + juce::String(optNum) + ")";
            float textW = juce::GlyphArrangement::getStringWidth(font, hintText);
            float pillPadX = 14.0f;
            float pillW = textW + pillPadX * 2.0f;
            float pillX = rect.getCentreX() - pillW * 0.5f;
            auto pillRect = juce::Rectangle<float>(pillX, pillY, pillW, pillH);

            // Translucent glass pill for inactive button
            g.setColour(isHover ? juce::Colour(0x18ffffff) : juce::Colour(0x0cffffff));
            g.fillRoundedRectangle(pillRect, pillH * 0.5f);
            g.setColour(isHover ? juce::Colour(0x355de5ff) : juce::Colour(0x18ffffff));
            g.drawRoundedRectangle(pillRect.reduced(0.5f), pillH * 0.5f, 0.8f);

            g.setColour(isHover ? juce::Colour(0xffe2e8f0) : juce::Colour(0xff94a3b8));
            g.drawText(hintText, pillRect, juce::Justification::centred);
        }
    };

    drawOptionButton(blindOpt1Rect, 1, "Option 1");
    drawOptionButton(blindOpt2Rect, 2, "Option 2");

    // Bottom Action Buttons: [ Reveal & Keep ] and [ Cancel ] - Balanced, Equal Proportions & Centered
    float actionY = startY + btnH + 20.0f;
    float btnActionW = 144.0f;
    float actionH = 36.0f;
    float actionGap = 16.0f;
    float totalActionW = btnActionW * 2.0f + actionGap; // 304px total width
    float actionStartX = cardRect.getCentreX() - totalActionW * 0.5f;

    blindRevealRect = juce::Rectangle<float>(actionStartX, actionY, btnActionW, actionH);
    blindCancelRect = juce::Rectangle<float>(actionStartX + btnActionW + actionGap, actionY, btnActionW, actionH);

    bool revHover = blindRevealRect.contains(getMouseXYRelative().toFloat());
    juce::ColourGradient revGrad(revHover ? juce::Colour(0x4510b981) : juce::Colour(0x2810b981),
                                 blindRevealRect.getX(), blindRevealRect.getY(),
                                 revHover ? juce::Colour(0x2810b981) : juce::Colour(0x1210b981),
                                 blindRevealRect.getX(), blindRevealRect.getBottom(), false);
    g.setGradientFill(revGrad);
    g.fillRoundedRectangle(blindRevealRect, 8.0f);
    g.setColour(revHover ? juce::Colour(0xff34d399) : juce::Colour(0xb010b981));
    g.drawRoundedRectangle(blindRevealRect.reduced(0.5f), 8.0f, 1.2f);

    g.setFont(MontserratFont::getFont(12.5f, true));
    g.setColour(revHover ? juce::Colours::white : juce::Colour(0xffecfdf5));
    g.drawText("Reveal & Keep", blindRevealRect, juce::Justification::centred);

    bool canHover = blindCancelRect.contains(getMouseXYRelative().toFloat());
    g.setColour(canHover ? juce::Colour(0x24ffffff) : juce::Colour(0x0effffff));
    g.fillRoundedRectangle(blindCancelRect, 8.0f);
    g.setColour(canHover ? juce::Colour(0x45ffffff) : juce::Colour(0x20ffffff));
    g.drawRoundedRectangle(blindCancelRect.reduced(0.5f), 8.0f, 0.8f);

    g.setFont(MontserratFont::getFont(12.5f, false));
    g.setColour(canHover ? juce::Colours::white : juce::Colour(0xff94a3b8));
    g.drawText("Cancel", blindCancelRect, juce::Justification::centred);
}
