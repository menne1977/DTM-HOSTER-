#include "Engine.h"
#include "Exporter.h"


//==============================================================================
// Designs (Studio-Mischpult, Modern flach, Pro-DAW)
struct Theme
{
    String name;
    Colour bg, panel, panel2, line, text, dim, accent, accent2, ok, btn, btnHi, lane, wave;
    float radius;
    bool gradient;
    bool trackColours;
};

static constexpr int kNumPresets = 7;
static constexpr int kCustomTheme = 7;

static Theme makeTheme (int i)
{
    auto c = [] (uint32 v) { return Colour (v); };
    switch (i)
    {
        case 1: return { "Modern flach", c (0xff0c0d12), c (0xff14161d), c (0xff1b1e28), c (0xff262a38), c (0xffe8eaf2), c (0xff7d8397),
                         c (0xff6c8cff), c (0xffff5d7a), c (0xff3ddc97), c (0xff222637), c (0xff2c3148), c (0xff0f1118), c (0xff6c8cff), 9.0f, false, true };
        case 2: return { "Pro-DAW", c (0xff2a2c30), c (0xff34373c), c (0xff3d4046), c (0xff4a4e55), c (0xffe6e8eb), c (0xff9aa0a8),
                         c (0xff3b9cff), c (0xffff4d4d), c (0xff5ad17a), c (0xff4a4e55), c (0xff555a62), c (0xff25272b), c (0xff5db3ff), 3.0f, false, false };
        case 3: return { "Nachtblau", c (0xff0b1220), c (0xff121b2e), c (0xff18243c), c (0xff26375a), c (0xffdbe6ff), c (0xff7f93b8),
                         c (0xff4fc3ff), c (0xffff5470), c (0xff47e0a1), c (0xff1c2a46), c (0xff253857), c (0xff08101c), c (0xff4fc3ff), 8.0f, false, true };
        case 4: return { "Hell", c (0xffeceef1), c (0xfffafbfc), c (0xffe2e5ea), c (0xffc9ced6), c (0xff1d2128), c (0xff6b7280),
                         c (0xff2563eb), c (0xffdc2626), c (0xff16a34a), c (0xffffffff), c (0xfff1f3f6), c (0xfff5f6f8), c (0xff2563eb), 6.0f, false, true };
        case 5: return { "Metal Rot", c (0xff0d0b0b), c (0xff171313), c (0xff211a1a), c (0xff3a2626), c (0xffeee0e0), c (0xff9a8080),
                         c (0xffd61f2c), c (0xffff3b3b), c (0xffd9d9d9), c (0xff2a1d1d), c (0xff3a2525), c (0xff090707), c (0xffd61f2c), 2.0f, true, false };
        case 6: return { "Retro LCD", c (0xff1b2217), c (0xff222b1d), c (0xff2a3523), c (0xff3f4e32), c (0xffc8f0a0), c (0xff7d9a62),
                         c (0xffa8ff60), c (0xffff7b4a), c (0xffa8ff60), c (0xff2c3826), c (0xff36452e), c (0xff10160d), c (0xffa8ff60), 4.0f, true, false };
        default: break;
    }
    return { "Studio-Mischpult", c (0xff1a1613), c (0xff26201b), c (0xff312922), c (0xff443a30), c (0xffeadfce), c (0xff9a8b78),
             c (0xffffb02e), c (0xffe8542a), c (0xff7bc96f), c (0xff4a3f34), c (0xff58493b), c (0xff14110e), c (0xffffb02e), 6.0f, true, false };
}

struct ColourSlot { const char* label; Colour Theme::* member; };
static const ColourSlot kSlots[] = {
    { "Hintergrund", &Theme::bg }, { "Flaechen", &Theme::panel }, { "Flaechen 2", &Theme::panel2 }, { "Linien / Rahmen", &Theme::line },
    { "Text", &Theme::text }, { "Text schwach", &Theme::dim }, { "Akzent (Zeit, Regler)", &Theme::accent },
    { "Aufnahme / Eins", &Theme::accent2 }, { "Play / Schlag", &Theme::ok }, { "Knoepfe", &Theme::btn },
    { "Knoepfe hell", &Theme::btnHi }, { "Spur-Hintergrund", &Theme::lane } };

static String themeToString (const Theme& t)
{
    StringArray parts;
    for (auto& sl : kSlots) parts.add (String (sl.label).retainCharacters ("ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz")
                                       + "=" + (t.*(sl.member)).toString());
    parts.add ("radius=" + String (t.radius, 1));
    parts.add ("gradient=" + String ((int) t.gradient));
    return parts.joinIntoString (";");
}

static Theme themeFromString (const String& s, const Theme& base)
{
    Theme t = base;
    t.name = "Eigenes Design";
    for (auto& p : StringArray::fromTokens (s, ";", ""))
    {
        const String k = p.upToFirstOccurrenceOf ("=", false, false), v = p.fromFirstOccurrenceOf ("=", false, false);
        for (auto& sl : kSlots)
            if (k == String (sl.label).retainCharacters ("ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz"))
                t.*(sl.member) = Colour::fromString (v);
        if (k == "radius")   t.radius = jlimit (0.0f, 16.0f, v.getFloatValue());
        if (k == "gradient") t.gradient = v.getIntValue() != 0;
    }
    t.wave = t.accent;
    return t;
}

static Theme& customTheme() { static Theme t = [] { auto x = makeTheme (0); x.name = "Eigenes Design"; return x; }(); return t; }

static Theme& theme() { static Theme t = makeTheme (0); return t; }
static int& themeIndex() { static int i = 0; return i; }

static const uint32 kPalette[] = { 0xffffb02e, 0xffe8542a, 0xff7bc96f, 0xff5d9cff, 0xffb07cff, 0xff3fd0d4,
                                   0xffff6fae, 0xfff2e05a, 0xff2fb59a, 0xffa8e05a, 0xffd08a5a, 0xffb8bcc6 };
static const char* kPaletteNames[] = { "Orange", "Rot", "Gruen", "Blau", "Lila", "Tuerkis",
                                       "Pink", "Gelb", "Petrol", "Hellgruen", "Braun", "Grau" };

static Colour trackColour (const Track& t, int i)
{
    if (t.colourArgb != 0) return Colour (t.colourArgb);
    return Colour (kPalette[i % 10]);
}

// Regler mit Prozent-Anzeige; Doppelklick = Ausgangswert
static void percentSlider (Slider& s, double defaultValue)
{
    s.setSliderStyle (Slider::LinearHorizontal);
    s.setTextBoxStyle (Slider::TextBoxRight, false, 46, 20);
    s.textFromValueFunction = [] (double v) { return String (roundToInt (v * 100.0)) + " %"; };
    s.valueFromTextFunction = [] (const String& t) { return t.retainCharacters ("0123456789.,-").replace (",", ".").getDoubleValue() / 100.0; };
    s.setDoubleClickReturnValue (true, defaultValue);
    s.setTooltip ("Doppelklick: zurueck auf " + String (roundToInt (defaultValue * 100.0)) + " %");
}

static void panSliderSetup (Slider& s)
{
    s.setSliderStyle (Slider::LinearHorizontal);
    s.setTextBoxStyle (Slider::TextBoxRight, false, 44, 20);
    s.textFromValueFunction = [] (double v)
    {
        const int p = roundToInt (v * 100.0);
        return p == 0 ? String ("Mitte") : (p < 0 ? "L " + String (-p) : "R " + String (p));
    };
    s.valueFromTextFunction = [] (const String& t)
    {
        const double n = t.retainCharacters ("0123456789").getDoubleValue() / 100.0;
        return t.containsIgnoreCase ("l") && ! t.containsIgnoreCase ("mitte") ? -n : n;
    };
    s.setDoubleClickReturnValue (true, 0.0);
    s.setTooltip ("Panorama in Prozent - Doppelklick: Mitte");
    s.updateText();
}

class DTMLookAndFeel : public LookAndFeel_V4
{
public:
    void apply (const Theme& t)
    {
        setColourScheme ({ t.bg, t.panel, t.panel2, t.line, t.text, t.btn, t.text, t.accent, t.text });
        setColour (TextButton::buttonColourId, t.btn);
        setColour (TextButton::buttonOnColourId, t.accent);
        setColour (TextButton::textColourOffId, t.text);
        setColour (TextButton::textColourOnId, Colour (0xff111111));
        setColour (ComboBox::backgroundColourId, t.btn);
        setColour (ComboBox::outlineColourId, t.line);
        setColour (ComboBox::textColourId, t.text);
        setColour (ComboBox::arrowColourId, t.dim);
        setColour (PopupMenu::backgroundColourId, t.panel);
        setColour (PopupMenu::highlightedBackgroundColourId, t.accent);
        setColour (PopupMenu::highlightedTextColourId, Colour (0xff111111));
        setColour (PopupMenu::textColourId, t.text);
        setColour (Label::textColourId, t.text);
        setColour (Slider::thumbColourId, t.accent);
        setColour (Slider::trackColourId, t.accent.withAlpha (0.6f));
        setColour (Slider::backgroundColourId, t.lane);
        setColour (Slider::textBoxTextColourId, t.text);
        setColour (Slider::textBoxBackgroundColourId, t.lane);
        setColour (Slider::textBoxOutlineColourId, t.line);
        setColour (Slider::textBoxHighlightColourId, t.accent.withAlpha (0.4f));
        setColour (ToggleButton::textColourId, t.text);
        setColour (ToggleButton::tickColourId, t.accent);
        setColour (ToggleButton::tickDisabledColourId, t.dim);
        setColour (ResizableWindow::backgroundColourId, t.bg);
        setColour (ScrollBar::thumbColourId, t.line);
        setColour (TextEditor::backgroundColourId, t.lane);
        setColour (TextEditor::textColourId, t.text);
        setColour (TextEditor::outlineColourId, t.line);
        setColour (AlertWindow::backgroundColourId, t.panel);
        setColour (AlertWindow::textColourId, t.text);
        setColour (ListBox::backgroundColourId, t.lane);
        setColour (ListBox::textColourId, t.text);
    }

    void drawButtonBackground (Graphics& g, Button& b, const Colour& bgColour, bool hi, bool down) override
    {
        const auto& t = theme();
        auto r = b.getLocalBounds().toFloat().reduced (0.5f);
        Colour base = bgColour;
        if (hi)   base = base.brighter (0.12f);
        if (down) base = base.darker (0.15f);
        if (t.gradient)
            g.setGradientFill (ColourGradient (base.brighter (0.10f), 0, r.getY(), base.darker (0.18f), 0, r.getBottom(), false));
        else
            g.setColour (base);
        g.fillRoundedRectangle (r, t.radius);
        g.setColour (t.line);
        g.drawRoundedRectangle (r, t.radius, 1.0f);
        if (t.gradient)
        {
            g.setColour (Colours::white.withAlpha (0.06f));
            g.drawHorizontalLine ((int) r.getY() + 1, r.getX() + t.radius, r.getRight() - t.radius);
        }
    }
};

static DTMLookAndFeel& dtmLaf() { static DTMLookAndFeel l; return l; }

static void setTheme (int i)
{
    themeIndex() = jlimit (0, kCustomTheme, i);
    theme() = themeIndex() == kCustomTheme ? customTheme() : makeTheme (themeIndex());
    dtmLaf().apply (theme());
}

// Transport-Knopf mit Symbol
class IconButton : public Button
{
public:
    enum Kind { toStart, back, play, stop, rec, fwd };
    IconButton (Kind k) : Button ({}), kind (k) {}
    Colour onColour;
    bool lit = false;

    void paintButton (Graphics& g, bool hi, bool down) override
    {
        const auto& t = theme();
        auto& laf = getLookAndFeel();
        Colour bgc = lit ? onColour : t.btn;
        laf.drawButtonBackground (g, *this, bgc, hi, down);
        auto r = getLocalBounds().toFloat().withSizeKeepingCentre (16.0f, 16.0f);
        g.setColour (lit ? Colours::white : (kind == rec ? t.accent2 : t.text));
        Path p;
        const float x = r.getX(), y = r.getY(), w = r.getWidth(), h = r.getHeight();
        switch (kind)
        {
            case toStart: p.addRectangle (x, y, 2.5f, h); p.addTriangle (x + w, y, x + w, y + h, x + 3.5f, y + h / 2); break;
            case back:    p.addTriangle (x + w / 2, y, x + w / 2, y + h, x, y + h / 2); p.addTriangle (x + w, y, x + w, y + h, x + w / 2, y + h / 2); break;
            case play:    p.addTriangle (x + 2, y, x + 2, y + h, x + w, y + h / 2); break;
            case stop:    p.addRectangle (r.reduced (1.5f)); break;
            case rec:     p.addEllipse (r.reduced (1.0f)); break;
            case fwd:     p.addTriangle (x, y, x, y + h, x + w / 2, y + h / 2); p.addTriangle (x + w / 2, y, x + w / 2, y + h, x + w, y + h / 2); break;
        }
        g.fillPath (p);
    }
private:
    Kind kind;
};


//==============================================================================
// Farb-Editor fuer das eigene Design
class LiveColourSelector : public ColourSelector, private ChangeListener
{
public:
    LiveColourSelector() : ColourSelector (ColourSelector::showColourAtTop | ColourSelector::showSliders
                                           | ColourSelector::showColourspace | ColourSelector::editableColour)
    { addChangeListener (this); }
    ~LiveColourSelector() override { removeChangeListener (this); }
    std::function<void (Colour)> onColour;
private:
    void changeListenerCallback (ChangeBroadcaster*) override { if (onColour) onColour (getCurrentColour()); }
};

