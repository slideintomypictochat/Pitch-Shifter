#include "PitchLookAndFeel.h"

using namespace juce;

PitchLookAndFeel::PitchLookAndFeel()
{
    setColour (ResizableWindow::backgroundColourId, Palette::background);
    setColour (Slider::textBoxTextColourId, Palette::text);
    setColour (Slider::textBoxOutlineColourId, Colours::transparentBlack);
    setColour (Slider::textBoxBackgroundColourId, Colours::transparentBlack);
    setColour (Slider::textBoxHighlightColourId, Palette::accent.withAlpha (0.4f));
    setColour (Label::textColourId, Palette::text);
    setColour (Label::textWhenEditingColourId, Palette::text);
    setColour (Label::outlineWhenEditingColourId, Palette::accent);
    setColour (TextEditor::backgroundColourId, Palette::well);
    setColour (TextEditor::textColourId, Palette::text);
    setColour (TextEditor::outlineColourId, Palette::panelEdge);
    setColour (TextEditor::focusedOutlineColourId, Palette::accent);
    setColour (TextEditor::highlightColourId, Palette::accent.withAlpha (0.4f));
    setColour (CaretComponent::caretColourId, Palette::accent);
    setColour (ComboBox::backgroundColourId, Palette::well);
    setColour (ComboBox::textColourId, Palette::text);
    setColour (ComboBox::outlineColourId, Palette::panelEdge);
    setColour (ComboBox::arrowColourId, Palette::accent);
    setColour (PopupMenu::backgroundColourId, Palette::panel);
    setColour (PopupMenu::textColourId, Palette::text);
    setColour (PopupMenu::highlightedBackgroundColourId, Palette::accent.withAlpha (0.25f));
    setColour (PopupMenu::highlightedTextColourId, Palette::text);
    setColour (ToggleButton::textColourId, Palette::text);
}

void PitchLookAndFeel::drawRotarySlider (Graphics& g, int x, int y, int w, int h, float pos,
                                         float startAngle, float endAngle, Slider& s)
{
    auto bounds = Rectangle<int> (x, y, w, h).toFloat().reduced (4.0f);
    const float size = jmin (bounds.getWidth(), bounds.getHeight());
    bounds = bounds.withSizeKeepingCentre (size, size);

    const auto centre = bounds.getCentre();
    const float radius = size * 0.5f;
    const float track = jmax (3.0f, size * 0.07f);
    const float arcR = radius - track * 0.5f;
    const float angle = startAngle + pos * (endAngle - startAngle);

    // Bipolar knobs (range symmetric around zero) draw their arc from the centre.
    const bool bipolar = s.getMinimum() < 0.0 && s.getMaximum() > 0.0;
    const float originPos = bipolar ? (float) s.valueToProportionOfLength (0.0) : 0.0f;
    const float originAngle = startAngle + originPos * (endAngle - startAngle);
    const auto valueColour = (bipolar && pos < originPos) ? Palette::accent2 : Palette::accent;

    Path bg;
    bg.addCentredArc (centre.x, centre.y, arcR, arcR, 0.0f, startAngle, endAngle, true);
    g.setColour (Palette::well);
    g.strokePath (bg, PathStrokeType (track, PathStrokeType::curved, PathStrokeType::rounded));

    if (s.isEnabled())
    {
        Path val;
        val.addCentredArc (centre.x, centre.y, arcR, arcR, 0.0f, jmin (originAngle, angle), jmax (originAngle, angle), true);
        g.setColour (valueColour);
        g.strokePath (val, PathStrokeType (track, PathStrokeType::curved, PathStrokeType::rounded));
    }

    // Knob body
    const float bodyR = arcR - track * 1.3f;
    ColourGradient grad (Palette::panelEdge.brighter (0.25f), centre.x, centre.y - bodyR,
                         Palette::panel.darker (0.4f), centre.x, centre.y + bodyR, false);
    g.setGradientFill (grad);
    g.fillEllipse (Rectangle<float> (bodyR * 2, bodyR * 2).withCentre (centre));
    g.setColour (Palette::panelEdge.brighter (0.1f));
    g.drawEllipse (Rectangle<float> (bodyR * 2, bodyR * 2).withCentre (centre), 1.0f);

    // Pointer
    Path pointer;
    const float pw = jmax (2.0f, size * 0.025f);
    pointer.addRoundedRectangle (-pw * 0.5f, -bodyR * 0.92f, pw, bodyR * 0.45f, pw * 0.5f);
    g.setColour (s.isEnabled() ? Palette::text : Palette::textDim);
    g.fillPath (pointer, AffineTransform::rotation (angle).translated (centre));
}

