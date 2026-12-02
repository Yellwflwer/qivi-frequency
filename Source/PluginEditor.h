#pragma once

#include <juce_gui_basics/juce_gui_basics.h>
#include <juce_audio_processors/juce_audio_processors.h>
#include "PluginProcessor.h"
#include "SpectrumAnalyzer.h"
#include "EQCurveComponent.h"
#include "CustomLookAndFeel.h"
#include "BandControlPanel.h"
#include <memory>

class QiviFrequencyAudioProcessorEditor : public juce::AudioProcessorEditor,
                                         private juce::Timer
{
public:
    explicit QiviFrequencyAudioProcessorEditor(QiviFrequencyAudioProcessor&);
    ~QiviFrequencyAudioProcessorEditor() override;

    void paint(juce::Graphics&) override;
    void resized() override;
    bool keyPressed(const juce::KeyPress& key) override;

private:
    void timerCallback() override;

    QiviFrequencyAudioProcessor& audioProcessor;
    SpectrumAnalyzer spectrumAnalyzer;

    CustomLookAndFeel customLookAndFeel;

    EQCurveComponent eqCurve;

    // Top Bar (Ultra-clean, zero duplicate range box)
    // Undo, Redo, A/B Switch, Copy, True Blind A/B, Phase-Vision Spectrum (FabFilter Pro-Q 4)
    juce::TextButton undoButton;
    juce::TextButton redoButton;
    juce::TextButton abButton;
    juce::TextButton copyButton;
    juce::TextButton blindButton;
    juce::TextButton phaseVisionButton { "Phase-Vision Spectrum" };

    void updateUndoRedoButtons();
    void updateABButtons();
    void updateBlindButton();

    // Bottom Bar (Essential controls only)
    juce::TextButton pianoRollButton;
    juce::TextButton bypassButton;
    juce::ComboBox phaseModeBox;
    juce::ComboBox linearResolutionBox;
    juce::TextButton analyzerButton;
    juce::TextButton soloMidButton { "M" };
    juce::TextButton soloSideButton { "S" };

    // Smart Auto-Gain & Output Gain
    juce::TextButton autoGainButton { "Auto" };
    juce::TextButton autoGainRematchButton;
    juce::Label autoGainLabel;
    juce::Slider outputGainSlider;
    juce::Label outputGainLabel;

    void showAnalyzerMenu();
    void updateAnalyzerButtonText();
    void updateAuditionButtons();

    // ═══════ Floating Band Control Panel (FabFilter Pro-Q 4 style) ═══════
    BandControlPanel bandControlPanel;

    // Footer Attachments
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> phaseAttachment;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> linearResAttachment;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> outputAttachment;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> autoGainAttachment;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> phaseVisionAttachment;

    // Cached atomic parameter pointers for 60Hz loop (zero string lookups)
    std::atomic<float>* cachedAnalyzerModeParam = nullptr;
    std::atomic<float>* cachedPhaseVisionParam = nullptr;
    std::atomic<float>* cachedAnalyzerTiltParam = nullptr;
    std::atomic<float>* cachedBypassParam = nullptr;
    std::atomic<float>* cachedPhaseModeParam = nullptr;

    bool bypassed = false;
    std::array<BandParameters, QiviFrequencyAudioProcessor::maxBands> cachedEditorParams;
    bool wasBlind = false;
    bool wasSoloMid = false;
    bool wasSoloSide = false;
    int lastAutoGainLabelState = -1;

    // Header Logo & Branding
    juce::Image logoImage;

    // Dynamic right-to-left footer layout state
    int footerDividerX = 0;
    bool lastAutoGainLayoutState = false;
    bool lastIsLinearLayoutState = false;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(QiviFrequencyAudioProcessorEditor)
};
