// Themed LookAndFeel, drawn by hand so each theme matches on every OS.
#pragma once

namespace classic
{
enum class Style { bevel, gel, glass };

struct Palette
{
    juce::String id, name;
    Style style = Style::bevel;
    juce::Colour face, window, text, light, shadow, dark, edge, border,
                 selection, selectionText, title1, title2, titleText, wave,
                 buttonTop, buttonBottom, hover;

    // Optional. Left unset, each follows the style and whether the palette is dark.
    juce::Colour buttonOutline {}, hoverTop {}, hoverBottom {}, closeButton {}, titleButton {},
                 titleGlyph {}, tooltip {}, tooltipText {}, tooltipOutline {};
};

// Calls f (tokenName, member) for every colour. The names are those used in theme files.
template <typename PaletteType, typename F>
void forEachColour (PaletteType& p, F&& f)
{
   #define CLASSIC_COLOUR(member) f (#member, p.member);
    CLASSIC_COLOUR (face)          CLASSIC_COLOUR (window)       CLASSIC_COLOUR (text)
    CLASSIC_COLOUR (light)         CLASSIC_COLOUR (shadow)       CLASSIC_COLOUR (dark)
    CLASSIC_COLOUR (edge)          CLASSIC_COLOUR (border)       CLASSIC_COLOUR (selection)
    CLASSIC_COLOUR (selectionText) CLASSIC_COLOUR (title1)       CLASSIC_COLOUR (title2)
    CLASSIC_COLOUR (titleText)     CLASSIC_COLOUR (wave)         CLASSIC_COLOUR (buttonTop)
    CLASSIC_COLOUR (buttonBottom)  CLASSIC_COLOUR (hover)        CLASSIC_COLOUR (buttonOutline)
    CLASSIC_COLOUR (hoverTop)      CLASSIC_COLOUR (hoverBottom)  CLASSIC_COLOUR (closeButton)
    CLASSIC_COLOUR (titleButton)   CLASSIC_COLOUR (titleGlyph)   CLASSIC_COLOUR (tooltip)
    CLASSIC_COLOUR (tooltipText)   CLASSIC_COLOUR (tooltipOutline)
   #undef CLASSIC_COLOUR
}

// Sizes and fonts shared by all themes. Set them before creating windows.
struct Metrics
{
    float fontSize = 13.0f, cornerSize = 3.0f;
    int scrollbarWidth = 16;
    juce::String typeface; // empty: the system default sans-serif
};

inline Metrics& metrics() { static Metrics m; return m; }

namespace detail
{
// Each theme comes in a light and a dark version, in the same order.
// A deque, so references to palettes stay valid when themes are added.
inline std::deque<Palette>& registry (bool darkMode)
{
    using C = juce::Colour;
    static std::deque<Palette> light {
        { "bevel", "Bevel", Style::bevel,
          C (0xffc0c0c0), C (0xffffffff), C (0xff000000), C (0xffdfdfdf), C (0xff808080), C (0xff000000), C (0xffffffff), C (0xff808080),
          C (0xff000080), C (0xffffffff), C (0xff000080), C (0xff1084d0), C (0xffffffff),
          C (0xff000080), C (0xffc0c0c0), C (0xffc0c0c0), C (0xffc0c0c0) },
        { "gel", "Gel", Style::gel,
          C (0xffece9d8), C (0xffffffff), C (0xff000000), C (0xfff6f5ee), C (0xffaca899), C (0xff716f64), C (0xffffffff), C (0xff7f9db9),
          C (0xff316ac5), C (0xffffffff), C (0xff3a93ff), C (0xff0053e1), C (0xffffffff),
          C (0xff316ac5), C (0xffffffff), C (0xffe3e1d4), C (0xfff8b331) },
        { "glass", "Glass", Style::glass,
          C (0xfff0f0f0), C (0xffffffff), C (0xff000000), C (0xffe8e8e8), C (0xffc8c8c8), C (0xff707070), C (0xffffffff), C (0xffabadb3),
          C (0xff3399ff), C (0xffffffff), C (0xffd6e6f7), C (0xffa9c4e0), C (0xff000000),
          C (0xff2b78c5), C (0xfff3f3f3), C (0xffd2d2d2), C (0xff3c7fb1) } };
    static std::deque<Palette> dark {
        { "bevel", "Bevel", Style::bevel,
          C (0xff3c3c3c), C (0xff1e1e1e), C (0xffe4e4e4), C (0xff4a4a4a), C (0xff1a1a1a), C (0xff000000), C (0xff707070), C (0xff707070),
          C (0xff2f62b5), C (0xffffffff), C (0xff101850), C (0xff2a5a8a), C (0xffffffff),
          C (0xff6fb3ff), C (0xff3c3c3c), C (0xff3c3c3c), C (0xff3c3c3c) },
        { "gel", "Gel", Style::gel,
          C (0xff37352e), C (0xff1f1e1a), C (0xffece9dc), C (0xff45433a), C (0xff1a1916), C (0xff8a8674), C (0xff5c594d), C (0xff5d7391),
          C (0xff316ac5), C (0xffffffff), C (0xff2468c4), C (0xff0a2f78), C (0xffffffff),
          C (0xff6ea8ff), C (0xff56534a), C (0xff3c3a33), C (0xffc98f24) },
        { "glass", "Glass", Style::glass,
          C (0xff2d2f33), C (0xff1b1d20), C (0xffe6e9ee), C (0xff3a3d42), C (0xff141517), C (0xff7a808a), C (0xff50545b), C (0xff4d525a),
          C (0xff2f7fd1), C (0xffffffff), C (0xff45596e), C (0xff232f3d), C (0xffffffff),
          C (0xff62b0f5), C (0xff4a4e55), C (0xff33363c), C (0xff4f9fd6) } };
    return darkMode ? dark : light;
}
} // namespace detail

inline const std::deque<Palette>& themes (bool darkMode = false) { return detail::registry (darkMode); }

// Ids from earlier versions still work: classic is bevel, luna is gel, aero is glass.
inline juce::String canonicalId (const juce::String& id)
{
    if (id == "classic") return "bevel";
    if (id == "luna")    return "gel";
    if (id == "aero")    return "glass";
    return id;
}

// Unknown ids fall back to Bevel.
inline const Palette& find (const juce::String& rawId, bool darkMode)
{
    const auto id = canonicalId (rawId);
    for (auto& t : themes (darkMode))
        if (id == t.id) return t;
    return themes (darkMode).front();
}

inline bool contains (const juce::String& rawId)
{
    const auto id = canonicalId (rawId);
    for (auto& t : themes())
        if (id == t.id) return true;
    return false;
}

// Adds a theme, or replaces the one with the same id. Call on the message thread,
// then apply the user's choice again so open windows pick up the change.
inline void addTheme (const Palette& light, Palette dark)
{
    jassert (light.id.isNotEmpty());
    dark.id = light.id;
    dark.name = light.name;
    dark.style = light.style;
    for (bool darkMode : { false, true })
    {
        auto& list = detail::registry (darkMode);
        const auto& source = darkMode ? dark : light;
        bool replaced = false;
        for (auto& t : list)
            if (t.id == source.id) { t = source; replaced = true; }
        if (! replaced) list.push_back (source);
    }
}

inline bool isDark (const Palette& p) { return p.face.getPerceivedBrightness() < 0.5f; }

// WCAG contrast ratio, from 1 (none) to 21. 4.5 is the usual minimum for text.
inline float contrastRatio (juce::Colour a, juce::Colour b)
{
    auto luminance = [] (juce::Colour c)
    {
        auto linear = [] (float v) { return v <= 0.04045f ? v / 12.92f : std::pow ((v + 0.055f) / 1.055f, 2.4f); };
        return 0.2126f * linear (c.getFloatRed()) + 0.7152f * linear (c.getFloatGreen())
             + 0.0722f * linear (c.getFloatBlue());
    };
    const float x = luminance (a), y = luminance (b);
    return (juce::jmax (x, y) + 0.05f) / (juce::jmin (x, y) + 0.05f);
}

// Recolours the highlights: selection, its text (black or white, whichever reads better) and wave.
inline Palette withAccent (Palette p, juce::Colour accent)
{
    p.selection = accent;
    p.selectionText = contrastRatio (accent, juce::Colours::white) >= contrastRatio (accent, juce::Colours::black)
                          ? juce::Colours::white : juce::Colours::black;
    p.wave = isDark (p) ? accent.brighter (0.5f) : accent;
    return p;
}

// An optional colour if the palette sets it, otherwise the fallback.
inline juce::Colour orElse (juce::Colour c, juce::Colour fallback) { return c == juce::Colour() ? fallback : c; }

// The Color setting: recolours any theme, in either mode.
struct ColourChoice
{
    juce::String id, name;
    juce::Colour colour; // unset for "default", which keeps the theme's own colours
};

namespace detail
{
inline std::deque<ColourChoice>& colourRegistry()
{
    using C = juce::Colour;
    static std::deque<ColourChoice> list {
        { "default", "Default", C() },
        { "teal",     "Teal",     C (0xff0f7c80) },
        { "green",    "Green",    C (0xff3a7d32) },
        { "purple",   "Purple",   C (0xff6b3fa0) },
        { "red",      "Red",      C (0xffb03038) },
        { "orange",   "Orange",   C (0xffb35c00) },
        { "graphite", "Graphite", C (0xff5f6368) } };
    return list;
}
} // namespace detail

inline const std::deque<ColourChoice>& colourChoices() { return detail::colourRegistry(); }

// Adds a colour, or replaces the one with the same id.
inline void addColourChoice (const ColourChoice& choice)
{
    jassert (choice.id.isNotEmpty() && choice.id != "default");
    if (choice.id.isEmpty() || choice.id == "default") return;
    for (auto& c : detail::colourRegistry())
        if (c.id == choice.id) { c = choice; return; }
    detail::colourRegistry().push_back (choice);
}

namespace detail
{
// c with another hue, at the same luminance, so it is as light to the eye as before.
inline juce::Colour withHueAtSameLuminance (juce::Colour c, float hue, float saturation)
{
    auto lightness = [] (juce::Colour x) { return contrastRatio (x, juce::Colours::black); };
    const float target = lightness (c);
    // Hues that are too dark even at full brightness give up some saturation instead.
    const bool fade = lightness (juce::Colour (hue, saturation, 1.0f, 1.0f)) < target;
    auto trial = [=] (float x)
    {
        return fade ? juce::Colour (hue, saturation * (1.0f - x), 1.0f, 1.0f) : juce::Colour (hue, saturation, x, 1.0f);
    };
    float low = 0.0f, high = 1.0f; // lightness rises with x either way
    for (int i = 0; i < 16; ++i)
    {
        const float mid = (low + high) * 0.5f;
        if (lightness (trial (mid)) < target) low = mid; else high = mid;
    }
    return trial ((low + high) * 0.5f).withAlpha (c.getFloatAlpha());
}
} // namespace detail

// Gives the highlights, title bar and tinted edges the hue of the colour. Title bars and edges
// keep their own lightness, so a theme keeps its character, and greys stay grey.
inline Palette withColour (const Palette& original, juce::Colour colour)
{
    auto p = withAccent (original, colour);
    const float strength = juce::jmin (1.0f, colour.getSaturation() * 2.0f); // muted for greyish colours
    auto tint = [&] (juce::Colour c)
    {
        return detail::withHueAtSameLuminance (c, colour.getHue(), c.getSaturation() * strength);
    };
    const bool dark = isDark (original), gel = original.style == Style::gel, glass = original.style == Style::glass;

    p.title1 = tint (original.title1);
    p.title2 = tint (original.title2);
    auto worst = [&p] (juce::Colour text) { return juce::jmin (contrastRatio (text, p.title1), contrastRatio (text, p.title2)); };
    if (worst (p.titleText) < 3.0f)
        p.titleText = worst (juce::Colours::white) >= worst (juce::Colours::black) ? juce::Colours::white : juce::Colours::black;

    p.border = tint (original.border);
    if (gel || glass)
    {
        const auto outline = gel ? juce::Colour (dark ? 0xff6d8fc2 : 0xff24518f) : original.dark;
        p.buttonOutline = tint (orElse (original.buttonOutline, outline));
        const auto button = juce::Colour (gel ? 0xff2f6fea : dark ? 0xff46627f : 0xffbdd3ea);
        p.titleButton = tint (orElse (original.titleButton, button));
    }
    if (glass) // gel keeps its contrasting hover ring
    {
        p.hover = tint (original.hover);
        p.hoverTop = tint (orElse (original.hoverTop, juce::Colour (dark ? 0xff40637f : 0xffeaf6fd)));
        p.hoverBottom = tint (orElse (original.hoverBottom, juce::Colour (dark ? 0xff27465f : 0xffa7d9f5)));
    }
    return p;
}

// The palette for all three settings. Unknown ids fall back to "bevel" and "default".
inline Palette makePalette (const juce::String& theme, bool darkMode, const juce::String& colour = "default")
{
    const auto& base = find (theme, darkMode);
    for (auto& c : colourChoices())
        if (c.id == colour && c.colour != juce::Colour())
            return withColour (base, c.colour);
    return base;
}

namespace detail
{
inline Palette& currentPalette() { static Palette p = themes().front(); return p; }
inline juce::String& currentColour() { static juce::String id { "default" }; return id; }
}

inline const Palette& pal() { return detail::currentPalette(); }

// A field or panel edge: 3D in the classic themes, a thin border in the others.
inline void bevel (juce::Graphics& g, juce::Rectangle<int> r, bool sunken, const Palette& p = pal())
{
    if (p.style != Style::bevel)
    {
        g.setColour (sunken ? p.border : p.shadow);
        g.drawRect (r);
        return;
    }
    auto edge = [&g] (juce::Rectangle<int> a, juce::Colour topLeft, juce::Colour bottomRight)
    {
        g.setColour (topLeft);
        g.fillRect (a.getX(), a.getY(), a.getWidth() - 1, 1);
        g.fillRect (a.getX(), a.getY(), 1, a.getHeight() - 1);
        g.setColour (bottomRight);
        g.fillRect (a.getX(), a.getBottom() - 1, a.getWidth(), 1);
        g.fillRect (a.getRight() - 1, a.getY(), 1, a.getHeight());
    };
    edge (r, sunken ? p.shadow : p.edge, sunken ? p.edge : p.dark);
    edge (r.reduced (1), sunken ? p.dark : p.light, sunken ? p.light : p.shadow);
}

// The surface of a button, scroll thumb or slider thumb.
inline void raised (juce::Graphics& g, juce::Rectangle<int> r, bool down, bool over, const Palette& p = pal())
{
    if (p.style == Style::bevel)
    {
        g.setColour (p.face);
        g.fillRect (r);
        bevel (g, r, down, p);
        return;
    }
    const auto area = r.toFloat().reduced (0.5f);
    auto top = down ? p.buttonBottom.darker (0.08f) : p.buttonTop;
    auto bottom = down ? p.buttonTop.darker (0.08f) : p.buttonBottom;
    if (p.style == Style::glass && over)
    {
        top = orElse (p.hoverTop, juce::Colour (isDark (p) ? 0xff40637f : 0xffeaf6fd));
        bottom = orElse (p.hoverBottom, juce::Colour (isDark (p) ? 0xff27465f : 0xffa7d9f5));
    }
    juce::ColourGradient fill (top, 0.0f, area.getY(), bottom, 0.0f, area.getBottom(), false);
    if (p.style == Style::glass) // the two-tone glass split
    {
        fill.addColour (0.48, top.darker (0.03f));
        fill.addColour (0.52, bottom.brighter (0.05f));
    }
    g.setGradientFill (fill);
    const float corner = metrics().cornerSize;
    g.fillRoundedRectangle (area, corner);
    if (over && p.style == Style::gel)
    {
        g.setColour (p.hover);
        g.drawRoundedRectangle (area.reduced (1.5f), juce::jmax (0.0f, corner - 1.0f), 1.5f);
    }
    const auto outline = p.style == Style::gel ? juce::Colour (isDark (p) ? 0xff6d8fc2 : 0xff24518f) : p.dark;
    g.setColour (p.style == Style::glass && over ? p.hover : orElse (p.buttonOutline, outline));
    g.drawRoundedRectangle (area, corner, 1.0f);
}

inline juce::Font font (bool bold = false)
{
    const int style = bold ? juce::Font::bold : juce::Font::plain;
   #if JUCE_MAJOR_VERSION >= 8
    juce::Font f (juce::FontOptions (metrics().fontSize, style));
   #else
    juce::Font f (metrics().fontSize, style);
   #endif
    if (metrics().typeface.isNotEmpty()) f.setTypefaceName (metrics().typeface);
    return f;
}

inline int textWidth (const juce::Font& f, const juce::String& text)
{
   #if JUCE_VERSION >= 0x080002
    return juce::roundToInt (juce::GlyphArrangement::getStringWidth (f, text));
   #else
    return juce::roundToInt (f.getStringWidthFloat (text));
   #endif
}

class Look : public juce::LookAndFeel_V2
{
public:
    Look()
    {
        if (metrics().typeface.isNotEmpty())
            setDefaultSansSerifTypefaceName (metrics().typeface);
        applyTheme (pal().id, isDark (pal()), detail::currentColour());
    }

