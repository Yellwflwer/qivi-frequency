#pragma once

#include <juce_gui_basics/juce_gui_basics.h>
#include <BinaryData.h>

// ═══════════════════════════════════════════════════════════════════════════════
// Centralized QIVI Midnight-Blue Theme Palette & Layout Constants
// ═══════════════════════════════════════════════════════════════════════════════
namespace QiviTheme
{
    static constexpr int headerHeight = 38;
    static constexpr int footerHeight = 48;

    static constexpr juce::uint32 bgDark          = 0xff080b16;
    static constexpr juce::uint32 bgHeaderStart   = 0xff0c0f1c;
    static constexpr juce::uint32 bgHeaderEnd     = 0xff0f1424;
    static constexpr juce::uint32 bgPanelTop      = 0xee0b1020;
    static constexpr juce::uint32 bgPanelBottom   = 0xf4070a14;
    static constexpr juce::uint32 bgPopup         = 0xf80b111e;
    static constexpr juce::uint32 bgGlass         = 0x10ffffff;
    static constexpr juce::uint32 bgGlassSubtle   = 0x0effffff;
    static constexpr juce::uint32 bgGlassHover    = 0x1effffff;

    static constexpr juce::uint32 borderSubtle    = 0x18ffffff;
    static constexpr juce::uint32 borderPopup     = 0x28ffffff;
    static constexpr juce::uint32 borderHeader    = 0xff1e2340;
    static constexpr juce::uint32 borderFooter    = 0xff1a1e35;

    static constexpr juce::uint32 accentCyan      = 0xff5de5ff;
    static constexpr juce::uint32 accentCyanCore  = 0xff38bdf8;
    static constexpr juce::uint32 accentGoldTop   = 0xfffae068;
    static constexpr juce::uint32 accentGoldBot   = 0xffdfb438;
    static constexpr juce::uint32 accentAmber     = 0xfff59e0b;
    static constexpr juce::uint32 accentRed       = 0xffef4444;
    static constexpr juce::uint32 accentCoral     = 0xfff87171;
    static constexpr juce::uint32 accentYellow    = 0xfffbbf24;

    static constexpr juce::uint32 textPrimary     = 0xffe2e8f4;
    static constexpr juce::uint32 textMuted       = 0xffc5d4ea;
    static constexpr juce::uint32 textDim         = 0xff94a3b8;
}

class MontserratFont
{
public:
    static juce::Typeface::Ptr getMedium()
    {
        static auto tf = juce::Typeface::createSystemTypefaceFor(
            BinaryData::MontserratMedium_ttf,
            static_cast<size_t>(BinaryData::MontserratMedium_ttfSize));
        return tf;
    }

    static juce::Typeface::Ptr getBold()
    {
        static auto tf = juce::Typeface::createSystemTypefaceFor(
            BinaryData::MontserratBold_ttf,
            static_cast<size_t>(BinaryData::MontserratBold_ttfSize));
        return tf;
    }

