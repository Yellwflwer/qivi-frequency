#pragma once

#include <juce_gui_basics/juce_gui_basics.h>
#include <juce_audio_processors/juce_audio_processors.h>
#include "SpectrumAnalyzer.h"
#include "EQBand.h"
#include <vector>
#include <functional>

class QiviFrequencyAudioProcessor;

struct NoteInfo
{
    juce::String name; // e.g. "C#7"
    int cents;         // e.g. -14

    juce::String getFormatted() const
    {
        juce::String s = name;
        if (cents != 0)
            s += " " + juce::String(cents > 0 ? "+" : "") + juce::String(cents);
        return s;
    }
};

class EQCurveComponent : public juce::Component
{
public:
    static constexpr int maxBands = 24;

    EQCurveComponent(QiviFrequencyAudioProcessor& processor, SpectrumAnalyzer& analyzer);
    ~EQCurveComponent() override = default;

    void paint(juce::Graphics& g) override;
    void resized() override;

    void mouseDown(const juce::MouseEvent& e) override;
    void mouseDrag(const juce::MouseEvent& e) override;
    void mouseUp(const juce::MouseEvent& e) override;
    void mouseWheelMove(const juce::MouseEvent& e, const juce::MouseWheelDetails& wheel) override;
    void mouseDoubleClick(const juce::MouseEvent& e) override;
    void mouseMove(const juce::MouseEvent& e) override;
    bool keyPressed(const juce::KeyPress& key) override;

    void setSelectedBand(int bandIndex);
    int getSelectedBand() const noexcept { return selectedBand; }
    const std::vector<int>& getSelectedBands() const noexcept { return selectedBands; }

    static juce::Colour getPlacementColour(int stereoPlacement) noexcept
    {
        return StereoPlacement::getPlacementColour(stereoPlacement);
    }

    std::function<void(int)> onBandSelected;
    std::function<void(float)> onRangeAutoExpanded;

    void updateCurves(const std::vector<BandParameters>& bands, double sampleRate);
    void updateCurves(const std::array<BandParameters, maxBands>& bands, double sampleRate);
    void setAnalyzerMode(int mode) { analyzerMode = mode; }
    void setDbRange(float range) { currentDbRange = range; staticBgDirty = true; repaint(); }
    float getDbRange() const noexcept { return currentDbRange; }

    void setPianoRollVisible(bool visible) { showPianoRoll = visible; staticBgDirty = true; repaint(); }
    bool isPianoRollVisible() const noexcept { return showPianoRoll; }

    juce::Colour getBandColour(int bandIndex) const;
    static NoteInfo frequencyToNote(float freq);

    float freqToX(float freq) const;
    float xToFreq(float x) const;
    float gainToY(float gainDb) const;
    float gainToYUnclamped(float gainDb) const;
    float yToGain(float y) const;
    float getCurveYAtX(float x) const;
    float getPianoRollNoteFreq(juce::Point<float> pos) const;

private:
    juce::Point<float> getBandNodePos(int bandIndex) const;
    int findBandNodeAt(juce::Point<float> pos, float radius = 18.0f) const;
    int getContextSensitiveTypeAt(float freq, float gain) const;

    void drawGrid(juce::Graphics& g, juce::Rectangle<float> bounds);
    void drawDbScales(juce::Graphics& g, juce::Rectangle<float> bounds);
    void drawPianoRoll(juce::Graphics& g, juce::Rectangle<float> bounds);
    void drawCurves(juce::Graphics& g, juce::Rectangle<float> bounds);
    void drawNodes(juce::Graphics& g);
    void drawHoverCard(juce::Graphics& g, int bandIndex, float cardX, float cardY, float animAlpha);
    void drawPreviewCurve(juce::Graphics& g, juce::Rectangle<float> bounds);
    void drawMarqueeSelection(juce::Graphics& g);
    void drawLevelMeter(juce::Graphics& g, juce::Rectangle<float> bounds);

    bool handleCardClick(juce::Point<float> pos);
    void showShapeMenu(int bandIndex);
    void showSlopeMenu(int bandIndex);
    void showBandOptionsMenu(int bandIndex);
    void showNodeContextMenu(int bandIndex);
    void showRangeMenu();
    void checkAutoExpandRange(float gainDb);

    juce::Rectangle<float> rangeBadgeRect;

    enum class ParamToEdit { None, Frequency, Gain, Q };
    void startInlineEditing(int band, ParamToEdit param, juce::Rectangle<float> area);
    void applyInlineEditing();

    QiviFrequencyAudioProcessor& processor;
    juce::AudioProcessorValueTreeState& apvts;
    SpectrumAnalyzer& analyzer;

    std::array<BandParameters, maxBands> bandParams{};
    double currentSampleRate = 44100.0;