class ThemeEditor : public Component
{
public:
    explicit ThemeEditor (std::function<void()> onChangedFn) : onChanged (std::move (onChangedFn))
    {
        addAndMakeVisible (info);
        info.setText ("Farbfeld anklicken und Farbe waehlen - die Oberflaeche aendert sich sofort.", dontSendNotification);
        for (int i = 0; i < (int) numElementsInArray (kSlots); ++i)
        {
            auto* l = labels.add (new Label ({}, kSlots[i].label));
            addAndMakeVisible (l);
            auto* b = swatches.add (new TextButton());
            addAndMakeVisible (b);
            b->onClick = [this, i] { pick (i); };
        }
        addAndMakeVisible (baseBox);
        baseBox.setTextWhenNothingSelected ("Startpunkt: Design uebernehmen...");
        for (int i = 0; i < kNumPresets; ++i) baseBox.addItem ("Uebernehmen: " + makeTheme (i).name, i + 1);
        baseBox.onChange = [this]
        {
            const int i = baseBox.getSelectedId() - 1;
            if (i < 0) return;
            customTheme() = makeTheme (i);
            customTheme().name = "Eigenes Design";
            baseBox.setSelectedId (0, dontSendNotification);
            notifyChanged();
        };
        addAndMakeVisible (radiusLabel);
        radiusLabel.setText ("Ecken-Rundung", dontSendNotification);
        addAndMakeVisible (radius);
        radius.setRange (0.0, 16.0, 1.0);
        radius.setTextBoxStyle (Slider::TextBoxRight, false, 40, 20);
        radius.setDoubleClickReturnValue (true, 6.0);
        radius.onValueChange = [this] { customTheme().radius = (float) radius.getValue(); notifyChanged(); };
        addAndMakeVisible (gradient);
        gradient.setButtonText ("Knoepfe mit Verlauf (Hardware-Look)");
        gradient.onClick = [this] { customTheme().gradient = gradient.getToggleState(); notifyChanged(); };
        refresh();
        setSize (440, 110 + (int) numElementsInArray (kSlots) * 30 + 80);
    }

    void refresh()
    {
        for (int i = 0; i < swatches.size(); ++i)
        {
            const Colour c = customTheme().*(kSlots[i].member);
            swatches[i]->setColour (TextButton::buttonColourId, c);
            swatches[i]->setButtonText (c.toDisplayString (false));
            swatches[i]->setColour (TextButton::textColourOffId, c.getPerceivedBrightness() > 0.55f ? Colours::black : Colours::white);
        }
        radius.setValue (customTheme().radius, dontSendNotification);
        gradient.setToggleState (customTheme().gradient, dontSendNotification);
    }

    void resized() override
    {
        auto r = getLocalBounds().reduced (12);
        info.setBounds (r.removeFromTop (24)); r.removeFromTop (6);
        baseBox.setBounds (r.removeFromTop (28)); r.removeFromTop (10);
        for (int i = 0; i < swatches.size(); ++i)
        {
            auto row = r.removeFromTop (30);
            labels[i]->setBounds (row.removeFromLeft (180));
            swatches[i]->setBounds (row.reduced (0, 3));
        }
        r.removeFromTop (8);
        auto row = r.removeFromTop (28);
        radiusLabel.setBounds (row.removeFromLeft (180));
        radius.setBounds (row);
        r.removeFromTop (6);
        gradient.setBounds (r.removeFromTop (26));
    }

private:
    void notifyChanged()
    {
        customTheme().wave = customTheme().accent;
        refresh();
        if (onChanged) onChanged();
    }

    void pick (int i)
    {
        auto cs = std::make_unique<LiveColourSelector>();
        cs->setCurrentColour (customTheme().*(kSlots[i].member), dontSendNotification);
        cs->setSize (300, 320);
        cs->onColour = [safe = SafePointer<ThemeEditor> (this), i] (Colour c)
        {
            if (safe == nullptr) return;
            customTheme().*(kSlots[i].member) = c;
            safe->notifyChanged();
        };
        CallOutBox::launchAsynchronously (std::move (cs), swatches[i]->getScreenBounds(), nullptr);
    }

    std::function<void()> onChanged;
    Label info, radiusLabel;
    OwnedArray<Label> labels;
    OwnedArray<TextButton> swatches;
    ComboBox baseBox;
    Slider radius;
    ToggleButton gradient;
};

//==============================================================================
class PluginWindow : public DocumentWindow
{
public:
    PluginWindow (const String& title, AudioProcessorEditor* editor, std::function<void()> onClose)
        : DocumentWindow (title, Colours::black, DocumentWindow::closeButton | DocumentWindow::minimiseButton),
          closeFn (std::move (onClose))
    {
        setUsingNativeTitleBar (true);
        setContentOwned (editor, true);
        setResizable (editor->isResizable(), false);
        centreWithSize (getWidth(), getHeight());
        setVisible (true);
        setAlwaysOnTop (false);
    }
    void closeButtonPressed() override { if (closeFn) closeFn(); }
private:
    std::function<void()> closeFn;
};

//==============================================================================
class LevelMeter : public Component
{
public:
    std::function<std::pair<float, float>()> source;

    // nur neu zeichnen, wenn sich der Pegel sichtbar aendert
    void update()
    {
        if (! source) return;
        auto v = source();
        if (std::abs (v.first - lastL) > 0.004f || std::abs (v.second - lastR) > 0.004f)
        {
            lastL = v.first; lastR = v.second;
            repaint();
        }
    }
    float lastL = -1.0f, lastR = -1.0f;
    void paint (Graphics& g) override
    {
        g.setColour (theme().lane);
        g.fillRoundedRectangle (getLocalBounds().toFloat(), 3.0f);
        if (! source) return;
        auto lv = source();
        auto b = getLocalBounds().reduced (1).toFloat();
        const float h = b.getHeight() / 2.0f - 1.0f;
        auto bar = [&] (float v, float y)
        {
            const float db = Decibels::gainToDecibels (v, -60.0f);
            const float f = jlimit (0.0f, 1.0f, (db + 60.0f) / 60.0f);
            g.setColour (v > 0.98f ? theme().accent2 : (f > 0.85f ? Colour (0xffffd23e) : theme().ok));
            g.fillRect (b.getX(), y, b.getWidth() * f, h);
        };
        bar (lv.first, b.getY());
        bar (lv.second, b.getY() + h + 2.0f);
    }
};


//==============================================================================
struct View
{
    double start = 0.0;     // Startzeit links (s)
    double pps = 40.0;      // Pixel pro Sekunde
    // Mausrad: x in Pixeln relativ zum Spurbeginn; true = verarbeitet
    std::function<bool (float, const MouseEvent&, const MouseWheelDetails&)> onWheel;
};
static constexpr int kLaneX = 34;

class WaveLane : public Component
{
public:
    WaveLane (Engine& e, Track& t, View& v, int index, std::function<void (int64)> seek)
        : engine (e), track (t), view (v), idx (index), seekFn (std::move (seek)) {}

    std::function<void()> onRightClick;

    // Welle wird als Bild zwischengespeichert und nur neu gezeichnet, wenn sich etwas aendert
    void paint (Graphics& g) override
    {
        const int w = getWidth(), h = getHeight();
        if (w <= 0 || h <= 0) return;
        const float sc = (float) g.getInternalContext().getPhysicalPixelScaleFactor();
        const bool recNow = engine.recording.load() && track.arm.load();
        const String key = String (w) + "/" + String (h) + "/" + String (sc) + "/" + String (view.start, 6) + "/" + String (view.pps, 4)
            + "/" + String (track.peakStart.load()) + "/" + String (track.peakEnd.load()) + "/" + String ((int) recNow)
            + "/" + String::toHexString ((int) trackColour (track, idx).getARGB()) + "/" + String::toHexString ((int) theme().lane.getARGB())
            + "/" + String::toHexString ((int) theme().accent2.getARGB()) + "/" + String (theme().radius)
            + "/" + String ((int) engine.punchOn.load()) + "/" + String (engine.punchIn.load()) + "/" + String (engine.punchOut.load())
            + "/" + String ((int) engine.metOn.load()) + "/" + String (engine.bpm.load()) + "/" + String (engine.beatsPerBar.load())
            + "/" + String (contentVersion);
        if (key != cacheKey || cache.isNull())
        {
            cacheKey = key;
            cache = Image (Image::ARGB, jmax (1, roundToInt (w * sc)), jmax (1, roundToInt (h * sc)), true);
            Graphics ig (cache);
            ig.addTransform (AffineTransform::scale (sc));
            renderContent (ig);
        }
        g.drawImage (cache, getLocalBounds().toFloat());

        // Abspielposition
        const double sr = engine.sampleRate > 0 ? engine.sampleRate : 44100.0;
        const float px = (float) (((double) engine.position.load() / sr - view.start) * view.pps);
        if (px >= 0 && px <= w)
        {
            g.setColour (theme().text.withAlpha (0.9f));
            g.fillRect (px, 0.0f, 1.5f, (float) h);
        }
    }

    void invalidate() { ++contentVersion; repaint(); }

    void renderContent (Graphics& g)
    {
        const int w = getWidth(), h = getHeight();
        const Colour colour = trackColour (track, idx);
        g.setColour (theme().lane);
        g.fillRoundedRectangle (getLocalBounds().toFloat(), theme().radius);
        const double sr = engine.sampleRate > 0 ? engine.sampleRate : 44100.0;

        // Punch-Bereich
        if (engine.punchOn.load() && engine.punchOut.load() > engine.punchIn.load())
        {
            const float x0 = (float) ((engine.punchIn.load() / sr - view.start) * view.pps);
            const float x1 = (float) ((engine.punchOut.load() / sr - view.start) * view.pps);
            g.setColour (theme().accent2.withAlpha (0.13f));
            g.fillRect (jmax (0.0f, x0), 0.0f, jmax (0.0f, jmin ((float) w, x1) - jmax (0.0f, x0)), (float) h);
            g.setColour (theme().accent2.withAlpha (0.7f));
            if (x0 >= 0 && x0 <= w) g.fillRect (x0, 0.0f, 1.5f, (float) h);
            if (x1 >= 0 && x1 <= w) g.fillRect (x1, 0.0f, 1.5f, (float) h);
        }

        // Taktlinien
        if (engine.metOn.load())
        {
            const double barSec = 60.0 / jmax (20.0, (double) engine.bpm.load()) * engine.beatsPerBar.load();
            if (barSec * view.pps > 12.0)
            {
                g.setColour (theme().text.withAlpha (0.07f));
                for (double t0 = std::ceil (view.start / barSec) * barSec; t0 < view.start + w / view.pps; t0 += barSec)
                    g.fillRect ((float) ((t0 - view.start) * view.pps), 0.0f, 1.0f, (float) h);
            }
        }

        const int ps = track.peakStart.load(), pe = jmin (track.peakEnd.load(), (int) track.peaks.size());
        const double binSec = (double) (1 << kPeakShift) / sr;
        const bool recNow = engine.recording.load() && track.arm.load();

        if (pe > ps)
        {
            const float x0 = (float) ((ps * binSec - view.start) * view.pps);
            const float x1 = (float) ((pe * binSec - view.start) * view.pps);
            g.setColour (colour.withAlpha (0.10f));
            g.fillRect (jmax (0.0f, x0), 0.0f, jmax (0.0f, jmin ((float) w, x1) - jmax (0.0f, x0)), (float) h);

            g.setColour (recNow ? theme().accent2 : colour);
            const float mid = h * 0.5f;
            for (int x = 0; x < w; ++x)
            {
                const double t0 = view.start + x / view.pps;
                const double t1 = view.start + (x + 1) / view.pps;
                int b0 = (int) std::floor (t0 / binSec), b1 = (int) std::ceil (t1 / binSec);
                b0 = jmax (b0, ps); b1 = jmin (b1, pe);
                if (b1 <= b0) continue;
                float m = 0.0f;
                for (int b = b0; b < b1; ++b) m = jmax (m, track.peaks[(size_t) b]);
                const float hh = jmin (1.0f, m) * (h * 0.5f - 2.0f);
                g.fillRect ((float) x, mid - hh, 1.0f, hh * 2.0f + 1.0f);
            }
        }
    }

    void mouseDown (const MouseEvent& e) override
    {
        if (e.mods.isPopupMenu()) { if (onRightClick) onRightClick(); return; }
        seek (e);
    }
    void mouseDrag (const MouseEvent& e) override { if (! e.mods.isPopupMenu()) seek (e); }
    void mouseWheelMove (const MouseEvent& e, const MouseWheelDetails& w) override
    {
        if (! (view.onWheel && view.onWheel (e.position.x, e, w)))
            Component::mouseWheelMove (e, w);
    }

private:
    void seek (const MouseEvent& e)
    {
        const double sec = jmax (0.0, view.start + e.position.x / view.pps);
        if (seekFn) seekFn ((int64) (sec * jmax (1.0, engine.sampleRate)));
    }

    Engine& engine;
    Track& track;
    View& view;
    int idx;
    std::function<void (int64)> seekFn;
    Image cache;
    String cacheKey;
    int contentVersion = 0;
};

//==============================================================================
class Ruler : public Component
{
public:
    Ruler (Engine& e, View& v, std::function<void (int64)> seek) : engine (e), view (v), seekFn (std::move (seek)) {}

