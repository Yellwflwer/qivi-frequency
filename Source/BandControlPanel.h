#pragma once

#include <juce_gui_basics/juce_gui_basics.h>
#include <juce_audio_processors/juce_audio_processors.h>
#include "PluginProcessor.h"
#include "CustomLookAndFeel.h"
#include "EQBand.h"
#include <memory>
#include <functional>

// Modern Rotary Slider with double-click text entry, mouse wheel, Shift fine-tune, and Ctrl-click reset
class ModernRotarySlider : public juce::Slider
{
public:
    std::function<void()> onSliderDragStart;
    std::function<void()> onSliderDragEnd;

    ModernRotarySlider()
    {
        setSliderStyle(juce::Slider::RotaryHorizontalVerticalDrag);
        setTextBoxStyle(juce::Slider::TextBoxBelow, false, 74, 16);
        setScrollWheelEnabled(true);
        setColour(juce::Slider::textBoxOutlineColourId, juce::Colour(0x00000000));
        setColour(juce::Slider::textBoxBackgroundColourId, juce::Colour(0x18203868));
        setColour(juce::Slider::textBoxTextColourId, juce::Colour(0xffe8f0ff));
    }

    void mouseDoubleClick(const juce::MouseEvent&) override
    {
        showTextBox();
    }

    void mouseDown(const juce::MouseEvent& e) override
    {
        // Ctrl-click resets to default value (like Pro-Q 4)
        if (e.mods.isCtrlDown() || e.mods.isCommandDown())
        {
            setValue(defaultVal, juce::sendNotificationAsync);
            return;
        }
        if (onSliderDragStart) onSliderDragStart();
        juce::Slider::mouseDown(e);
    }

    void mouseUp(const juce::MouseEvent& e) override
    {
        juce::Slider::mouseUp(e);
        if (onSliderDragEnd) onSliderDragEnd();
    }

    void mouseWheelMove(const juce::MouseEvent& e, const juce::MouseWheelDetails& wheel) override
    {
        double delta = (wheel.deltaY != 0 ? wheel.deltaY : -wheel.deltaX);
        if (delta != 0.0)
        {
            float step = e.mods.isShiftDown() ? 0.003f : 0.015f; // Shift: fine tuning!
            float norm = static_cast<float>(valueToProportionOfLength(getValue()));
            norm = juce::jlimit(0.0f, 1.0f, norm + (delta > 0.0 ? step : -step));
            setValue(proportionOfLengthToValue(norm), juce::sendNotificationAsync);
            return;
        }
        juce::Slider::mouseWheelMove(e, wheel);
    }

    void setDefaultValue(double def) noexcept { defaultVal = def; }

private:
    double defaultVal = 0.0;
};