    // Switches palette. Call sendLookAndFeelChange() on open windows afterwards.
    void applyTheme (const juce::String& id, bool darkMode, const juce::String& colour = "default")
    {
        detail::currentPalette() = makePalette (id, darkMode, colour);
        detail::currentColour() = juce::String (colour);
        const auto& p = pal();
        using namespace juce;
        setColour (ResizableWindow::backgroundColourId, p.face);
        setColour (DocumentWindow::textColourId, p.titleText);
        setColour (TextButton::textColourOffId, p.text);
        setColour (TextButton::textColourOnId, p.text);
        setColour (ToggleButton::textColourId, p.text);
        setColour (Label::textColourId, p.text);
        setColour (GroupComponent::textColourId, p.text);
        setColour (ListBox::backgroundColourId, p.window);
        setColour (ListBox::textColourId, p.text);
        setColour (ListBox::outlineColourId, Colours::transparentBlack);
        setColour (TreeView::backgroundColourId, p.window);
        setColour (TreeView::linesColourId, p.border); // visible on dark too
        setColour (TextEditor::backgroundColourId, p.window);
        setColour (TextEditor::textColourId, p.text);
        setColour (TextEditor::highlightColourId, p.selection);
        setColour (TextEditor::highlightedTextColourId, p.selectionText);
        setColour (CaretComponent::caretColourId, p.text);
        setColour (ComboBox::backgroundColourId, p.window);
        setColour (ComboBox::textColourId, p.text);
        setColour (PopupMenu::backgroundColourId, p.style == Style::bevel ? p.face : p.window);
        setColour (PopupMenu::textColourId, p.text);
        setColour (PopupMenu::headerTextColourId, p.text);
        setColour (PopupMenu::highlightedBackgroundColourId, p.selection);
        setColour (PopupMenu::highlightedTextColourId, p.selectionText);
        setColour (ScrollBar::thumbColourId, p.face);
        setColour (AlertWindow::backgroundColourId, p.face);
        setColour (AlertWindow::textColourId, p.text);
        setColour (TabbedComponent::backgroundColourId, p.face);
        setColour (TabbedComponent::outlineColourId, Colours::transparentBlack);
        setColour (TooltipWindow::backgroundColourId, orElse (p.tooltip, isDark (p) ? p.window : Colour (0xffffffe1)));
        setColour (TooltipWindow::textColourId, orElse (p.tooltipText, p.text));
        setColour (TooltipWindow::outlineColourId, orElse (p.tooltipOutline, isDark (p) ? p.border : Colours::black));
    }