    void paint (Graphics& g) override
    {
        g.fillAll (theme().bg);
        g.setColour (theme().panel2);
        g.fillRoundedRectangle (getLocalBounds().withTrimmedLeft (kLaneX).toFloat(), 3.0f);
        const int w = getWidth() - kLaneX - 8;
        if (engine.punchOn.load() && engine.punchOut.load() > engine.punchIn.load())
        {
            const double srr = engine.sampleRate > 0 ? engine.sampleRate : 44100.0;
            const float x0 = (float) (kLaneX + (engine.punchIn.load() / srr - view.start) * view.pps);
            const float x1 = (float) (kLaneX + (engine.punchOut.load() / srr - view.start) * view.pps);
            g.setColour (theme().accent2.withAlpha (0.35f));
            g.fillRect (jmax ((float) kLaneX, x0), 0.0f, jmax (0.0f, jmin ((float) getWidth(), x1) - jmax ((float) kLaneX, x0)), (float) getHeight());
        }
        const double ivs[] = { 0.5, 1, 2, 5, 10, 15, 30, 60, 120, 300, 600 };
        double iv = 600;
        for (double c : ivs) if (c * view.pps >= 70.0) { iv = c; break; }

        g.setFont (11.0f);
        for (double t0 = std::ceil (view.start / iv) * iv; t0 < view.start + w / view.pps; t0 += iv)
        {
            const float x = (float) (kLaneX + (t0 - view.start) * view.pps);
            g.setColour (theme().dim);
            g.fillRect (x, (float) getHeight() - 7.0f, 1.0f, 7.0f);
            const int m = (int) (t0 / 60.0);
            const double sec = t0 - m * 60.0;
            g.drawText (String::formatted ("%d:%02d", m, (int) sec), (int) x + 3, 0, 50, 14, Justification::left);
        }

        if (engine.metOn.load())
        {
            const double barSec = 60.0 / jmax (20.0, (double) engine.bpm.load()) * engine.beatsPerBar.load();
            if (barSec * view.pps >= 28.0)
            {
                g.setColour (theme().accent.withAlpha (0.85f));
                for (double t0 = std::ceil (view.start / barSec) * barSec; t0 < view.start + w / view.pps; t0 += barSec)
                {
                    const float x = (float) (kLaneX + (t0 - view.start) * view.pps);
                    g.fillRect (x, 14.0f, 1.0f, 9.0f);
                    g.drawText (String ((int) std::lround (t0 / barSec) + 1), (int) x + 2, 12, 36, 11, Justification::left);
                }
            }
        }
        const double sr = engine.sampleRate > 0 ? engine.sampleRate : 44100.0;
        const float px = (float) (kLaneX + ((double) engine.position.load() / sr - view.start) * view.pps);
        if (px >= kLaneX && px <= getWidth())
        {
            g.setColour (theme().text);
            g.fillRect (px, 0.0f, 1.5f, (float) getHeight());
        }
    }

    void mouseDown (const MouseEvent& e) override { seek (e); }
    void mouseDrag (const MouseEvent& e) override { seek (e); }
    void mouseWheelMove (const MouseEvent& e, const MouseWheelDetails& w) override
    {
        if (view.onWheel) view.onWheel (e.position.x - kLaneX, e, w);
    }

private:
    void seek (const MouseEvent& e)
    {
        const double sec = jmax (0.0, view.start + (e.position.x - kLaneX) / view.pps);
        if (seekFn) seekFn ((int64) (sec * jmax (1.0, engine.sampleRate)));
    }
    Engine& engine; View& view; std::function<void (int64)> seekFn;
};

//==============================================================================
class MetroView : public Component
{
public:
    explicit MetroView (Engine& e) : engine (e) {}
    int style = 0;   // 0 Punkte, 1 Balken, 2 Pendel, 3 Blitz

    void paint (Graphics& g) override
    {
        auto b = getLocalBounds().toFloat().reduced (2.0f);
        g.setColour (theme().lane);
        g.fillRoundedRectangle (b, theme().radius);
        g.setColour (theme().line);
        g.drawRoundedRectangle (b, theme().radius, 1.0f);

        const double sr = engine.sampleRate > 0 ? engine.sampleRate : 44100.0;
        const double beatLen = sr * 60.0 / jmax (20.0, (double) engine.bpm.load());
        const int64 pos = engine.position.load();
        const int bpb = jmax (1, engine.beatsPerBar.load());
        const bool countIn = pos < 0;
        const bool active = engine.playing.load() && (engine.metOn.load() || countIn);

        const double pb = (double) pos / beatLen;
        const int64 bi = (int64) std::floor (pb);
        const double phase = pb - (double) bi;
        const int inBar = active ? (int) (((bi % bpb) + bpb) % bpb) : -1;
        const bool one = inBar == 0;
        const Colour cOne = theme().accent2, cBeat = theme().ok;
        const Colour accent = countIn ? theme().accent : (one ? cOne : cBeat);

        auto area = b.reduced (6.0f);
        if (style == 3)   // Blitz
        {
            if (active)
            {
                const float a = (float) std::pow (1.0 - phase, 2.0);
                g.setColour (accent.withAlpha (0.15f + 0.75f * a));
                g.fillRoundedRectangle (b, 5.0f);
            }
        }
        else if (style == 2)   // Pendel
        {
            const float cx = area.getCentreX(), by = area.getBottom();
            const float len = area.getHeight() - 4.0f;
            const double side = (inBar % 2 == 0) ? 1.0 : -1.0;
            const double ang = active ? side * std::cos (phase * MathConstants<double>::pi) * 0.7 : 0.0;
            const float tx = cx + (float) std::sin (ang) * len, ty = by - (float) std::cos (ang) * len;
            g.setColour (Colours::grey);
            g.drawLine (cx, by, tx, ty, 2.0f);
            g.setColour (active ? accent : Colours::grey);
            g.fillEllipse (tx - 6.0f, ty - 6.0f, 12.0f, 12.0f);
        }
        else if (style == 1)   // Balken
        {
            const float gap = 3.0f, segW = (area.getWidth() - gap * (bpb - 1)) / bpb;
            for (int i = 0; i < bpb; ++i)
            {
                auto r = juce::Rectangle<float> (area.getX() + i * (segW + gap), area.getY() + 6.0f, segW, area.getHeight() - 12.0f);
                g.setColour (theme().panel2);
                g.fillRect (r);
                if (active && i <= inBar)
                {
                    g.setColour (i == 0 ? cOne : cBeat);
                    g.fillRect (i < inBar ? r : r.withWidth (r.getWidth() * (float) (1.0 - phase * 0.0)));
                }
            }
        }
        else   // Punkte
        {
            const float d = jmin (area.getHeight() - 4.0f, area.getWidth() / bpb - 4.0f);
            const float total = d * bpb + 6.0f * (bpb - 1);
            float x = area.getCentreX() - total * 0.5f;
            for (int i = 0; i < bpb; ++i)
            {
                const bool cur = active && i == inBar;
                g.setColour (cur ? (i == 0 ? cOne : cBeat).withMultipliedBrightness (1.0f - (float) phase * 0.5f)
                                 : theme().panel2);
                g.fillEllipse (x, area.getCentreY() - d * 0.5f, d, d);
                x += d + 6.0f;
            }
        }

        g.setColour (theme().dim);
        g.setFont (FontOptions (13.0f, Font::bold));
        g.drawText (countIn ? "Vorzaehler" : (active ? String (inBar + 1) + " / " + String (bpb) : "Metronom aus"),
                    getLocalBounds().reduced (6, 2), Justification::topRight);
    }

private:
    Engine& engine;
};

//==============================================================================
class TrackStrip : public Component
{
public:
    static constexpr int kMissingId = 9999;

    TrackStrip (Engine& e, int i, View& v, std::function<void (int64)> seek, std::function<void()> showPluginList)
        : engine (e), idx (i), track (*e.tracks[i]), openList (std::move (showPluginList)),
          lane (e, *e.tracks[i], v, i, std::move (seek))
    {
        addAndMakeVisible (lane);
        lane.onRightClick = [this] { showTakeMenu(); };

        addAndMakeVisible (soloBtn);
        soloBtn.setButtonText ("S");
        soloBtn.setColour (TextButton::buttonOnColourId, Colour (0xff2f8fd8));
        soloBtn.setColour (TextButton::textColourOnId, Colours::white);
        soloBtn.setClickingTogglesState (true);
        soloBtn.onClick = [this] { track.solo = soloBtn.getToggleState(); };

        addAndMakeVisible (panSlider);
        panSlider.setRange (-1.0, 1.0, 0.01);
        panSliderSetup (panSlider);
        panSlider.onValueChange = [this] { track.pan = (float) panSlider.getValue(); };

        addAndMakeVisible (nameLabel);
        nameLabel.setEditable (true);
        nameLabel.setColour (Label::backgroundColourId, theme().lane);
        nameLabel.onTextChange = [this] { track.name = nameLabel.getText(); };

        addAndMakeVisible (instrBtn);
        instrBtn.setButtonText ("Instrument");
        instrBtn.onClick = [this]
        {
            track.instrument = instrBtn.getToggleState();
            if (instrBtn.getToggleState()) { track.midiOn = true; midiBtn.setToggleState (true, dontSendNotification); }
        };

        addAndMakeVisible (inputBox);
        inputBox.onChange = [this]
        {
            // 100 + k = mono, 200 + k = stereo; ab kSecondIn das zweite Interface
            const int id = inputBox.getSelectedId();
            if (id <= 0 || id == kMissingId) return;
            const int base = id >= kSecondIn ? kSecondIn : 0, rest = id - base;
            if (id == 1) { track.stereoIn = false; track.inCh = -1; }
            else if (rest >= 200) { track.inCh = base + rest - 200; track.stereoIn = true; }
            else { track.stereoIn = false; track.inCh = base + rest - 100; }
        };

        addAndMakeVisible (midiBtn);
        midiBtn.setButtonText ("MIDI");
        midiBtn.onClick = [this] { track.midiOn = midiBtn.getToggleState(); };

        addAndMakeVisible (pluginBtn);
        pluginBtn.onClick = [this] { showPluginMenu(); };

        addAndMakeVisible (editBtn);
        editBtn.setButtonText ("Editor");
        editBtn.onClick = [this] { toggleEditor(); };

        addAndMakeVisible (gainSlider);
        gainSlider.setRange (0.0, 1.25, 0.01);
        percentSlider (gainSlider, 0.8);
        gainSlider.onValueChange = [this] { track.gain = (float) gainSlider.getValue(); };

        addAndMakeVisible (muteBtn);
        muteBtn.setButtonText ("M");
        muteBtn.setColour (TextButton::buttonOnColourId, Colours::orange);
        muteBtn.setClickingTogglesState (true);
        muteBtn.onClick = [this] { track.mute = muteBtn.getToggleState(); };

        addAndMakeVisible (armBtn);
        armBtn.setButtonText ("Rec");
        armBtn.setColour (TextButton::buttonOnColourId, Colours::red);
        armBtn.setClickingTogglesState (true);
        armBtn.onClick = [this] { track.arm = armBtn.getToggleState(); };

        addAndMakeVisible (meter);
        meter.source = [this] { return std::make_pair (track.levelL.load(), track.levelR.load()); };

        addAndMakeVisible (takeLabel);
        takeLabel.setTooltip ("Last des Plugins dieser Spur. \"ruht\" = kein Signal, das Plugin wird nicht gerechnet und wacht beim Spielen sofort auf.");
        takeLabel.setColour (Label::textColourId, Colours::grey);

        refreshAll();
    }

    ~TrackStrip() override { win.reset(); }

    void refreshInputs()
    {
        const auto names = engine.getInputNames();
        const auto names2 = engine.second.getInputNames();
        const bool two = engine.second.isEnabled() && ! names2.isEmpty();
        inputBox.clear (dontSendNotification);
        inputBox.addItem ("Kein Eingang", 1);

        auto addAll = [this] (const StringArray& n, int base, const String& prefix)
        {
            for (int k = 0; k < n.size(); ++k)
                inputBox.addItem (prefix + "Mono: " + n[k], base + 100 + k);
            for (int k = 0; k + 1 < n.size(); k += 2)
                inputBox.addItem (prefix + "Stereo: " + n[k] + " + " + n[k + 1], base + 200 + k);
        };
        String mainName;
        if (auto* dev = engine.deviceManager.getCurrentAudioDevice()) mainName = dev->getName();
        if (two) inputBox.addSectionHeading ("1: " + mainName);
        addAll (names, 0, two ? "1 " : "");
        if (two)
        {
            inputBox.addSectionHeading ("2: " + engine.second.wantName);
            addAll (names2, kSecondIn, "2 ");
        }

        // Eingang gerade nicht da (Interface ab)? Auswahl behalten, sie gilt wieder nach dem Anstecken
        const int ic = track.inCh.load();
        int id = 1;
        if (ic >= 0)
        {
            const bool sec = ic >= kSecondIn;
            const int k = sec ? ic - kSecondIn : ic;
            id = (sec ? kSecondIn : 0) + (track.stereoIn.load() ? 200 : 100) + k;
            if (inputBox.indexOfItemId (id) < 0)
            {
                inputBox.addItem ("(nicht verbunden: " + String (sec ? "2. Interface, " : "") + "Eingang " + String (k + 1) + ")", kMissingId);
                id = kMissingId;
            }
        }
        inputBox.setSelectedId (id, dontSendNotification);
    }

    void refreshAll()
    {
        nameLabel.setText (track.name, dontSendNotification);
        instrBtn.setToggleState (track.instrument.load(), dontSendNotification);
        midiBtn.setToggleState (track.midiOn.load(), dontSendNotification);
        gainSlider.setValue (track.gain.load(), dontSendNotification);
        panSlider.setValue (track.pan.load(), dontSendNotification);
        soloBtn.setToggleState (track.solo.load(), dontSendNotification);
        muteBtn.setToggleState (track.mute.load(), dontSendNotification);
        armBtn.setToggleState (track.arm.load(), dontSendNotification);
        refreshInputs();
        refreshPluginText();
    }