class BandControlPanel : public juce::Component, private juce::Timer
{
public:
    BandControlPanel(QiviFrequencyAudioProcessor& p)
        : processor(p)
    {
        // 1. FREQ Slider
        freqSlider.setDefaultValue(1000.0);
        freqSlider.textFromValueFunction = [](double val) {
            if (val >= 1000.0)
                return juce::String(val / 1000.0, 2) + " kHz";
            return juce::String(val, 1) + " Hz";
        };
        freqSlider.valueFromTextFunction = [](const juce::String& text) {
            return parseNoteOrFrequency(text, 1000.0);
        };
        freqSlider.onSliderDragStart = [this]() { processor.setActivelyEditing(true); };
        freqSlider.onSliderDragEnd   = [this]() { processor.setActivelyEditing(false); processor.triggerLinearPhaseUpdate(); };
        addAndMakeVisible(freqSlider);

        freqTitle.setJustificationType(juce::Justification::centred);
        freqTitle.setColour(juce::Label::textColourId, juce::Colour(0x80c0d8ff));
        freqTitle.setFont(MontserratFont::getFont(10.0f, true));
        addAndMakeVisible(freqTitle);

        // 2. GAIN Slider
        gainSlider.setDefaultValue(0.0);
        gainSlider.textFromValueFunction = [](double val) {
            if (std::abs(val) < 0.005) val = 0.0;
            return (val >= 0.0 ? "+" : "") + juce::String(val, 2) + " dB";
        };
        gainSlider.valueFromTextFunction = [](const juce::String& text) {
            auto t = text.trim().toLowerCase();
            if (t.endsWith("db")) return t.dropLastCharacters(2).trim().getDoubleValue();
            return t.getDoubleValue();
        };
        gainSlider.onSliderDragStart = [this]() { processor.setActivelyEditing(true); };
        gainSlider.onSliderDragEnd   = [this]() { processor.setActivelyEditing(false); processor.triggerLinearPhaseUpdate(); };
        addAndMakeVisible(gainSlider);

        gainTitle.setJustificationType(juce::Justification::centred);
        gainTitle.setColour(juce::Label::textColourId, juce::Colour(0x80c0d8ff));
        gainTitle.setFont(MontserratFont::getFont(10.0f, true));
        addAndMakeVisible(gainTitle);

        // 3. Gain-Q Interaction Button (between Gain and Q)
        gainQButton.setColour(juce::TextButton::buttonColourId, juce::Colour(0x00000000));
        gainQButton.setTooltip("Gain-Q Interaction (Analog behavior)");
        gainQButton.onClick = [this]() {
            if (currentBand >= 0 && currentBand < QiviFrequencyAudioProcessor::maxBands)
            {
                juce::String prefix = "band" + juce::String(currentBand + 1) + "_";
                if (auto* p = processor.getAPVTS().getParameter(prefix + "gain_q"))
                {
                    float cur = p->getValue();
                    p->setValueNotifyingHost(cur > 0.5f ? 0.0f : 1.0f);
                    repaint();
                }
            }
        };
        addAndMakeVisible(gainQButton);

        // 4. Q Slider
        qSlider.setDefaultValue(1.0);
        qSlider.textFromValueFunction = [](double val) {
            return juce::String(val, 3);
        };
        qSlider.valueFromTextFunction = [](const juce::String& text) {
            return text.trim().getDoubleValue();
        };
        qSlider.onSliderDragStart = [this]() { processor.setActivelyEditing(true); };
        qSlider.onSliderDragEnd   = [this]() { processor.setActivelyEditing(false); processor.triggerLinearPhaseUpdate(); };
        addAndMakeVisible(qSlider);

        qTitle.setJustificationType(juce::Justification::centred);
        qTitle.setColour(juce::Label::textColourId, juce::Colour(0x80c0d8ff));
        qTitle.setFont(MontserratFont::getFont(10.0f, true));
        addAndMakeVisible(qTitle);

        // 5. Filter Type Dropdown (10 types from Pro-Q 4)
        auto typeNames = FilterType::getNames();
        for (int i = 0; i < typeNames.size(); ++i)
            typeBox.addItem(typeNames[i], i + 1);
        typeBox.setColour(juce::ComboBox::backgroundColourId, juce::Colour(0x203b5fd9));
        typeBox.setColour(juce::ComboBox::textColourId, juce::Colour(0xffc8d8ff));
        typeBox.setColour(juce::ComboBox::outlineColourId, juce::Colour(0x404f7af5));
        typeBox.onChange = [this]() {
            if (isAttaching) return;
            updateFilterTypeSpecificControls();
            int type = typeBox.getSelectedId() - 1;
            if (!FilterType::hasGain(type) && currentBand >= 0)
            {
                juce::String prefix = "band" + juce::String(currentBand + 1) + "_";
                if (auto* gainParam = processor.getAPVTS().getParameter(prefix + "gain"))
                    gainParam->setValueNotifyingHost(gainParam->getNormalisableRange().convertTo0to1(0.0f));
            }
            processor.triggerAutoGainRematch();
        };
        addAndMakeVisible(typeBox);

        // 6. Filter Slope Dropdown (up to Brickwall)
        auto slopeNames = FilterSlope::getNames();
        for (int i = 0; i < slopeNames.size(); ++i)
            slopeBox.addItem(slopeNames[i], i + 1);
        slopeBox.setColour(juce::ComboBox::backgroundColourId, juce::Colour(0x203b5fd9));
        slopeBox.setColour(juce::ComboBox::textColourId, juce::Colour(0xffc8d8ff));
        slopeBox.setColour(juce::ComboBox::outlineColourId, juce::Colour(0x404f7af5));
        slopeBox.onChange = [this]() {
            if (isAttaching) return;
            processor.triggerAutoGainRematch();
        };
        addAndMakeVisible(slopeBox);

        // 9. Power / Bypass Band Button
        powerButton.setColour(juce::TextButton::buttonColourId, juce::Colour(0x00000000));
        powerButton.setTooltip("Bypass this band");
        powerButton.onClick = [this]() {
            if (currentBand >= 0 && currentBand < QiviFrequencyAudioProcessor::maxBands)
            {
                juce::String prefix = "band" + juce::String(currentBand + 1) + "_";
                auto* bypassParam = processor.getAPVTS().getParameter(prefix + "bypassed");
                auto* enParam = processor.getAPVTS().getParameter(prefix + "enabled");

                float curBypass = bypassParam ? bypassParam->getValue() : 0.0f;
                float newBypass = (curBypass > 0.5f) ? 0.0f : 1.0f;

                if (bypassParam) bypassParam->setValueNotifyingHost(newBypass);
                if (enParam) enParam->setValueNotifyingHost(newBypass > 0.5f ? 0.0f : 1.0f);

                processor.triggerLinearPhaseUpdate();
                processor.triggerAutoGainRematch();
                repaint();
            }
        };
        addAndMakeVisible(powerButton);

        // 10. Previous `<` & Next `>` band navigation
        prevBandButton.setButtonText("<");
        prevBandButton.setColour(juce::TextButton::buttonColourId, juce::Colour(0x00000000));
        prevBandButton.setColour(juce::TextButton::textColourOffId, juce::Colour(0x80c0d8ff));
        prevBandButton.onClick = [this]() { stepBand(-1); };
        addAndMakeVisible(prevBandButton);

        bandNameLabel.setJustificationType(juce::Justification::centred);
        bandNameLabel.setColour(juce::Label::textColourId, juce::Colour(0xffc8d8ff));
        bandNameLabel.setFont(MontserratFont::getFont(11.0f, true));
        addAndMakeVisible(bandNameLabel);

        nextBandButton.setButtonText(">");
        nextBandButton.setColour(juce::TextButton::buttonColourId, juce::Colour(0x00000000));
        nextBandButton.setColour(juce::TextButton::textColourOffId, juce::Colour(0x80c0d8ff));
        nextBandButton.onClick = [this]() { stepBand(1); };
        addAndMakeVisible(nextBandButton);

        // 10c. Placement Quick Cycle Button (Stereo -> Mid -> Side -> Left -> Right)
        placementButton.setColour(juce::TextButton::buttonColourId, juce::Colour(0x00000000));
        placementButton.setButtonText("");
        placementButton.setTooltip("Stereo Placement (click to cycle Stereo, Mid, Side, Left, Right)");
        placementButton.onClick = [this]() {
            if (currentBand >= 0 && currentBand < QiviFrequencyAudioProcessor::maxBands)
            {
                juce::String prefix = "band" + juce::String(currentBand + 1) + "_";
                if (auto* param = processor.getAPVTS().getParameter(prefix + "stereo"))
                {
                    int curPlacement = curStereoParam != nullptr ? static_cast<int>(curStereoParam->load())
                        : static_cast<int>(processor.getAPVTS().getRawParameterValue(prefix + "stereo")->load());
                    int nextPlacement = (curPlacement + 1) % StereoPlacement::NumPlacements;
                    param->setValueNotifyingHost(param->getNormalisableRange().convertTo0to1(static_cast<float>(nextPlacement)));
                    processor.triggerLinearPhaseUpdate();
                    processor.pushUndoSnapshot();
                    repaint();
                }
            }
        };
        addAndMakeVisible(placementButton);

        // 10b. Band Solo Button (Headphone icon)
        soloButton.setColour(juce::TextButton::buttonColourId, juce::Colour(0x00000000));
        soloButton.setTooltip("Solo audition band (click to toggle)");
        soloButton.onClick = [this]() {
            if (currentBand >= 0)
            {
                if (processor.getSoloBand() == currentBand)
                    processor.setSolo(-1, 0.0f);
                else
                    processor.setSolo(currentBand, 0.0f);
            }
            else
            {
                processor.setSolo(-1, 0.0f);
            }
            repaint();
        };
        addAndMakeVisible(soloButton);

        // 11. Delete Button
        deleteButton.setColour(juce::TextButton::buttonColourId, juce::Colour(0x00000000));
        deleteButton.setColour(juce::TextButton::textColourOffId, juce::Colour(0x80f87171));
        deleteButton.setTooltip("Delete selected band(s)");
        deleteButton.onClick = [this]() {
            if (onDeleteSelected)
            {
                onDeleteSelected();
            }
            else if (currentBand >= 0)
            {
                int b = currentBand;
                processor.removeBand(b);
                if (onDelete) onDelete(b);
            }
        };
        addAndMakeVisible(deleteButton);

        // 12. Close Button
        closeButton.setColour(juce::TextButton::buttonColourId, juce::Colour(0x00000000));
        closeButton.setColour(juce::TextButton::textColourOffId, juce::Colour(0x80c0d8ff));
        closeButton.setTooltip("Close panel");
        closeButton.onClick = [this]() {
            detachBand();
            if (onClose) onClose();
        };
        addAndMakeVisible(closeButton);
    }