    void drawButtonBackground (juce::Graphics& g, juce::Button& b, const juce::Colour&, bool over, bool down) override
    {
        g.fillAll (pal().face);
        raised (g, b.getLocalBounds(), down || b.getToggleState(), over);
    }

    juce::Font getTextButtonFont (juce::TextButton&, int) override { return font(); }

    void drawToggleButton (juce::Graphics& g, juce::ToggleButton& b, bool, bool) override
    {
        const auto& p = pal();
        const juce::Rectangle<int> box (2, (b.getHeight() - 13) / 2, 13, 13);
        const bool radio = b.getRadioGroupId() != 0;
        g.setColour (p.window);
        if (radio)
        {
            g.fillEllipse (box.toFloat());
            g.setColour (p.style == Style::bevel ? p.shadow.interpolatedWith (p.text, 0.2f) : p.border);
            g.drawEllipse (box.toFloat().reduced (0.5f), 1.2f);
            g.setColour (p.text);
            if (b.getToggleState()) g.fillEllipse (box.toFloat().reduced (4.0f));
        }
        else
        {
            g.fillRect (box);
            bevel (g, box, true);
            g.setColour (p.text.withMultipliedAlpha (b.isEnabled() ? 1.0f : 0.5f));
            if (b.getToggleState())
                for (int i = 0; i < 7; ++i) // pixel tick
                    g.fillRect (box.getX() + 3 + i, box.getY() + (i < 3 ? 5 + i : 9 - i), 1, 3);
        }
        g.setColour (p.text.withMultipliedAlpha (b.isEnabled() ? 1.0f : 0.5f));
        g.setFont (font());
        g.drawText (b.getButtonText(), b.getLocalBounds().withTrimmedLeft (20), juce::Justification::centredLeft);
    }