    void refreshPluginText()
    {
        pluginBtn.setButtonText (track.plugin != nullptr ? track.pluginDesc.name : String ("Plugin laden..."));
        editBtn.setEnabled (track.plugin != nullptr);
    }

    void tick()
    {
        meter.update();
        track.editorOpen = win != nullptr;
        if (++cpuTick % 10 == 0)
        {
            String c;
            if (track.plugin != nullptr)
                c = track.asleep.load() ? String ("ruht")
                                        : "CPU " + String (track.cpuLoad.load() * 100.0f, 1) + " %";
            takeLabel.setText (c, dontSendNotification);
        }
        if (armBtn.getToggleState() != track.arm.load())
            armBtn.setToggleState (track.arm.load(), dontSendNotification);
    }

    void closeEditor()
    {
        MessageManager::callAsync ([safe = SafePointer<TrackStrip> (this)] { if (safe != nullptr) safe->win.reset(); });
    }

    void paint (Graphics& g) override
    {
        auto rr = getLocalBounds().reduced (2).toFloat();
        g.setColour (theme().panel);
        g.fillRoundedRectangle (rr, theme().radius + 2.0f);
        g.setColour (theme().line);
        g.drawRoundedRectangle (rr, theme().radius + 2.0f, 1.0f);
        const Colour tc = trackColour (track, idx);
        g.setColour (tc);
        g.fillRoundedRectangle (rr.getX() + 3.0f, rr.getY() + 36.0f, 4.0f, rr.getHeight() - 44.0f, 2.0f);
        g.fillEllipse (6.0f, 6.0f, 22.0f, 22.0f);
        g.setColour (tc.getPerceivedBrightness() > 0.55f ? Colour (0xff111111) : Colours::white);
        g.setFont (FontOptions (13.0f, Font::bold));
        g.drawText (String (idx + 1), 6, 6, 22, 22, Justification::centred);
    }

    void repaintLane() { lane.repaint(); }
    void closeEditorNow() { win.reset(); }

    void mouseDown (const MouseEvent& e) override
    {
        if (e.x < kLaneX - 4) showColourMenu();
    }

    PopupMenu makeColourMenu()
    {
        PopupMenu c;
        for (int k = 0; k < (int) numElementsInArray (kPalette); ++k)
            c.addColouredItem (1000 + k, kPaletteNames[k], Colour (kPalette[k]), true, track.colourArgb == kPalette[k]);
        c.addSeparator();
        c.addItem (1999, "Standardfarbe", true, track.colourArgb == 0);
        return c;
    }

    void applyColourChoice (int r)
    {
        if (r == 1999) track.colourArgb = 0;
        else if (r >= 1000 && r < 1000 + (int) numElementsInArray (kPalette)) track.colourArgb = kPalette[r - 1000];
        else return;
        repaint();
        lane.repaint();
    }

    void showColourMenu()
    {
        makeColourMenu().showMenuAsync (PopupMenu::Options(), [safe = SafePointer<TrackStrip> (this)] (int r)
        {
            if (safe != nullptr) safe->applyColourChoice (r);
        });
    }

    void applyTheme()
    {
        nameLabel.setColour (Label::backgroundColourId, theme().lane);
        nameLabel.setColour (Label::textColourId, theme().text);
        takeLabel.setColour (Label::textColourId, theme().dim);
        armBtn.setColour (TextButton::buttonOnColourId, theme().accent2);
        lane.invalidate();
        repaint();
    }

    void showTakeMenu()
    {
        PopupMenu m;
        const bool has = track.hasTake.load();
        const bool rec = engine.recording.load();
        m.addSectionHeader (track.name);
        m.addItem (1, "Aufnahme aus Spur entfernen (Datei bleibt)", has && ! rec);
        m.addItem (2, "Aufnahme loeschen (Dateien in den Papierkorb)", has && ! rec);
        m.addSeparator();
        m.addItem (3, "Aufnahme im Finder/Explorer zeigen", has);
        m.addSeparator();
        m.addSubMenu ("Spurfarbe", makeColourMenu());
        m.addItem (4, "Plugin ohne Signal ruhen lassen (spart CPU)", true, track.maySleep.load());
        if (rec) m.addItem (0, "(waehrend der Aufnahme gesperrt)", false);

        m.showMenuAsync (PopupMenu::Options(), [safe = SafePointer<TrackStrip> (this)] (int r)
        {
            if (safe == nullptr || r == 0) return;
            auto& self = *safe;
            if (r >= 1000) { self.applyColourChoice (r); return; }
            if (r == 4) { self.track.maySleep = ! self.track.maySleep.load(); self.engine.saveSetup(); return; }
            if (r == 3) { self.track.takeFile.revealToUser(); return; }
            if (r == 1) { self.engine.deleteTake (self.idx, false); self.lane.repaint(); self.engine.saveSetup(); return; }
            if (r == 2)
            {
                auto opts = MessageBoxOptions::makeOptionsOkCancel (MessageBoxIconType::QuestionIcon, "Aufnahme loeschen",
                    "Die Aufnahme von \"" + self.track.name + "\" wird geloescht.\nDie Dateien (nass und trocken) kommen in den Papierkorb.",
                    "Loeschen", "Abbrechen");
                AlertWindow::showAsync (opts, [safe] (int res)
                {
                    if (safe == nullptr || res != 1) return;
                    safe->engine.deleteTake (safe->idx, true);
                    safe->lane.repaint();
                    safe->engine.saveSetup();
                });
            }
        });
    }

    void resized() override
    {
        auto all = getLocalBounds().reduced (6, 4);
        auto r = all.removeFromTop (30);
        r.removeFromLeft (kLaneX - 6);
        nameLabel.setBounds (r.removeFromLeft (120)); r.removeFromLeft (6);
        instrBtn.setBounds (r.removeFromLeft (92)); r.removeFromLeft (2);
        inputBox.setBounds (r.removeFromLeft (165)); r.removeFromLeft (6);
        midiBtn.setBounds (r.removeFromLeft (56)); r.removeFromLeft (4);
        pluginBtn.setBounds (r.removeFromLeft (165)); r.removeFromLeft (4);
        editBtn.setBounds (r.removeFromLeft (58)); r.removeFromLeft (10);
        gainSlider.setBounds (r.removeFromLeft (150)); r.removeFromLeft (4);
        panSlider.setBounds (r.removeFromLeft (110)); r.removeFromLeft (6);
        muteBtn.setBounds (r.removeFromLeft (30)); r.removeFromLeft (3);
        soloBtn.setBounds (r.removeFromLeft (30)); r.removeFromLeft (3);
        armBtn.setBounds (r.removeFromLeft (46)); r.removeFromLeft (8);
        meter.setBounds (r.removeFromLeft (70).reduced (0, 3)); r.removeFromLeft (6);
        takeLabel.setBounds (r);

        all.removeFromTop (4);
        lane.setBounds (all.withTrimmedLeft (kLaneX - 6).withTrimmedRight (2));
    }

private:
    void showPluginMenu()
    {
        PopupMenu m;
        m.addItem (1, "Plugin entfernen", track.plugin != nullptr);
        m.addItem (2, "Plugin-Liste / Plugins suchen...");
        m.addSeparator();
        auto types = engine.knownPlugins.getTypes();
        Array<PluginDescription> list;
        for (auto& d : types)
            if (d.pluginFormatName == "VST3" || d.pluginFormatName == "AudioUnit")
                list.add (d);
        KnownPluginList::addToMenu (m, list, KnownPluginList::sortByManufacturer);

        m.showMenuAsync (PopupMenu::Options().withTargetComponent (&pluginBtn),
            [this, safe = SafePointer<TrackStrip> (this), list] (int r)
            {
                if (safe == nullptr || r == 0) return;
                if (r == 1) { win.reset(); engine.removePlugin (idx); refreshPluginText(); return; }
                if (r == 2) { if (openList) openList(); return; }
                const int k = KnownPluginList::getIndexChosenByMenu (list, r);
                if (k < 0) return;
                win.reset();
                pluginBtn.setButtonText ("Lade " + list[k].name + "...");
                engine.loadPlugin (idx, list[k], [safe] (const String& err)
                {
                    if (safe == nullptr) return;
                    safe->refreshPluginText();
                    if (err.isNotEmpty())
                        AlertWindow::showMessageBoxAsync (MessageBoxIconType::WarningIcon, "Plugin", err);
                });
            });
    }

    void toggleEditor()
    {
        if (win != nullptr) { win->toFront (true); return; }
        if (track.plugin == nullptr || ! track.plugin->hasEditor()) return;
        if (auto* ed = track.plugin->createEditorIfNeeded())
            win = std::make_unique<PluginWindow> (track.name + " - " + track.pluginDesc.name, ed, [this] { closeEditor(); });
    }

    Engine& engine;
    int idx;
    Track& track;
    std::function<void()> openList;

    Label nameLabel;
    ToggleButton instrBtn, midiBtn;
    ComboBox inputBox;
    TextButton pluginBtn, editBtn, muteBtn, soloBtn, armBtn;
    Slider gainSlider, panSlider;
    WaveLane lane;
    LevelMeter meter;
    Label takeLabel;
    int cpuTick = 0;
    std::unique_ptr<PluginWindow> win;
};

//==============================================================================
// Reiter "Zweites Interface" im Audio-Fenster
class SecondPanel : public Component, private Timer
{
public:
    SecondPanel (Engine& e, std::function<void()> changed) : engine (e), onChanged (std::move (changed))
    {
        auto text = [this] (Label& l, const String& t, float h, Colour c)
        {
            l.setText (t, dontSendNotification);
            l.setFont (FontOptions (h));
            l.setColour (Label::textColourId, c);
            l.setJustificationType (Justification::topLeft);
            l.setMinimumHorizontalScale (1.0f);
            addAndMakeVisible (l);
        };
        text (intro, "Hier kannst du ein zweites Interface dazunehmen, damit ihr mehr Eingaenge habt. Seine Eingaenge "
                     "erscheinen in jeder Spur mit einer 2 davor. Ausgang und Takt bleiben beim Haupt-Interface; "
                     "die beiden Takte gleicht das Programm laufend an.", 14.0f, theme().text);
        text (devLabel, "Interface:", 14.0f, theme().text);
        text (bufLabel, "Puffer:", 14.0f, theme().text);
        text (info, "", 14.0f, theme().text);
        text (hint, "Eingaenge am Haupt-Interface haben etwas weniger Verzoegerung. Wer beim Spielen am empfindlichsten ist, "
                    "sollte dort einstecken. Beide Interfaces am besten auf dieselbe Samplerate stellen.", 13.0f, theme().dim);

        addAndMakeVisible (devBox);
        devBox.onChange = [this]
        {
            const int id = devBox.getSelectedId();
            if (id <= 0) return;
            if (id == 1) engine.second.disable();
            else
            {
                const auto& en = entries.getReference (id - 2);
                engine.second.wantType = en.type;
                engine.second.wantName = en.name;
            }
            reopen();
        };

        addAndMakeVisible (bufBox);
        bufBox.addItem ("wie Haupt-Interface", 1);
        for (int b : { 32, 64, 128, 256, 512, 1024 }) bufBox.addItem (String (b), b);
        bufBox.setSelectedId (engine.second.wantBuffer > 0 ? engine.second.wantBuffer : 1, dontSendNotification);
        bufBox.onChange = [this]
        {
            const int id = bufBox.getSelectedId();
            engine.second.wantBuffer = id <= 1 ? 0 : id;
            reopen();
        };

        addAndMakeVisible (outBtn);
        outBtn.setButtonText ("Master auch auf diesem Interface ausgeben (z. B. zweiter Kopfhoerer)");
        outBtn.setToggleState (engine.second.wantOutput, dontSendNotification);
        outBtn.onClick = [this] { engine.second.wantOutput = outBtn.getToggleState(); reopen(); };

        addAndMakeVisible (againBtn);
        againBtn.setButtonText ("Neu verbinden");
        againBtn.onClick = [this] { fillDevices(); reopen(); };

        addAndMakeVisible (panelBtn);
        panelBtn.setButtonText ("Treiber-Einstellungen");
        panelBtn.onClick = [this]
        {
            auto* d = engine.second.getDevice();
            if (d != nullptr && d->hasControlPanel() && d->showControlPanel()) reopen();
        };

        fillDevices();
        timerCallback();
        startTimerHz (3);
    }

    void resized() override
    {
        auto r = getLocalBounds().reduced (18, 14);
        intro.setBounds (r.removeFromTop (62));
        r.removeFromTop (8);
        auto row = r.removeFromTop (28);
        devLabel.setBounds (row.removeFromLeft (80).translated (0, 4)); devBox.setBounds (row);
        r.removeFromTop (8);
        row = r.removeFromTop (28);
        bufLabel.setBounds (row.removeFromLeft (80).translated (0, 4)); bufBox.setBounds (row.removeFromLeft (190));
        r.removeFromTop (8);
        outBtn.setBounds (r.removeFromTop (28));
        r.removeFromTop (8);
        row = r.removeFromTop (30);
        againBtn.setBounds (row.removeFromLeft (150)); row.removeFromLeft (10);
        panelBtn.setBounds (row.removeFromLeft (190));
        r.removeFromTop (14);
        info.setBounds (r.removeFromTop (150));
        r.removeFromTop (6);
        hint.setBounds (r.removeFromTop (60));
    }

private:
    void fillDevices()
    {
        const auto cur = engine.deviceManager.getAudioDeviceSetup();
        entries = engine.second.listDevices (engine.deviceManager.getCurrentAudioDeviceType(), cur.inputDeviceName, cur.outputDeviceName);
        devBox.clear (dontSendNotification);
        devBox.addItem ("Aus (nur ein Interface)", 1);
        int sel = 1;
        String lastType;
        for (int i = 0; i < entries.size(); ++i)
        {
            const auto& en = entries.getReference (i);
            if (en.type != lastType) { devBox.addSectionHeading (en.type); lastType = en.type; }
            devBox.addItem (en.name, i + 2);
            if (en.type == engine.second.wantType && en.name == engine.second.wantName) sel = i + 2;
        }
        if (sel == 1 && engine.second.isEnabled())
        {
            entries.add ({ engine.second.wantType, engine.second.wantName });
            devBox.addItem (engine.second.wantName + " (nicht angeschlossen)", entries.size() + 1);
            sel = entries.size() + 1;
        }
        devBox.setSelectedId (sel, dontSendNotification);
    }