    ~BandControlPanel() override
    {
        stopTimer();
        detachBand(true);
    }

    void attachToBand(int bandIndex)
    {
        if (bandIndex < 0 || bandIndex >= QiviFrequencyAudioProcessor::maxBands)
        {
            detachBand();
            return;
        }

        isAttaching = true;

        // Reset all previous attachments FIRST to prevent old attachments from receiving
        // parameter changes and overwriting previous bands
        freqAttach.reset();
        gainAttach.reset();
        qAttach.reset();
        typeAttach.reset();
        slopeAttach.reset();

        currentBand = bandIndex;
        juce::String prefix = "band" + juce::String(bandIndex + 1) + "_";

        auto& apvts = processor.getAPVTS();
        curStereoParam = apvts.getRawParameterValue(prefix + "stereo");
        curBypassedParam = apvts.getRawParameterValue(prefix + "bypassed");
        curEnabledParam = apvts.getRawParameterValue(prefix + "enabled");
        curGainQParam = apvts.getRawParameterValue(prefix + "gain_q");

        freqAttach = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>(apvts, prefix + "freq", freqSlider);
        gainAttach = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>(apvts, prefix + "gain", gainSlider);
        qAttach = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>(apvts, prefix + "q", qSlider);
        typeAttach = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment>(apvts, prefix + "type", typeBox);
        slopeAttach = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment>(apvts, prefix + "slope", slopeBox);

        bandNameLabel.setText(juce::String(bandIndex + 1), juce::dontSendNotification);

        updateFilterTypeSpecificControls();

        // Smooth fade-in animation
        targetAlpha = 1.0f;
        if (!isVisible() || currentAlpha < 0.05f)
        {
            currentAlpha = 0.0f;
            setAlpha(0.0f);
            setVisible(true);
        }
        isFading = true;
        startTimerHz(60);
        repaint();

        isAttaching = false;
    }

