#include "PluginProcessor.h"
#include "PluginEditor.h"

QiviFrequencyAudioProcessorEditor::QiviFrequencyAudioProcessorEditor(QiviFrequencyAudioProcessor& p)
    : AudioProcessorEditor(&p),
      audioProcessor(p),
      eqCurve(audioProcessor, spectrumAnalyzer),
      bandControlPanel(audioProcessor)
{
    setOpaque(true);
    setLookAndFeel(&customLookAndFeel);
    eqCurve.setLookAndFeel(&customLookAndFeel);
    bandControlPanel.setLookAndFeel(&customLookAndFeel);

    // Cache atomic parameter pointers once for zero-lookup 60Hz loop
    cachedAnalyzerModeParam = audioProcessor.getAPVTS().getRawParameterValue("analyzer_mode");
    cachedPhaseVisionParam = audioProcessor.getAPVTS().getRawParameterValue("phase_vision");
    cachedAnalyzerTiltParam = audioProcessor.getAPVTS().getRawParameterValue("analyzer_tilt");
    cachedBypassParam = audioProcessor.getAPVTS().getRawParameterValue("bypass");
    cachedPhaseModeParam = audioProcessor.getAPVTS().getRawParameterValue("phase_mode");

    // Load custom logo image from BinaryData
    logoImage = juce::ImageFileFormat::loadFrom(BinaryData::logo_png, BinaryData::logo_pngSize);

    // 1. Main EQ Canvas
    addAndMakeVisible(eqCurve);

    // 2b. Undo, Redo, A/B Switch, Copy (FabFilter Pro-Q 4)
    undoButton.setColour(juce::TextButton::buttonColourId, juce::Colour(0x00000000));
    undoButton.setTooltip("Undo (Ctrl+Z)");
    undoButton.onClick = [this]() {
        audioProcessor.performUndo();
        updateUndoRedoButtons();
        updateABButtons();
        eqCurve.repaint();
        repaint();
    };
    addAndMakeVisible(undoButton);

    redoButton.setColour(juce::TextButton::buttonColourId, juce::Colour(0x00000000));
    redoButton.setTooltip("Redo (Ctrl+Y / Ctrl+Shift+Z)");
    redoButton.onClick = [this]() {
        audioProcessor.performRedo();
        updateUndoRedoButtons();
        updateABButtons();
        eqCurve.repaint();
        repaint();
    };
    addAndMakeVisible(redoButton);

    abButton.setColour(juce::TextButton::buttonColourId, juce::Colour(0x00000000));
    abButton.setTooltip("A/B State Switch: Toggle between EQ states A and B");
    abButton.onClick = [this]() {
        audioProcessor.switchAB();
        updateUndoRedoButtons();
        updateABButtons();
        eqCurve.repaint();
        repaint();
    };
    addAndMakeVisible(abButton);

    copyButton.setColour(juce::TextButton::buttonColourId, juce::Colour(0x00000000));
    copyButton.setTooltip("Copy: Copy active state to inactive state");
    copyButton.onClick = [this]() {
        audioProcessor.copyAB();
        repaint();
    };
    addAndMakeVisible(copyButton);

    blindButton.setButtonText("Blind");
    blindButton.setColour(juce::TextButton::buttonColourId, juce::Colour(0x00000000));
    blindButton.setColour(juce::TextButton::textColourOffId, juce::Colour(0xffc5d4ea));
    blindButton.setTooltip("True Blind A/B Test - Compare Option 1 vs Option 2 with visual bias removed");
    blindButton.onClick = [this]() {
        if (audioProcessor.isBlindTestActive())
            audioProcessor.cancelBlindTest();
        else
            audioProcessor.startBlindTest();
        updateBlindButton();
        eqCurve.repaint();
    };
    addAndMakeVisible(blindButton);

    juce::Component::SafePointer<QiviFrequencyAudioProcessorEditor> safeThis(this);
    audioProcessor.onUndoRedoChanged = [safeThis]() {
        if (safeThis == nullptr) return;
        safeThis->updateUndoRedoButtons();
        safeThis->updateABButtons();
        safeThis->updateBlindButton();
        safeThis->eqCurve.repaint();
        safeThis->repaint();
    };

    updateUndoRedoButtons();
    updateABButtons();
    updateBlindButton();

    // 3. Piano Roll Toggle Button (Crisp vector icon drawn in paint())
    pianoRollButton.setButtonText("");
    pianoRollButton.setColour(juce::TextButton::buttonColourId, juce::Colour(0x00000000));
    pianoRollButton.setTooltip("Toggle Piano Roll frequency display");
    pianoRollButton.onClick = [this]() {
        bool newState = !eqCurve.isPianoRollVisible();
        eqCurve.setPianoRollVisible(newState);
        eqCurve.resized();
        resized();
        repaint();
    };
    addAndMakeVisible(pianoRollButton);

    // 4. Global Bypass Button
    bypassButton.setButtonText("");
    bypassButton.setColour(juce::TextButton::buttonColourId, juce::Colour(0x00000000));
    bypassButton.setColour(juce::TextButton::buttonOnColourId, juce::Colour(0x00000000));
    bypassButton.setTooltip("Bypass EQ");
    bypassButton.onClick = [this]() {
        bypassed = !bypassed;
        if (auto* param = audioProcessor.getAPVTS().getParameter("bypass"))
        {
            param->setValueNotifyingHost(bypassed ? 1.0f : 0.0f);
        }
        repaint();
    };
    addAndMakeVisible(bypassButton);

    // Sync initial bypass state
    if (auto* bpVal = audioProcessor.getAPVTS().getRawParameterValue("bypass"))
        bypassed = bpVal->load() > 0.5f;

    // 5. Phase Mode Box (Zero Latency, Natural Phase, Linear Phase)
    // Styled cleanly with transparent background inside the unified [ Phase | Analyzer ] section
    auto phases = PhaseMode::getNames();
    for (int i = 0; i < phases.size(); ++i)
        phaseModeBox.addItem(phases[i], i + 1);
    phaseModeBox.setSelectedId(1, juce::dontSendNotification);
    phaseModeBox.setColour(juce::ComboBox::backgroundColourId, juce::Colour(0x00000000));
    phaseModeBox.setColour(juce::ComboBox::outlineColourId, juce::Colour(0x00000000));
    phaseModeBox.onChange = [this]() {
        audioProcessor.updateHostLatency();
        audioProcessor.triggerLinearPhaseUpdate();
        resized();
        repaint();
    };
    addAndMakeVisible(phaseModeBox);
    phaseAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment>(
        audioProcessor.getAPVTS(), "phase_mode", phaseModeBox);

    // 5b. Linear Phase Resolution Box (Low, Medium, High, Very High, Maximum - Pro-Q 4 Manual page 31 & 32)
    auto resNames = LinearPhaseResolution::getNames();
    for (int i = 0; i < resNames.size(); ++i)
        linearResolutionBox.addItem(resNames[i], i + 1);
    linearResolutionBox.setSelectedId(2, juce::dontSendNotification);
    linearResolutionBox.setColour(juce::ComboBox::backgroundColourId, juce::Colour(0x00000000));
    linearResolutionBox.setColour(juce::ComboBox::outlineColourId, juce::Colour(0x00000000));
    linearResolutionBox.onChange = [this]() {
        audioProcessor.updateHostLatency();
        audioProcessor.triggerLinearPhaseUpdate();
    };
    addChildComponent(linearResolutionBox);
    linearResAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment>(
        audioProcessor.getAPVTS(), "linear_resolution", linearResolutionBox);

    // 6. Integrated Analyzer Button (Mode + Spectrum Tilt in one menu)
    analyzerButton.setColour(juce::TextButton::buttonColourId, juce::Colour(0x00000000));
    analyzerButton.setColour(juce::TextButton::textColourOffId, juce::Colour(0x00000000));
    analyzerButton.setColour(juce::TextButton::textColourOnId, juce::Colour(0x00000000));
    updateAnalyzerButtonText();
    analyzerButton.onClick = [this]() {
        showAnalyzerMenu();
    };
    addAndMakeVisible(analyzerButton);

    // 6b. Audition Monitor: Solo Mid and Solo Side buttons (Coral Red for Mid, Golden Amber for Side)
    soloMidButton.setButtonText("M");
    soloMidButton.setClickingTogglesState(true);
    soloMidButton.setColour(juce::TextButton::buttonColourId, juce::Colour(0x10ffffff));
    soloMidButton.setColour(juce::TextButton::buttonOnColourId, juce::Colour(0x35f87171)); // Coral Red glow
    soloMidButton.setColour(juce::TextButton::textColourOffId, juce::Colour(0xff94a3b8));
    soloMidButton.setColour(juce::TextButton::textColourOnId, juce::Colour(0xfff87171));
    soloMidButton.setTooltip("Solo Mid (Monitor Mono)");
    soloMidButton.onClick = [this]() {
        bool newState = soloMidButton.getToggleState();
        audioProcessor.setSoloMid(newState);
        updateAuditionButtons();
    };
    addAndMakeVisible(soloMidButton);

    soloSideButton.setButtonText("S");
    soloSideButton.setClickingTogglesState(true);
    soloSideButton.setColour(juce::TextButton::buttonColourId, juce::Colour(0x10ffffff));
    soloSideButton.setColour(juce::TextButton::buttonOnColourId, juce::Colour(0x35fbbf24)); // Golden Amber glow
    soloSideButton.setColour(juce::TextButton::textColourOffId, juce::Colour(0xff94a3b8));
    soloSideButton.setColour(juce::TextButton::textColourOnId, juce::Colour(0xfffbbf24));
    soloSideButton.setTooltip("Solo Side (Monitor Stereo difference)");
    soloSideButton.onClick = [this]() {
        bool newState = soloSideButton.getToggleState();
        audioProcessor.setSoloSide(newState);
        updateAuditionButtons();
    };
    addAndMakeVisible(soloSideButton);

    // 6c. Phase-Vision Spectrum Button
    phaseVisionButton.setButtonText("Phase-Vision Spectrum");
    phaseVisionButton.setClickingTogglesState(true);
    phaseVisionButton.setColour(juce::TextButton::buttonColourId, juce::Colour(0x00000000));
    phaseVisionButton.setColour(juce::TextButton::buttonOnColourId, juce::Colour(0x00000000));
    phaseVisionButton.setColour(juce::TextButton::textColourOffId, juce::Colour(0x00000000));
    phaseVisionButton.setColour(juce::TextButton::textColourOnId, juce::Colour(0x00000000));
    phaseVisionButton.setTooltip("Phase-Vision Spectrum - Real-time frequency phase correlation map");
    phaseVisionAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment>(
        audioProcessor.getAPVTS(), "phase_vision", phaseVisionButton);
    phaseVisionButton.onClick = [this]() {
        if (phaseVisionButton.getToggleState())
        {
            if (cachedAnalyzerModeParam != nullptr)
            {
                int mode = static_cast<int>(cachedAnalyzerModeParam->load());
                if (mode == 0 || mode == 1)
                {
                    if (auto* amParam = audioProcessor.getAPVTS().getParameter("analyzer_mode"))
                    {
                        amParam->setValueNotifyingHost(amParam->getNormalisableRange().convertTo0to1(3.0f));
                        updateAnalyzerButtonText();
                    }
                }
            }
        }
        eqCurve.repaint();
        repaint();
    };
    addAndMakeVisible(phaseVisionButton);

    // 7. Output Gain Rotary Knob (Round & Modern like FabFilter)
    outputGainSlider.setSliderStyle(juce::Slider::RotaryHorizontalVerticalDrag);
    outputGainSlider.setTextBoxStyle(juce::Slider::NoTextBox, true, 0, 0);
    outputGainSlider.setDoubleClickReturnValue(true, 0.0);
    outputGainSlider.setScrollWheelEnabled(true);
    outputGainSlider.setTooltip("Output Level (Double-click: 0 dB, Scroll: Adjust)");
    addAndMakeVisible(outputGainSlider);
    outputAttachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>(
        audioProcessor.getAPVTS(), "output_gain", outputGainSlider);

    outputGainLabel.setJustificationType(juce::Justification::centred);
    outputGainLabel.setColour(juce::Label::textColourId, juce::Colour(0xffc8d8ff));
    outputGainLabel.setFont(MontserratFont::getFont(10.5f, true));
    addAndMakeVisible(outputGainLabel);

    outputGainSlider.onValueChange = [this]() {
        double val = outputGainSlider.getValue();
        if (std::abs(val) < 0.05) val = 0.0;
        outputGainLabel.setText((val >= 0.0 ? "+" : "") + juce::String(val, 1) + " dB", juce::dontSendNotification);
    };
    outputGainLabel.setText("+0.0 dB", juce::dontSendNotification);

    // 7b. Smart Auto-Gain Button, Re-measure Button & Compensation Readout
    autoGainButton.setButtonText("Auto");
    autoGainButton.setClickingTogglesState(true);
    autoGainButton.setColour(juce::TextButton::buttonColourId, juce::Colour(0x10ffffff));
    autoGainButton.setColour(juce::TextButton::buttonOnColourId, juce::Colour(0x2838bdf8));
    autoGainButton.setColour(juce::TextButton::textColourOffId, juce::Colour(0xffa0b8d8));
    autoGainButton.setColour(juce::TextButton::textColourOnId, juce::Colour(0xff38bdf8));
    autoGainButton.setTooltip("Smart Auto-Gain (Measure & Lock) - Matches Pre-EQ and Post-EQ loudness and locks fixed dB value");
    autoGainAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment>(
        audioProcessor.getAPVTS(), "auto_gain", autoGainButton);
    addAndMakeVisible(autoGainButton);

    autoGainRematchButton.setButtonText(""); // Crisp vector refresh icon drawn in paint()
    autoGainRematchButton.setColour(juce::TextButton::buttonColourId, juce::Colour(0x00000000));
    autoGainRematchButton.setTooltip("Re-measure Auto-Gain (Match loudness now)");
    autoGainRematchButton.onClick = [this]() {
        audioProcessor.triggerAutoGainRematch();
        repaint();
    };
    addChildComponent(autoGainRematchButton);

    autoGainLabel.setJustificationType(juce::Justification::centredLeft);
    autoGainLabel.setColour(juce::Label::textColourId, juce::Colour(0xff38bdf8));
    autoGainLabel.setFont(MontserratFont::getFont(10.0f, true));
    autoGainLabel.setText("", juce::dontSendNotification);
    addAndMakeVisible(autoGainLabel);

    bool initialAgOn = autoGainButton.getToggleState();
    autoGainLabel.setVisible(initialAgOn);
    autoGainRematchButton.setVisible(initialAgOn);
    lastAutoGainLayoutState = initialAgOn;

    // 8. Floating Band Control Panel (Docked at bottom center)
    addChildComponent(bandControlPanel);

    eqCurve.onBandSelected = [this](int band) {
        if (band >= 0)
            bandControlPanel.attachToBand(band);
        else
            bandControlPanel.detachBand();
    };

    eqCurve.onRangeAutoExpanded = [this](float r) {
        if (r >= 30.0f)
        {
            if (auto* p = audioProcessor.getAPVTS().getParameter("display_range"))
                p->setValueNotifyingHost(p->getNormalisableRange().convertTo0to1(3.0f));
        }
    };

    bandControlPanel.onClose = [this]() {
        eqCurve.setSelectedBand(-1);
    };

    bandControlPanel.onDelete = [this](int b) {
        audioProcessor.removeBand(b);
        int nextBand = audioProcessor.findAnotherUsedBand(b);
        if (nextBand >= 0)
        {
            eqCurve.setSelectedBand(nextBand);
            bandControlPanel.attachToBand(nextBand);
        }
        else
        {
            eqCurve.setSelectedBand(-1);
            bandControlPanel.detachBand();
        }
    };

    bandControlPanel.onDeleteSelected = [this]() {
        auto sel = eqCurve.getSelectedBands();
        if (sel.empty() && bandControlPanel.getCurrentBand() >= 0)
            sel.push_back(bandControlPanel.getCurrentBand());

        for (int b : sel)
        {
            if (b >= 0 && b < QiviFrequencyAudioProcessor::maxBands)
                audioProcessor.removeBand(b);
        }

        int nextBand = audioProcessor.findAnotherUsedBand(-1);
        if (nextBand >= 0)
        {
            eqCurve.setSelectedBand(nextBand);
            bandControlPanel.attachToBand(nextBand);
        }
        else
        {
            eqCurve.setSelectedBand(-1);
            bandControlPanel.detachBand();
        }
    };

    bandControlPanel.onSelectBand = [this](int b) {
        eqCurve.setSelectedBand(b);
    };

    // Window Setup
    setSize(1020, 640);
    setResizable(true, true);
    setResizeLimits(880, 500, 1920, 1200);

    // 60 FPS UI timer for Spectrum and Curves
    startTimerHz(60);
}