    void reopen()
    {
        if (engine.recording.load())
        {
            info.setText ("Waehrend der Aufnahme geht das nicht. Bitte zuerst stoppen.", dontSendNotification);
            return;
        }
        engine.openSecond();
        if (onChanged) onChanged();
        timerCallback();
    }

    void timerCallback() override
    {
        auto& s = engine.second;
        const double sr = jmax (1.0, engine.sampleRate);
        String t;
        if (! s.isEnabled()) t = "Aus.";
        else if (s.isRunning())
        {
            t << "Laeuft: " << s.wantName << "\n"
              << s.getInputNames().size() << " Eingaenge, " << roundToInt (s.getRate()) << " Hz, Puffer " << s.getBlock() << "\n"
              << "Zusaetzliche Verzoegerung gegenueber dem Haupt-Interface: " << String (1000.0 * s.getExtraDelay() / sr, 1) << " ms\n"
              << "Takt-Unterschied: " << roundToInt (s.getPpm()) << " ppm (wird ausgeglichen)   Aussetzer: " << s.getDropouts();
            if (std::abs (s.getPpm()) > 1500.0f)
                t << "\nDie Takte passen nicht zusammen. Bitte an beiden Interfaces dieselbe Samplerate einstellen.";
            if (s.isOutputMissing()) t << "\nEin passender Ausgang wurde bei diesem Treiber nicht gefunden.";
        }
        else if (s.lastError.isNotEmpty()) t = s.wantName + ": " + s.lastError;
        else t = s.wantName + ": startet...";
        info.setText (t, dontSendNotification);
        panelBtn.setEnabled (s.getDevice() != nullptr && s.getDevice()->hasControlPanel());
        againBtn.setEnabled (s.isEnabled());
    }

    Engine& engine;
    std::function<void()> onChanged;
    Array<SecondInterface::Entry> entries;
    Label intro, devLabel, bufLabel, info, hint;
    ComboBox devBox, bufBox;
    ToggleButton outBtn;
    TextButton againBtn, panelBtn;
};

//==============================================================================
class MainComponent : public Component, private Timer, private ChangeListener, private ScrollBar::Listener
{
public:
    MainComponent()
        : ruler (engine, view, [this] (int64 p) { seekTo (p); }),
          metroView (engine)
    {
        engine.loadPluginList();
        auto setup = engine.readSetup();
        const XmlElement* audioState = setup != nullptr ? setup->getChildByName ("DEVICESETUP") : nullptr;
        engine.start (const_cast<XmlElement*> (audioState));
        if (setup != nullptr) engine.applySetup (*setup);
        recoveryMessage = engine.recoverAfterCrash();
        engine.openSecond();

        for (int i = 0; i < kMaxTracks; ++i)
        {
            auto* s = new TrackStrip (engine, i, view, [this] (int64 p) { seekTo (p); }, [this] { showPluginList(); });
            strips.add (s);
            content.addAndMakeVisible (s);
        }
        viewport.setViewedComponent (&content, false);
        viewport.setScrollBarsShown (true, false);
        addAndMakeVisible (viewport);
        addAndMakeVisible (ruler);

        auto setupBtn = [this] (TextButton& b, const String& text, std::function<void()> fn)
        {
            b.setButtonText (text);
            b.onClick = std::move (fn);
            b.setMouseClickGrabsKeyboardFocus (false);
            addAndMakeVisible (b);
        };
        auto setupIcon = [this] (IconButton& b, const String& tip, std::function<void()> fn)
        {
            b.setTooltip (tip);
            b.onClick = std::move (fn);
            b.setMouseClickGrabsKeyboardFocus (false);
            addAndMakeVisible (b);
        };
        setupIcon (toStartBtn, "Zum Anfang", [this] { engine.toStart(); view.start = 0.0; });
        setupIcon (backBtn, "5 s zurueck", [this] { engine.skip (-5.0); });
        setupIcon (playBtn, "Play (Leertaste)", [this] { engine.play(); });
        setupIcon (stopBtn, "Stop (Leertaste)", [this] { engine.stop(); afterStop(); });
        setupIcon (recBtn, "Aufnahme", [this] { startRecording(); });
        setupIcon (fwdBtn, "5 s vor", [this] { engine.skip (5.0); });

        // Design + Sparmodus
        addAndMakeVisible (themeBox);
        for (int i = 0; i < kNumPresets; ++i) themeBox.addItem ("Design: " + makeTheme (i).name, i + 1);
        themeBox.addItem ("Design: Eigenes", kCustomTheme + 1);
        themeBox.addSeparator();
        themeBox.addItem ("Eigenes Design bearbeiten...", 100);
        if (engine.uiCustomTheme.isNotEmpty()) customTheme() = themeFromString (engine.uiCustomTheme, makeTheme (0));
        themeBox.setSelectedId (engine.uiTheme + 1, dontSendNotification);
        themeBox.onChange = [this]
        {
            const int id = themeBox.getSelectedId();
            if (id == 100) { openThemeEditor(); return; }
            engine.uiTheme = id - 1;
            applyTheme();
        };
        addAndMakeVisible (ecoBtn);
        ecoBtn.setButtonText ("Sparmodus");
        ecoBtn.setToggleState (engine.uiEco, dontSendNotification);
        ecoBtn.onClick = [this] { engine.uiEco = ecoBtn.getToggleState(); startTimerHz (engine.uiEco ? 15 : 30); };

        setupBtn (audioBtn, "Audio", [this] { showAudioSettings(); });
        setupBtn (midiBtn, "MIDI neu", [this] { engine.refreshMidiInputs(); });
        setupBtn (pluginsBtn, "Plugins", [this] { showPluginList(); });
        setupBtn (lessBtn, "-", [this] { setActive (engine.activeTracks.load() - 1); });
        setupBtn (moreBtn, "+", [this] { setActive (engine.activeTracks.load() + 1); });
        setupBtn (zoomOutBtn, "Zoom -", [this] { zoom (0.67); });
        setupBtn (zoomInBtn, "Zoom +", [this] { zoom (1.5); });
        setupBtn (pageLeftBtn, "<", [this] { scrollBy (-0.5); });
        setupBtn (pageRightBtn, ">", [this] { scrollBy (0.5); });
        setupBtn (zoomAllBtn, "Alles zeigen", [this] { zoomAll(); });
        setupBtn (followBtn, "Folgen", [] {});
        followBtn.setClickingTogglesState (true);
        followBtn.setToggleState (true, dontSendNotification);
        followBtn.setTooltip ("An: die Ansicht laeuft beim Abspielen und Aufnehmen mit");
        pageLeftBtn.setTooltip ("Ansicht nach links (Pfeiltaste links)");
        pageRightBtn.setTooltip ("Ansicht nach rechts (Pfeiltaste rechts)");
        zoomInBtn.setTooltip ("Hineinzoomen (Cmd/Strg + Mausrad)");
        zoomOutBtn.setTooltip ("Herauszoomen (Cmd/Strg + Mausrad)");
        addAndMakeVisible (hScroll);
        hScroll.setAutoHide (false);
        hScroll.addListener (this);
        view.onWheel = [this] (float x, const MouseEvent& e, const MouseWheelDetails& w) { return handleWheel (x, e, w); };
        setupBtn (punchBtn, "Punch an/aus", [this] { engine.punchOn = punchBtn.getToggleState(); });
        punchBtn.setClickingTogglesState (true);
        punchBtn.setColour (TextButton::buttonOnColourId, Colours::red);
        setupBtn (setInBtn, "In = Position (I)", [this] { setPunchIn(); });
        setupBtn (setOutBtn, "Out = Position (O)", [this] { setPunchOut(); });
        addAndMakeVisible (punchLabel);
        addAndMakeVisible (preRollBox);
        preRollBox.addItem ("Pre-Roll 0 s", 1);
        preRollBox.addItem ("Pre-Roll 2 s", 2);
        preRollBox.addItem ("Pre-Roll 3 s", 3);
        preRollBox.addItem ("Pre-Roll 5 s", 4);
        preRollBox.onChange = [this] { const float v[] = { 0.0f, 2.0f, 3.0f, 5.0f }; engine.preRoll = v[jlimit (0, 3, preRollBox.getSelectedId() - 1)]; };
        setupBtn (newSessionBtn, "Lied", [this] { showSongMenu(); });
        setupBtn (exportBtn, "Export WAV/MP3", [this] { showExport(); });
        setupBtn (saveBtn, "Vorlagen", [this] { showTemplateMenu(); });
        addAndMakeVisible (songLabel);
        songLabel.setFont (FontOptions (15.0f, Font::bold));

        addAndMakeVisible (outBox);
        outBox.onChange = [this] { engine.outCh = (outBox.getSelectedId() - 1) * 2; };
        addAndMakeVisible (outLabel);
        outLabel.setText ("Ausgang:", dontSendNotification);
        addAndMakeVisible (tracksLabel);


        addAndMakeVisible (masterSlider);
        masterSlider.setRange (0.0, 1.25, 0.01);
        percentSlider (masterSlider, 0.9);
        masterSlider.setValue (engine.masterGain.load(), dontSendNotification);
        masterSlider.onValueChange = [this] { engine.masterGain = (float) masterSlider.getValue(); };
        addAndMakeVisible (masterLabel);
        masterLabel.setText ("Master", dontSendNotification);
        addAndMakeVisible (masterMeter);
        masterMeter.source = [this] { return std::make_pair (engine.masterL.load(), engine.masterR.load()); };

        addAndMakeVisible (timeLabel);
        timeLabel.setFont (FontOptions (30.0f, Font::bold));
        timeLabel.setJustificationType (Justification::centred);
        addAndMakeVisible (statusLabel);
        statusLabel.setColour (Label::textColourId, Colours::lightgrey);

        // ---- Metronom ----
        addAndMakeVisible (metroView);
        addAndMakeVisible (metOnBtn);
        metOnBtn.setButtonText ("Metronom");
        metOnBtn.setClickingTogglesState (true);
        metOnBtn.setColour (TextButton::buttonOnColourId, Colour (0xff2b7a2b));
        metOnBtn.setMouseClickGrabsKeyboardFocus (false);
        metOnBtn.onClick = [this] { engine.metOn = metOnBtn.getToggleState(); };

        addAndMakeVisible (bpmSlider);
        bpmSlider.setSliderStyle (Slider::LinearBar);
        bpmSlider.setRange (30.0, 300.0, 1.0);
        bpmSlider.setTextValueSuffix (" BPM");
        bpmSlider.setTextBoxIsEditable (true);
        bpmSlider.setDoubleClickReturnValue (true, 100.0);
        bpmSlider.setTooltip ("Ziehen oder Zahl eintippen - Doppelklick: 100 BPM");
        bpmSlider.onValueChange = [this] { engine.bpm = (float) bpmSlider.getValue(); };

        setupBtn (tapBtn, "Tap", [this] { tapTempo(); });

        auto fillCombo = [this] (ComboBox& c, std::initializer_list<const char*> items)
        {
            int id = 1;
            for (auto* it : items) c.addItem (it, id++);
            addAndMakeVisible (c);
        };
        fillCombo (barBox, { "2/4", "3/4", "4/4", "5/4", "6/4", "7/4" });
        barBox.onChange = [this] { engine.beatsPerBar = barBox.getSelectedId() + 1; };
        fillCombo (subBox, { "Viertel", "Achtel", "Sechzehntel" });
        subBox.onChange = [this] { const int v[] = { 1, 2, 4 }; engine.subdiv = v[jlimit (0, 2, subBox.getSelectedId() - 1)]; };
        fillCombo (soundBox, { "Klick", "Holzblock", "Cowbell", "Hi-Hat", "Piep" });
        soundBox.onChange = [this] { engine.clickType = soundBox.getSelectedId() - 1; };
        fillCombo (countBox, { "Kein Vorzaehler", "1 Takt Vorzaehler", "2 Takte Vorzaehler" });
        countBox.onChange = [this] { engine.countInBars = countBox.getSelectedId() - 1; };
        fillCombo (styleBox, { "Anzeige: Punkte", "Anzeige: Balken", "Anzeige: Pendel", "Anzeige: Blitz" });
        styleBox.onChange = [this] { metroView.style = styleBox.getSelectedId() - 1; };
        addAndMakeVisible (clickOutBox);
        clickOutBox.onChange = [this]
        {
            const int id = clickOutBox.getSelectedId();
            engine.clickOutCh = id <= 1 ? -1 : (id - 2) * 2;
        };
        addAndMakeVisible (clickVolSlider);
        clickVolSlider.setRange (0.0, 1.0, 0.01);
        percentSlider (clickVolSlider, 0.6);
        clickVolSlider.onValueChange = [this] { engine.metVol = (float) clickVolSlider.getValue(); };
        addAndMakeVisible (clickVolLabel);
        clickVolLabel.setText ("Klick-Pegel", dontSendNotification);

        syncMetronomeUi();
        punchBtn.setToggleState (engine.punchOn.load(), dontSendNotification);
        {
            const float pr = engine.preRoll.load();
            preRollBox.setSelectedId (pr < 1.0f ? 1 : (pr < 2.5f ? 2 : (pr < 4.0f ? 3 : 4)), dontSendNotification);
        }

        engine.deviceManager.addChangeListener (this);
        engine.knownPlugins.addChangeListener (this);

        setWantsKeyboardFocus (true);
        refreshDevices();
        setActive (engine.activeTracks.load());
        setSize (1280, 760);
        applyTheme();
        startTimerHz (engine.uiEco ? 15 : 30);
        status = "Bereit.";
       #if JUCE_WINDOWS
        if (engine.deviceManager.getCurrentAudioDeviceType() != "ASIO")
            for (auto* t : engine.deviceManager.getAvailableDeviceTypes())
                if (t->getTypeName() == "ASIO" && ! t->getDeviceNames().isEmpty())
                    status = "Tipp: Fuer wenig Latenz unter Audio bei \"Audio device type\" ASIO waehlen.";
       #endif
        lastAutoSave = Time::getMillisecondCounter();
        if (recoveryMessage.isNotEmpty())
        {
            status = recoveryMessage;
            engine.saveSetup();
            AlertWindow::showMessageBoxAsync (MessageBoxIconType::InfoIcon, "Wiederhergestellt",
                recoveryMessage + "\nDie Aufnahme bis zum Absturz ist wieder in der Spur.");
        }
    }