    void startFadeOut(std::function<void()> onComplete = nullptr)
    {
        if (!isVisible() && currentAlpha <= 0.0f)
        {
            if (onComplete) onComplete();
            return;
        }
        onFadeOutComplete = std::move(onComplete);
        targetAlpha = 0.0f;
        isFading = true;
        startTimerHz(60);
    }

    void detachBand(bool immediate = false)
    {
        if (immediate)
        {
            stopTimer();
            isFading = false;
            currentAlpha = 0.0f;
            setAlpha(0.0f);
            setVisible(false);
            freqAttach.reset();
            gainAttach.reset();
            qAttach.reset();
            typeAttach.reset();
            slopeAttach.reset();
            curStereoParam = nullptr;
            curBypassedParam = nullptr;
            curEnabledParam = nullptr;
            curGainQParam = nullptr;
            currentBand = -1;
            return;
        }

        startFadeOut();
    }

    void timerCallback() override
    {
        const float step = 0.12f; // Smooth synchronous fade at 60Hz (~120-150ms)
        if (currentAlpha < targetAlpha)
        {
            currentAlpha = std::min(1.0f, currentAlpha + step);
            setAlpha(currentAlpha);
            if (currentAlpha >= 1.0f)
            {
                isFading = false;
                stopTimer();
            }
        }
        else if (currentAlpha > targetAlpha)
        {
            currentAlpha = std::max(0.0f, currentAlpha - step);
            setAlpha(currentAlpha);
            if (currentAlpha <= 0.0f)
            {
                isFading = false;
                stopTimer();
                setVisible(false);
                freqAttach.reset();
                gainAttach.reset();
                qAttach.reset();
                typeAttach.reset();
                slopeAttach.reset();
                curStereoParam = nullptr;
                curBypassedParam = nullptr;
                curEnabledParam = nullptr;
                curGainQParam = nullptr;
                currentBand = -1;
                if (onFadeOutComplete)
                {
                    auto cb = std::move(onFadeOutComplete);
                    cb();
                }
            }
        }
        else
        {
            stopTimer();
        }
    }