QiviFrequencyAudioProcessorEditor::~QiviFrequencyAudioProcessorEditor()
{
    stopTimer();
    audioProcessor.onUndoRedoChanged = nullptr;
    bandControlPanel.detachBand(true);
    setLookAndFeel(nullptr);
    eqCurve.setLookAndFeel(nullptr);
    bandControlPanel.setLookAndFeel(nullptr);
}

void QiviFrequencyAudioProcessorEditor::updateUndoRedoButtons()
{
    undoButton.setEnabled(audioProcessor.canUndo());
    redoButton.setEnabled(audioProcessor.canRedo());
    repaint();
}

void QiviFrequencyAudioProcessorEditor::updateABButtons()
{
    repaint();
}

void QiviFrequencyAudioProcessorEditor::updateBlindButton()
{
    bool isBlind = audioProcessor.isBlindTestActive();
    if (isBlind != wasBlind)
    {
        wasBlind = isBlind;
        blindButton.setColour(juce::TextButton::buttonColourId, isBlind ? juce::Colour(0x35f59e0b) : juce::Colour(0x00000000));
        blindButton.setColour(juce::TextButton::textColourOffId, isBlind ? juce::Colour(0xfff59e0b) : juce::Colour(0xffc5d4ea));
        if (isBlind)
        {
            bandControlPanel.setVisible(false);
        }
    }
}