    void fillTextEditorBackground (juce::Graphics& g, int, int, juce::TextEditor&) override { g.fillAll (pal().window); }
    void drawTextEditorOutline (juce::Graphics& g, int w, int h, juce::TextEditor&) override
    {
        bevel (g, { 0, 0, w, h }, true);
    }

    void drawComboBox (juce::Graphics& g, int w, int h, bool down, int, int, int, int, juce::ComboBox&) override
    {
        g.fillAll (pal().window);
        bevel (g, { 0, 0, w, h }, true);
        const juce::Rectangle<int> button (w - 18, 2, 16, h - 4);
        raised (g, button, down, false);
        g.setColour (pal().text);
        for (int i = 0; i < 4; ++i)
            g.fillRect (button.getCentreX() - 3 + i, button.getCentreY() - 1 + i, 7 - 2 * i, 1);
    }

    juce::Font getComboBoxFont (juce::ComboBox&) override { return font(); }
    void positionComboBoxText (juce::ComboBox& box, juce::Label& label) override
    {
        label.setBounds (2, 2, box.getWidth() - 20, box.getHeight() - 4);
        label.setFont (font());
    }

    juce::Font getPopupMenuFont() override { return font(); }
    void drawPopupMenuBackground (juce::Graphics& g, int w, int h) override
    {
        g.fillAll (pal().style == Style::bevel ? pal().face : pal().window);
        bevel (g, { 0, 0, w, h }, false);
    }