    ~MainComponent() override
    {
        stopTimer();
        hScroll.removeListener (this);
        engine.deviceManager.removeChangeListener (this);
        engine.knownPlugins.removeChangeListener (this);
        engine.stop();
        engine.saveSetup();
        engine.savePluginList();
        strips.clear();
    }

    void paint (Graphics& g) override { g.fillAll (theme().bg); }

    void openThemeEditor()
    {
        // Startpunkt = aktuelles Design
        if (engine.uiTheme != kCustomTheme)
        {
            customTheme() = theme();
            customTheme().name = "Eigenes Design";
        }
        engine.uiTheme = kCustomTheme;
        themeBox.setSelectedId (kCustomTheme + 1, dontSendNotification);
        customChanged();

        if (themeWindow != nullptr) { themeWindow->toFront (true); return; }
        DialogWindow::LaunchOptions o;
        o.content.setOwned (new ThemeEditor ([safe = SafePointer<MainComponent> (this)] { if (safe != nullptr) safe->customChanged(); }));
        o.dialogTitle = "Eigenes Design";
        o.componentToCentreAround = this;
        o.dialogBackgroundColour = theme().panel;
        o.useNativeTitleBar = true;
        o.resizable = false;
        themeWindow = o.launchAsync();
    }

    void customChanged()
    {
        engine.uiTheme = kCustomTheme;
        engine.uiCustomTheme = themeToString (customTheme());
        applyTheme();
    }

    void applyTheme()
    {
        setTheme (engine.uiTheme);
        songLabel.setColour (Label::textColourId, theme().accent);
        playBtn.onColour = theme().ok;
        recBtn.onColour = theme().accent2;
        timeLabel.setColour (Label::textColourId, theme().accent);
        timeLabel.setColour (Label::backgroundColourId, theme().lane);
        timeLabel.setColour (Label::outlineColourId, theme().line);
        statusLabel.setColour (Label::textColourId, theme().dim);
        for (auto* s2 : strips) s2->applyTheme();
        if (auto* top = getTopLevelComponent())
        {
            if (auto* dw = dynamic_cast<DocumentWindow*> (top)) dw->setBackgroundColour (theme().bg);
            top->sendLookAndFeelChange();
            top->repaint();
        }
        sendLookAndFeelChange();
        repaint();
    }

    void resized() override
    {
        auto r = getLocalBounds().reduced (8);
        auto t1 = r.removeFromTop (46);
        toStartBtn.setBounds (t1.removeFromLeft (44)); t1.removeFromLeft (4);
        backBtn.setBounds (t1.removeFromLeft (44)); t1.removeFromLeft (4);
        playBtn.setBounds (t1.removeFromLeft (66)); t1.removeFromLeft (4);
        stopBtn.setBounds (t1.removeFromLeft (66)); t1.removeFromLeft (4);
        recBtn.setBounds (t1.removeFromLeft (66)); t1.removeFromLeft (4);
        fwdBtn.setBounds (t1.removeFromLeft (44)); t1.removeFromLeft (10);
        timeLabel.setBounds (t1.removeFromLeft (140)); t1.removeFromLeft (10);
        masterLabel.setBounds (t1.removeFromLeft (50));
        masterSlider.setBounds (t1.removeFromLeft (160).reduced (0, 10));
        t1.removeFromLeft (4);
        masterMeter.setBounds (t1.removeFromLeft (90).reduced (0, 10)); t1.removeFromLeft (10);
        metroView.setBounds (t1.removeFromLeft (jmin (300, t1.getWidth())));

        r.removeFromTop (6);
        auto t2 = r.removeFromTop (30);
        audioBtn.setBounds (t2.removeFromLeft (80)); t2.removeFromLeft (4);
        midiBtn.setBounds (t2.removeFromLeft (80)); t2.removeFromLeft (4);
        pluginsBtn.setBounds (t2.removeFromLeft (80)); t2.removeFromLeft (10);
        outLabel.setBounds (t2.removeFromLeft (64));
        outBox.setBounds (t2.removeFromLeft (150)); t2.removeFromLeft (10);
        tracksLabel.setBounds (t2.removeFromLeft (78));
        lessBtn.setBounds (t2.removeFromLeft (28)); t2.removeFromLeft (2);
        moreBtn.setBounds (t2.removeFromLeft (28)); t2.removeFromLeft (10);

        newSessionBtn.setBounds (t2.removeFromLeft (70)); t2.removeFromLeft (4);
        exportBtn.setBounds (t2.removeFromLeft (124)); t2.removeFromLeft (4);
        saveBtn.setBounds (t2.removeFromLeft (90)); t2.removeFromLeft (10);
        themeBox.setBounds (t2.removeFromLeft (200)); t2.removeFromLeft (6);
        ecoBtn.setBounds (t2.removeFromLeft (110));

        r.removeFromTop (6);
        auto t3 = r.removeFromTop (30);
        metOnBtn.setBounds (t3.removeFromLeft (96)); t3.removeFromLeft (4);
        bpmSlider.setBounds (t3.removeFromLeft (120)); t3.removeFromLeft (4);
        tapBtn.setBounds (t3.removeFromLeft (44)); t3.removeFromLeft (6);
        barBox.setBounds (t3.removeFromLeft (64)); t3.removeFromLeft (4);
        subBox.setBounds (t3.removeFromLeft (104)); t3.removeFromLeft (4);
        soundBox.setBounds (t3.removeFromLeft (104)); t3.removeFromLeft (4);
        countBox.setBounds (t3.removeFromLeft (150)); t3.removeFromLeft (4);
        styleBox.setBounds (t3.removeFromLeft (140)); t3.removeFromLeft (8);
        clickVolLabel.setBounds (t3.removeFromLeft (74));
        clickVolSlider.setBounds (t3.removeFromLeft (130)); t3.removeFromLeft (8);
        clickOutBox.setBounds (t3.removeFromLeft (160));

        r.removeFromTop (6);
        auto t4 = r.removeFromTop (30);
        punchBtn.setBounds (t4.removeFromLeft (110)); t4.removeFromLeft (4);
        setInBtn.setBounds (t4.removeFromLeft (140)); t4.removeFromLeft (4);
        setOutBtn.setBounds (t4.removeFromLeft (150)); t4.removeFromLeft (10);
        punchLabel.setBounds (t4.removeFromLeft (260)); t4.removeFromLeft (4);
        preRollBox.setBounds (t4.removeFromLeft (130)); t4.removeFromLeft (16);
        songLabel.setBounds (t4);

        r.removeFromTop (6);
        statusLabel.setBounds (r.removeFromBottom (24));
        ruler.setBounds (r.removeFromTop (24));
        auto nav = r.removeFromBottom (28);
        r.removeFromBottom (4);
        pageLeftBtn.setBounds (nav.removeFromLeft (36)); nav.removeFromLeft (2);
        pageRightBtn.setBounds (nav.removeFromLeft (36)); nav.removeFromLeft (8);
        zoomOutBtn.setBounds (nav.removeFromLeft (70)); nav.removeFromLeft (2);
        zoomInBtn.setBounds (nav.removeFromLeft (70)); nav.removeFromLeft (2);
        zoomAllBtn.setBounds (nav.removeFromLeft (100)); nav.removeFromLeft (8);
        followBtn.setBounds (nav.removeFromLeft (76)); nav.removeFromLeft (10);
        hScroll.setBounds (nav.reduced (0, 4));
        viewport.setBounds (r);
        layoutStrips();
    }

    bool keyPressed (const KeyPress& k) override
    {
        if (k == KeyPress::spaceKey)
        {
            if (engine.playing.load()) { engine.stop(); afterStop(); } else engine.play();
            return true;
        }
        if (k == KeyPress::leftKey)  { scrollBy (-0.25); return true; }
        if (k == KeyPress::rightKey) { scrollBy (0.25); return true; }
        if (k == KeyPress::homeKey)  { engine.toStart(); view.start = 0.0; return true; }
        if (k.getTextCharacter() == 'i' || k.getTextCharacter() == 'I') { setPunchIn(); return true; }
        if (k.getTextCharacter() == 'o' || k.getTextCharacter() == 'O') { setPunchOut(); return true; }
        return false;
    }

private:
    static constexpr int kStripH = 98;

    static String fmtTime (double sec)
    {
        const int m = (int) (sec / 60.0);
        return String::formatted ("%d:%04.1f", m, sec - m * 60.0);
    }

    void setPunchIn()
    {
        engine.punchIn = jmax<int64> (0, engine.position.load());
        if (engine.punchOut.load() <= engine.punchIn.load())
            engine.punchOut = engine.punchIn.load() + (int64) (5.0 * jmax (1.0, engine.sampleRate));
    }

    void setPunchOut()
    {
        engine.punchOut = jmax<int64> (engine.punchIn.load() + 1, engine.position.load());
    }

    void timerCallback() override
    {
        const double sr = engine.sampleRate > 0 ? engine.sampleRate : 44100.0;
        const int64 p = engine.position.load();
        const double sec = (double) p / sr;
        const double asec = std::abs (sec);
        const int m = (int) (asec / 60.0);
        const double s = asec - m * 60.0;
        timeLabel.setText (String (sec < 0 ? "-" : "") + String::formatted ("%02d:%04.1f", m, s), dontSendNotification);

        {
            const double srr = engine.sampleRate > 0 ? engine.sampleRate : 44100.0;
            punchLabel.setText ("In " + fmtTime ((double) engine.punchIn.load() / srr) + "   Out " + fmtTime ((double) engine.punchOut.load() / srr),
                                dontSendNotification);
            // Punch: nach Out noch 2 s weiterlaufen, dann automatisch stoppen und einfuegen
            if (engine.recording.load() && engine.punchOn.load()
                && p > engine.punchOut.load() + (int64) (2.0 * srr))
            {
                engine.stop();
                afterStop();
            }
        }

        const bool rec = engine.recording.load();
        if (recBtn.lit != rec) { recBtn.lit = rec; recBtn.repaint(); }
        const bool pl = engine.playing.load();
        if (playBtn.lit != pl) { playBtn.lit = pl; playBtn.repaint(); }

        // Ansicht folgt der Abspielposition
        const double visible = visibleSeconds();
        if (followBtn.getToggleState() && engine.playing.load()
            && (sec > view.start + visible * 0.97 || (sec >= 0 && sec < view.start)))
            view.start = jmax (0.0, sec - visible * 0.05);
        updateScrollBar();

        const bool animate = engine.playing.load() || p != lastPos || view.start != lastStart || view.pps != lastPps;
        lastPos = p; lastStart = view.start; lastPps = view.pps;

        for (auto* s2 : strips) s2->tick();
        masterMeter.update();
        {
            const bool act = engine.playing.load();
            if (act || metroWasActive) metroView.repaint();
            metroWasActive = act;
        }
        if (animate)
        {
            ruler.repaint();
            for (auto* s2 : strips) s2->repaintLane();
        }

        {
            const String sn = engine.songName.isNotEmpty() ? "Lied: " + engine.songName : String ("Lied: (ohne Namen - Lied > Speichern unter)");
            if (songLabel.getText() != sn) songLabel.setText (sn, dontSendNotification);
        }
        // Absturzschutz: Aufnahme-Merker schreiben, sonst alle 60 s automatisch sichern
        engine.updateRecoveryMarker();
        if (! engine.recording.load() && Time::getMillisecondCounter() - lastAutoSave > 60000u)
        {
            lastAutoSave = Time::getMillisecondCounter();
            engine.saveSetup();
        }

        if (++statusTick % 15 == 0)
        {
            String info;
            if (auto* dev = engine.deviceManager.getCurrentAudioDevice())
            {
                const int bs = dev->getCurrentBufferSizeSamples();
                const double sr = dev->getCurrentSampleRate();
                const double bufMs = 1000.0 * bs / sr;
                const double rtMs = 1000.0 * (dev->getInputLatencyInSamples() + dev->getOutputLatencyInSamples()) / sr;
                info = dev->getName() + " | " + String ((int) sr) + " Hz | Puffer " + String (bs) + " (" + String (bufMs, 1) + " ms)"
                       + " | Gesamt rein+raus ca. " + String (rtMs, 1) + " ms | CPU "
                       + String (roundToInt (engine.deviceManager.getCpuUsage() * 100.0)) + " %";
            }
            else info = "Kein Audio-Geraet - Audio-Einstellungen oeffnen";

            auto setupNow = engine.deviceManager.getAudioDeviceSetup();
            if (setupNow.inputDeviceName.isNotEmpty() && setupNow.outputDeviceName.isNotEmpty()
                && setupNow.inputDeviceName != setupNow.outputDeviceName)
                info = "ACHTUNG: Eingang (" + setupNow.inputDeviceName + ") und Ausgang (" + setupNow.outputDeviceName
                       + ") sind verschiedene Geraete - kostet viel CPU und Latenz. Bitte beides auf das Interface stellen.   " + info;

            if (engine.second.isEnabled())
            {
                info << "   |   2: " << engine.second.wantName << " ";
                if (engine.second.isRunning())
                    info << "+" << String (1000.0 * engine.second.getExtraDelay() / jmax (1.0, engine.sampleRate), 1) << " ms";
                else
                    info << "(" << (engine.second.lastError.isNotEmpty() ? engine.second.lastError : String ("startet...")) << ")";
            }
            if (engine.diskDrops.load() > 0)
                info = "ACHTUNG: Die Festplatte kam bei der letzten Aufnahme nicht mit, es fehlen Stuecke.   " + info;
            if (engine.takeRateMismatch())
                info = "ACHTUNG: Die Aufnahmen haben eine andere Samplerate als das Interface und klingen zu schnell oder zu langsam. Bitte die Samplerate umstellen.   " + info;

            watchInterfaces();
            statusLabel.setText (info + "   |   " + status, dontSendNotification);
        }
    }

