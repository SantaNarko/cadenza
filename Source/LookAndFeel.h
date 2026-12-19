/*  Cadenza — Copyright (C) 2026 Vakajank-cy. GNU AGPL v3. */
#pragma once
#include "Common.h"

namespace cadenza
{
// Dark, calm studio look: rounded buttons, thin outlines, violet accent.
class CadenzaLookAndFeel : public LookAndFeel_V4
{
public:
    CadenzaLookAndFeel()
    {
        auto scheme = LookAndFeel_V4::getDarkColourScheme();
        scheme.setUIColour (ColourScheme::windowBackground, Theme::bg);
        scheme.setUIColour (ColourScheme::widgetBackground, Theme::panelHi);
        scheme.setUIColour (ColourScheme::menuBackground, Theme::panel);
        scheme.setUIColour (ColourScheme::outline, Theme::grid);
        scheme.setUIColour (ColourScheme::defaultText, Theme::text);
        scheme.setUIColour (ColourScheme::defaultFill, Theme::accent);
        scheme.setUIColour (ColourScheme::highlightedText, Colours::white);
        scheme.setUIColour (ColourScheme::highlightedFill, Theme::accent.withAlpha (0.55f));
        scheme.setUIColour (ColourScheme::menuText, Theme::text);
        setColourScheme (scheme);

        setColour (ResizableWindow::backgroundColourId, Theme::bg);
        setColour (TextButton::buttonColourId, Theme::panelHi);
        setColour (TextButton::buttonOnColourId, Theme::accent);
        setColour (TextButton::textColourOffId, Theme::text);
        setColour (TextButton::textColourOnId, Colours::white);
        setColour (Label::textColourId, Theme::text);
        setColour (Slider::thumbColourId, Theme::text);
        setColour (Slider::trackColourId, Theme::accent);
        setColour (Slider::backgroundColourId, Theme::grid);
        setColour (Slider::rotarySliderFillColourId, Theme::accent);
        setColour (Slider::rotarySliderOutlineColourId, Theme::grid);
        setColour (Slider::textBoxOutlineColourId, Colours::transparentBlack);
        setColour (Slider::textBoxTextColourId, Theme::textDim);
        setColour (ComboBox::backgroundColourId, Theme::panelHi);
        setColour (ComboBox::outlineColourId, Theme::grid);
        setColour (PopupMenu::backgroundColourId, Theme::panel);
        setColour (PopupMenu::highlightedBackgroundColourId, Theme::accent.withAlpha (0.6f));
        setColour (TextEditor::backgroundColourId, Theme::bg);
        setColour (TextEditor::outlineColourId, Theme::grid);
        setColour (TextEditor::focusedOutlineColourId, Theme::accent);
        setColour (ScrollBar::thumbColourId, Theme::gridBar);
        setColour (ListBox::backgroundColourId, Theme::bg);
        setColour (TreeView::backgroundColourId, Theme::bg);
        setColour (AlertWindow::backgroundColourId, Theme::panel);
        setColour (DocumentWindow::textColourId, Theme::text);
        setColour (TooltipWindow::backgroundColourId, Theme::panelHi);
        setColour (TooltipWindow::textColourId, Theme::text);
        setColour (TooltipWindow::outlineColourId, Theme::grid);
    }

    Font getTextButtonFont (TextButton&, int buttonHeight) override
    {
        return FontOptions (jmin (14.0f, (float) buttonHeight * 0.55f), Font::bold);
    }

    void drawButtonBackground (Graphics& g, Button& b, const Colour& backgroundColour,
                               bool isHighlighted, bool isDown) override
    {
        auto r = b.getLocalBounds().toFloat().reduced (0.5f);
        auto c = b.getToggleState() ? b.findColour (TextButton::buttonOnColourId) : backgroundColour;

        if (isDown)            c = c.brighter (0.15f);
        else if (isHighlighted) c = c.brighter (0.07f);

        g.setColour (c);
        g.fillRoundedRectangle (r, jmin (6.0f, r.getHeight() * 0.3f));
        g.setColour (Colours::white.withAlpha (0.06f));
        g.drawRoundedRectangle (r, jmin (6.0f, r.getHeight() * 0.3f), 1.0f);
    }