void PitchLookAndFeel::drawLinearSlider (Graphics& g, int x, int y, int w, int h, float pos, float minPos,
                                         float maxPos, Slider::SliderStyle style, Slider& s)
{
    if (style == Slider::LinearBar || style == Slider::LinearBarVertical)
    {
        auto r = Rectangle<int> (x, y, w, h).toFloat();
        g.setColour (Palette::well);
        g.fillRoundedRectangle (r, 4.0f);

        const bool bipolar = s.getMinimum() < 0.0 && s.getMaximum() > 0.0;
        const float zeroX = bipolar ? (float) x + (float) s.valueToProportionOfLength (0.0) * (float) w : (float) x;
        const float lo = jmin (zeroX, pos), hi = jmax (zeroX, pos);
        if (hi - lo > 0.5f)
        {
            g.setColour ((pos < zeroX ? Palette::accent2 : Palette::accent).withAlpha (0.28f));
            g.fillRoundedRectangle (Rectangle<float> (lo, r.getY() + 2, hi - lo, r.getHeight() - 4), 3.0f);
        }

        g.setColour (s.hasKeyboardFocus (true) ? Palette::accent : Palette::panelEdge);
        g.drawRoundedRectangle (r.reduced (0.5f), 4.0f, 1.0f);
        return;
    }

    if (style == Slider::LinearVertical)
    {
        auto r = Rectangle<int> (x, y, w, h).toFloat();
        const float cx = r.getCentreX();
        const float trackW = 6.0f;

        g.setColour (Palette::well);
        g.fillRoundedRectangle (Rectangle<float> (cx - trackW * 0.5f, r.getY(), trackW, r.getHeight()), 3.0f);

        // Tick marks (centre = ratio 1.0)
        g.setColour (Palette::textDim.withAlpha (0.5f));
        for (int i = 0; i <= 8; ++i)
        {
            const float ty = r.getY() + r.getHeight() * (float) i / 8.0f;
            const float len = (i % 2 == 0) ? 14.0f : 8.0f;
            g.drawHorizontalLine ((int) ty, cx + 8.0f, cx + 8.0f + len);
            g.drawHorizontalLine ((int) ty, cx - 8.0f - len, cx - 8.0f);
        }

        const float centreY = r.getCentreY();
        g.setColour (pos < centreY ? Palette::accent : Palette::accent2);
        g.fillRoundedRectangle (Rectangle<float> (cx - trackW * 0.5f, jmin (pos, centreY), trackW, std::abs (pos - centreY)), 3.0f);

        auto thumb = Rectangle<float> (34.0f, 18.0f).withCentre ({ cx, pos });
        ColourGradient grad (Colour (0xffdfe5ef), thumb.getX(), thumb.getY(),
                             Colour (0xff8892a6), thumb.getX(), thumb.getBottom(), false);
        g.setGradientFill (grad);
        g.fillRoundedRectangle (thumb, 4.0f);
        g.setColour (Palette::well);
        g.drawHorizontalLine ((int) thumb.getCentreY(), thumb.getX() + 5, thumb.getRight() - 5);
        return;
    }

    LookAndFeel_V4::drawLinearSlider (g, x, y, w, h, pos, minPos, maxPos, style, s);
}

void PitchLookAndFeel::drawComboBox (Graphics& g, int w, int h, bool, int, int, int, int, ComboBox& box)
{
    auto r = Rectangle<int> (w, h).toFloat();
    g.setColour (Palette::well);
    g.fillRoundedRectangle (r, 4.0f);
    g.setColour (box.hasKeyboardFocus (true) ? Palette::accent : Palette::panelEdge);
    g.drawRoundedRectangle (r.reduced (0.5f), 4.0f, 1.0f);

    Path arrow;
    const float ax = (float) w - 16.0f, ay = (float) h * 0.5f;
    arrow.startNewSubPath (ax - 4.0f, ay - 2.0f);
    arrow.lineTo (ax, ay + 2.5f);
    arrow.lineTo (ax + 4.0f, ay - 2.0f);
    g.setColour (Palette::accent);
    g.strokePath (arrow, PathStrokeType (1.8f, PathStrokeType::curved, PathStrokeType::rounded));
}

Font PitchLookAndFeel::getComboBoxFont (ComboBox&)
{
    return Font (FontOptions (15.0f));
}

void PitchLookAndFeel::positionComboBoxText (ComboBox& box, Label& label)
{
    label.setBounds (8, 1, box.getWidth() - 30, box.getHeight() - 2);
    label.setFont (getComboBoxFont (box));
    label.setJustificationType (Justification::centredLeft);
}

void PitchLookAndFeel::drawToggleButton (Graphics& g, ToggleButton& b, bool highlighted, bool)
{
    auto r = b.getLocalBounds().toFloat();
    auto sw = r.removeFromLeft (38.0f).withSizeKeepingCentre (34.0f, 18.0f);

    const bool on = b.getToggleState();
    g.setColour (on ? Palette::accent.withAlpha (0.85f) : Palette::well);
    g.fillRoundedRectangle (sw, 9.0f);
    g.setColour (highlighted ? Palette::accent : Palette::panelEdge);
    g.drawRoundedRectangle (sw.reduced (0.5f), 9.0f, 1.0f);

    auto knob = Rectangle<float> (14.0f, 14.0f).withCentre ({ on ? sw.getRight() - 9.0f : sw.getX() + 9.0f, sw.getCentreY() });
    g.setColour (on ? Palette::background : Palette::textDim);
    g.fillEllipse (knob);

    g.setColour (b.isEnabled() ? Palette::text : Palette::textDim);
    g.setFont (Font (FontOptions (14.0f)));
    g.drawFittedText (b.getButtonText(), r.toNearestInt().withTrimmedLeft (6), Justification::centredLeft, 1);
}

Label* PitchLookAndFeel::createSliderTextBox (Slider& s)
{
    auto* l = LookAndFeel_V4::createSliderTextBox (s);
    l->setFont (Font (FontOptions (s.getSliderStyle() == Slider::LinearBar ? 17.0f : 13.5f)));
    l->setColour (Label::textColourId, Palette::text);
    const bool bar = s.getSliderStyle() == Slider::LinearBar;
    l->setColour (Label::outlineColourId, bar ? Colours::transparentBlack : Palette::panelEdge);
    l->setColour (Label::backgroundColourId, bar ? Colours::transparentBlack : Palette::well);
    l->setColour (TextEditor::backgroundColourId, Palette::well);
    l->setColour (TextEditor::outlineColourId, Palette::accent);
    l->setColour (TextEditor::focusedOutlineColourId, Palette::accent);
    return l;
}

Font PitchLookAndFeel::getLabelFont (Label& l)
{
    return l.getFont();
}
