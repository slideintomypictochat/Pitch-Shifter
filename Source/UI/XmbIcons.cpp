#include "XmbIcons.h"

using namespace juce;

namespace
{
    Path stroked (const Path& p, float width)
    {
        Path out;
        PathStrokeType (width, PathStrokeType::curved, PathStrokeType::rounded).createStrokedPath (out, p);
        return out;
    }

    void addArrowHead (Path& p, juce::Point<float> tip, float angle, float size)
    {
        Path head;
        head.addTriangle (0.0f, -size, -size * 0.8f, size * 0.5f, size * 0.8f, size * 0.5f);
        p.addPath (head, AffineTransform::rotation (angle).translated (tip));
    }

    void addNote (Path& p, float x, float y, float stemTop)
    {
        Path head;
        head.addEllipse (-0.13f, -0.09f, 0.26f, 0.18f);
        p.addPath (head, AffineTransform::rotation (-0.45f).translated (x, y));
        p.addRectangle (x + 0.085f, stemTop, 0.055f, y - stemTop);
    }
}

Path XmbIcons::getPath (Icon icon)
{
    Path p;
    switch (icon)
    {
        case Icon::Note: // two beamed notes
        {
            addNote (p, 0.26f, 0.78f, 0.20f);
            addNote (p, 0.70f, 0.68f, 0.10f);
            Path beam;
            beam.startNewSubPath (0.345f, 0.20f);
            beam.lineTo (0.84f, 0.10f);
            beam.lineTo (0.84f, 0.25f);
            beam.lineTo (0.345f, 0.35f);
            beam.closeSubPath();
            p.addPath (beam);
            break;
        }
        case Icon::Fork: // tuning fork
        {
            Path s;
            s.startNewSubPath (0.32f, 0.06f);
            s.lineTo (0.32f, 0.48f);
            s.quadraticTo (0.32f, 0.66f, 0.5f, 0.66f);
            s.quadraticTo (0.68f, 0.66f, 0.68f, 0.48f);
            s.lineTo (0.68f, 0.06f);
            s.startNewSubPath (0.5f, 0.66f);
            s.lineTo (0.5f, 0.95f);
            p = stroked (s, 0.1f);
            break;
        }
        case Icon::Glide: // rising slide with arrow
        {
            Path s;
            s.startNewSubPath (0.08f, 0.84f);
            s.cubicTo (0.45f, 0.84f, 0.42f, 0.24f, 0.78f, 0.22f);
            p = stroked (s, 0.1f);
            addArrowHead (p, { 0.92f, 0.2f }, MathConstants<float>::halfPi, 0.13f);
            p.addEllipse (0.02f, 0.78f, 0.13f, 0.13f);
            break;
        }
        case Icon::Mic:
        {
            p.addRoundedRectangle (0.35f, 0.04f, 0.30f, 0.52f, 0.15f);
            Path s;
            s.startNewSubPath (0.2f, 0.4f);
            s.quadraticTo (0.2f, 0.72f, 0.5f, 0.72f);
            s.quadraticTo (0.8f, 0.72f, 0.8f, 0.4f);
            s.startNewSubPath (0.5f, 0.72f);
            s.lineTo (0.5f, 0.92f);
            s.startNewSubPath (0.32f, 0.93f);
            s.lineTo (0.68f, 0.93f);
            p.addPath (stroked (s, 0.08f));
            break;
        }
        case Icon::Gear:
        {
            const int teeth = 8;
            Path g;
            for (int i = 0; i < teeth * 4; ++i)
            {
                const float a = MathConstants<float>::twoPi * ((float) i - 0.5f) / (float) (teeth * 4);
                const float r = (i % 4 < 2) ? 0.47f : 0.36f;
                const juce::Point<float> pt (0.5f + r * std::sin (a), 0.5f - r * std::cos (a));
                if (i == 0) g.startNewSubPath (pt); else g.lineTo (pt);
            }
            g.closeSubPath();
            g.addEllipse (0.36f, 0.36f, 0.28f, 0.28f);
            g.setUsingNonZeroWinding (false);
            p = g;
            break;
        }
        case Icon::Speaker:
        {
            p.startNewSubPath (0.06f, 0.36f);
            p.lineTo (0.24f, 0.36f);
            p.lineTo (0.48f, 0.14f);
            p.lineTo (0.48f, 0.86f);
            p.lineTo (0.24f, 0.64f);
            p.lineTo (0.06f, 0.64f);
            p.closeSubPath();
            Path s;
            s.addCentredArc (0.5f, 0.5f, 0.18f, 0.18f, 0.0f, 0.5f, 2.64f, true);
            s.addCentredArc (0.5f, 0.5f, 0.36f, 0.36f, 0.0f, 0.55f, 2.59f, true);
            p.addPath (stroked (s, 0.08f));
            break;
        }
        case Icon::Palette:
        {
            Path g;
            g.addEllipse (0.04f, 0.12f, 0.92f, 0.76f);
            g.addEllipse (0.56f, 0.56f, 0.17f, 0.17f); // thumb hole
            g.addEllipse (0.22f, 0.30f, 0.13f, 0.13f);
            g.addEllipse (0.44f, 0.22f, 0.13f, 0.13f);
            g.addEllipse (0.66f, 0.30f, 0.13f, 0.13f);
            g.addEllipse (0.22f, 0.54f, 0.13f, 0.13f);
            g.setUsingNonZeroWinding (false);
            p = g;
            break;
        }
        case Icon::Sharp:
        {
            Path s;
            s.startNewSubPath (0.38f, 0.08f); s.lineTo (0.32f, 0.92f);
            s.startNewSubPath (0.68f, 0.08f); s.lineTo (0.62f, 0.92f);
            p = stroked (s, 0.08f);
            Path bars;
            bars.startNewSubPath (0.14f, 0.40f); bars.lineTo (0.86f, 0.30f);
            bars.startNewSubPath (0.14f, 0.72f); bars.lineTo (0.86f, 0.62f);
            p.addPath (stroked (bars, 0.13f));
            break;
        }
        case Icon::Cents: // fine ruler
        {
            Path s;
            s.startNewSubPath (0.06f, 0.72f); s.lineTo (0.94f, 0.72f);
            for (int i = 0; i <= 8; ++i)
            {
                const float x = 0.1f + 0.1f * (float) i;
                s.startNewSubPath (x, 0.72f);
                s.lineTo (x, i == 4 ? 0.18f : (i % 2 == 0 ? 0.42f : 0.54f));
            }
            p = stroked (s, 0.06f);
            break;
        }
        case Icon::Interval:
            addNote (p, 0.26f, 0.80f, 0.36f);
            addNote (p, 0.62f, 0.50f, 0.06f);
            break;
        case Icon::Snap: // staircase
        {
            Path s;
            s.startNewSubPath (0.06f, 0.9f);
            s.lineTo (0.30f, 0.9f); s.lineTo (0.30f, 0.66f);
            s.lineTo (0.54f, 0.66f); s.lineTo (0.54f, 0.42f);
            s.lineTo (0.78f, 0.42f); s.lineTo (0.78f, 0.18f);
            s.lineTo (0.94f, 0.18f);
            p = stroked (s, 0.1f);
            break;
        }
        case Icon::Target:
        {
            Path s;
            s.addEllipse (0.08f, 0.08f, 0.84f, 0.84f);
            s.addEllipse (0.28f, 0.28f, 0.44f, 0.44f);
            p = stroked (s, 0.08f);
            p.addEllipse (0.42f, 0.42f, 0.16f, 0.16f);
            break;
        }
        case Icon::Ratio: // fader
        {
            Path s;
            s.startNewSubPath (0.5f, 0.05f); s.lineTo (0.5f, 0.95f);
            for (int i = 0; i < 5; ++i)
            {
                const float y = 0.12f + 0.19f * (float) i;
                s.startNewSubPath (0.18f, y); s.lineTo (0.3f, y);
                s.startNewSubPath (0.7f, y);  s.lineTo (0.82f, y);
            }
            p = stroked (s, 0.06f);
            p.addRoundedRectangle (0.3f, 0.36f, 0.4f, 0.2f, 0.05f);
            break;
        }
        case Icon::Clock:
        {
            Path s;
            s.addEllipse (0.08f, 0.08f, 0.84f, 0.84f);
            s.startNewSubPath (0.5f, 0.5f); s.lineTo (0.5f, 0.22f);
            s.startNewSubPath (0.5f, 0.5f); s.lineTo (0.7f, 0.6f);
            p = stroked (s, 0.08f);
            break;
        }
        case Icon::Wave:
        {
            Path s;
            for (int i = 0; i <= 40; ++i)
            {
                const float x = 0.05f + 0.9f * (float) i / 40.0f;
                const float y = 0.5f - 0.32f * std::sin ((x - 0.05f) * MathConstants<float>::twoPi * 1.5f);
                if (i == 0) s.startNewSubPath (x, y); else s.lineTo (x, y);
            }
            p = stroked (s, 0.09f);
            break;
        }
        case Icon::Arrows:
        {
            Path s;
            s.startNewSubPath (0.32f, 0.9f); s.lineTo (0.32f, 0.25f);
            s.startNewSubPath (0.68f, 0.1f); s.lineTo (0.68f, 0.75f);
            p = stroked (s, 0.1f);
            addArrowHead (p, { 0.32f, 0.12f }, 0.0f, 0.14f);
            addArrowHead (p, { 0.68f, 0.88f }, MathConstants<float>::pi, 0.14f);
            break;
        }
        case Icon::Info:
        {
            Path s;
            s.addEllipse (0.08f, 0.08f, 0.84f, 0.84f);
            s.startNewSubPath (0.5f, 0.45f); s.lineTo (0.5f, 0.72f);
            p = stroked (s, 0.08f);
            p.addEllipse (0.44f, 0.24f, 0.12f, 0.12f);
            break;
        }
        case Icon::Mix:
        {
            Path s;
            s.addEllipse (0.06f, 0.2f, 0.58f, 0.58f);
            s.addEllipse (0.36f, 0.2f, 0.58f, 0.58f);
            p = stroked (s, 0.08f);
            break;
        }
        case Icon::Level: // bars
            for (int i = 0; i < 4; ++i)
            {
                const float h = 0.25f + 0.2f * (float) i;
                p.addRoundedRectangle (0.08f + 0.23f * (float) i, 0.92f - h, 0.16f, h, 0.03f);
            }
            break;
        case Icon::Swatch:
            p.addEllipse (0.1f, 0.1f, 0.8f, 0.8f);
            break;
        case Icon::Download:
        {
            // arrow dropping into a tray
            Path s;
            s.startNewSubPath (0.5f, 0.08f); s.lineTo (0.5f, 0.52f);
            s.startNewSubPath (0.1f, 0.58f); s.lineTo (0.1f, 0.88f); s.lineTo (0.9f, 0.88f); s.lineTo (0.9f, 0.58f);
            p = stroked (s, 0.1f);
            addArrowHead (p, { 0.5f, 0.66f }, MathConstants<float>::pi, 0.17f);
            break;
        }
        case Icon::Refresh:
        {
            Path s;
            s.addCentredArc (0.5f, 0.52f, 0.34f, 0.34f, 0.0f, 0.5f, MathConstants<float>::twoPi - 0.2f, true);
            p = stroked (s, 0.09f);
            addArrowHead (p, { 0.55f, 0.185f }, MathConstants<float>::halfPi, 0.14f);
            break;
        }
        case Icon::Keys:
        {
            // a small piano keyboard: outline, key dividers, three black keys
            Path s;
            s.addRoundedRectangle (0.06f, 0.18f, 0.88f, 0.64f, 0.06f);
            for (float x : { 0.28f, 0.5f, 0.72f })
            {
                s.startNewSubPath (x, 0.52f);
                s.lineTo (x, 0.82f);
            }
            p = stroked (s, 0.07f);
            for (float x : { 0.28f, 0.5f, 0.72f })
                p.addRectangle (x - 0.07f, 0.18f, 0.14f, 0.36f);
            break;
        }
        case Icon::Search:
        {
            Path s;
            s.addEllipse (0.12f, 0.12f, 0.52f, 0.52f);
            s.startNewSubPath (0.56f, 0.56f); s.lineTo (0.88f, 0.88f);
            p = stroked (s, 0.1f);
            break;
        }
        case Icon::Branch:
        {
            // two paths splitting: recommended / test
            Path s;
            s.startNewSubPath (0.3f, 0.92f); s.lineTo (0.3f, 0.2f);
            s.startNewSubPath (0.3f, 0.62f); s.cubicTo (0.3f, 0.45f, 0.72f, 0.48f, 0.72f, 0.3f);
            p = stroked (s, 0.09f);
            p.addEllipse (0.2f, 0.06f, 0.2f, 0.2f);
            p.addEllipse (0.62f, 0.12f, 0.2f, 0.2f);
            break;
        }
    }
    return p;
}

void XmbIcons::draw (Graphics& g, Icon icon, Rectangle<float> area, float alpha, bool glow, Colour swatch)
{
    auto path = getPath (icon);
    path.applyTransform (AffineTransform::scale (area.getWidth(), area.getHeight()).translated (area.getPosition()));

    if (glow)
        DropShadow (Colours::white.withAlpha (0.55f * alpha), roundToInt (area.getWidth() * 0.35f), {}).drawForPath (g, path);

    g.setColour (Colours::black.withAlpha (0.22f * alpha));
    g.fillPath (path, AffineTransform::translation (0.0f, area.getHeight() * 0.04f));

    if (icon == Icon::Swatch && ! swatch.isTransparent())
    {
        ColourGradient grad (swatch.brighter (0.4f), area.getX(), area.getY(),
                             swatch.darker (0.3f), area.getRight(), area.getBottom(), false);
        g.setGradientFill (grad);
        g.setOpacity (alpha);
        g.fillPath (path);
        g.setColour (Colours::white.withAlpha (alpha));
        g.strokePath (path, PathStrokeType (jmax (1.0f, area.getWidth() * 0.07f)));
        return;
    }

    g.setColour (Colours::white.withAlpha (alpha));
    g.fillPath (path);
}