    // Folder tree: dotted-era +/- boxes with connecting lines.
    bool areLinesDrawnForTreeView (juce::TreeView&) override { return true; }
    int getTreeViewIndentSize (juce::TreeView&) override { return 18; }

    void drawTreeviewPlusMinusBox (juce::Graphics& g, const juce::Rectangle<float>& area, juce::Colour,
                                   bool isOpen, bool) override
    {
        const juce::Rectangle<int> box (juce::roundToInt (area.getCentreX()) - 4,
                                        juce::roundToInt (area.getCentreY()) - 4, 9, 9);
        g.setColour (pal().window);
        g.fillRect (box);
        g.setColour (pal().border);
        g.drawRect (box);
        g.setColour (pal().text);
        g.fillRect (box.getX() + 2, box.getY() + 4, 5, 1);
        if (! isOpen) g.fillRect (box.getX() + 4, box.getY() + 2, 1, 5);
    }

    // Dialog boxes: grey face, raised edge, navy caption.
    void drawAlertBox (juce::Graphics& g, juce::AlertWindow& window, const juce::Rectangle<int>& textArea,
                       juce::TextLayout& layout) override
    {
        g.fillAll (pal().face);
        bevel (g, window.getLocalBounds(), false);
        g.setColour (pal().style == Style::glass ? pal().title2 : pal().title1);
        g.fillRect (3, 3, window.getWidth() - 6, 5);
        layout.draw (g, textArea.toFloat());
    }