bool QiviFrequencyAudioProcessorEditor::keyPressed(const juce::KeyPress& key)
{
    if (audioProcessor.isBlindTestActive())
    {
        if (key == juce::KeyPress('1') || key == juce::KeyPress(juce::KeyPress::numberPad1))
        {
            audioProcessor.setBlindOption(1);
            eqCurve.repaint();
            return true;
        }
        if (key == juce::KeyPress('2') || key == juce::KeyPress(juce::KeyPress::numberPad2))
        {
            audioProcessor.setBlindOption(2);
            eqCurve.repaint();
            return true;
        }
        if (key == juce::KeyPress::escapeKey)
        {
            audioProcessor.cancelBlindTest();
            updateBlindButton();
            eqCurve.repaint();
            return true;
        }
    }

    bool isCmdOrCtrl = key.getModifiers().isCommandDown() || key.getModifiers().isCtrlDown();
    if (isCmdOrCtrl)
    {
        if (key.getKeyCode() == 'Z' || key.getKeyCode() == 'z')
        {
            if (key.getModifiers().isShiftDown())
                audioProcessor.performRedo();
            else
                audioProcessor.performUndo();
            updateUndoRedoButtons();
            updateABButtons();
            eqCurve.repaint();
            repaint();
            return true;
        }
        if (key.getKeyCode() == 'Y' || key.getKeyCode() == 'y')
        {
            audioProcessor.performRedo();
            updateUndoRedoButtons();
            updateABButtons();
            eqCurve.repaint();
            repaint();
            return true;
        }
    }
    return false;
}

void QiviFrequencyAudioProcessorEditor::updateAnalyzerButtonText()
{
    int currentMode = cachedAnalyzerModeParam != nullptr ? static_cast<int>(cachedAnalyzerModeParam->load()) : 3;

    juce::String modeName = "Pre+Post";
    if (currentMode == 0) modeName = "Off";
    else if (currentMode == 1) modeName = "Pre";
    else if (currentMode == 2) modeName = "Post";
    else if (currentMode == 3) modeName = "Pre+Post";

    juce::String newText = "Analyzer: " + modeName;
    if (analyzerButton.getButtonText() != newText)
    {
        analyzerButton.setButtonText(newText);
        eqCurve.setAnalyzerMode(currentMode);
        repaint();
    }
}