    void changeListenerCallback (ChangeBroadcaster* src) override
    {
        if (src == &engine.knownPlugins) { engine.savePluginList(); return; }
        refreshDevices();
        // Nur Aenderungen im Audio-Fenster gelten als Wunsch-Interface (nicht ein automatischer Wechsel, z. B. Kabel ab)
        if (audioDialog != nullptr)
            if (auto st = engine.deviceManager.createStateXml())
            {
                engine.preferredAudio = std::make_unique<XmlElement> (*st);
                if (auto setup = engine.readSetup())
                {
                    if (auto* old = setup->getChildByName ("DEVICESETUP")) setup->removeChildElement (old, true);
                    setup->addChildElement (st.release());
                    setup->writeTo (Engine::getSetupFile());
                }
            }
    }

    void refreshDevices()
    {
        for (auto* s : strips) s->refreshInputs();
        auto outs = engine.getOutputNames();
        outBox.clear (dontSendNotification);
        clickOutBox.clear (dontSendNotification);
        clickOutBox.addItem ("Klick: wie Master", 1);
        for (int k = 0; k + 1 < outs.size(); k += 2)
        {
            outBox.addItem (outs[k] + " + " + outs[k + 1], k / 2 + 1);
            clickOutBox.addItem ("Klick: " + outs[k] + " + " + outs[k + 1], k / 2 + 2);
        }
        const int sel = engine.outCh.load() / 2 + 1;
        outBox.setSelectedId (outBox.indexOfItemId (sel) >= 0 ? sel : 1, dontSendNotification);
        if (outBox.getSelectedId() > 0) engine.outCh = (outBox.getSelectedId() - 1) * 2;

        const int co = engine.clickOutCh.load();
        const int cid = co < 0 ? 1 : co / 2 + 2;
        clickOutBox.setSelectedId (clickOutBox.indexOfItemId (cid) >= 0 ? cid : 1, dontSendNotification);
        if (clickOutBox.indexOfItemId (cid) < 0) engine.clickOutCh = -1;
    }

    void syncMetronomeUi()
    {
        metOnBtn.setToggleState (engine.metOn.load(), dontSendNotification);
        bpmSlider.setValue (engine.bpm.load(), dontSendNotification);
        barBox.setSelectedId (jlimit (2, 7, engine.beatsPerBar.load()) - 1, dontSendNotification);
        const int sd = engine.subdiv.load();
        subBox.setSelectedId (sd >= 4 ? 3 : (sd == 2 ? 2 : 1), dontSendNotification);
        soundBox.setSelectedId (jlimit (0, 4, engine.clickType.load()) + 1, dontSendNotification);
        countBox.setSelectedId (jlimit (0, 2, engine.countInBars.load()) + 1, dontSendNotification);
        styleBox.setSelectedId (1, dontSendNotification);
        clickVolSlider.setValue (engine.metVol.load(), dontSendNotification);
    }

    void tapTempo()
    {
        const double now = Time::getMillisecondCounterHiRes();
        if (! taps.isEmpty() && now - taps.getLast() > 2500.0) taps.clear();
        taps.add (now);
        while (taps.size() > 6) taps.remove (0);
        if (taps.size() >= 2)
        {
            const double avg = (taps.getLast() - taps.getFirst()) / (taps.size() - 1);
            const double b = jlimit (30.0, 300.0, 60000.0 / avg);
            bpmSlider.setValue (std::round (b), sendNotificationSync);
        }
    }

    void seekTo (int64 samples)
    {
        if (engine.recording.load()) return;      // waehrend der Aufnahme nicht springen
        engine.position = jmax<int64> (0, samples);
    }

    double laneWidthPx() const { return jmax (50.0, (double) ruler.getWidth() - kLaneX - 8.0); }
    double visibleSeconds() const { return laneWidthPx() / view.pps; }

    // Laenge aller Aufnahmen (s)
    double contentSeconds() const
    {
        const double sr = engine.sampleRate > 0 ? engine.sampleRate : 44100.0;
        const double binSec = (double) (1 << kPeakShift) / sr;
        double len = jmax (0.0, (double) engine.position.load() / sr);
        for (int i = 0; i < engine.activeTracks.load(); ++i)
            len = jmax (len, engine.tracks[i]->peakEnd.load() * binSec);
        if (engine.punchOn.load()) len = jmax (len, (double) engine.punchOut.load() / sr);
        return len;
    }

    void updateScrollBar()
    {
        const double vis = visibleSeconds();
        const double total = jmax (contentSeconds() + vis * 0.5, view.start + vis, 30.0);
        hScroll.setRangeLimits (0.0, total, dontSendNotification);
        hScroll.setCurrentRange (view.start, vis, dontSendNotification);
        hScroll.setSingleStepSize (vis * 0.1);
    }

    void scrollBarMoved (ScrollBar*, double newStart) override
    {
        view.start = jmax (0.0, newStart);
    }

    void scrollBy (double pages)
    {
        view.start = jmax (0.0, view.start + pages * visibleSeconds());
    }

    void zoomAt (double anchorSec, double factor)
    {
        const double before = (anchorSec - view.start) * view.pps;
        view.pps = jlimit (2.0, 400.0, view.pps * factor);
        view.start = jmax (0.0, anchorSec - before / view.pps);
    }

    void zoom (double factor)
    {
        // Anker: Abspiel-Linie, wenn sichtbar, sonst Mitte der Ansicht
        const double sr = engine.sampleRate > 0 ? engine.sampleRate : 44100.0;
        const double ph = (double) engine.position.load() / sr;
        const double vis = visibleSeconds();
        const double anchor = (ph >= view.start && ph <= view.start + vis) ? ph : view.start + vis * 0.5;
        zoomAt (anchor, factor);
    }

    void zoomAll()
    {
        const double len = jmax (10.0, contentSeconds() * 1.05);
        view.pps = jlimit (2.0, 400.0, laneWidthPx() / len);
        view.start = 0.0;
    }

    bool handleWheel (float x, const MouseEvent& e, const MouseWheelDetails& w)
    {
        // Cmd/Strg + Mausrad = Zoom an der Mausposition
        if (e.mods.isCommandDown() || e.mods.isCtrlDown())
        {
            const float d = w.deltaY != 0.0f ? w.deltaY : w.deltaX;
            if (d == 0.0f) return true;
            zoomAt (view.start + jmax (0.0f, x) / view.pps, d > 0 ? 1.25 : 0.8);
            return true;
        }
        // seitlich wischen oder Umschalt + Mausrad = nach links / rechts
        float dx = w.deltaX;
        if (e.mods.isShiftDown() && dx == 0.0f) dx = w.deltaY;
        if (dx == 0.0f) return false;   // normales Mausrad: Spuren hoch/runter
        view.start = jmax (0.0, view.start - dx * visibleSeconds() * 0.5);
        return true;
    }

    void setActive (int n)
    {
        n = jlimit (1, kMaxTracks, n);
        engine.activeTracks = n;
        tracksLabel.setText ("Spuren: " + String (n), dontSendNotification);
        layoutStrips();
    }

    void layoutStrips()
    {
        const int n = engine.activeTracks.load();
        content.setSize (jmax (900, viewport.getMaximumVisibleWidth()), n * kStripH + 4);
        for (int i = 0; i < strips.size(); ++i)
        {
            strips[i]->setVisible (i < n);
            strips[i]->setBounds (0, i * kStripH, content.getWidth(), kStripH);
        }
    }

    void startRecording()
    {
        auto err = engine.record();
        status = err.isNotEmpty() ? err : "Aufnahme laeuft -> " + engine.sessionDir.getFullPathName();
        if (err.isNotEmpty())
            AlertWindow::showMessageBoxAsync (MessageBoxIconType::InfoIcon, "Aufnahme", err);
    }

    void afterStop()
    {
        for (auto* s : strips) s->refreshAll();
        engine.saveSetup();
        status = "Gestoppt. Aufnahmen in: " + engine.sessionDir.getFullPathName();
    }

    //==============================================================================
    // Lieder / Vorlagen
    void askName (const String& title, const String& message, const String& def, std::function<void (String)> done)
    {
        auto* aw = new AlertWindow (title, message, MessageBoxIconType::NoIcon, this);
        aw->addTextEditor ("name", def, "Name:");
        aw->addButton ("OK", 1, KeyPress (KeyPress::returnKey));
        aw->addButton ("Abbrechen", 0, KeyPress (KeyPress::escapeKey));
        aw->enterModalState (true, ModalCallbackFunction::create ([aw, done] (int r)
        {
            if (r == 1 && done) done (aw->getTextEditorContents ("name").trim());
        }), true);
    }

    void prepareSwitch()
    {
        engine.stop();
        for (auto* s2 : strips) s2->closeEditorNow();
        if (engine.isSavedSong()) engine.writeSongFile();   // aktuelles Lied vorher sichern
    }

    void afterSwitch (const String& msg)
    {
        view.start = 0.0;
        syncMetronomeUi();
        punchBtn.setToggleState (engine.punchOn.load(), dontSendNotification);
        refreshDevices();
        setActive (engine.activeTracks.load());
        for (auto* s2 : strips) { s2->refreshAll(); s2->repaintLane(); }
        engine.saveSetup();
        status = msg;
        repaint();
    }

    void showError (const String& err)
    {
        AlertWindow::showMessageBoxAsync (MessageBoxIconType::WarningIcon, "DTM Hoster", err);
    }

    void showSongMenu()
    {
        if (engine.recording.load()) return;
        PopupMenu m, open;
        auto songs = Engine::listSongs();
        for (int i = 0; i < songs.size(); ++i)
            open.addItem (100 + i, songs[i].getFileName(), true, songs[i] == engine.sessionDir);
        if (songs.isEmpty()) open.addItem (99, "(noch keine Lieder gespeichert)", false);

        m.addItem (1, "Neues Lied...");
        m.addSubMenu ("Lied oeffnen", open);
        m.addSeparator();
        m.addItem (2, "Lied speichern", true);
        m.addItem (3, "Lied speichern unter...");
        m.addSeparator();
        m.addItem (4, "Lied-Ordner zeigen");

        m.showMenuAsync (PopupMenu::Options().withTargetComponent (&newSessionBtn),
            [safe = SafePointer<MainComponent> (this), songs] (int r)
            {
                if (safe == nullptr || r == 0) return;
                auto& self = *safe;
                if (r == 1)
                {
                    self.askName ("Neues Lied", "Name fuer das neue Lied (Spuren und Plugins bleiben, Aufnahmen werden leer):",
                                  "Lied " + Time::getCurrentTime().formatted ("%d.%m. %H-%M"),
                                  [safe] (String n)
                                  {
                                      if (safe == nullptr) return;
                                      safe->prepareSwitch();
                                      safe->engine.newSong (n);
                                      safe->afterSwitch ("Neues Lied: " + n);
                                  });
                }
                else if (r == 2 || r == 3)
                {
                    if (r == 2 && self.engine.isSavedSong())
                    {
                        self.engine.writeSongFile();
                        self.status = "Lied gespeichert: " + self.engine.songName;
                        return;
                    }
                    self.askName ("Lied speichern unter", "Name des Liedes:", self.engine.songName,
                                  [safe] (String n)
                                  {
                                      if (safe == nullptr) return;
                                      auto err = safe->engine.saveSongAs (n);
                                      if (err.isNotEmpty()) safe->showError (err);
                                      else { safe->engine.saveSetup(); safe->status = "Lied gespeichert: " + n; }
                                  });
                }
                else if (r == 4)
                {
                    Engine::getSongsDir().createDirectory();
                    Engine::getSongsDir().revealToUser();
                }
                else if (r >= 100 && r - 100 < songs.size())
                {
                    self.prepareSwitch();
                    auto err = self.engine.loadSong (songs[r - 100]);
                    if (err.isNotEmpty()) self.showError (err);
                    self.afterSwitch ("Lied geladen: " + self.engine.songName);
                }
            });
    }