    static juce::Font getFont(float height, bool bold = false)
    {
        // Fast-path cached UI fonts for 60fps micro-interaction render performance
        if (std::abs(height - 12.0f) < 0.05f)
        {
            static const juce::Font fMedium = juce::Font(juce::FontOptions(getMedium()).withHeight(12.0f));
            static const juce::Font fBold = juce::Font(juce::FontOptions(getBold()).withHeight(12.0f));
            return bold ? fBold : fMedium;
        }
        if (std::abs(height - 11.0f) < 0.05f)
        {
            static const juce::Font fMedium = juce::Font(juce::FontOptions(getMedium()).withHeight(11.0f));
            static const juce::Font fBold = juce::Font(juce::FontOptions(getBold()).withHeight(11.0f));
            return bold ? fBold : fMedium;
        }
        if (std::abs(height - 11.5f) < 0.05f)
        {
            static const juce::Font fMedium = juce::Font(juce::FontOptions(getMedium()).withHeight(11.5f));
            static const juce::Font fBold = juce::Font(juce::FontOptions(getBold()).withHeight(11.5f));
            return bold ? fBold : fMedium;
        }
        if (std::abs(height - 10.5f) < 0.05f)
        {
            static const juce::Font fMedium = juce::Font(juce::FontOptions(getMedium()).withHeight(10.5f));
            static const juce::Font fBold = juce::Font(juce::FontOptions(getBold()).withHeight(10.5f));
            return bold ? fBold : fMedium;
        }
        if (std::abs(height - 9.5f) < 0.05f)
        {
            static const juce::Font fMedium = juce::Font(juce::FontOptions(getMedium()).withHeight(9.5f));
            static const juce::Font fBold = juce::Font(juce::FontOptions(getBold()).withHeight(9.5f));
            return bold ? fBold : fMedium;
        }
        if (std::abs(height - 12.5f) < 0.05f)
        {
            static const juce::Font fMedium = juce::Font(juce::FontOptions(getMedium()).withHeight(12.5f));
            static const juce::Font fBold = juce::Font(juce::FontOptions(getBold()).withHeight(12.5f));
            return bold ? fBold : fMedium;
        }
        if (std::abs(height - 15.0f) < 0.05f)
        {
            static const juce::Font fMedium = juce::Font(juce::FontOptions(getMedium()).withHeight(15.0f));
            static const juce::Font fBold = juce::Font(juce::FontOptions(getBold()).withHeight(15.0f));
            return bold ? fBold : fMedium;
        }

        return juce::Font(juce::FontOptions(bold ? getBold() : getMedium()).withHeight(height));
    }
};

class CustomLookAndFeel : public juce::LookAndFeel_V4
{
public:
    CustomLookAndFeel()
    {
        // ── Modern 2026 Studio UI Palette (Modern Dark Flat / Glassmorphism) ──
        setColour(juce::ComboBox::backgroundColourId, juce::Colour(0x10ffffff));
        setColour(juce::ComboBox::textColourId, juce::Colour(0xffe2e8f4));
        setColour(juce::ComboBox::outlineColourId, juce::Colour(0x16ffffff));
        setColour(juce::ComboBox::arrowColourId, juce::Colour(0xff5de5ff));

        setColour(juce::PopupMenu::backgroundColourId, juce::Colour(0xf50c1122));
        setColour(juce::PopupMenu::textColourId, juce::Colour(0xffe2e8f4));
        setColour(juce::PopupMenu::highlightedBackgroundColourId, juce::Colour(0x255de5ff));
        setColour(juce::PopupMenu::highlightedTextColourId, juce::Colours::white);

        setColour(juce::TextButton::buttonColourId, juce::Colour(0x10ffffff));
        setColour(juce::TextButton::textColourOffId, juce::Colour(0xffc5d4ea));
        setColour(juce::TextButton::textColourOnId, juce::Colour(0xff5de5ff));

        setColour(juce::Slider::trackColourId, juce::Colour(0x253b5fd9));
        setColour(juce::Slider::thumbColourId, juce::Colour(0xff5de5ff));
        setColour(juce::Slider::textBoxTextColourId, juce::Colour(0xffe2e8f4));
        setColour(juce::Slider::textBoxOutlineColourId, juce::Colour(0x00000000));
        setColour(juce::Slider::textBoxBackgroundColourId, juce::Colour(0x10ffffff));
    }

    juce::Typeface::Ptr getTypefaceForFont(const juce::Font& f) override
    {
        if (f.isBold())
            return MontserratFont::getBold();
        return MontserratFont::getMedium();
    }

    juce::Font getComboBoxFont(juce::ComboBox&) override
    {
        return MontserratFont::getFont(12.0f, false);
    }

    juce::Font getPopupMenuFont() override
    {
        return MontserratFont::getFont(12.5f, false);
    }