    int selectedBand = -1;
    std::vector<int> selectedBands;
    int draggingBand = -1;
    int hoveredBand = -1;
    static constexpr int numCurvePoints = 480;
    int analyzerMode = 3; // Pre+Post
    float currentDbRange = 12.0f;
    bool showPianoRoll = false;
    int pianoRollLastSnappedBand = -1;
    float pianoRollPreSnapFreq = 0.0f;
    juce::uint32 pianoRollSnapTimeMs = 0;

    // Zoomable frequency range
    float minFreq = 10.0f;
    float maxFreq = 30000.0f;

    // Horizontal Zoom interaction
    bool isZoomingFreq = false;
    juce::Point<float> zoomStartPos;
    float zoomStartMinFreq = 10.0f;
    float zoomStartMaxFreq = 30000.0f;

    // Drag modifiers & initial states
    juce::Point<float> dragStartPos;
    std::vector<std::pair<float, float>> dragInitialFreqGain; // initial freq/gain for all selected bands
    bool dragIsConstrainedHoriz = false;
    bool dragIsConstrainedVert = false;
    bool pendingCurveDrag = false;
    juce::Point<float> pendingDragStartPos;

    // Marquee / Box Selection
    bool isMarqueeSelecting = false;
    juce::Point<float> marqueeStartPos;
    juce::Rectangle<float> marqueeRect;

    // Hover Curve Preview (Auto-EQ Sketch)
    bool showHoverPreview = false;
    float previewFreq = 1000.0f;
    float previewGain = 0.0f;
    int previewType = FilterType::Bell;

    // Solo Audition (Pro-Q 4 Manual page 23)
    int soloingBand = -1;
    bool isHoldingSolo = false;
    float soloListeningGain = 0.0f;
    juce::Point<float> soloDragStartPos;
    float soloStartFreq = 1000.0f;
    void drawSoloRangeBand(juce::Graphics& g, juce::Rectangle<float> bounds);
    juce::Rectangle<float> cardSoloRect;
    juce::Rectangle<float> cardPowerRect;
    juce::Rectangle<float> cardCloseRect;
    juce::Rectangle<float> cardShapeRect;
    juce::Rectangle<float> cardChevronRect;
    juce::Rectangle<float> cardCtrlRect;
    juce::Rectangle<float> cardFreqRect;
    juce::Rectangle<float> cardGainRect;
    juce::Rectangle<float> cardQRect;

    // Interactive vertical mouse drag on floating tooltip values (Freq, Gain, Q)
    enum class TooltipDragParam { None, Frequency, Gain, Q };
    TooltipDragParam activeTooltipDrag = TooltipDragParam::None;
    int tooltipDragBand = -1;
    juce::Point<float> tooltipDragStartPos;
    float tooltipDragStartFreq = 1000.0f;
    float tooltipDragStartGain = 0.0f;
    float tooltipDragStartQ = 1.0f;
    int tooltipHoveredParam = 0; // 0: none, 1: Freq, 2: Gain, 3: Q

    // Direct parameter value inline editor
    juce::TextEditor inlineEditor;
    ParamToEdit currentEditingParam = ParamToEdit::None;
    int editingBand = -1;

    // Output Level Meter state
    float smoothedMeterL = 0.0f;
    float smoothedMeterR = 0.0f;
    float peakHoldL = 0.0f;
    float peakHoldR = 0.0f;
    int peakHoldTimerL = 0;
    int peakHoldTimerR = 0;

    // Smooth UI Curve & Node Animation state (morphing 80-120ms, DSP remains instant)
    struct AnimatedBandParams
    {
        float frequency = 1000.0f;
        float gainDb = 0.0f;
        float q = 1.0f;
        float enabledWeight = 0.0f; // 0.0f = bypassed/flat, 1.0f = full curve
        float nodeScale = 1.0f;     // for pop-in scale animation (0.15f -> 1.0f)
        int filterType = FilterType::Bell;
        int slope = FilterSlope::Slope12dB;
        int stereoPlacement = StereoPlacement::Stereo;
        bool isUsed = false;
        bool isBypassed = false;
        bool isInitialized = false;
    };
    std::array<AnimatedBandParams, maxBands> animatedBands;

    // Floating Parameter Panel micro-interactions (Fade + Slide + Viewport Clamping)
    float cardAnimationAlpha = 0.0f;
    juce::Point<float> currentCardPos { 0.0f, 0.0f };
    int lastTargetBand = -1;

    // Wheel Q interaction highlight & debounced Undo
    int wheelHighlightBand = -1;
    int wheelHighlightTimer = 0;
    bool wheelUndoPending = false;

    // Precomputed 120-note MIDI table (notes 16..135) for zero-pow Piano Roll draw & hit-test
    struct MidiNoteEntry
    {
        float freq = 440.0f;
        float fLow = 427.0f;
        float fHigh = 453.0f;
        bool isBlack = false;
        int noteInOctave = 0;
        int octave = 4;
    };
    static constexpr int midiNoteMin = 16;
    static constexpr int midiNoteMax = 135;
    static constexpr int numMidiNotes = midiNoteMax - midiNoteMin + 1;
    std::array<MidiNoteEntry, numMidiNotes> midiNoteTable {};