    juce::Font getAlertWindowTitleFont() override { return font (true); }
    juce::Font getAlertWindowMessageFont() override { return font(); }
    juce::Font getAlertWindowFont() override { return font(); }
    int getAlertWindowButtonHeight() override { return 24; }

    void drawProgressBar (juce::Graphics& g, juce::ProgressBar&, int w, int h, double value, const juce::String&) override
    {
        g.fillAll (pal().face);
        bevel (g, { 0, 0, w, h }, true);
        g.setColour (pal().selection);
        if (value >= 0.0 && value <= 1.0)   // segmented blocks
        {
            const int end = 3 + juce::roundToInt (value * (w - 6));
            for (int x = 3; x < end; x += 10)
                g.fillRect (x, 3, juce::jmin (8, end - x), h - 6);
        }
        else
        {
            const int start = (int) (juce::Time::getMillisecondCounter() / 8 % (juce::uint32) juce::jmax (1, w - 36));
            for (int i = 0; i < 3; ++i)
                g.fillRect (3 + start + i * 10, 3, 8, h - 6);
        }
    }

    int getDefaultScrollbarWidth() override { return metrics().scrollbarWidth; }
    int getMinimumScrollbarThumbSize (juce::ScrollBar&) override { return 16; }
    bool areScrollbarButtonsVisible() override { return true; }
    int getScrollbarButtonSize (juce::ScrollBar&) override { return metrics().scrollbarWidth; }

    void drawScrollbarButton (juce::Graphics& g, juce::ScrollBar&, int w, int h, int direction,
                              bool, bool, bool down) override
    {
        g.fillAll (pal().face);
        raised (g, { 0, 0, w, h }, down, false);
        juce::Path p;
        p.addTriangle (-3.5f, 2.0f, 3.5f, 2.0f, 0.0f, -2.0f); // points up
        p.applyTransform (juce::AffineTransform::rotation (juce::MathConstants<float>::halfPi * (float) direction)
                              .translated ((float) w * 0.5f, (float) h * 0.5f));
        g.setColour (pal().text);
        g.fillPath (p);
    }