void QiviFrequencyAudioProcessorEditor::showAnalyzerMenu()
{
    juce::PopupMenu menu;

    int currentMode = 3;
    if (auto* p = audioProcessor.getAPVTS().getRawParameterValue("analyzer_mode"))
        currentMode = static_cast<int>(p->load());

    int currentTilt = 3; // default 4.5 dB/oct
    if (auto* p = audioProcessor.getAPVTS().getRawParameterValue("analyzer_tilt"))
        currentTilt = static_cast<int>(p->load());

    juce::String tiltLabel = "4.5 dB/oct";
    if (currentTilt == 0) tiltLabel = "0 dB/oct";
    else if (currentTilt == 1) tiltLabel = "1.5 dB/oct";
    else if (currentTilt == 2) tiltLabel = "3 dB/oct";
    else if (currentTilt == 3) tiltLabel = "4.5 dB/oct";
    else if (currentTilt == 4) tiltLabel = "6 dB/oct";

    menu.addSectionHeader("ANALYZER MODE");
    menu.addItem(1, "Off", true, currentMode == 0);
    menu.addItem(2, "Pre", true, currentMode == 1);
    menu.addItem(3, "Post", true, currentMode == 2);
    menu.addItem(4, "Pre + Post", true, currentMode == 3);

    menu.addSeparator();

    juce::PopupMenu tiltSubMenu;
    tiltSubMenu.setLookAndFeel(&customLookAndFeel);
    tiltSubMenu.addItem(11, "0 dB/oct", true, currentTilt == 0);
    tiltSubMenu.addItem(12, "1.5 dB/oct", true, currentTilt == 1);
    tiltSubMenu.addItem(13, "3 dB/oct", true, currentTilt == 2);
    tiltSubMenu.addItem(14, "4.5 dB/oct (Default)", true, currentTilt == 3);
    tiltSubMenu.addItem(15, "6 dB/oct", true, currentTilt == 4);

    menu.addSubMenu("Tilt: " + tiltLabel, tiltSubMenu);

    menu.setLookAndFeel(&customLookAndFeel);
    juce::Component::SafePointer<QiviFrequencyAudioProcessorEditor> safeThis(this);
    menu.showMenuAsync(juce::PopupMenu::Options().withTargetComponent(&analyzerButton).withParentComponent(this),
        [safeThis](int result)
        {
            if (safeThis == nullptr) return;
            if (result >= 1 && result <= 4)
            {
                if (auto* param = safeThis->audioProcessor.getAPVTS().getParameter("analyzer_mode"))
                    param->setValueNotifyingHost(param->getNormalisableRange().convertTo0to1(static_cast<float>(result - 1)));
                safeThis->updateAnalyzerButtonText();
            }
            else if (result >= 11 && result <= 15)
            {
                if (auto* param = safeThis->audioProcessor.getAPVTS().getParameter("analyzer_tilt"))
                    param->setValueNotifyingHost(param->getNormalisableRange().convertTo0to1(static_cast<float>(result - 11)));
                safeThis->updateAnalyzerButtonText();
            }
            safeThis->repaint();
        });
}

void QiviFrequencyAudioProcessorEditor::timerCallback()
{
    double sr = audioProcessor.getSampleRate();
    if (sr <= 0.0) sr = 48000.0;
    spectrumAnalyzer.setSampleRate(static_cast<float>(sr));
    updateAnalyzerButtonText();

    // Sync footer layout if phase_mode changed via DAW automation
    bool isLinearNow = (cachedPhaseModeParam != nullptr && cachedPhaseModeParam->load(std::memory_order_relaxed) >= 2.0f);
    if (isLinearNow != lastIsLinearLayoutState)
    {
        lastIsLinearLayoutState = isLinearNow;
        resized();
        repaint();
    }

    int analyzerMode = cachedAnalyzerModeParam != nullptr ? static_cast<int>(cachedAnalyzerModeParam->load()) : 3;
    bool pvOn = cachedPhaseVisionParam != nullptr ? (cachedPhaseVisionParam->load() > 0.5f) : false;

    spectrumAnalyzer.setPhaseVisionEnabled(pvOn);

    if (analyzerMode > 0)
    {
        spectrumAnalyzer.updateFftData(audioProcessor.getFftPostQueue(), audioProcessor.getFftPreQueue());
        if (pvOn)
            spectrumAnalyzer.updatePhaseData(audioProcessor.getFftPostPhaseQueue());
    }

    if (cachedAnalyzerTiltParam != nullptr)
    {
        int tiltIdx = static_cast<int>(cachedAnalyzerTiltParam->load());
        float tiltSlope = 4.5f;
        switch (tiltIdx)
        {
            case 0: tiltSlope = 0.0f; break;
            case 1: tiltSlope = 1.5f; break;
            case 2: tiltSlope = 3.0f; break;
            case 3: tiltSlope = 4.5f; break;
            case 4: tiltSlope = 6.0f; break;
            default: tiltSlope = 4.5f; break;
        }
        if (std::abs(spectrumAnalyzer.getTiltSlope() - tiltSlope) > 0.01f)
            spectrumAnalyzer.setTiltSlope(tiltSlope);
    }

    audioProcessor.getBandParametersFast(cachedEditorParams);
    eqCurve.updateCurves(cachedEditorParams, sr);

    // Sync bypass state if changed from automation
    if (cachedBypassParam != nullptr)
    {
        bool curBp = cachedBypassParam->load() > 0.5f;
        if (curBp != bypassed)
        {
            bypassed = curBp;
            repaint();
        }
    }

    // Dynamic output gain text update (normalize -0.0 dB -> +0.0 dB)
    double val = outputGainSlider.getValue();
    if (std::abs(val) < 0.05) val = 0.0;
    juce::String txt = (val >= 0.0 ? "+" : "") + juce::String(val, 1) + " dB";
    if (outputGainLabel.getText() != txt)
        outputGainLabel.setText(txt, juce::dontSendNotification);

    // Dynamic Auto-Gain layout check & readout
    bool isAgOn = autoGainButton.getToggleState();
    if (isAgOn != lastAutoGainLayoutState)
    {
        autoGainRematchButton.setVisible(isAgOn);
        autoGainLabel.setVisible(isAgOn);
        lastAutoGainLabelState = -1;
        resized();
        repaint();
    }

    if (isAgOn)
    {
        if (!autoGainRematchButton.isEnabled())
            autoGainRematchButton.setEnabled(true);
        auto agState = audioProcessor.getAutoGainState();
        int curStateInt = static_cast<int>(agState);

        if (agState == QiviFrequencyAudioProcessor::AutoGainState::Measuring)
        {
            float prog = audioProcessor.getAutoGainProgress();
            juce::String autoTxt = "Measuring... " + juce::String(juce::roundToInt(prog * 100.0f)) + "%";
            if (autoGainLabel.getText() != autoTxt)
                autoGainLabel.setText(autoTxt, juce::dontSendNotification);
            if (lastAutoGainLabelState != curStateInt)
            {
                lastAutoGainLabelState = curStateInt;
                autoGainLabel.setColour(juce::Label::textColourId, juce::Colour(QiviTheme::accentAmber));
                repaint(autoGainRematchButton.getBounds());
            }
        }
        else if (agState == QiviFrequencyAudioProcessor::AutoGainState::Locked)
        {
            float curDb = audioProcessor.getCurrentAutoGainDb();
            if (std::abs(curDb) < 0.05f) curDb = 0.0f;
            juce::String autoTxt = juce::String("Locked: ") + (curDb >= 0.0f ? "+" : "") + juce::String(curDb, 1) + " dB";
            if (autoGainLabel.getText() != autoTxt)
                autoGainLabel.setText(autoTxt, juce::dontSendNotification);
            if (lastAutoGainLabelState != curStateInt)
            {
                lastAutoGainLabelState = curStateInt;
                autoGainLabel.setColour(juce::Label::textColourId, juce::Colour(QiviTheme::accentCyanCore));
                repaint(autoGainRematchButton.getBounds());
            }
        }
        else
        {
            if (autoGainLabel.getText() != "Measuring...")
                autoGainLabel.setText("Measuring...", juce::dontSendNotification);
            if (lastAutoGainLabelState != curStateInt)
            {
                lastAutoGainLabelState = curStateInt;
                autoGainLabel.setColour(juce::Label::textColourId, juce::Colour(QiviTheme::accentAmber));
                repaint(autoGainRematchButton.getBounds());
            }
        }
    }
    else
    {
        if (autoGainRematchButton.isEnabled())
            autoGainRematchButton.setEnabled(false);
        if (autoGainLabel.getText().isNotEmpty())
            autoGainLabel.setText("", juce::dontSendNotification);
        lastAutoGainLabelState = -1;
    }
    updateBlindButton();
    updateAuditionButtons();
}