    // Curve Path Caching for ultra-low GUI thread CPU usage
    void rebuildBaseFreqCache();
    void rebuildCurves(juce::Rectangle<float> bounds);

    struct BranchedChannelPaths
    {
        juce::Path full;   // Used when !hasStereoBands (continuous 100% curve)
        juce::Path fade1;  // smoothstep tier ~0.22x
        juce::Path fade2;  // smoothstep tier ~0.50x
        juce::Path fade3;  // smoothstep tier ~0.78x
        juce::Path solid;  // smoothstep tier 1.00x

        void clear()
        {
            full.clear();
            fade1.clear();
            fade2.clear();
            fade3.clear();
            solid.clear();
        }

        bool isEmpty() const
        {
            return full.isEmpty() && fade1.isEmpty() && fade2.isEmpty() && fade3.isEmpty() && solid.isEmpty();
        }
    };

    juce::Path cachedCompositeCurve;
    juce::Path cachedFillPath;
    juce::Path cachedStereoCurve;
    juce::Path cachedStereoFill;
    BranchedChannelPaths cachedMidBranches;
    BranchedChannelPaths cachedSideBranches;
    BranchedChannelPaths cachedLeftBranches;
    BranchedChannelPaths cachedRightBranches;
    bool hasStereoBands = false;
    bool hasMidBands = false;
    bool hasSideBands = false;
    bool hasLeftBands = false;
    bool hasRightBands = false;
    void drawAutoLegend(juce::Graphics& g, juce::Rectangle<float> bounds);

    // ═══════ Live Phase-Vision Spectrum Pill & Fix ═══════
    void drawPhaseVisionPill(juce::Graphics& g, juce::Rectangle<float> bounds);
    void applyPhaseFixAt(float freq);
    juce::Rectangle<float> phasePillRect;
    bool curvesNeedRebuild = true;
    juce::Rectangle<float> lastCachedBounds;
    float lastCachedDbRange = -1.0f;
    float lastCachedMinFreq = -1.0f;
    float lastCachedMaxFreq = -1.0f;

    // Background and focus curve UI render caching
    juce::ColourGradient cachedBgGrad;
    juce::ColourGradient cachedGlowGrad;
    juce::ColourGradient cachedMeterGrad;
    juce::Image cachedStaticBgImage;
    bool staticBgDirty = true;
    void renderStaticBackground();
    std::vector<std::pair<float, float>> cachedRebuildPoints;
    std::array<float, numCurvePoints + 1> cachedBaseXCoords {};
    std::array<float, numCurvePoints + 1> cachedBaseFreqs {};
    juce::Path focusCurve;
    juce::Path focusFill;
    std::vector<std::pair<float, float>> focusPoints;
    int lastCachedFocusBand = -1;

    // Per-band individual curve and tinted fill cache (built in single rebuildCurves pass)
    struct BandIndividualVisual
    {
        int bandIndex = -1;
        int placement = StereoPlacement::Stereo;
        bool isBypassed = false;
        juce::Path curve;
        juce::Path fill;
    };
    std::vector<BandIndividualVisual> cachedBandIndividualFills;
    juce::uint32 lastBypassedPreviewMask = 0;

    struct AllPassPhasePath { juce::Path dashedPhase; juce::Colour colour; float strokeWidth = 1.2f; };
    std::vector<AllPassPhasePath> cachedAllPassPaths;

    std::vector<juce::RangedAudioParameter*> activeDraggingParams;
    void beginDragGestures(const std::vector<int>& bands);
    void endDragGestures();
    bool dragRepaintPending = false;

    juce::Rectangle<float> plotBounds;
    juce::Rectangle<float> rightScaleBounds;
    juce::Rectangle<float> meterBounds;
    juce::Rectangle<float> pianoRollBounds;
    juce::Rectangle<float> freqScaleBounds;
    juce::Rectangle<float> cardBounds;

    // ═══════ True Blind A/B Test Overlay ═══════
    void drawBlindTestOverlay(juce::Graphics& g, juce::Rectangle<float> bounds);
    juce::Rectangle<float> blindOpt1Rect;
    juce::Rectangle<float> blindOpt2Rect;
    juce::Rectangle<float> blindRevealRect;
    juce::Rectangle<float> blindCancelRect;

    juce::String revealToastText;
    int revealToastTimer = 0;

    // Cached atomic parameter pointers for 60Hz loop (zero string lookups)
    std::atomic<float>* cachedDisplayRangeParam = nullptr;
    std::atomic<float>* cachedBypassParam = nullptr;
    std::atomic<float>* cachedPhaseVisionParam = nullptr;

    // Hover state tracking for efficient selective repainting
    bool wasOverBadge = false;
    bool wasOverPhasePill = false;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(EQCurveComponent)
};
