#include "Theme.h"
#include "PanelModel.h"

// More looks for panel knobs and sliders. Each draws inside the area it is given and scales with it,
// so a control keeps its character at any size.
namespace looks
{
using juce::Colour;
using juce::Graphics;
using juce::Path;
using juce::PathStrokeType;
using juce::Point;
using juce::Rectangle;

Opts optsOf (const juce::Component& c)
{
    const auto& pr = c.getProperties();
    Opts o;
    o.ticks = (bool) pr.getWithDefault ("ticks", false);
    o.glow = (bool) pr.getWithDefault ("glow", false);
    o.rounded = (bool) pr.getWithDefault ("rounded", false);
    o.thick = thicknessFactor ((int) pr.getWithDefault ("thickness", 0));
    o.scale = juce::jlimit (0.3f, 12.0f, (float) (double) pr.getWithDefault ("uiScale", 1.0));
    return o;
}

void halo (Graphics& g, Rectangle<float> r, Colour c, bool ellipse, float scale)
{
    for (int i = 4; i >= 1; --i)
    {
        const float grow = (float) i * 2.2f * scale;
        g.setColour (c.withAlpha (0.07f + 0.02f * (float) (5 - i)));

        if (ellipse) g.fillEllipse (r.expanded (grow));
        else         g.fillRoundedRectangle (r.expanded (grow), grow + 2.0f);
    }
}

namespace
{
    float cornerFor (const classic::Palette& p, float radius)
    {
        const auto fx = classic::effectsOf (p);
        return radius >= 0.0f ? radius : classic::metrics().cornerSize * fx.radius / 3.0f;
    }
}

void surface (Graphics& g, Rectangle<float> r, bool ellipse, Colour tint, bool down, bool over, float radius)
{
    const auto& p = theme::pal();
    const auto fx = classic::effectsOf (p);
    const bool dark = classic::isDark (p);
    const float corner = ellipse ? 0.0f : cornerFor (p, radius);
    const bool tinted = tint != Colour();

    Path shape;

    if (ellipse) shape.addEllipse (r);
    else         shape.addRoundedRectangle (r.getX(), r.getY(), r.getWidth(), r.getHeight(), corner);

    if (p.style == classic::Style::bevel)
    {
        g.setColour (tinted ? tint : p.face);
        g.fillPath (shape);

        const auto area = r.reduced (0.5f);
        const juce::Colour hi = down ? p.shadow : p.edge, lo = down ? p.edge : p.dark;

        if (ellipse)
        {
            Path a, b;
            a.addCentredArc (area.getCentreX(), area.getCentreY(), area.getWidth() * 0.5f, area.getHeight() * 0.5f, 0.0f,
                             juce::MathConstants<float>::pi * 0.75f, juce::MathConstants<float>::pi * 1.75f, true);
            b.addCentredArc (area.getCentreX(), area.getCentreY(), area.getWidth() * 0.5f, area.getHeight() * 0.5f, 0.0f,
                             -juce::MathConstants<float>::pi * 0.25f, juce::MathConstants<float>::pi * 0.75f, true);
            g.setColour (hi);  g.strokePath (a, PathStrokeType (1.5f));
            g.setColour (lo);  g.strokePath (b, PathStrokeType (1.5f));
        }
        else
        {
            g.setColour (hi);  g.fillRect (area.getX(), area.getY(), area.getWidth(), 1.0f);  g.fillRect (area.getX(), area.getY(), 1.0f, area.getHeight());
            g.setColour (lo);  g.fillRect (area.getX(), area.getBottom() - 1.0f, area.getWidth(), 1.0f);  g.fillRect (area.getRight() - 1.0f, area.getY(), 1.0f, area.getHeight());
        }

        if (over)
        {
            g.setColour (p.hover.withAlpha (0.18f));
            g.fillPath (shape);
        }

        return;
    }

    auto top = tinted ? tint.brighter (0.12f) : p.buttonTop, bottom = tinted ? tint.darker (0.12f) : p.buttonBottom;

    if (down)
    {
        const auto t = top;
        top = bottom.darker (0.08f);
        bottom = t.darker (0.08f);
    }

    if (p.style == classic::Style::glass && over && ! tinted)
    {
        top = classic::orElse (p.hoverTop, Colour (dark ? 0xff40637f : 0xffeaf6fd));
        bottom = classic::orElse (p.hoverBottom, Colour (dark ? 0xff27465f : 0xffa7d9f5));
    }
    else if (over)
    {
        top = top.brighter (0.06f);
        bottom = bottom.brighter (0.06f);
    }

    g.setGradientFill (juce::ColourGradient (top, 0.0f, r.getY(), bottom, 0.0f, r.getBottom(), false));
    g.fillPath (shape);

    {
        // gloss: the upper half is lighter, softly in Gel and with a hard edge in Glass
        juce::Graphics::ScopedSaveState state (g);
        g.reduceClipRegion (shape);
        const float dim = dark ? 0.5f : 1.0f;
        const auto gloss = r.withHeight (r.getHeight() * (p.style == classic::Style::glass ? 0.5f : 0.55f));
        const auto sheen = juce::Colours::white.withAlpha (fx.gloss * dim * (down ? 0.3f : 1.0f));

        if (fx.gloss > 0.0f)
        {
            if (p.style == classic::Style::glass)
            {
                g.setColour (sheen);
                g.fillRect (gloss);
            }
            else
            {
                g.setGradientFill (juce::ColourGradient (sheen, 0.0f, gloss.getY(), sheen.withAlpha (0.0f), 0.0f, gloss.getBottom(), false));
                g.fillRect (gloss);
            }
        }

        if (! down && fx.innerHighlight > 0.0f)
        {
            g.setColour (juce::Colours::white.withAlpha (fx.innerHighlight * dim));
            g.fillRect (r.getX() + corner * 0.5f + (ellipse ? r.getWidth() * 0.2f : 0.0f), r.getY() + 1.0f,
                        r.getWidth() - corner - (ellipse ? r.getWidth() * 0.4f : 0.0f), 1.0f);
        }
    }

    if (over && fx.glow > 0.0f && ! ellipse)
    {
        for (int i = 3; i >= 1; --i)
        {
            g.setColour (p.hover.withAlpha (fx.glow * 0.18f / (float) i));
            g.drawRoundedRectangle (r.expanded ((float) i * 0.5f), corner + (float) i * 0.5f, 1.0f);
        }
    }

    const auto outline = p.style == classic::Style::gel ? Colour (dark ? 0xff6d8fc2 : 0xff24518f) : p.dark;
    g.setColour (p.style == classic::Style::glass && over ? p.hover : classic::orElse (p.buttonOutline, outline));

    if (ellipse) g.drawEllipse (r.reduced (0.5f), 1.0f);
    else         g.drawRoundedRectangle (r.reduced (0.5f), corner, 1.0f);
}

void well (Graphics& g, Rectangle<float> r, bool ellipse, float radius)
{
    const auto& p = theme::pal();
    const auto fx = classic::effectsOf (p);
    const float corner = ellipse ? 0.0f : cornerFor (p, radius);

    Path shape;

    if (ellipse) shape.addEllipse (r);
    else         shape.addRoundedRectangle (r.getX(), r.getY(), r.getWidth(), r.getHeight(), corner);

    g.setColour (p.window);
    g.fillPath (shape);

    if (p.style == classic::Style::bevel)
    {
        const auto area = r.reduced (0.5f);

        if (ellipse)
        {
            Path a, b;
            a.addCentredArc (area.getCentreX(), area.getCentreY(), area.getWidth() * 0.5f, area.getHeight() * 0.5f, 0.0f,
                             juce::MathConstants<float>::pi * 0.75f, juce::MathConstants<float>::pi * 1.75f, true);
            b.addCentredArc (area.getCentreX(), area.getCentreY(), area.getWidth() * 0.5f, area.getHeight() * 0.5f, 0.0f,
                             -juce::MathConstants<float>::pi * 0.25f, juce::MathConstants<float>::pi * 0.75f, true);
            g.setColour (p.shadow);  g.strokePath (a, PathStrokeType (1.5f));
            g.setColour (p.edge);    g.strokePath (b, PathStrokeType (1.5f));
        }
        else
        {
            g.setColour (p.shadow);  g.fillRect (area.getX(), area.getY(), area.getWidth(), 1.0f);  g.fillRect (area.getX(), area.getY(), 1.0f, area.getHeight());
            g.setColour (p.edge);    g.fillRect (area.getX(), area.getBottom() - 1.0f, area.getWidth(), 1.0f);  g.fillRect (area.getRight() - 1.0f, area.getY(), 1.0f, area.getHeight());
        }

        return;
    }

    if (fx.fieldShade > 0.0f)
    {
        juce::Graphics::ScopedSaveState state (g);
        g.reduceClipRegion (shape);
        const float depth = juce::jmin (6.0f, (ellipse ? r.getHeight() : r.getHeight()) * 0.4f);
        g.setGradientFill (juce::ColourGradient (juce::Colours::black.withAlpha (fx.fieldShade * (classic::isDark (p) ? 1.6f : 1.0f)), 0.0f, r.getY(),
                                                 juce::Colours::transparentBlack, 0.0f, r.getY() + depth, false));
        g.fillRect (r);
    }

    g.setColour (p.border);

    if (ellipse) g.drawEllipse (r.reduced (0.5f), 1.0f);
    else         g.drawRoundedRectangle (r.reduced (0.5f), corner, 1.0f);
}

void lamp (Graphics& g, Rectangle<float> dot, Colour accent, bool on)
{
    const auto& p = theme::pal();
    const auto fx = classic::effectsOf (p);
    const auto base = on ? accent : p.window.darker (0.15f);

    if (p.style == classic::Style::bevel || fx.gloss <= 0.0f)
    {
        g.setColour (base);
        g.fillEllipse (dot);
    }
    else
    {
        g.setGradientFill (juce::ColourGradient (on ? accent.brighter (0.5f) : p.window.brighter (0.15f), dot.getCentreX() - dot.getWidth() * 0.2f,
                                                 dot.getY() + dot.getHeight() * 0.15f, on ? accent.darker (0.2f) : p.window.darker (0.3f),
                                                 dot.getRight(), dot.getBottom(), true));
        g.fillEllipse (dot);
        g.setColour (juce::Colours::white.withAlpha (fx.gloss * (on ? 0.5f : 0.25f)));
        g.fillEllipse (Rectangle<float> (dot.getWidth() * 0.5f, dot.getHeight() * 0.32f).withCentre ({ dot.getCentreX(), dot.getY() + dot.getHeight() * 0.3f }));
    }

    g.setColour (p.style == classic::Style::bevel ? p.shadow : p.edge);
    g.drawEllipse (dot.reduced (0.5f), 1.0f);
}

namespace
{
    Colour accentOf (const juce::Slider& s)
    {
        return theme::readableOn (s.findColour (juce::Slider::rotarySliderFillColourId), theme::pal().window, 2.0f)
                   .withMultipliedAlpha (s.isEnabled() ? 1.0f : 0.4f);
    }