    int getCurrentBand() const noexcept { return currentBand; }

    std::function<void()> onClose;
    std::function<void(int)> onDelete;
    std::function<void()> onDeleteSelected;
    std::function<void(int)> onSelectBand;

    void paint(juce::Graphics& g) override
    {
        auto bounds = getLocalBounds().toFloat();

        // 1. Drop shadow
        g.setColour(juce::Colour(0x90000000));
        g.fillRoundedRectangle(bounds.translated(0.0f, 3.5f), 12.0f);

        // 2. Chassis background — modern obsidian dark glass (alpha ~0.92, Requirement 2)
        juce::ColourGradient bgGrad(juce::Colour(QiviTheme::bgPanelTop), bounds.getCentreX(), bounds.getY(),
                                    juce::Colour(QiviTheme::bgPanelBottom), bounds.getCentreX(), bounds.getBottom(), false);
        g.setGradientFill(bgGrad);
        g.fillRoundedRectangle(bounds, 12.0f);

        // 3. Ultra-thin translucent white/silver border (~0.10 opacity, 0.8px stroke)
        g.setColour(juce::Colour(QiviTheme::borderSubtle));
        g.drawRoundedRectangle(bounds.reduced(0.5f), 12.0f, 0.8f);

        // 3b. Sleek accent bar at the top edge in band color (Requirement 2)
        int currentPlacement = StereoPlacement::Stereo;
        if (curStereoParam != nullptr)
            currentPlacement = static_cast<int>(curStereoParam->load());
        else if (currentBand >= 0)
        {
            juce::String prefix = "band" + juce::String(currentBand + 1) + "_";
            if (auto* sp = processor.getAPVTS().getRawParameterValue(prefix + "stereo"))
                currentPlacement = static_cast<int>(sp->load());
        }
        juce::Colour bandCol = StereoPlacement::getPlacementColour(currentPlacement);
        juce::Path topAccent;
        topAccent.addRoundedRectangle(bounds.getX() + 20.0f, bounds.getY() + 1.0f, bounds.getWidth() - 40.0f, 2.0f, 1.0f);
        g.setColour(bandCol.withAlpha(0.85f));
        g.fillPath(topAccent);

        // 4. Subtle top sheen
        juce::ColourGradient sheen(juce::Colour(0x18ffffff), 0.0f, bounds.getY(),
                                   juce::Colour(0x00000000), 0.0f, bounds.getY() + 35.0f, false);
        g.setGradientFill(sheen);
        g.fillRoundedRectangle(bounds.reduced(1.0f), 11.0f);

        // 5. Draw Power Icon
        if (currentBand >= 0)
        {
            auto pRect = powerButton.getBounds().toFloat();
            float pcx = pRect.getCentreX(), pcy = pRect.getCentreY();
            float pr = 6.5f;
            juce::Path pwr;
            pwr.addCentredArc(pcx, pcy, pr, pr, 0.0f, 0.6f, juce::MathConstants<float>::twoPi - 0.6f, true);
            pwr.startNewSubPath(pcx, pcy - pr - 1.8f);
            pwr.lineTo(pcx, pcy - 1.2f);

            bool isBypassed = false;
            if (curBypassedParam != nullptr)
                isBypassed = curBypassedParam->load() > 0.5f;
            else if (curEnabledParam != nullptr)
                isBypassed = curEnabledParam->load() < 0.5f;
            else
            {
                juce::String prefix = "band" + juce::String(currentBand + 1) + "_";
                if (auto* bp = processor.getAPVTS().getRawParameterValue(prefix + "bypassed"))
                    isBypassed = bp->load() > 0.5f;
                else if (auto* ep = processor.getAPVTS().getRawParameterValue(prefix + "enabled"))
                    isBypassed = ep->load() < 0.5f;
            }

            g.setColour(isBypassed ? juce::Colour(0xffef4444) : bandCol); // Red glow when bypassed!
            g.strokePath(pwr, juce::PathStrokeType(1.6f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        }

        // 6. Draw Gain-Q Interaction Icon (small interlocking gears)
        {
            auto gqRect = gainQButton.getBounds().toFloat();
            float gqX = gqRect.getCentreX(), gqY = gqRect.getCentreY();
            bool isGQ = false;
            if (curGainQParam != nullptr)
                isGQ = curGainQParam->load() > 0.5f;
            else if (currentBand >= 0)
            {
                juce::String prefix = "band" + juce::String(currentBand + 1) + "_";
                if (auto* p = processor.getAPVTS().getRawParameterValue(prefix + "gain_q"))
                    isGQ = p->load() > 0.5f;
            }
            g.setColour(isGQ ? juce::Colour(0xff5de5ff) : juce::Colour(0x4080a0c0));
            // Two small interlocking circles
            g.drawEllipse(gqX - 5.5f, gqY - 3.5f, 7.0f, 7.0f, 1.2f);
            g.drawEllipse(gqX - 1.5f, gqY - 3.5f, 7.0f, 7.0f, 1.2f);
        }

        // 7. Draw Delete (trash) button
        auto dRect = deleteButton.getBounds().toFloat();
        bool isDelHover = deleteButton.isMouseOver();
        g.setColour(isDelHover ? juce::Colour(0x28f87171) : juce::Colour(0x14f87171));
        g.fillRoundedRectangle(dRect, 5.0f);
        g.setColour(isDelHover ? juce::Colour(0x60f87171) : juce::Colour(0x30f87171));
        g.drawRoundedRectangle(dRect.reduced(0.5f), 5.0f, 0.8f);

        float dcx = dRect.getCentreX(), dcy = dRect.getCentreY();
        juce::Path trash;
        trash.startNewSubPath(dcx - 6.0f, dcy - 4.5f);
        trash.lineTo(dcx + 6.0f, dcy - 4.5f);
        trash.startNewSubPath(dcx - 4.5f, dcy - 4.5f);
        trash.lineTo(dcx - 3.8f, dcy + 6.0f);
        trash.lineTo(dcx + 3.8f, dcy + 6.0f);
        trash.lineTo(dcx + 4.5f, dcy - 4.5f);
        g.setColour(isDelHover ? juce::Colour(0xfff87171) : juce::Colour(0xb0f87171));
        g.strokePath(trash, juce::PathStrokeType(1.4f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

        // 8. Draw Close [x] icon
        auto cRect = closeButton.getBounds().toFloat();
        bool isCloseHover = closeButton.isMouseOver();
        if (isCloseHover)
        {
            g.setColour(juce::Colour(0x20ffffff));
            g.fillRoundedRectangle(cRect, 4.0f);
        }
        float ccx = cRect.getCentreX(), ccy = cRect.getCentreY();
        float cs = 4.0f;
        juce::Path xp;
        xp.startNewSubPath(ccx - cs, ccy - cs);
        xp.lineTo(ccx + cs, ccy + cs);
        xp.startNewSubPath(ccx + cs, ccy - cs);
        xp.lineTo(ccx - cs, ccy + cs);
        g.setColour(isCloseHover ? juce::Colours::white : juce::Colour(0x80c0d8ff));
        g.strokePath(xp, juce::PathStrokeType(1.4f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

        // 9. Draw Solo headphone icon
        if (!soloButton.getBounds().isEmpty())
        {
            auto sRect = soloButton.getBounds().toFloat();
            bool isSoloActive = (processor.getSoloBand() == currentBand);
            bool isSoloHover = soloButton.isMouseOver();
            if (isSoloActive)
            {
                g.setColour(juce::Colour(0xff38bdf8));
                g.fillRoundedRectangle(sRect, 5.0f);
            }
            else
            {
                g.setColour(isSoloHover ? juce::Colour(0x205de5ff) : juce::Colour(0x10ffffff));
                g.fillRoundedRectangle(sRect, 5.0f);
                g.setColour(isSoloHover ? juce::Colour(0x505de5ff) : juce::Colour(0x18ffffff));
                g.drawRoundedRectangle(sRect.reduced(0.5f), 5.0f, 0.8f);
            }
            float scx = sRect.getCentreX(), scy = sRect.getCentreY();
            float sr = 5.8f;
            juce::Path hp;
            hp.addCentredArc(scx, scy - 1.0f, sr, sr, 0.0f, -juce::MathConstants<float>::halfPi - 0.7f,
                             juce::MathConstants<float>::halfPi + 0.7f, true);
            g.setColour(isSoloActive ? juce::Colour(0xff080b16) : (isSoloHover ? juce::Colour(0xffe2e8f0) : juce::Colour(0xff5de5ff)));
            g.strokePath(hp, juce::PathStrokeType(1.5f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
            g.fillRect(scx - sr - 1.2f, scy - 2.2f, 2.4f, 5.0f);
            g.fillRect(scx + sr - 1.2f, scy - 2.2f, 2.4f, 5.0f);
        }

        // 10. Placement Pill Button (Stereo, Mid, Side, Left, Right)
        if (!placementButton.getBounds().isEmpty() && currentBand >= 0)
        {
            auto pRect = placementButton.getBounds().toFloat();
            juce::Colour col = bandCol;
            juce::String text = StereoPlacement::getShortName(currentPlacement);

            bool isHover = placementButton.isMouseOver();
            g.setColour(col.withAlpha(isHover ? 0.28f : 0.14f));
            g.fillRoundedRectangle(pRect, pRect.getHeight() * 0.5f);

            g.setColour(col.withAlpha(isHover ? 0.95f : 0.65f));
            g.drawRoundedRectangle(pRect.reduced(0.5f), pRect.getHeight() * 0.5f, 1.0f);

            g.setFont(MontserratFont::getFont(10.5f, true));
            g.setColour(col);
            g.drawText(text, pRect, juce::Justification::centred);
        }
    }

    void resized() override
    {
        // Panel size: 560 x 124
        // Left Section: Power (top-left), Shape & Slope
        powerButton.setBounds(14, 14, 24, 24);
        typeBox.setBounds(44, 20, 110, 28);
        slopeBox.setBounds(44, 62, 110, 28);

        // Center Section: FREQ, GAIN, Gain-Q button, Q
        // GAIN knob is 76px; FREQ and Q are 60px.
        // Vertical center of knobs is aligned at Y = 48:
        // - FREQ (60px): Y = 18 (18 + 30 = 48), height = 78 (knob 60 + textbox 18)
        // - GAIN (76px): Y = 10 (10 + 38 = 48), height = 94 (knob 76 + textbox 18) -> 10px clearance from top!
        // - Q (60px): Y = 18 (18 + 30 = 48), height = 78 (knob 60 + textbox 18)
        int knobSize = 60;
        int knobY = 18;
        int centerStartX = 168;

        freqSlider.setBounds(centerStartX, knobY, knobSize, knobSize + 18);
        freqTitle.setBounds(centerStartX, 98, knobSize, 14);

        int gainKnobSize = 76;
        int gainKnobY = 10;
        int gainX = 242;
        gainSlider.setBounds(gainX, gainKnobY, gainKnobSize, gainKnobSize + 18);
        gainTitle.setBounds(gainX, 104, gainKnobSize, 14);

        // Gain-Q button between GAIN and Q (centered at Y = 48)
        gainQButton.setBounds(321, 39, 18, 18);

        int qX = 344;
        qSlider.setBounds(qX, knobY, knobSize, knobSize + 18);
        qTitle.setBounds(qX, 98, knobSize, 14);

        // Right Section: Clean, spacious layout
        // Row 1 (top): Band Stepper < 1 >, Placement Pill Button, and Close [X] button
        prevBandButton.setBounds(414, 21, 20, 24);
        bandNameLabel.setBounds(434, 21, 26, 24);
        nextBandButton.setBounds(460, 21, 20, 24);
        placementButton.setBounds(484, 21, 36, 24);

        // Close button at top-right with clear margins
        closeButton.setBounds(526, 14, 20, 20);

        // Row 2 (bottom): Two equal-sized square buttons (34x34px) side-by-side
        soloButton.setBounds(428, 58, 34, 34);
        deleteButton.setBounds(470, 58, 34, 34);
    }

private:
    void stepBand(int direction)
    {
        if (currentBand < 0) return;
        auto params = processor.getCurrentBandParameters();

        // Collect all used band indices sorted by frequency (includes bypassed, skips deleted)
        std::vector<std::pair<float, int>> activeBands;
        for (int i = 0; i < QiviFrequencyAudioProcessor::maxBands; ++i)
        {
            if (params[static_cast<size_t>(i)].isUsed)
                activeBands.push_back({ params[static_cast<size_t>(i)].frequency, i });
        }
        std::sort(activeBands.begin(), activeBands.end());

        if (activeBands.empty()) return;

        int curIdx = 0;
        for (size_t i = 0; i < activeBands.size(); ++i)
        {
            if (activeBands[i].second == currentBand)
            {
                curIdx = static_cast<int>(i);
                break;
            }
        }

        int nextIdx = (curIdx + direction + static_cast<int>(activeBands.size())) % static_cast<int>(activeBands.size());
        int targetBand = activeBands[static_cast<size_t>(nextIdx)].second;

        attachToBand(targetBand);
        if (onSelectBand) onSelectBand(targetBand);
    }

    void updateFilterTypeSpecificControls()
    {
        int type = typeBox.getSelectedId() - 1;
        bool hasGain = FilterType::hasGain(type);
        gainSlider.setEnabled(hasGain);
        gainSlider.setAlpha(hasGain ? 1.0f : 0.22f);
        gainTitle.setAlpha(hasGain ? 1.0f : 0.35f);

        bool hasSlope = (type == FilterType::LowCut || type == FilterType::HighCut || type == FilterType::AllPass);
        slopeBox.setEnabled(hasSlope);
        slopeBox.setAlpha(hasSlope ? 1.0f : 0.45f);

        gainQButton.setEnabled(type == FilterType::Bell);
        gainQButton.setAlpha(type == FilterType::Bell ? 1.0f : 0.3f);
    }

    QiviFrequencyAudioProcessor& processor;
    int currentBand = -1;

    std::atomic<float>* curStereoParam = nullptr;
    std::atomic<float>* curBypassedParam = nullptr;
    std::atomic<float>* curEnabledParam = nullptr;
    std::atomic<float>* curGainQParam = nullptr;

    ModernRotarySlider freqSlider, gainSlider, qSlider;
    juce::Label freqTitle { "", "FREQ" }, gainTitle { "", "GAIN" }, qTitle { "", "Q" };
    juce::ComboBox typeBox, slopeBox;
    juce::TextButton powerButton, gainQButton, deleteButton, closeButton, soloButton;
    juce::TextButton prevBandButton, nextBandButton, placementButton;
    juce::Label bandNameLabel;

    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> freqAttach;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> gainAttach;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> qAttach;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> typeAttach;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> slopeAttach;

    float currentAlpha = 0.0f;
    float targetAlpha = 0.0f;
    bool isFading = false;
    bool isAttaching = false;
    std::function<void()> onFadeOutComplete;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(BandControlPanel)
};