    juce::Font getTextButtonFont(juce::TextButton&, int) override
    {
        return MontserratFont::getFont(12.0f, false);
    }

    juce::Font getLabelFont(juce::Label&) override
    {
        return MontserratFont::getFont(12.0f, false);
    }

    void positionComboBoxText(juce::ComboBox& box, juce::Label& label) override
    {
        label.setBounds(10, 0, box.getWidth() - 28, box.getHeight());
        label.setFont(getComboBoxFont(box));
        label.setJustificationType(juce::Justification::centredLeft);
    }

    void drawComboBox(juce::Graphics& g, int width, int height, bool /*isButtonDown*/,
                      int /*buttonX*/, int /*buttonY*/, int /*buttonW*/, int /*buttonH*/,
                      juce::ComboBox& box) override
    {
        auto bounds = juce::Rectangle<float>(0.0f, 0.0f, static_cast<float>(width), static_cast<float>(height)).reduced(0.5f);
        bool isHover = box.isMouseOver() && box.isEnabled();

        // Modern dark flat/glass background with soft hover highlight
        g.setColour(isHover ? juce::Colour(0x1effffff) : box.findColour(juce::ComboBox::backgroundColourId));
        g.fillRoundedRectangle(bounds, 5.0f);

        // Ultra-thin subtle border (~0.08 - 0.15 opacity)
        g.setColour(isHover ? juce::Colour(0x28ffffff) : box.findColour(juce::ComboBox::outlineColourId));
        g.drawRoundedRectangle(bounds, 5.0f, 0.8f);

        // Modern chevron arrow
        juce::Path arrow;
        float arrowX = bounds.getRight() - 14.0f;
        float arrowY = bounds.getCentreY() - 1.5f;
        arrow.startNewSubPath(arrowX - 3.5f, arrowY);
        arrow.lineTo(arrowX, arrowY + 3.5f);
        arrow.lineTo(arrowX + 3.5f, arrowY);

        g.setColour(box.findColour(juce::ComboBox::arrowColourId).withAlpha(box.isEnabled() ? 0.9f : 0.3f));
        g.strokePath(arrow, juce::PathStrokeType(1.4f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    }

    void preparePopupMenuWindow(juce::Component& window) override
    {
        window.setOpaque(false);
    }

    int getPopupMenuBorderSize() override
    {
        return 3;
    }

    void drawPopupMenuBackground(juce::Graphics& g, int width, int height) override
    {
        auto bounds = juce::Rectangle<float>(0.0f, 0.0f, static_cast<float>(width), static_cast<float>(height)).reduced(0.5f);
        
        // Deep obsidian-navy glass background matching plugin palette
        g.setColour(juce::Colour(0xf80b111e));
        g.fillRoundedRectangle(bounds, 8.0f);

        // Elegant subtle translucent border (~0.15 opacity)
        g.setColour(juce::Colour(0x28ffffff));
        g.drawRoundedRectangle(bounds, 8.0f, 0.8f);
    }

    void drawPopupMenuSectionHeader(juce::Graphics& g, const juce::Rectangle<int>& area, const juce::String& sectionName) override
    {
        g.setFont(MontserratFont::getFont(10.5f, true));
        g.setColour(juce::Colour(0xff5de5ff)); // Electric cyan
        g.drawFittedText(sectionName, area.getX() + 14, area.getY() + 3, area.getWidth() - 20, area.getHeight() - 3,
                         juce::Justification::centredLeft, 1);
    }

    void getIdealPopupMenuItemSize(const juce::String& text, const bool isSeparator,
                                   int /*standardMenuItemHeight*/, int& idealWidth, int& idealHeight) override
    {
        if (isSeparator)
        {
            idealWidth = 50;
            idealHeight = 9;
        }
        else
        {
            auto font = MontserratFont::getFont(12.5f, false);
            idealHeight = 28; // Comfortable modern height
            idealWidth = juce::GlyphArrangement::getStringWidthInt(font, text) + 54;
        }
    }

    void drawPopupMenuItem(juce::Graphics& g, const juce::Rectangle<int>& area,
                           const bool isSeparator, const bool isActive,
                           const bool isHighlighted, const bool isTicked,
                           const bool hasSubMenu, const juce::String& text,
                           const juce::String& /*shortcutKeyText*/,
                           const juce::Drawable* /*icon*/, const juce::Colour* const /*textColourToUse*/) override
    {
        if (isSeparator)
        {
            auto r = area.toFloat().reduced(12.0f, 0.0f);
            float y = r.getCentreY();
            juce::ColourGradient sepGrad(juce::Colour(0x003b5fd9), r.getX(), y,
                                         juce::Colour(0x003b5fd9), r.getRight(), y, false);
            sepGrad.addColour(0.5, juce::Colour(0x405de5ff));
            g.setGradientFill(sepGrad);
            g.fillRect(r.getX(), y, r.getWidth(), 1.0f);
            return;
        }

        // Floating pill item area with margins
        auto itemArea = area.toFloat().reduced(4.0f, 1.5f);

        if (isHighlighted && isActive)
        {
            // Sleek glowing pill on hover
            g.setColour(juce::Colour(0x283b5fd9));
            g.fillRoundedRectangle(itemArea, 5.0f);
            g.setColour(juce::Colour(0x505de5ff));
            g.drawRoundedRectangle(itemArea, 5.0f, 1.0f);
        }

        auto textRect = itemArea.reduced(8.0f, 0.0f);

        // Draw checkmark on left if ticked
        if (isTicked)
        {
            float tickX = textRect.getX() + 2.0f;
            float tickY = textRect.getCentreY();
            juce::Path tick;
            tick.startNewSubPath(tickX, tickY);
            tick.lineTo(tickX + 3.0f, tickY + 3.5f);
            tick.lineTo(tickX + 8.5f, tickY - 3.5f);
            g.setColour(juce::Colour(0xff5de5ff)); // bright cyan checkmark
            g.strokePath(tick, juce::PathStrokeType(2.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

            textRect.removeFromLeft(16.0f);
        }
        else
        {
            textRect.removeFromLeft(16.0f); // consistent alignment
        }

        // Draw submenu chevron on right
        if (hasSubMenu)
        {
            float arrX = textRect.getRight() - 6.0f;
            float arrY = textRect.getCentreY();
            juce::Path chevron;
            chevron.startNewSubPath(arrX - 3.0f, arrY - 3.5f);
            chevron.lineTo(arrX, arrY);
            chevron.lineTo(arrX - 3.0f, arrY + 3.5f);
            g.setColour(isHighlighted ? juce::Colour(0xff5de5ff) : juce::Colour(0x7088a0c8));
            g.strokePath(chevron, juce::PathStrokeType(1.6f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

            textRect.removeFromRight(12.0f);
        }

        // Text typography
        g.setFont(MontserratFont::getFont(12.0f, isTicked || isHighlighted));
        if (isHighlighted)
            g.setColour(juce::Colour(0xffffffff));
        else if (isTicked)
            g.setColour(juce::Colour(0xff5de5ff));
        else
            g.setColour(isActive ? juce::Colour(0xffc5d4ea) : juce::Colour(0x5088a0c8));

        g.drawFittedText(text, textRect.toNearestInt(), juce::Justification::centredLeft, 1);
    }

    void drawRotarySlider(juce::Graphics& g, int x, int y, int width, int height,
                          float sliderPosProportional, float rotaryStartAngle, float rotaryEndAngle,
                          juce::Slider& slider) override
    {
        auto bounds = juce::Rectangle<float>(static_cast<float>(x), static_cast<float>(y),
                                              static_cast<float>(width), static_cast<float>(height));

        float side = juce::jmin(bounds.getWidth(), bounds.getHeight());
        auto knobArea = bounds.withSizeKeepingCentre(side, side);

        float radius = side * 0.5f - 2.5f;
        float cx = knobArea.getCentreX();
        float cy = knobArea.getCentreY();

        bool isBipolar = (slider.getMinimum() < 0.0 && slider.getMaximum() > 0.0);
        float midAngle = (rotaryStartAngle + rotaryEndAngle) * 0.5f;
        float angle = rotaryStartAngle + sliderPosProportional * (rotaryEndAngle - rotaryStartAngle);

        // 1. Top center 0 dB amber notch marker (like Pro-Q 4)
        if (isBipolar)
        {
            g.setColour(juce::Colour(0xfff59e0b)); // Amber marker
            g.fillEllipse(cx - 1.5f, cy - radius - 1.5f, 3.0f, 3.0f);
        }

        // 2. Outer dark bezel ring
        g.setColour(juce::Colour(0xff090c16));
        g.fillEllipse(cx - radius, cy - radius, radius * 2.0f, radius * 2.0f);
        g.setColour(juce::Colour(0x354f7af5));
        g.drawEllipse(cx - radius, cy - radius, radius * 2.0f, radius * 2.0f, 1.0f);

        // 3. Track arc (background arc)
        float arcRadius = radius - 3.5f;
        juce::Path trackArc;
        trackArc.addCentredArc(cx, cy, arcRadius, arcRadius, 0.0f, rotaryStartAngle, rotaryEndAngle, true);
        g.setColour(juce::Colour(0x20a0b8ff));
        g.strokePath(trackArc, juce::PathStrokeType(2.5f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

        // 4. Filled arc (cyan glow — value indicator)
        float arcStart = isBipolar ? midAngle : rotaryStartAngle;
        float arcEnd = angle;
        if (arcStart > arcEnd) std::swap(arcStart, arcEnd);

        if (std::abs(arcEnd - arcStart) > 0.01f)
        {
            juce::Path valueArc;
            valueArc.addCentredArc(cx, cy, arcRadius, arcRadius, 0.0f, arcStart, arcEnd, true);
            g.setColour(juce::Colour(0xff5de5ff));
            g.strokePath(valueArc, juce::PathStrokeType(2.5f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

            // Glow effect
            g.setColour(juce::Colour(0x405de5ff));
            g.strokePath(valueArc, juce::PathStrokeType(5.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        }

        // 5. Inner circular cap
        float capRadius = arcRadius - 3.0f;
        juce::ColourGradient capGrad(juce::Colour(0xff1e243c), cx, cy - capRadius,
                                     juce::Colour(0xff0c0f1c), cx, cy + capRadius, false);
        g.setGradientFill(capGrad);
        g.fillEllipse(cx - capRadius, cy - capRadius, capRadius * 2.0f, capRadius * 2.0f);
        g.setColour(juce::Colour(0x20ffffff));
        g.drawEllipse(cx - capRadius, cy - capRadius, capRadius * 2.0f, capRadius * 2.0f, 0.8f);

        // 6. Modern pointer dot on the cap face (white with cyan glow)
        float dotDist = capRadius * 0.62f;
        float dotX = cx + std::sin(angle) * dotDist;
        float dotY = cy - std::cos(angle) * dotDist;

        g.setColour(juce::Colour(0x805de5ff));
        g.fillEllipse(dotX - 3.0f, dotY - 3.0f, 6.0f, 6.0f);
        g.setColour(juce::Colours::white);
        g.fillEllipse(dotX - 1.75f, dotY - 1.75f, 3.5f, 3.5f);
    }

    void drawLabel(juce::Graphics& g, juce::Label& label) override
    {
        auto bounds = label.getLocalBounds().toFloat();
        g.setColour(label.findColour(juce::Label::textColourId));
        g.setFont(getLabelFont(label));
        g.drawText(label.getText(), bounds, label.getJustificationType(), true);
    }
};