    Colour accentOfTrack (const juce::Slider& s)
    {
        return s.findColour (juce::Slider::trackColourId).withMultipliedAlpha (s.isEnabled() ? 1.0f : 0.4f);
    }

    void arcStroke (Graphics& g, Point<float> c, float r, float from, float to, float width, Colour colour, bool round)
    {
        Path p;
        p.addCentredArc (c.x, c.y, r, r, 0.0f, from, to, true);
        g.setColour (colour);
        g.strokePath (p, PathStrokeType (width, PathStrokeType::curved, round ? PathStrokeType::rounded : PathStrokeType::butt));
    }

    void bodyDisc (Graphics& g, Point<float> c, float r, bool lit)
    {
        const auto& p = theme::pal();
        const auto box = Rectangle<float> (r * 2.0f, r * 2.0f).withCentre (c);
        surface (g, box, true, lit ? p.buttonTop.brighter (0.2f) : Colour(), false, false);
    }

    void tickRing (Graphics& g, Point<float> c, float r, float len, float from, float to, int n, Colour colour, float width)
    {
        g.setColour (colour);

        for (int i = 0; i < n; ++i)
        {
            const float a = from + (float) i / (float) (n - 1) * (to - from);
            g.drawLine ({ c.getPointOnCircumference (r - len, a), c.getPointOnCircumference (r, a) }, width);
        }
    }
}

//==============================================================================
void drawKnob (Graphics& g, Rectangle<float> area, float prop, float a0, float a1, int variant, const Opts& o, juce::Slider& s)
{
    const auto& p = theme::pal();
    const auto accent = accentOf (s);
    const auto c = area.getCentre();
    float radius = juce::jmin (area.getWidth(), area.getHeight()) * 0.5f - 2.0f;

    if (radius < 5.0f)
        return;

    const float angle = a0 + prop * (a1 - a0);
    const float u = radius / 30.0f;                      // a unit that grows with the knob
    const float line = juce::jmax (1.2f, 2.0f * u * o.thick);
    const bool round = o.rounded;
    const bool alive = s.isEnabled();

    // tick marks around the outside; the vintage knob always has them
    if (o.ticks || variant == 3)
    {
        const float len = juce::jmax (3.0f, radius * 0.12f);
        tickRing (g, c, radius, len, a0, a1, 11, p.text.withAlpha (0.7f), juce::jmax (1.0f, u * 0.9f));
        radius -= len + 2.0f;
    }

    const auto pointerFrom = [&] (float inner, float outer, float width, Colour col)
    {
        g.setColour (col);
        g.drawLine ({ c.getPointOnCircumference (inner, angle), c.getPointOnCircumference (outer, angle) }, width);
    };

    switch (variant)
    {
        case 3:   // vintage: a ridged cap with a pointer line
        {
            const float body = radius * 0.86f;

            if (o.glow)
                halo (g, Rectangle<float> (body * 2.0f, body * 2.0f).withCentre (c), accent.withAlpha (0.5f), true, u * 0.5f);

            bodyDisc (g, c, body, false);

            for (int i = 0; i < 28; ++i)   // the knurling
            {
                const float a = (float) i / 28.0f * juce::MathConstants<float>::twoPi;
                g.setColour (p.dark.withAlpha (0.45f));
                g.drawLine ({ c.getPointOnCircumference (body * 0.86f, a), c.getPointOnCircumference (body * 0.98f, a) }, 1.0f);
            }

            bodyDisc (g, c, body * 0.72f, true);
            pointerFrom (body * 0.15f, body * 0.68f, line * 1.2f, alive ? accent : p.text.withAlpha (0.4f));
            break;
        }

        case 4:   // flat: one coloured disc with a line
        {
            const float body = radius * 0.94f;
            const auto box = Rectangle<float> (body * 2.0f, body * 2.0f).withCentre (c);

            if (o.glow)
                halo (g, box, accent.withAlpha (0.6f), true, u * 0.5f);

            g.setColour (accent.interpolatedWith (p.window, 0.55f));
            g.fillEllipse (box);
            g.setColour (accent);
            g.drawEllipse (box.reduced (line * 0.5f), line * 0.7f);
            pointerFrom (body * 0.3f, body * 0.82f, line * 1.3f, theme::blackOrWhiteOn (accent.interpolatedWith (p.window, 0.55f)));
            break;
        }

        case 5:   // pointer: a dark disc and a bold wedge
        {
            const float body = radius * 0.92f;
            const auto box = Rectangle<float> (body * 2.0f, body * 2.0f).withCentre (c);
            surface (g, box, true, p.window.interpolatedWith (p.face, 0.25f), false, false);

            Path wedge;
            const float half = juce::jmax (0.14f, 0.2f * o.thick);
            wedge.startNewSubPath (c.getPointOnCircumference (body * 0.92f, angle));
            wedge.lineTo (c.getPointOnCircumference (body * 0.3f, angle - half * 2.2f));
            wedge.lineTo (c.getPointOnCircumference (body * 0.3f, angle + half * 2.2f));
            wedge.closeSubPath();

            if (o.glow)
            {
                g.setColour (accent.withAlpha (0.25f));
                g.strokePath (wedge, PathStrokeType (u * 5.0f, PathStrokeType::curved, PathStrokeType::rounded));
            }

            g.setColour (accent);
            g.fillPath (wedge);
            break;
        }

        case 6:   // segmented: a ring of lamps
        {
            const int n = 15;
            const float width = juce::jmax (3.0f, radius * 0.24f * o.thick);
            const float ringR = radius - width * 0.5f;
            const float step = (a1 - a0) / (float) n;

            for (int i = 0; i < n; ++i)
            {
                const bool lit = alive && ((float) i + 0.5f) / (float) n <= prop + 0.0001f;
                const float from = a0 + (float) i * step + step * 0.14f, to = a0 + (float) (i + 1) * step - step * 0.14f;

                if (lit && o.glow)
                    arcStroke (g, c, ringR, from, to, width + u * 3.0f, accent.withAlpha (0.25f), round);

                arcStroke (g, c, ringR, from, to, width, lit ? accent : p.window.brighter (0.12f), round);
            }

            bodyDisc (g, c, juce::jmax (3.0f, radius - width - 3.0f) * 0.8f, false);
            pointerFrom (radius * 0.18f, radius * 0.5f, line, p.text);
            break;
        }

        case 7:   // chicken head: a beak that points at the value
        {
            const float body = radius * 0.92f;
            bodyDisc (g, c, body * 0.5f, false);   // the knob itself; the beak sits on top and reaches past it

            Path beak;
            beak.startNewSubPath (c.getPointOnCircumference (body, angle));
            beak.lineTo (c.getPointOnCircumference (body * 0.42f, angle + 1.0f));
            beak.lineTo (c.getPointOnCircumference (body * 0.36f, angle + juce::MathConstants<float>::pi));
            beak.lineTo (c.getPointOnCircumference (body * 0.42f, angle - 1.0f));
            beak.closeSubPath();
            beak = beak.createPathWithRoundedCorners (body * 0.1f);

            if (o.glow)
            {
                g.setColour (accent.withAlpha (0.25f));
                g.strokePath (beak, PathStrokeType (u * 5.0f));
            }

            {
                // the beak takes the theme's button face and outline
                const auto fx = classic::effectsOf (p);
                g.setGradientFill (juce::ColourGradient (p.buttonTop, c.x - body * 0.5f, c.y - body * 0.5f,
                                                         p.buttonBottom, c.x + body * 0.6f, c.y + body * 0.6f, false));
                g.fillPath (beak);

                if (fx.gloss > 0.0f)
                {
                    juce::Graphics::ScopedSaveState keep (g);
                    g.reduceClipRegion (beak.getBounds().toNearestInt());
                    g.setColour (juce::Colours::white.withAlpha (fx.gloss * 0.5f));
                    g.fillPath (beak, juce::AffineTransform::scale (0.8f, 0.8f, c.x, c.y).translated (-body * 0.03f, -body * 0.04f));
                }

                g.setColour (p.style == classic::Style::bevel ? p.dark : classic::orElse (p.buttonOutline, p.edge));
                g.strokePath (beak, PathStrokeType (1.2f));
            }
            pointerFrom (body * 0.45f, body * 0.92f, line, alive ? accent : p.text.withAlpha (0.4f));
            break;
        }

        case 8:   // minimal: a thin ring and a dot
        {
            const float ringR = radius * 0.88f;
            arcStroke (g, c, ringR, a0, a1, juce::jmax (1.0f, u * 0.9f * o.thick), p.text.withAlpha (0.28f), true);

            if (alive)
            {
                if (o.glow)
                    arcStroke (g, c, ringR, a0, angle, line * 1.0f + u * 4.0f, accent.withAlpha (0.2f), true);

                arcStroke (g, c, ringR, a0, angle, line * 1.1f, accent, true);
            }

            const float dot = juce::jmax (3.0f, 4.0f * u * (0.6f + 0.4f * o.thick));
            g.setColour (alive ? accent : p.text.withAlpha (0.4f));
            g.fillEllipse (Rectangle<float> (dot * 2.0f, dot * 2.0f).withCentre (c.getPointOnCircumference (ringR, angle)));
            pointerFrom (radius * 0.18f, radius * 0.5f, juce::jmax (1.0f, u), p.text.withAlpha (0.6f));
            break;
        }

        default:  // 9, neon ring: a glowing arc around a dark disc
        {
            const float width = juce::jmax (3.0f, radius * 0.17f * o.thick);
            const float ringR = radius - width * 0.5f - u;
            arcStroke (g, c, ringR, a0, a1, width, p.window.brighter (0.1f), round);

            if (alive)
            {
                for (int i = 3; i >= 1; --i)
                    arcStroke (g, c, ringR, a0, angle, width + (float) i * u * (o.glow ? 2.4f : 1.4f),
                               accent.withAlpha (o.glow ? 0.16f : 0.09f), true);

                arcStroke (g, c, ringR, a0, angle, width, accent, round);
            }

            const float inner = radius - width - u * 4.0f;
            g.setColour (p.window.darker (0.1f));
            g.fillEllipse (Rectangle<float> (inner * 2.0f, inner * 2.0f).withCentre (c));
            g.setColour (accent.withAlpha (0.45f));
            g.drawEllipse (Rectangle<float> (inner * 2.0f, inner * 2.0f).withCentre (c), 1.0f);
            pointerFrom (inner * 0.25f, inner * 0.8f, line, accent);
            break;
        }
    }
}

//==============================================================================
void drawLinear (Graphics& g, Rectangle<int> area, float pos, bool vertical, int variant, const Opts& o, juce::Slider& s)
{
    const auto& p = theme::pal();
    const auto accent = accentOfTrack (s);
    const bool alive = s.isEnabled();
    const auto r = area.toFloat();
    const float u = o.scale;
    const float cross = vertical ? r.getWidth() : r.getHeight();
    const float length = vertical ? r.getHeight() : r.getWidth();
    const auto centre = r.getCentre();

    // along: 0 at the low end; a point at distance d from the low end, `off` to the side of the middle
    const auto at = [&] (float along, float off) -> Point<float>
    {
        return vertical ? Point<float> (centre.x + off, r.getBottom() - along) : Point<float> (r.getX() + along, centre.y + off);
    };

    const float posAlong = vertical ? r.getBottom() - pos : pos - r.getX();
    const float prop = juce::jlimit (0.0f, 1.0f, length > 0.0f ? posAlong / length : 0.0f);

    // a bar from `a` to `b` along the slider, `width` across, centred on the slider
    const auto bar = [&] (float a, float b, float width)
    {
        const auto p1 = at (juce::jmin (a, b), 0.0f), p2 = at (juce::jmax (a, b), 0.0f);
        return vertical ? Rectangle<float> (p1.x - width * 0.5f, p2.y, width, p1.y - p2.y)
                        : Rectangle<float> (p1.x, p1.y - width * 0.5f, p2.x - p1.x, width);
    };

    const auto marks = [&] (int n, float reach, float inner, Colour col)
    {
        g.setColour (col);

        for (int i = 0; i < n; ++i)
        {
            const float along = length * (float) i / (float) (n - 1);
            g.drawLine ({ at (along, -reach), at (along, -inner) }, 1.0f);
            g.drawLine ({ at (along, inner), at (along, reach) }, 1.0f);
        }
    };

    const auto fillRound = [&] (Rectangle<float> rc, float radius)
    {
        g.fillRoundedRectangle (rc, o.rounded ? juce::jmax (radius, juce::jmin (rc.getWidth(), rc.getHeight()) * 0.5f) : radius);
    };

    switch (variant)
    {
        case 2:   // channel strip: a groove with a scale and a wide cap
        {
            const float groove = juce::jmax (3.0f, 5.0f * u * o.thick);
            const auto slot = bar (0.0f, length, groove);
            well (g, slot.expanded (1.5f), false, o.rounded ? slot.getWidth() * 0.5f : -1.0f);
            g.setColour (accent.withAlpha (0.9f));
            fillRound (bar (0.0f, posAlong, groove), 1.5f);

            if (alive && o.glow)
                halo (g, bar (0.0f, posAlong, groove), accent, false, u * 0.4f);

            marks (o.ticks ? 21 : 11, juce::jmin (cross * 0.5f, 16.0f * u), 5.0f * u + groove * 0.5f, p.text.withAlpha (0.55f));

            const float capLong = 18.0f * u, capWide = juce::jmin (cross, 34.0f * u);
            const auto cap = (vertical ? Rectangle<float> (capWide, capLong) : Rectangle<float> (capLong, capWide)).withCentre (at (posAlong, 0.0f));
            classic::raised (g, cap.toNearestInt(), false, s.isMouseOverOrDragging());
            g.setColour (p.text.withAlpha (0.8f));
            g.drawLine ({ at (posAlong, -capWide * 0.35f), at (posAlong, capWide * 0.35f) }, 1.5f * u);
            break;
        }

        case 3:   // thin line: a hairline and a small round thumb
        {
            const float line = juce::jmax (1.0f, 1.5f * u * o.thick);
            g.setColour (p.text.withAlpha (0.35f));
            g.fillRect (bar (0.0f, length, line));

            if (o.ticks)
            {
                g.setColour (p.text.withAlpha (0.5f));

                for (int i = 0; i < 11; ++i)
                    g.fillEllipse (Rectangle<float> (3.0f * u, 3.0f * u).withCentre (at (length * (float) i / 10.0f, 8.0f * u + line)));
            }

            if (alive && o.glow)
                halo (g, bar (0.0f, posAlong, line * 2.0f), accent, false, u * 0.35f);

            g.setColour (accent);
            g.fillRect (bar (0.0f, posAlong, line * 1.8f));
            const float d = juce::jmin (cross, 13.0f * u);
            const auto thumb = Rectangle<float> (d, d).withCentre (at (posAlong, 0.0f));
            surface (g, thumb, true, Colour(), false, s.isMouseOverOrDragging());
            g.setColour (alive ? accent : p.text.withAlpha (0.4f));
            g.drawEllipse (thumb.reduced (1.5f), juce::jmax (1.2f, 1.6f * u));
            break;
        }

        case 4:   // filled: a thick bar that fills up
        {
            const float width = juce::jmin (cross, juce::jmax (6.0f, 14.0f * u * o.thick));
            const auto track = bar (0.0f, length, width);
            well (g, track, false, o.rounded ? width * 0.5f : -1.0f);

            if (alive)
            {
                if (o.glow)
                    halo (g, bar (0.0f, posAlong, width), accent, false, u * 0.4f);

                g.setColour (accent);
                fillRound (bar (0.0f, posAlong, width).reduced (vertical ? 2.0f : 0.0f, vertical ? 0.0f : 2.0f), 2.0f);
                g.setColour (theme::blackOrWhiteOn (accent).withAlpha (0.55f));
                g.drawLine ({ at (posAlong, -width * 0.5f + 2.0f), at (posAlong, width * 0.5f - 2.0f) }, juce::jmax (1.0f, u));
            }

            if (o.ticks)
                marks (11, width * 0.5f + 6.0f * u, width * 0.5f + 2.0f, p.text.withAlpha (0.5f));

            break;
        }

        case 5:   // LED ladder: a stack of lamps
        {
            const float lamp = juce::jmax (3.0f, 5.0f * u * o.thick), gap = juce::jmax (1.5f, 2.0f * u);
            const int n = juce::jmax (2, (int) (length / (lamp + gap)));
            const float width = juce::jmin (cross, juce::jmax (6.0f, 16.0f * u));

            for (int i = 0; i < n; ++i)
            {
                const float a = ((float) i + 0.5f) / (float) n;
                const bool lit = alive && a <= prop + 0.0001f;
                const auto cell = (vertical ? Rectangle<float> (width, lamp) : Rectangle<float> (lamp, width))
                                      .withCentre (at (length * a, 0.0f));
                const auto col = a > 0.85f ? Colour (0xffe5484d) : a > 0.7f ? Colour (0xfff5a524) : accent;

                if (lit && o.glow)
                    halo (g, cell, col, false, u * 0.25f);

                g.setColour (lit ? col : p.window.brighter (0.1f));
                fillRound (cell, 1.0f);
            }

            if (o.ticks)
                marks (6, width * 0.5f + 7.0f * u, width * 0.5f + 3.0f * u, p.text.withAlpha (0.5f));

            break;
        }

        case 6:   // centre zero: fills out from the middle
        {
            const float width = juce::jmin (cross, juce::jmax (4.0f, 8.0f * u * o.thick));
            const float mid = length * 0.5f;
            well (g, bar (0.0f, length, width), false, o.rounded ? width * 0.5f : -1.0f);

            if (alive)
            {
                if (o.glow)
                    halo (g, bar (mid, posAlong, width), accent, false, u * 0.3f);

                g.setColour (accent);
                g.fillRect (bar (mid, posAlong, width).reduced (vertical ? 1.0f : 0.0f, vertical ? 0.0f : 1.0f));
            }

            g.setColour (p.text.withAlpha (0.75f));
            g.drawLine ({ at (mid, -width * 0.5f - 4.0f * u), at (mid, width * 0.5f + 4.0f * u) }, 1.5f);

            if (o.ticks)
                marks (11, width * 0.5f + 8.0f * u, width * 0.5f + 4.0f * u, p.text.withAlpha (0.4f));

            const float d = juce::jmax (8.0f, 11.0f * u);
            Path diamond;
            const auto m = at (posAlong, 0.0f);
            diamond.addQuadrilateral (m.x, m.y - d * 0.7f, m.x + d * 0.7f, m.y, m.x, m.y + d * 0.7f, m.x - d * 0.7f, m.y);
            g.setGradientFill (juce::ColourGradient (p.buttonTop, 0.0f, m.y - d * 0.7f, p.buttonBottom, 0.0f, m.y + d * 0.7f, false));
            g.fillPath (diamond);
            g.setColour (alive ? accent : p.text.withAlpha (0.4f));
            g.strokePath (diamond, PathStrokeType (juce::jmax (1.2f, 1.5f * u)));
            break;
        }

        default:  // 7, ball: a groove and a round handle
        {
            const float groove = juce::jmax (2.0f, 4.0f * u * o.thick);
            well (g, bar (0.0f, length, groove).expanded (1.5f), false, groove);

            if (alive)
            {
                g.setColour (accent);
                fillRound (bar (0.0f, posAlong, groove), 1.5f);
            }

            if (o.ticks)
                marks (11, groove * 0.5f + 9.0f * u, groove * 0.5f + 6.0f * u, p.text.withAlpha (0.5f));

            const float d = juce::jmin (cross, 22.0f * u);
            const auto ball = Rectangle<float> (d, d).withCentre (at (posAlong, 0.0f));

            if (alive && o.glow)
                halo (g, ball, accent, true, u * 0.5f);

            surface (g, ball, true, Colour(), false, s.isMouseOverOrDragging());
            g.setColour (alive ? accent : p.text.withAlpha (0.4f));
            g.fillEllipse (Rectangle<float> (d * 0.28f, d * 0.28f).withCentre (ball.getCentre()));
            break;
        }
    }
}
}