    void drawLinearSlider (Graphics& g, int x, int y, int w, int h, float sliderPos, float, float,
                           Slider::SliderStyle style, Slider& s) override
    {
        if (style != Slider::LinearVertical && style != Slider::LinearHorizontal)
            return LookAndFeel_V4::drawLinearSlider (g, x, y, w, h, sliderPos, 0, 0, style, s);

        const bool vertical = style == Slider::LinearVertical;
        auto track = vertical ? Rectangle<float> ((float) x + (float) w * 0.5f - 2.0f, (float) y, 4.0f, (float) h)
                              : Rectangle<float> ((float) x, (float) y + (float) h * 0.5f - 2.0f, (float) w, 4.0f);
        g.setColour (s.findColour (Slider::backgroundColourId));
        g.fillRoundedRectangle (track, 2.0f);

        auto filled = vertical ? track.withTop (sliderPos) : track.withRight (sliderPos);
        g.setColour (s.findColour (Slider::trackColourId));
        g.fillRoundedRectangle (filled, 2.0f);

        auto thumb = vertical ? Rectangle<float> ((float) x + (float) w * 0.5f - 11.0f, sliderPos - 5.0f, 22.0f, 10.0f)
                              : Rectangle<float> (sliderPos - 5.0f, (float) y + (float) h * 0.5f - 8.0f, 10.0f, 16.0f);
        g.setColour (Colour (0xffd9d9df));
        g.fillRoundedRectangle (thumb, 3.0f);
        g.setColour (Colours::black.withAlpha (0.4f));
        if (vertical) g.drawHorizontalLine ((int) sliderPos, thumb.getX() + 3, thumb.getRight() - 3);
    }

    void drawRotarySlider (Graphics& g, int x, int y, int w, int h, float pos, float start, float end, Slider& s) override
    {
        auto r = Rectangle<float> ((float) x, (float) y, (float) w, (float) h).reduced (3.0f);
        auto radius = jmin (r.getWidth(), r.getHeight()) * 0.5f;
        auto c = r.getCentre();
        auto angle = start + pos * (end - start);

        Path bgArc, arc;
        bgArc.addCentredArc (c.x, c.y, radius, radius, 0, start, end, true);
        g.setColour (s.findColour (Slider::rotarySliderOutlineColourId));
        g.strokePath (bgArc, PathStrokeType (3.0f, PathStrokeType::curved, PathStrokeType::rounded));

        const bool bipolar = s.getMinimum() < 0 && s.getMaximum() > 0;
        auto from = bipolar ? (start + end) * 0.5f : start;
        arc.addCentredArc (c.x, c.y, radius, radius, 0, jmin (from, angle), jmax (from, angle), true);
        g.setColour (s.findColour (Slider::rotarySliderFillColourId));
        g.strokePath (arc, PathStrokeType (3.0f, PathStrokeType::curved, PathStrokeType::rounded));

        Point<float> tip (c.x + (radius - 5.0f) * std::sin (angle), c.y - (radius - 5.0f) * std::cos (angle));
        g.setColour (Theme::text);
        g.drawLine ({ c, tip }, 2.0f);
    }

    void drawPopupMenuBackground (Graphics& g, int w, int h) override
    {
        g.fillAll (Theme::panel);
        g.setColour (Theme::grid);
        g.drawRect (0, 0, w, h);
    }

    void drawMenuBarBackground (Graphics& g, int w, int h, bool, MenuBarComponent&) override
    {
        g.fillAll (Theme::panel);
        g.setColour (Colours::black.withAlpha (0.4f));
        g.drawHorizontalLine (h - 1, 0, (float) w);
    }

    void drawDocumentWindowTitleBar (DocumentWindow& w, Graphics& g, int width, int height, int, int, const Image*, bool) override
    {
        g.fillAll (Theme::panel);
        g.setColour (Theme::text);
        g.setFont (FontOptions (14.0f, Font::bold));
        g.drawText (w.getName(), 0, 0, width, height, Justification::centred);
    }
};
} // namespace cadenza