    void drawScrollbar (juce::Graphics& g, juce::ScrollBar&, int x, int y, int w, int h, bool vertical,
                        int thumbStart, int thumbSize, bool, bool) override
    {
        g.setColour (pal().light);
        g.fillRect (x, y, w, h);
        if (thumbSize <= 0) return;
        const auto thumb = vertical ? juce::Rectangle<int> (x, thumbStart, w, thumbSize)
                                    : juce::Rectangle<int> (thumbStart, y, thumbSize, h);
        raised (g, thumb, false, false);
    }

    juce::ImageEffectFilter* getScrollbarEffect() override { return nullptr; }

    void drawTableHeaderBackground (juce::Graphics& g, juce::TableHeaderComponent& h) override
    {
        g.fillAll (pal().face);
        bevel (g, h.getLocalBounds(), false);
    }

    void drawTableHeaderColumn (juce::Graphics& g, juce::TableHeaderComponent&, const juce::String& name, int,
                                int w, int h, bool, bool down, int flags) override
    {
        g.setColour (pal().face);
        g.fillRect (0, 0, w, h);
        raised (g, { 0, 0, w, h }, down, false);
        g.setColour (pal().text);
        g.setFont (font());
        g.drawText (name, 6, 0, w - 20, h, juce::Justification::centredLeft);
        const bool up = (flags & juce::TableHeaderComponent::sortedForwards) != 0;
        if (up || (flags & juce::TableHeaderComponent::sortedBackwards) != 0)
        {
            juce::Path p;
            const float cx = (float) w - 10.0f, cy = (float) h * 0.5f, s = up ? 1.0f : -1.0f;
            p.addTriangle (cx - 4, cy + 2 * s, cx + 4, cy + 2 * s, cx, cy - 3 * s);
            g.setColour (pal().text.withAlpha (0.55f));
            g.fillPath (p);
        }
    }

    void drawLinearSlider (juce::Graphics& g, int x, int y, int w, int h, float pos, float, float,
                           juce::Slider::SliderStyle, juce::Slider&) override
    {
        const juce::Rectangle<int> track (x, y + h / 2 - 3, w, 6);
        g.setColour (pal().window);
        g.fillRect (track);
        bevel (g, track, true);
        g.setColour (pal().selection); // filled up to the thumb
        g.fillRect (track.reduced (1, 2).withRight ((int) pos));
        const juce::Rectangle<int> thumb ((int) pos - 5, y + h / 2 - 10, 11, 20);
        raised (g, thumb, false, false);
    }

    int getSliderThumbRadius (juce::Slider&) override { return 6; }

    void drawMenuBarBackground (juce::Graphics& g, int, int, bool, juce::MenuBarComponent&) override { g.fillAll (pal().face); }
    juce::Font getMenuBarFont (juce::MenuBarComponent&, int, const juce::String&) override { return font(); }
    void drawMenuBarItem (juce::Graphics& g, int w, int h, int, const juce::String& text, bool over, bool open,
                          bool, juce::MenuBarComponent&) override
    {
        if (over || open) { g.setColour (pal().selection); g.fillRect (0, 0, w, h); }
        g.setColour (over || open ? pal().selectionText : pal().text);
        g.setFont (font());
        g.drawText (text, 0, 0, w, h, juce::Justification::centred);
    }

    void drawResizableWindowBorder (juce::Graphics& g, int w, int h, const juce::BorderSize<int>&,
                                    juce::ResizableWindow&) override
    {
        bevel (g, { 0, 0, w, h }, false);
    }

    void drawDocumentWindowTitleBar (juce::DocumentWindow& window, juce::Graphics& g, int w, int h,
                                     int, int, const juce::Image*, bool) override
    {
        const auto& p = pal();
        const bool active = window.isActiveWindow();
        const auto first = active ? p.title1 : p.title1.withSaturation (p.title1.getSaturation() * 0.3f);
        const auto second = active ? p.title2 : p.title2.withSaturation (p.title2.getSaturation() * 0.3f);
        // Classic captions fade left to right; the later styles shade top to bottom.
        g.setGradientFill (p.style == Style::bevel ? juce::ColourGradient::horizontal (first, 0.0f, second, (float) w)
                                                   : juce::ColourGradient::vertical (first, 0.0f, second, (float) h));
        g.fillRect (0, 0, w, h);
        if (p.style == Style::glass)
        {
            g.setColour (juce::Colours::white.withAlpha (isDark (p) ? 0.08f : 0.35f));
            g.fillRect (0, 0, w, h / 2);
        }
        g.setColour (p.titleText);
        g.setFont (font (true));
        g.drawText (window.getName(), 6, 0, w - 70, h, juce::Justification::centredLeft);
    }