void QiviFrequencyAudioProcessorEditor::updateAuditionButtons()
{
    bool curMid = audioProcessor.isSoloMid();
    if (curMid != wasSoloMid)
    {
        wasSoloMid = curMid;
        soloMidButton.setToggleState(curMid, juce::dontSendNotification);
    }

    bool curSide = audioProcessor.isSoloSide();
    if (curSide != wasSoloSide)
    {
        wasSoloSide = curSide;
        soloSideButton.setToggleState(curSide, juce::dontSendNotification);
    }
}

void QiviFrequencyAudioProcessorEditor::paint(juce::Graphics& g)
{
    auto bounds = getLocalBounds().toFloat();
    int w = getWidth();

    // === Deep blue-black chassis ===
    g.setColour(juce::Colour(0xff080b16));
    g.fillAll();

    // 1. Top Header Bar (height 38px)
    auto headerRect = bounds.removeFromTop(38.0f);

    juce::ColourGradient hdrGrad(juce::Colour(0xff0c0f1c), 0.0f, 0.0f,
                                  juce::Colour(0xff0f1424), (float)w, 0.0f, false);
    g.setGradientFill(hdrGrad);
    g.fillRect(headerRect);

    // Thin bottom border on header
    g.setColour(juce::Colour(0xff1e2340));
    g.drawHorizontalLine(37, 0.0f, (float)w);

    // ── FabFilter Pro-Q 4 Style Header Layout ──
    // 1a. Left curved scoop background tab (perfectly centered and balanced)
    {
        juce::Path scoop;
        scoop.startNewSubPath(0.0f, 0.0f);
        scoop.lineTo(114.0f, 0.0f);
        scoop.cubicTo(126.0f, 0.0f, 134.0f, 37.0f, 148.0f, 37.0f);
        scoop.lineTo(0.0f, 37.0f);
        scoop.closeSubPath();

        juce::ColourGradient scoopGrad(juce::Colour(0xff060812), 0.0f, 0.0f,
                                       juce::Colour(0xff090c18), 130.0f, 37.0f, false);
        g.setGradientFill(scoopGrad);
        g.fillPath(scoop);

        // Elegant curved edge highlight on scoop
        juce::Path scoopEdge;
        scoopEdge.startNewSubPath(114.0f, 0.0f);
        scoopEdge.cubicTo(126.0f, 0.0f, 134.0f, 37.0f, 148.0f, 37.0f);
        g.setColour(juce::Colour(0x22ffffff));
        g.strokePath(scoopEdge, juce::PathStrokeType(1.0f));
    }

    // 1b. Logo image (crisp, proportionate 24x24, perfectly centered at midline y = 19)
    if (logoImage.isValid())
    {
        g.drawImageWithin(logoImage, 16, 7, 24, 24, juce::RectanglePlacement::centred);
    }

    // 1c. Brand Name: "QIVI" (Uppercase bold pure white, evenly spaced and centered)
    g.setFont(MontserratFont::getFont(17.5f, true));
    g.setColour(juce::Colour(0xfff0f4fa));
    g.drawText("QIVI", 49, 0, 56, 38, juce::Justification::centredLeft);

    // 1d. Product Name: "Frequency" in signature FabFilter Gold (Centered and balanced)
    g.setFont(MontserratFont::getFont(18.5f, true));
    juce::ColourGradient goldGrad(juce::Colour(0xfffae068), 162.0f, 5.0f,
                                  juce::Colour(0xffdfb438), 162.0f, 33.0f, false);
    g.setGradientFill(goldGrad);
    g.drawText("Frequency", 162, 0, 130, 38, juce::Justification::centredLeft);

    // 1e. Undo, Redo, A/B Switch, Copy in Header Bar (Modern dark flat/glass style)
    if (undoButton.isVisible() && !undoButton.getBounds().isEmpty())
    {
        auto uRect = undoButton.getBounds().toFloat();
        bool canU = audioProcessor.canUndo();
        bool isHov = undoButton.isMouseOver() && canU;
        g.setColour(isHov ? juce::Colour(0x20ffffff) : juce::Colour(0x0effffff));
        g.fillRoundedRectangle(uRect.reduced(1.0f, 1.0f), 4.0f);
        g.setColour(isHov ? juce::Colour(0x35ffffff) : juce::Colour(0x14ffffff));
        g.drawRoundedRectangle(uRect.reduced(1.0f, 1.0f), 4.0f, 0.8f);

        float cx = uRect.getCentreX(), cy = uRect.getCentreY();
        juce::Path p;
        p.addCentredArc(cx + 0.5f, cy + 0.5f, 4.8f, 4.8f, 0.0f, juce::MathConstants<float>::pi * 0.15f, juce::MathConstants<float>::pi * 1.55f, true);
        float ex = cx + 0.5f - 4.8f, ey = cy + 0.5f;
        p.startNewSubPath(ex - 2.8f, ey - 2.8f);
        p.lineTo(ex, ey);
        p.lineTo(ex + 2.8f, ey - 2.8f);
        g.setColour(canU ? (isHov ? juce::Colours::white : juce::Colour(0xffc8d8ff)) : juce::Colour(0x3580a0c0));
        g.strokePath(p, juce::PathStrokeType(1.5f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    }

    if (redoButton.isVisible() && !redoButton.getBounds().isEmpty())
    {
        auto rRect = redoButton.getBounds().toFloat();
        bool canR = audioProcessor.canRedo();
        bool isHov = redoButton.isMouseOver() && canR;
        g.setColour(isHov ? juce::Colour(0x20ffffff) : juce::Colour(0x0effffff));
        g.fillRoundedRectangle(rRect.reduced(1.0f, 1.0f), 4.0f);
        g.setColour(isHov ? juce::Colour(0x35ffffff) : juce::Colour(0x14ffffff));
        g.drawRoundedRectangle(rRect.reduced(1.0f, 1.0f), 4.0f, 0.8f);

        float cx = rRect.getCentreX(), cy = rRect.getCentreY();
        juce::Path p;
        p.addCentredArc(cx - 0.5f, cy + 0.5f, 4.8f, 4.8f, 0.0f, -juce::MathConstants<float>::pi * 1.55f, -juce::MathConstants<float>::pi * 0.15f, true);
        float ex = cx - 0.5f + 4.8f, ey = cy + 0.5f;
        p.startNewSubPath(ex - 2.8f, ey - 2.8f);
        p.lineTo(ex, ey);
        p.lineTo(ex + 2.8f, ey - 2.8f);
        g.setColour(canR ? (isHov ? juce::Colours::white : juce::Colour(0xffc8d8ff)) : juce::Colour(0x3580a0c0));
        g.strokePath(p, juce::PathStrokeType(1.5f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    }

    if (abButton.isVisible() && !abButton.getBounds().isEmpty())
    {
        auto abRect = abButton.getBounds().toFloat();
        bool isHov = abButton.isMouseOver();
        g.setColour(isHov ? juce::Colour(0x20ffffff) : juce::Colour(0x0effffff));
        g.fillRoundedRectangle(abRect.reduced(1.0f, 1.0f), 4.0f);
        g.setColour(isHov ? juce::Colour(0x35ffffff) : juce::Colour(0x14ffffff));
        g.drawRoundedRectangle(abRect.reduced(1.0f, 1.0f), 4.0f, 0.8f);

        int slot = audioProcessor.getActiveSlot(); // 0 = A, 1 = B
        float cx = abRect.getCentreX(), cy = abRect.getCentreY();
        g.setFont(MontserratFont::getFont(12.0f, true));

        // "A"
        g.setColour(slot == 0 ? juce::Colours::white : juce::Colour(0x5580a0c0));
        g.drawText("A", static_cast<int>(cx - 13.0f), static_cast<int>(cy - 9.0f), 10, 18, juce::Justification::centred);

        // "/"
        g.setColour(juce::Colour(0x3580a0c0));
        g.drawText("/", static_cast<int>(cx - 3.0f), static_cast<int>(cy - 9.0f), 6, 18, juce::Justification::centred);

        // "B"
        g.setColour(slot == 1 ? juce::Colours::white : juce::Colour(0x5580a0c0));
        g.drawText("B", static_cast<int>(cx + 3.0f), static_cast<int>(cy - 9.0f), 10, 18, juce::Justification::centred);
    }

    if (copyButton.isVisible() && !copyButton.getBounds().isEmpty())
    {
        auto cpRect = copyButton.getBounds().toFloat();
        bool isHov = copyButton.isMouseOver();
        g.setColour(isHov ? juce::Colour(0x20ffffff) : juce::Colour(0x0effffff));
        g.fillRoundedRectangle(cpRect.reduced(1.0f, 1.0f), 4.0f);
        g.setColour(isHov ? juce::Colour(0x35ffffff) : juce::Colour(0x14ffffff));
        g.drawRoundedRectangle(cpRect.reduced(1.0f, 1.0f), 4.0f, 0.8f);

        g.setFont(MontserratFont::getFont(11.5f, false));
        g.setColour(isHov ? juce::Colours::white : juce::Colour(0xffc2d2ea));
        g.drawText("Copy", cpRect, juce::Justification::centred);
    }

    if (blindButton.isVisible() && !blindButton.getBounds().isEmpty())
    {
        auto bRect = blindButton.getBounds().toFloat();
        bool isBlind = audioProcessor.isBlindTestActive();
        bool isHov = blindButton.isMouseOver();

        if (isBlind)
        {
            g.setColour(juce::Colour(0x35f59e0b)); // Glowing amber when active
            g.fillRoundedRectangle(bRect.reduced(1.0f, 1.0f), 4.0f);
            g.setColour(juce::Colour(0xfff59e0b));
            g.drawRoundedRectangle(bRect.reduced(1.0f, 1.0f), 4.0f, 1.0f);
        }
        else
        {
            g.setColour(isHov ? juce::Colour(0x20ffffff) : juce::Colour(0x0effffff));
            g.fillRoundedRectangle(bRect.reduced(1.0f, 1.0f), 4.0f);
            g.setColour(isHov ? juce::Colour(0x35ffffff) : juce::Colour(0x14ffffff));
            g.drawRoundedRectangle(bRect.reduced(1.0f, 1.0f), 4.0f, 0.8f);
        }

        g.setFont(MontserratFont::getFont(11.5f, isBlind));
        g.setColour(isBlind ? juce::Colour(0xfffff7ed) : (isHov ? juce::Colours::white : juce::Colour(0xffc2d2ea)));
        g.drawText("Blind", bRect, juce::Justification::centred);
    }

    // 2. Bottom Footer Bar (height 48px)
    int footerH = 48;
    auto footerRect = juce::Rectangle<float>(0.0f, static_cast<float>(getHeight() - footerH),
                                              static_cast<float>(w), static_cast<float>(footerH));

    juce::ColourGradient footGrad(juce::Colour(0xff080b16), 0.0f, footerRect.getY(),
                                   juce::Colour(0xff0a0d1a), (float)w, footerRect.getBottom(), false);
    g.setGradientFill(footGrad);
    g.fillRect(footerRect);

    // Top border on footer
    g.setColour(juce::Colour(0xff1a1e35));
    g.drawHorizontalLine(static_cast<int>(footerRect.getY()), 0.0f, (float)w);

    // Vertical divider between [M][S] and [Bypass][Auto][Output]
    if (footerDividerX > 0)
    {
        float divMSX = static_cast<float>(footerDividerX);
        float divMSY = footerRect.getCentreY() - 8.0f;
        g.setColour(juce::Colour(0x18ffffff));
        g.drawVerticalLine(static_cast<int>(divMSX), divMSY, divMSY + 16.0f);
    }

    // ── Piano Roll Button Glass Background + Crisp Vector Keyboard Icon ──
    if (!pianoRollButton.getBounds().isEmpty())
    {
        auto prBounds = pianoRollButton.getBounds().toFloat();
        bool prActive = eqCurve.isPianoRollVisible();
        bool prHov = pianoRollButton.isMouseOver();
        g.setColour(prActive ? juce::Colour(0x2500cfff) : (prHov ? juce::Colour(0x1effffff) : juce::Colour(0x0cffffff)));
        g.fillRoundedRectangle(prBounds, 5.0f);
        g.setColour(prActive ? juce::Colour(0x505de5ff) : (prHov ? juce::Colour(0x28ffffff) : juce::Colour(0x14ffffff)));
        g.drawRoundedRectangle(prBounds, 5.0f, 0.8f);

        auto iconRect = prBounds.withSizeKeepingCentre(14.0f, 11.0f);
        juce::Colour iconCol = prActive ? juce::Colour(QiviTheme::accentCyan)
                                        : (prHov ? juce::Colours::white : juce::Colour(0xff9bb4dc));
        g.setColour(iconCol);
        g.drawRoundedRectangle(iconRect, 1.5f, 1.25f);

        // White key dividers (3 keys)
        float keyW = iconRect.getWidth() / 3.0f;
        float k1 = iconRect.getX() + keyW;
        float k2 = iconRect.getX() + keyW * 2.0f;
        g.drawLine(k1, iconRect.getY() + 1.0f, k1, iconRect.getBottom() - 1.0f, 1.0f);
        g.drawLine(k2, iconRect.getY() + 1.0f, k2, iconRect.getBottom() - 1.0f, 1.0f);

        // Two crisp black key bars
        float bkH = iconRect.getHeight() * 0.56f;
        g.fillRect(k1 - 1.5f, iconRect.getY() + 0.8f, 3.0f, bkH);
        g.fillRect(k2 - 1.5f, iconRect.getY() + 0.8f, 3.0f, bkH);
    }

    // ── Bypass Icon (Vector power symbol) with Modern Glass Pill ──
    if (!bypassButton.getBounds().isEmpty())
    {
        auto bRect = bypassButton.getBounds().toFloat();
        bool bHov = bypassButton.isMouseOver();
        g.setColour(bHov ? juce::Colour(0x1effffff) : juce::Colour(0x0cffffff));
        g.fillEllipse(bRect);
        g.setColour(bHov ? juce::Colour(0x30ffffff) : juce::Colour(0x14ffffff));
        g.drawEllipse(bRect, 0.8f);

        float pcx = bRect.getCentreX(), pcy = bRect.getCentreY();
        float pr = 5.5f;
        juce::Path pwr;
        pwr.addCentredArc(pcx, pcy, pr, pr, 0.0f, 0.6f, juce::MathConstants<float>::twoPi - 0.6f, true);
        pwr.startNewSubPath(pcx, pcy - pr - 1.5f);
        pwr.lineTo(pcx, pcy - 1.0f);

        // Bright electric cyan when enabled, dim red when bypassed
        g.setColour(bypassed ? juce::Colour(0xffef4444) : juce::Colour(0xff5de5ff));
        g.strokePath(pwr, juce::PathStrokeType(1.5f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    }

    // ── Auto-Gain Button Glass Background ──
    if (!autoGainButton.getBounds().isEmpty())
    {
        auto agBounds = autoGainButton.getBounds().toFloat();
        bool agActive = autoGainButton.getToggleState();
        bool agHov = autoGainButton.isMouseOver();
        g.setColour(agActive ? juce::Colour(0x2838bdf8) : (agHov ? juce::Colour(0x1effffff) : juce::Colour(0x0cffffff)));
        g.fillRoundedRectangle(agBounds, 5.0f);
        g.setColour(agActive ? juce::Colour(0xff38bdf8) : (agHov ? juce::Colour(0x28ffffff) : juce::Colour(0x14ffffff)));
        g.drawRoundedRectangle(agBounds, 5.0f, 0.8f);
    }

    // ── Auto-Gain Re-measure Button Glass Background + Crisp Vector Refresh Icon ──
    if (autoGainRematchButton.isVisible() && !autoGainRematchButton.getBounds().isEmpty())
    {
        auto rmBounds = autoGainRematchButton.getBounds().toFloat();
        bool rmHov = autoGainRematchButton.isMouseOver();
        bool isMeasuring = audioProcessor.isAutoGainMeasuring();
        g.setColour(isMeasuring ? juce::Colour(0x35f59e0b) : (rmHov ? juce::Colour(0x2038bdf8) : juce::Colour(0x0cffffff)));
        g.fillRoundedRectangle(rmBounds, 5.0f);
        g.setColour(isMeasuring ? juce::Colour(QiviTheme::accentAmber) : (rmHov ? juce::Colour(QiviTheme::accentCyanCore) : juce::Colour(0x18ffffff)));
        g.drawRoundedRectangle(rmBounds, 5.0f, 0.8f);

        float rcx = rmBounds.getCentreX();
        float rcy = rmBounds.getCentreY();
        float rr = 4.6f;
        juce::Path refreshPath;
        refreshPath.addCentredArc(rcx, rcy, rr, rr, 0.0f, 0.45f, juce::MathConstants<float>::twoPi - 0.55f, true);
        float tipAngle = juce::MathConstants<float>::twoPi - 0.55f;
        float tx = rcx + std::sin(tipAngle) * rr;
        float ty = rcy - std::cos(tipAngle) * rr;
        refreshPath.startNewSubPath(tx - 2.6f, ty - 1.2f);
        refreshPath.lineTo(tx, ty);
        refreshPath.lineTo(tx - 0.6f, ty - 2.9f);

        g.setColour(isMeasuring ? juce::Colour(QiviTheme::accentAmber)
                                : (rmHov ? juce::Colours::white : juce::Colour(QiviTheme::accentCyanCore)));
        g.strokePath(refreshPath, juce::PathStrokeType(1.45f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    }

    // ── Unified Capsule Container for [ Phase Mode | Analyzer ] (Modern Dark Flat/Glass) ──
    if (phaseModeBox.isVisible() && analyzerButton.isVisible())
    {
        float secLeft = static_cast<float>(phaseModeBox.getX() - 1);
        float secRight = static_cast<float>(analyzerButton.getRight() + 1);
        float secY = static_cast<float>(phaseModeBox.getY() - 1);
        float secH = static_cast<float>(phaseModeBox.getHeight() + 2);
        auto secBounds = juce::Rectangle<float>(secLeft, secY, secRight - secLeft, secH);

        // Modern translucent dark glass container fill & ultra-thin border (~0.08 opacity)
        g.setColour(juce::Colour(0x10ffffff));
        g.fillRoundedRectangle(secBounds, 6.0f);
        g.setColour(juce::Colour(0x15ffffff));
        g.drawRoundedRectangle(secBounds, 6.0f, 0.8f);

        // Vertical divider between Phase Mode and Analyzer
        float divX = static_cast<float>(analyzerButton.getX());
        g.setColour(juce::Colour(0x14ffffff));
        g.drawVerticalLine(static_cast<int>(divX), secBounds.getY() + 3.0f, secBounds.getBottom() - 3.0f);

        // Subtle hover illumination
        if (analyzerButton.isMouseOver())
        {
            auto hRect = juce::Rectangle<float>(divX, secY, secRight - divX, secH).reduced(1.0f);
            g.setColour(juce::Colour(0x14ffffff));
            g.fillRoundedRectangle(hRect, 5.0f);
        }
        else if (phaseModeBox.isMouseOver())
        {
            auto hRect = juce::Rectangle<float>(secLeft, secY, divX - secLeft, secH).reduced(1.0f);
            g.setColour(juce::Colour(0x14ffffff));
            g.fillRoundedRectangle(hRect, 5.0f);
        }
    }

    // Modern hyphen separator between "Linear Phase" and resolution dropdown (Pro-Q 4 style)
    if (linearResolutionBox.isVisible())
    {
        g.setFont(MontserratFont::getFont(12.0f, true));
        g.setColour(juce::Colour(0x6080a0c0));
        g.drawText("-", phaseModeBox.getRight(), phaseModeBox.getY(),
                   linearResolutionBox.getX() - phaseModeBox.getRight(), phaseModeBox.getHeight(),
                   juce::Justification::centred);
    }

    // Custom text and chevron for integrated Analyzer button inside unified capsule
    if (analyzerButton.isVisible() && !analyzerButton.getBounds().isEmpty())
    {
        auto bBounds = analyzerButton.getBounds().toFloat();
        // Text
        g.setFont(MontserratFont::getFont(12.0f, false));
        g.setColour(analyzerButton.isMouseOver() ? juce::Colours::white : juce::Colour(0xffc8d8ff));
        g.drawText(analyzerButton.getButtonText(), bBounds.reduced(10.0f, 0.0f), juce::Justification::centredLeft);

        // Chevron arrow
        juce::Path arrow;
        float arrowX = bBounds.getRight() - 14.0f;
        float arrowY = bBounds.getCentreY() - 1.5f;
        arrow.startNewSubPath(arrowX - 3.5f, arrowY);
        arrow.lineTo(arrowX, arrowY + 3.5f);
        arrow.lineTo(arrowX + 3.5f, arrowY);
        g.setColour(juce::Colour(0xff5de5ff));
        g.strokePath(arrow, juce::PathStrokeType(1.4f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    }

    // Custom styling for Phase-Vision toggle button on Top Header (184 x 24 px)
    if (phaseVisionButton.isVisible() && !phaseVisionButton.getBounds().isEmpty())
    {
        auto pb = phaseVisionButton.getBounds().toFloat();
        bool isPvOn = phaseVisionButton.getToggleState();
        bool isHovered = phaseVisionButton.isMouseOver();

        if (isPvOn)
        {
            g.setColour(isHovered ? juce::Colour(0x3838bdf8) : juce::Colour(0x2838bdf8));
            g.fillRoundedRectangle(pb, 4.0f);
            g.setColour(isHovered ? juce::Colour(0xff7dd3fc) : juce::Colour(0xff38bdf8));
            g.drawRoundedRectangle(pb.reduced(0.5f), 4.0f, 1.0f);
        }
        else
        {
            g.setColour(isHovered ? juce::Colour(0x1effffff) : juce::Colour(0x0effffff));
            g.fillRoundedRectangle(pb, 4.0f);
            g.setColour(isHovered ? juce::Colour(0x2effffff) : juce::Colour(0x16ffffff));
            g.drawRoundedRectangle(pb.reduced(0.5f), 4.0f, 0.8f);
        }

        float centerY = pb.getCentreY();
        auto font = MontserratFont::getFont(11.0f, true);
        g.setFont(font);

        if (isPvOn)
        {
            float dotR = 2.2f;
            float dotD = dotR * 2.0f;
            float startX = pb.getX() + 8.0f;
            g.setColour(juce::Colour(0xff38bdf8)); // Cyan
            g.fillEllipse(startX, centerY - dotR, dotD, dotD);
            g.setColour(juce::Colour(0xfffbbf24)); // Gold
            g.fillEllipse(startX + 5.5f, centerY - dotR, dotD, dotD);
            g.setColour(juce::Colour(0xfff43f5e)); // Red
            g.fillEllipse(startX + 11.0f, centerY - dotR, dotD, dotD);

            float textX = startX + 18.0f;
            auto textRect = juce::Rectangle<float>(textX, pb.getY(), pb.getRight() - textX - 4.0f, pb.getHeight());
            g.setColour(isHovered ? juce::Colours::white : juce::Colour(0xffe0f2fe));
            g.drawText("Phase-Vision Spectrum", textRect, juce::Justification::centredLeft);
        }
        else
        {
            float dotR = 2.5f;
            float dotD = dotR * 2.0f;
            float dotX = pb.getX() + 10.0f;
            g.setColour(isHovered ? juce::Colour(0xff94a3b8) : juce::Colour(0xff64748b));
            g.fillEllipse(dotX, centerY - dotR, dotD, dotD);

            float textX = dotX + 8.5f;
            auto textRect = juce::Rectangle<float>(textX, pb.getY(), pb.getRight() - textX - 4.0f, pb.getHeight());
            g.setColour(isHovered ? juce::Colours::white : juce::Colour(0xff94a3b8));
            g.drawText("Phase-Vision Spectrum", textRect, juce::Justification::centredLeft);
        }
    }
}

void QiviFrequencyAudioProcessorEditor::resized()
{
    auto bounds = getLocalBounds();
    int w = getWidth();

    // Top Header Layout (height 38)
    auto headerArea = bounds.removeFromTop(38);
    int topY = 6;
    int topH = 26;

    // Undo, Redo, A/B Switch, Copy, True Blind A/B, Phase-Vision Spectrum
    undoButton.setBounds(318, topY + 1, 24, topH - 2);
    redoButton.setBounds(346, topY + 1, 24, topH - 2);
    abButton.setBounds(384, topY + 1, 36, topH - 2);
    copyButton.setBounds(426, topY + 1, 46, topH - 2);
    blindButton.setBounds(478, topY + 1, 56, topH - 2);
    phaseVisionButton.setBounds(546, topY + 1, 184, topH - 2);

    // Bottom Footer Layout (height 48)
    auto footerArea = bounds.removeFromBottom(48);
    int botY = footerArea.getY() + 10;
    int botH = 28;

    // Left controls
    pianoRollButton.setBounds(footerArea.getX() + 12, botY, 28, botH);

    bool isLinear = (cachedPhaseModeParam != nullptr && cachedPhaseModeParam->load(std::memory_order_relaxed) >= 2.0f)
                    || (phaseModeBox.getSelectedId() == 3);
    lastIsLinearLayoutState = isLinear;
    linearResolutionBox.setVisible(isLinear);

    int secX = footerArea.getX() + 48;
    if (isLinear)
    {
        phaseModeBox.setBounds(secX, botY, 112, botH);
        linearResolutionBox.setBounds(secX + 120, botY, 84, botH);
        analyzerButton.setBounds(secX + 210, botY, 150, botH);
    }
    else
    {
        phaseModeBox.setBounds(secX, botY, 126, botH);
        analyzerButton.setBounds(secX + 126, botY, 150, botH);
    }

    // Right: Dynamic Right-to-Left Packing for Output Control Section
    bool isAgOn = autoGainButton.getToggleState();
    int curX = footerArea.getRight() - 18;
    int outCenterY22 = footerArea.getY() + (footerArea.getHeight() - 22) / 2;
    int outCenterY24 = footerArea.getY() + (footerArea.getHeight() - 24) / 2;
    int knobSize = 30;
    int knobCenterY = footerArea.getY() + (footerArea.getHeight() - knobSize) / 2;

    // 1) dB labels (outputGainLabel & autoGainLabel)
    int labelW = isAgOn ? 112 : 52;
    curX -= labelW;
    if (isAgOn)
    {
        outputGainLabel.setBounds(curX, footerArea.getY() + 6, labelW, 16);
        autoGainLabel.setBounds(curX, footerArea.getY() + 24, labelW, 16);
    }
    else
    {
        outputGainLabel.setBounds(curX, footerArea.getY() + (footerArea.getHeight() - 16) / 2, labelW, 16);
        autoGainLabel.setBounds(curX, footerArea.getY() + 24, labelW, 16);
    }
    outputGainLabel.setJustificationType(juce::Justification::centredLeft);

    // 2) Output Gain rotary knob
    curX -= (6 + knobSize);
    outputGainSlider.setBounds(curX, knobCenterY, knobSize, knobSize);

    // 3) Re-measure button (only occupies space when Auto-Gain is ON)
    curX -= 10;
    if (isAgOn)
    {
        curX -= 22;
        autoGainRematchButton.setBounds(curX, outCenterY22, 22, 22);
        curX -= 4;
    }

    // 4) Auto-Gain button
    curX -= 42;
    autoGainButton.setBounds(curX, outCenterY22, 42, 22);

    // 5) Global Bypass button
    curX -= (6 + 24);
    bypassButton.setBounds(curX, outCenterY24, 24, 24);

    // 6) Vertical divider separator
    curX -= 10;
    footerDividerX = curX;
    curX -= 10;

    // 7) Solo Mid / Side buttons [M][S]
    curX -= 26;
    soloSideButton.setBounds(curX, outCenterY22, 26, 22);
    curX -= (4 + 26);
    soloMidButton.setBounds(curX, outCenterY22, 26, 22);

    lastAutoGainLayoutState = isAgOn;

    // Main Canvas takes everything in the center
    eqCurve.setBounds(bounds);

    // Floating Band Control Panel (centered above footer, floating on top of canvas)
    // Professional 2026 proportions: 560 x 124
    // Elevated higher above frequency scale axis (clearing numbers by 22px)
    {
        int panelW = 560;
        int panelH = 124;
        int panelX = (w - panelW) / 2;
        int panelY = footerArea.getY() - panelH - (eqCurve.isPianoRollVisible() ? 72 : 54);
        bandControlPanel.setBounds(panelX, panelY, panelW, panelH);
    }
}