    void showTemplateMenu()
    {
        if (engine.recording.load()) return;
        auto tpl = Engine::listTemplates();
        PopupMenu m, apply, newFrom, del;
        for (int i = 0; i < tpl.size(); ++i)
        {
            const String n = tpl[i].getFileNameWithoutExtension();
            apply.addItem (100 + i, n);
            newFrom.addItem (300 + i, n);
            del.addItem (500 + i, n);
        }
        if (tpl.isEmpty()) { apply.addItem (99, "(noch keine Vorlagen)", false); newFrom.addItem (98, "(noch keine Vorlagen)", false); }

        m.addItem (1, "Aktuelle Spuren als Vorlage speichern...");
        m.addSeparator();
        m.addSubMenu ("Neues Lied aus Vorlage", newFrom);
        m.addSubMenu ("Vorlage auf dieses Lied anwenden (Aufnahmen bleiben)", apply);
        m.addSeparator();
        m.addSubMenu ("Vorlage loeschen", del, ! tpl.isEmpty());
        m.addItem (2, "Vorlagen-Ordner zeigen");

        m.showMenuAsync (PopupMenu::Options().withTargetComponent (&saveBtn),
            [safe = SafePointer<MainComponent> (this), tpl] (int r)
            {
                if (safe == nullptr || r == 0) return;
                auto& self = *safe;
                if (r == 1)
                {
                    self.askName ("Vorlage speichern",
                                  "Gespeichert werden Spurnamen, Eingaenge, Plugins mit Einstellungen, Lautstaerke, Pan und Metronom - keine Aufnahmen.",
                                  "Band-Setup", [safe] (String n)
                                  {
                                      if (safe == nullptr) return;
                                      auto err = safe->engine.saveTemplate (n);
                                      if (err.isNotEmpty()) safe->showError (err); else safe->status = "Vorlage gespeichert: " + n;
                                  });
                }
                else if (r == 2)
                {
                    Engine::getTemplatesDir().createDirectory();
                    Engine::getTemplatesDir().revealToUser();
                }
                else if (r >= 300 && r < 500 && r - 300 < tpl.size())
                {
                    const File f = tpl[r - 300];
                    self.askName ("Neues Lied aus Vorlage", "Name fuer das neue Lied:",
                                  "Lied " + Time::getCurrentTime().formatted ("%d.%m. %H-%M"),
                                  [safe, f] (String n)
                                  {
                                      if (safe == nullptr) return;
                                      safe->prepareSwitch();
                                      safe->engine.newSong (n);
                                      auto err = safe->engine.applyTemplate (f, false);
                                      if (err.isNotEmpty()) safe->showError (err);
                                      safe->engine.writeSongFile();
                                      safe->afterSwitch ("Neues Lied \"" + n + "\" aus Vorlage " + f.getFileNameWithoutExtension());
                                  });
                }
                else if (r >= 100 && r < 300 && r - 100 < tpl.size())
                {
                    self.prepareSwitch();
                    auto err = self.engine.applyTemplate (tpl[r - 100], true);
                    if (err.isNotEmpty()) self.showError (err);
                    self.afterSwitch ("Vorlage angewendet: " + tpl[r - 100].getFileNameWithoutExtension());
                }
                else if (r >= 500 && r - 500 < tpl.size())
                {
                    const File f = tpl[r - 500];
                    auto opts = MessageBoxOptions::makeOptionsOkCancel (MessageBoxIconType::QuestionIcon, "Vorlage loeschen",
                        "Vorlage \"" + f.getFileNameWithoutExtension() + "\" in den Papierkorb legen?", "Loeschen", "Abbrechen");
                    AlertWindow::showAsync (opts, [safe, f] (int res)
                    {
                        if (safe == nullptr || res != 1) return;
                        f.moveToTrash();
                        safe->status = "Vorlage geloescht: " + f.getFileNameWithoutExtension();
                    });
                }
            });
    }

    // Auswahl fuer das zweite Interface wurde geaendert
    void secondChanged()
    {
        secondDelay = 3000;
        secondNext = Time::getMillisecondCounter() + secondDelay;
        refreshDevices();
        if (auto setup = engine.readSetup())      // sofort sichern
        {
            setup->setAttribute ("if2Type", engine.second.wantType);
            setup->setAttribute ("if2Name", engine.second.wantName);
            setup->setAttribute ("if2Buffer", engine.second.wantBuffer);
            setup->setAttribute ("if2Out", engine.second.wantOutput);
            setup->writeTo (Engine::getSetupFile());
        }
    }

    // Interfaces ueberwachen: abgezogene Geraete wieder verbinden, mit wachsender Pause,
    // weil das Oeffnen eines ASIO-Treibers die Oberflaeche kurz anhaelt
    void watchInterfaces()
    {
        const auto now = Time::getMillisecondCounter();
        const bool dead = engine.mainLooksDead();
        if (audioDialog != nullptr || engine.playing.load() || engine.recording.load()) return;

        if (engine.preferredMissing() || (dead && engine.preferredAudio != nullptr))
        {
            if (now >= mainNext)
            {
                if (engine.tryReopenPreferred())
                {
                    status = "Interface wieder verbunden: " + engine.deviceManager.getAudioDeviceSetup().outputDeviceName;
                    mainDelay = 3000;
                    secondNext = 0;
                }
                else mainDelay = jmin (60000u, mainDelay * 2);
                mainNext = Time::getMillisecondCounter() + mainDelay;
            }
            return;
        }
        mainDelay = 3000;

        const bool rateOff = engine.second.isRunning() && std::abs (engine.second.getRate() - engine.sampleRate) > 1.0
                             && std::abs (secondRateTried - engine.sampleRate) > 1.0;
        if (engine.secondNeedsReopen() || rateOff)
        {
            if (now >= secondNext)
            {
                if (rateOff) secondRateTried = engine.sampleRate;
                if (engine.openSecond().isEmpty() && engine.second.isOpen())
                {
                    status = "Zweites Interface verbunden: " + engine.second.wantName;
                    refreshDevices();
                    // laeuft es wirklich, wird die Pause unten zurueckgesetzt
                }
                secondDelay = jmin (60000u, secondDelay * 2);
                secondNext = Time::getMillisecondCounter() + secondDelay;
            }
        }
        else if (engine.second.isRunning()) secondDelay = 3000;
    }

    void showAudioSettings()
    {
        if (audioDialog != nullptr) { audioDialog->toFront (true); return; }
        auto* sel = new AudioDeviceSelectorComponent (engine.deviceManager, 0, 32, 0, 32, true, false, false, false);
        auto* tabs = new TabbedComponent (TabbedButtonBar::TabsAtTop);
        tabs->setTabBarDepth (34);
        tabs->addTab ("1: Haupt-Interface", theme().panel, sel, true);
        tabs->addTab ("2: Zweites Interface", theme().panel, new SecondPanel (engine, [this] { secondChanged(); }), true);
        tabs->setSize (600, 560);
        DialogWindow::LaunchOptions o;
        o.content.setOwned (tabs);
        o.dialogTitle = "Audio-Einstellungen (Interface, Samplerate, Puffer)";
        o.componentToCentreAround = this;
        o.dialogBackgroundColour = theme().panel;
        o.useNativeTitleBar = true;
        o.resizable = false;
        audioDialog = o.launchAsync();
    }

    void showPluginList()
    {
        auto* pl = new PluginListComponent (engine.formatManager, engine.knownPlugins,
                                            Engine::getDeadMansFile(), nullptr);
        pl->setSize (760, 520);
        DialogWindow::LaunchOptions o;
        o.content.setOwned (pl);
        o.dialogTitle = "Plugins (Optionen unten links: nach VST3/AU suchen)";
        o.componentToCentreAround = this;
        o.dialogBackgroundColour = Colour (0xff202020);
        o.useNativeTitleBar = true;
        o.resizable = true;
        o.launchAsync();
    }

    void showExport()
    {
        engine.stop();
        bool anySolo = false;
        for (int i = 0; i < engine.activeTracks.load(); ++i)
            if (engine.tracks[i]->solo.load()) anySolo = true;

        Array<ExportItem> items;
        for (int i = 0; i < engine.activeTracks.load(); ++i)
        {
            auto& t = *engine.tracks[i];
            if (! t.hasTake.load()) continue;
            ExportItem it;
            it.name = String::formatted ("%02d_", i + 1) + t.name;
            it.file = t.takeFile;
            it.start = t.takeStart;
            it.gain = t.gain.load();
            it.pan = t.pan.load();
            it.mute = t.mute.load() || (anySolo && ! t.solo.load());
            items.add (it);
        }
        if (items.isEmpty())
        {
            AlertWindow::showMessageBoxAsync (MessageBoxIconType::InfoIcon, "Export", "Noch keine Aufnahme vorhanden.");
            return;
        }

        auto* aw = new AlertWindow ("Export", "Jede Spur wird als Mono- und als Stereo-Datei exportiert, dazu ein Mixdown.",
                                    MessageBoxIconType::NoIcon, this);
        aw->addComboBox ("fmt", { "WAV (24 Bit)", "MP3 (320 kbps)", "WAV + MP3" });
        aw->getComboBoxComponent ("fmt")->setSelectedItemIndex (0);
        aw->addButton ("Export starten", 1, KeyPress (KeyPress::returnKey));
        aw->addButton ("Abbrechen", 0, KeyPress (KeyPress::escapeKey));
        auto* self = this;
        aw->enterModalState (true, ModalCallbackFunction::create ([self, aw, items] (int r)
        {
            if (r != 1) return;
            const int f = aw->getComboBoxComponent ("fmt")->getSelectedItemIndex();
            const bool wav = (f == 0 || f == 2), mp3 = (f == 1 || f == 2);
            File lame;
            if (mp3)
            {
                lame = findLame();
                if (lame == File())
                {
                    AlertWindow::showMessageBoxAsync (MessageBoxIconType::WarningIcon, "MP3",
                        "Fuer MP3 wird das Programm 'lame' gebraucht.\nMac: im Terminal  brew install lame\n"
                        "Windows: lame.exe neben DTM Hoster legen.\nWAV-Export geht auch ohne.");
                    return;
                }
            }
            auto dir = self->engine.sessionDir.getChildFile ("Export_" + Time::getCurrentTime().formatted ("%H-%M-%S"));
            auto* job = new ExportJob (items, dir, wav, mp3, lame);
            job->onDone = [safe = SafePointer<MainComponent> (self)] (ExportJob& j)
            {
                if (safe == nullptr) return;
                if (j.error.isNotEmpty()) safe->status = "Export: " + j.error;
                else
                {
                    safe->status = "Export fertig: " + j.outputDir().getFullPathName();
                    j.outputDir().revealToUser();
                }
            };
            job->launchThread();
        }), true);
    }

    Engine engine;
    View view;
    Ruler ruler;
    MetroView metroView;
    OwnedArray<TrackStrip> strips;
    Component content;
    Viewport viewport;

    TooltipWindow tooltips { this, 600 };
    IconButton toStartBtn { IconButton::toStart }, backBtn { IconButton::back }, playBtn { IconButton::play },
               stopBtn { IconButton::stop }, recBtn { IconButton::rec }, fwdBtn { IconButton::fwd };
    ComboBox themeBox;
    Component::SafePointer<DialogWindow> audioDialog;
    bool metroWasActive = false;
    Component::SafePointer<DialogWindow> themeWindow;
    ToggleButton ecoBtn;
    Label songLabel;
    String recoveryMessage;
    uint32 lastAutoSave = 0;
    TextButton audioBtn, midiBtn, pluginsBtn, lessBtn, moreBtn, zoomOutBtn, zoomInBtn, newSessionBtn, exportBtn, saveBtn;
    TextButton pageLeftBtn, pageRightBtn, zoomAllBtn, followBtn;
    ScrollBar hScroll { false };
    TextButton metOnBtn, tapBtn, punchBtn, setInBtn, setOutBtn;
    ComboBox preRollBox;
    Label punchLabel;
    ComboBox outBox, barBox, subBox, soundBox, countBox, styleBox, clickOutBox;
    Slider bpmSlider, clickVolSlider;
    Label outLabel, tracksLabel, masterLabel, timeLabel, statusLabel, clickVolLabel;
    Slider masterSlider;
    LevelMeter masterMeter;
    Array<double> taps;
    String status;
    int statusTick = 0;
    uint32 mainDelay = 3000, mainNext = 0, secondDelay = 3000, secondNext = 0;
    double secondRateTried = 0.0;
    int64 lastPos = 0;
    double lastStart = 0.0, lastPps = 0.0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MainComponent)
};

//==============================================================================
class DTMHosterApp : public JUCEApplication
{
public:
    const String getApplicationName() override    { return "DTM Hoster"; }
    const String getApplicationVersion() override { return "0.11.0"; }
    bool moreThanOneInstanceAllowed() override    { return false; }

    void initialise (const String&) override
    {
        setTheme (0);
        LookAndFeel::setDefaultLookAndFeel (&dtmLaf());
        window = std::make_unique<MainWindow> (getApplicationName());
    }
    void shutdown() override { window.reset(); LookAndFeel::setDefaultLookAndFeel (nullptr); }
    void systemRequestedQuit() override { quit(); }

    class MainWindow : public DocumentWindow
    {
    public:
        explicit MainWindow (const String& name)
            : DocumentWindow (name, Colour (0xff161616), DocumentWindow::allButtons)
        {
            setUsingNativeTitleBar (true);
            setContentOwned (new MainComponent(), true);
            setResizable (true, true);
            setResizeLimits (1000, 480, 3000, 2000);
            centreWithSize (getWidth(), getHeight());
            setVisible (true);
        }
        void closeButtonPressed() override { JUCEApplication::getInstance()->systemRequestedQuit(); }
    };

private:
    std::unique_ptr<MainWindow> window;
};

START_JUCE_APPLICATION (DTMHosterApp)