    struct TitleButton : public juce::Button
    {
        explicit TitleButton (int t) : juce::Button ({}), type (t) {}
        void paintButton (juce::Graphics& g, bool over, bool down) override
        {
            const auto& p = pal();
            const auto r = getLocalBounds().reduced (1, 2);
            auto glyph = p.text;
            if (p.style == Style::bevel) raised (g, r, down, over);
            else
            {
                const bool close = type == juce::DocumentWindow::closeButton;
                auto base = close ? orElse (p.closeButton, juce::Colour (p.style == Style::gel ? 0xffe0603c : 0xffc75050))
                                  : orElse (p.titleButton, juce::Colour (p.style == Style::gel ? 0xff2f6fea : isDark (p) ? 0xff46627f : 0xffbdd3ea));
                if (over) base = base.brighter (0.2f);
                if (down) base = base.darker (0.2f);
                g.setGradientFill (juce::ColourGradient::vertical (base.brighter (0.25f), (float) r.getY(),
                                                                   base, (float) r.getBottom()));
                g.fillRoundedRectangle (r.toFloat(), metrics().cornerSize);
                g.setColour (juce::Colours::white.withAlpha (0.8f));
                g.drawRoundedRectangle (r.toFloat().reduced (0.5f), metrics().cornerSize, 1.0f);
                glyph = close || p.style == Style::gel || isDark (p) ? juce::Colours::white : juce::Colours::black;
            }
            g.setColour (orElse (p.titleGlyph, glyph));
            const int x = r.getCentreX() - 4, y = r.getCentreY() - 4;
            if (type == juce::DocumentWindow::minimiseButton) g.fillRect (x, y + 6, 6, 2);
            else if (type == juce::DocumentWindow::maximiseButton) { g.drawRect (x, y, 9, 8); g.fillRect (x, y, 9, 2); }
            else
            {
                g.drawLine ((float) x, (float) y, (float) x + 8, (float) y + 8, 1.7f);
                g.drawLine ((float) x + 8, (float) y, (float) x, (float) y + 8, 1.7f);
            }
        }
        int type;
    };

    // Tabs, as used by the Preferences window.
    int getTabButtonBestWidth (juce::TabBarButton& b, int) override
    {
        return textWidth (font(), b.getButtonText()) + 22;
    }

    int getTabButtonOverlap (int) override { return 0; }

    void drawTabButton (juce::TabBarButton& b, juce::Graphics& g, bool over, bool) override
    {
        const auto& p = pal();
        const bool front = b.isFrontTab();
        auto r = b.getLocalBounds().withTrimmedTop (front ? 0 : 3);
        g.setColour (front ? p.face : p.light);
        g.fillRect (r);
        g.setColour (p.style == Style::bevel ? p.edge : p.border);
        g.fillRect (r.getX(), r.getY(), 1, r.getHeight());
        g.fillRect (r.getX(), r.getY(), r.getWidth(), 1);
        g.setColour (p.style == Style::bevel ? p.dark : p.border);
        g.fillRect (r.getRight() - 1, r.getY() + 1, 1, r.getHeight() - 1);
        if (p.style != Style::bevel && (front || over))
        {
            g.setColour (p.style == Style::gel ? p.hover : p.selection);
            g.fillRect (r.getX() + 1, r.getY() + 1, r.getWidth() - 2, 2);
        }
        g.setColour (p.text);
        g.setFont (font());
        g.drawText (b.getButtonText(), r, juce::Justification::centred);
    }

    void drawTabbedButtonBarBackground (juce::TabbedButtonBar&, juce::Graphics&) override {}
    void drawTabAreaBehindFrontButton (juce::TabbedButtonBar&, juce::Graphics& g, int w, int h) override
    {
        g.setColour (pal().style == Style::bevel ? pal().edge : pal().border);
        g.fillRect (0, h - 1, w, 1);
    }

    juce::Button* createDocumentWindowButton (int type) override { return new TitleButton (type); }

    void positionDocumentWindowButtons (juce::DocumentWindow&, int x, int y, int w, int h,
                                        juce::Button* min, juce::Button* max, juce::Button* close, bool) override
    {
        int right = x + w - 2;
        if (close != nullptr) { close->setBounds (right - 18, y, 18, h); right -= 20; }
        if (max != nullptr)   { max->setBounds (right - 18, y, 18, h); right -= 18; }
        if (min != nullptr)   min->setBounds (right - 18, y, 18, h);
    }
};
} // namespace classic
