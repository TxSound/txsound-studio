#include "BasicEditor.h"
#include "ui/TXLookAndFeel.h"
#include "ui/Text.h"
#include "Spectrum.h"
#include "engine/Sidechain.h"
#include "engine/Routing.h"

using tx::T;

namespace txs
{
namespace
{
/** Las listas caben enteras en los controles estrechos. */
struct BasicLook : public TXLookAndFeel
{
    void positionComboBoxText (juce::ComboBox& box, juce::Label& label) override
    {
        const bool narrow = box.getWidth() < 110;
        label.setBounds (narrow ? 5 : 8, 1, box.getWidth() - (narrow ? 27 : 34), box.getHeight() - 2);
        label.setFont (juce::FontOptions (narrow ? 12.0f : 14.0f));
        label.setBorderSize ({ 0, 2, 0, 0 });
    }
};

TXLookAndFeel& look()       { static BasicLook l; return l; }
/** Alarga la curva. Path::isEmpty() no vale para saber si ha empezado: con un solo punto dice que si esta vacia. */
void extend (juce::Path& path, juce::Point<float> to)
{
    if (juce::Path::Iterator (path).next()) path.lineTo (to);
    else                                    path.startNewSubPath (to);
}

juce::String utf (const char* s)    { return juce::String::fromUTF8 (s); }

const juce::Colour bandColours[] { juce::Colour (0xffe5533d), juce::Colour (0xfff29a3c), juce::Colour (0xffe8c93c), juce::Colour (0xff52c48a),
                                   juce::Colour (0xff3cc8e6), juce::Colour (0xff6f8bf0), juce::Colour (0xffb678e0) };

/** Un gesto sobre un control: un paso de deshacer, y la automatizacion sabe que se esta tocando. */
struct Gesture
{
    void begin (te::AutomatableParameter& p)
    {
        if (! held.contains (&p)) { held.add (&p); p.parameterChangeGestureBegin(); }
    }

    void end()
    {
        for (auto& p : held) p->parameterChangeGestureEnd();
        held.clear();
    }

    ~Gesture()      { end(); }
    juce::Array<te::AutomatableParameter::Ptr> held;
};

//==============================================================================
/** Un control: nombre, mando (o lista) y valor. */
struct Cell : public juce::Component
{
    Cell (BasicPlugin& p, int i) : plugin (p), index (i), def (p.info().params[(size_t) i])
    {
        name.setText (utf (def.name), juce::dontSendNotification);
        name.setJustificationType (juce::Justification::centred);
        name.setFont (juce::FontOptions (12.0f));
        name.setColour (juce::Label::textColourId, txui::dim);
        name.setInterceptsMouseClicks (false, false);
        name.setMinimumHorizontalScale (0.75f);
        addAndMakeVisible (name);

        if (def.choices != nullptr)
        {
            box.addItemList (juce::StringArray::fromTokens (utf (def.choices), "|", {}), 1);
            box.setWantsKeyboardFocus (false);
            box.onChange = [this]
            {
                plugin.edit.getUndoManager().beginNewTransaction (utf (def.name));
                plugin.param (index).setParameter ((float) (box.getSelectedId() - 1), juce::sendNotification);
            };
            addAndMakeVisible (box);
        }
        else
        {
            const auto r = BasicPlugin::range (def);
            juce::NormalisableRange<double> d (r.start, r.end, 0.0, r.skew);
            knob.setNormalisableRange (d);
            knob.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
            knob.setTextBoxStyle (juce::Slider::TextBoxBelow, false, 78, 18);
            knob.setColour (juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
            knob.setColour (juce::Slider::textBoxTextColourId, txui::text);
            knob.setDoubleClickReturnValue (true, def.def);
            knob.textFromValueFunction = [this] (double v) { return BasicPlugin::text (def, (float) v); };
            knob.valueFromTextFunction = [this] (const juce::String& s) { return (double) plugin.param (index).stringToValue (s); };
            knob.onDragStart = [this] { plugin.edit.getUndoManager().beginNewTransaction (utf (def.name)); gesture.begin (plugin.param (index)); };
            knob.onDragEnd = [this] { gesture.end(); };
            knob.onValueChange = [this] { plugin.param (index).setParameter ((float) knob.getValue(), juce::sendNotification); };
            addAndMakeVisible (knob);
        }

        refresh();
    }

    void refresh()
    {
        const float v = plugin.get (index);

        if (def.choices != nullptr)      box.setSelectedId (juce::roundToInt (v) + 1, juce::dontSendNotification);
        else if (! knob.isMouseButtonDown()) { knob.setValue (v, juce::dontSendNotification); knob.updateText(); }
    }

    void resized() override
    {
        auto r = getLocalBounds();
        name.setBounds (r.removeFromTop (16));
        if (def.choices != nullptr) box.setBounds (r.withSizeKeepingCentre (juce::jmin (r.getWidth() - 4, 130), 24));
        else                        knob.setBounds (r);
    }

    BasicPlugin& plugin;
    const int index;
    const BasicPlugin::Param& def;
    juce::Label name;
    juce::Slider knob;
    juce::ComboBox box;
    Gesture gesture;
};

//==============================================================================
/** La grafica: que esta haciendo el plugin. */
struct Display : public juce::Component
{
    explicit Display (BasicPlugin& p) : plugin (p) {}

    virtual void tick()     { repaint(); }

    void paint (juce::Graphics& g) override
    {
        const auto r = getLocalBounds().toFloat();
        txui::drawWell (g, r, 8.0f);
        juce::Path clip;
        clip.addRoundedRectangle (r.reduced (1.0f), 7.0f);
        g.reduceClipRegion (clip);
        draw (g, r.reduced (1.0f));
    }

    virtual void draw (juce::Graphics&, juce::Rectangle<float>) = 0;

    static float xOf (double f, juce::Rectangle<float> r)       { return spectrumX (f, r); }
    static double fOf (float x, juce::Rectangle<float> r)       { return spectrumF (x, r); }

    static void frequencyGrid (juce::Graphics& g, juce::Rectangle<float> r)
    {
        g.setFont (juce::FontOptions (11.0f));

        for (auto [f, s] : { std::pair (50.0, "50"), { 100.0, "100" }, { 200.0, "200" }, { 500.0, "500" }, { 1000.0, "1k" }, { 2000.0, "2k" }, { 5000.0, "5k" }, { 10000.0, "10k" } })
        {
            const float x = xOf (f, r);
            g.setColour (juce::Colours::white.withAlpha (0.06f));
            g.drawVerticalLine ((int) x, r.getY(), r.getBottom());
            g.setColour (txui::dim.withAlpha (0.7f));
            g.drawText (s, juce::Rectangle<float> (x - 20, r.getBottom() - 15, 40, 13), juce::Justification::centred, false);
        }
    }

    static void note (juce::Graphics& g, const juce::String& s, juce::Rectangle<float> r, juce::Justification j = juce::Justification::topLeft)
    {
        g.setFont (juce::FontOptions (11.5f));
        g.setColour (txui::dim);
        g.drawText (s, r.reduced (10, 7), j, false);
    }

    BasicPlugin& plugin;
};

//==============================================================================
const juce::Colour otherColour (0xfff06fb4);

/** Con el espectro de lo que sale y, encima, el de otra pista: la llave o una elegida para comparar. */
struct SpectrumDisplay : public Display
{
    explicit SpectrumDisplay (BasicPlugin& p) : Display (p), listener (p.edit) {}

    void tick() override
    {
        own.tick (plugin.after);
        auto key = Sidechain::source (plugin);
        auto t = key != nullptr ? key : listener.track();
        name = t == nullptr ? juce::String() : key != nullptr ? T ("Llave: ") + t->getName() : t->getName();

        if (t != nullptr)   { other.tick (key != nullptr ? plugin.keyed : listener.scope); clash.tick (own, other, plugin.rate()); }
        else                clash.clear();

        repaint();
    }

    void drawSpectra (juce::Graphics& g, juce::Rectangle<float> r)
    {
        const double rate = plugin.rate();
        g.setGradientFill (juce::ColourGradient (txui::dim.withAlpha (0.42f), 0, r.getY(), txui::dim.withAlpha (0.10f), 0, r.getBottom(), false));
        g.fillPath (own.path (r, rate));

        if (name.isEmpty())
            return;

        clash.draw (g, r, own, other, rate);
        const auto p = other.path (r, rate);
        g.setColour (otherColour.withAlpha (0.12f));
        g.fillPath (p);
        g.setColour (otherColour.withAlpha (0.9f));
        g.strokePath (p, juce::PathStrokeType (1.4f));
    }

    /** Que es cada color y donde se tapan. */
    void drawLegend (juce::Graphics& g, juce::Rectangle<float> r)
    {
        if (name.isEmpty())
            return;

        auto box = r.reduced (38.0f, 6.0f).removeFromTop (48.0f).removeFromRight (250.0f);
        const auto line = [&] (juce::Colour c, const juce::String& s)
        {
            auto row = box.removeFromTop (15.0f);
            g.setColour (c);
            g.fillRoundedRectangle (row.removeFromRight (10.0f).withSizeKeepingCentre (10.0f, 8.0f), 2.0f);
            g.setColour (txui::text.withAlpha (0.85f));
            g.setFont (juce::FontOptions (11.5f));
            g.drawText (s, row.withTrimmedRight (5.0f), juce::Justification::centredRight, true);
        };

        auto mine = plugin.getOwnerTrack();
        line (txui::dim, mine != nullptr ? mine->getName() : T ("Esta pista"));
        line (otherColour, name);
        if (const float f = clash.worst(); f > 0.0f)
            line (juce::Colour (0xffff4a3d), T ("Se tapan más hacia ") + (f < 1000.0f ? juce::String (juce::roundToInt (f / 10.0f) * 10) + " Hz" : juce::String (f / 1000.0f, 1).replaceCharacter ('.', ',') + " kHz"));
    }

    SpectrumTrace own, other;
    ClashFinder clash;
    TrackListener listener;
    juce::String name;                          // el de la otra pista (vacio: no hay)
};

//==============================================================================
/** Puntos que se arrastran sobre una curva de frecuencia: el ecualizador y el dinamico. */
struct CurveDisplay : public SpectrumDisplay
{
    static constexpr float range = 20.0f;
    struct Node { int freq, gain, q; const char* letter; juce::Colour colour; };        // indices de sus controles (-1: no tiene)

    CurveDisplay (BasicPlugin& p, std::vector<Node> n) : SpectrumDisplay (p), nodes (std::move (n))
    {
        setMouseCursor (juce::MouseCursor::CrosshairCursor);
    }

    virtual int filters (basics::Eq::Filters&) = 0;             // lo que esta haciendo ahora
    virtual bool active (int node) const = 0;
    virtual juce::Rectangle<float> area() const                 { return getLocalBounds().toFloat().reduced (1.0f); }
    virtual void behind (juce::Graphics&, juce::Rectangle<float>) {}
    virtual juce::String extra (int) const                      { return {}; }

    float yOf (double db, juce::Rectangle<float> r) const       { return r.getCentreY() - (float) db / range * (r.getHeight() * 0.5f - 6.0f); }

    juce::Point<float> position (int n) const
    {
        const auto r = area();
        const auto& d = nodes[(size_t) n];
        return { juce::jlimit (r.getX() + 7.0f, r.getRight() - 7.0f, xOf (plugin.get (d.freq), r)), yOf (d.gain >= 0 ? plugin.get (d.gain) : 0.0, r) };
    }

    int nodeAt (juce::Point<float> p) const
    {
        int best = -1;
        float nearest = 16.0f;

        for (int i = 0; i < (int) nodes.size(); ++i)
            if (const float d = position (i).getDistanceFrom (p); d < nearest) { nearest = d; best = i; }

        return best;
    }

    juce::Path curveOf (const basics::Eq::Filters& f, int used, juce::Rectangle<float> r) const
    {
        juce::Path curve;
        const double rate = plugin.rate();

        for (float x = r.getX(); x <= r.getRight(); x += 1.5f)
        {
            const double hz = juce::jmin (fOf (x, r), 0.499 * rate);
            double m = 1.0;
            for (int i = 0; i < used; ++i) m *= f[(size_t) i].magnitude (hz, rate);
            extend (curve, { x, juce::jlimit (r.getY() - 5.0f, r.getBottom() + 5.0f, yOf (20.0 * std::log10 (juce::jmax (1.0e-6, m)), r)) });
        }

        return curve;
    }

    juce::Path filled (juce::Path curve, juce::Rectangle<float> r) const
    {
        curve.lineTo (r.getRight(), yOf (0, r));
        curve.lineTo (r.getX(), yOf (0, r));
        curve.closeSubPath();
        return curve;
    }

    void draw (juce::Graphics& g, juce::Rectangle<float>) override
    {
        const auto r = area();

        for (int db = -18; db <= 18; db += 6)
        {
            const float y = yOf (db, r);
            g.setColour (juce::Colours::white.withAlpha (db == 0 ? 0.16f : 0.05f));
            g.drawHorizontalLine ((int) y, r.getX(), r.getRight());
            g.setColour (txui::dim.withAlpha (0.7f));
            g.setFont (juce::FontOptions (11.0f));
            if (db % 12 == 0) g.drawText ((db > 0 ? "+" : "") + juce::String (db), juce::Rectangle<float> (r.getRight() - 32, y - 7, 28, 14), juce::Justification::centredRight, false);
        }

        frequencyGrid (g, r);
        drawSpectra (g, r);
        behind (g, r);

        basics::Eq::Filters f;
        const int used = filters (f);
        const auto curve = curveOf (f, used, r);
        g.setColour (txui::accent.withAlpha (0.13f));
        g.fillPath (filled (curve, r));
        g.setColour (txui::accent.withAlpha (0.25f));
        g.strokePath (curve, juce::PathStrokeType (5.0f));
        g.setColour (txui::accent.brighter (0.2f));
        g.strokePath (curve, juce::PathStrokeType (2.0f));

        for (int i = 0; i < (int) nodes.size(); ++i)
        {
            const float size = i == over || i == held ? 21.0f : 17.0f;
            const auto dot = juce::Rectangle<float> (size, size).withCentre (position (i));
            g.setColour (juce::Colour (0xff0b0d10));
            g.fillEllipse (dot.expanded (1.5f));
            g.setColour (nodes[(size_t) i].colour.withAlpha (active (i) ? 1.0f : 0.45f));
            g.fillEllipse (dot);
            g.setColour (juce::Colour (0xff0b0d10));
            g.setFont (juce::FontOptions (11.5f, juce::Font::bold));
            g.drawText (nodes[(size_t) i].letter, dot, juce::Justification::centred, false);
        }

        drawLegend (g, r);

        if (const int n = held >= 0 ? held : over; n >= 0)
        {
            const auto& d = nodes[(size_t) n];
            const auto& params = plugin.info().params;
            juce::String t = utf (params[(size_t) d.freq].name) + "   " + BasicPlugin::text (params[(size_t) d.freq], plugin.get (d.freq));
            if (d.gain >= 0) t << "   " << BasicPlugin::text (params[(size_t) d.gain], plugin.get (d.gain));
            if (d.q >= 0)    t << "   Q " << BasicPlugin::text (params[(size_t) d.q], plugin.get (d.q));
            note (g, t + extra (n), r);
        }
    }

    void mouseMove (const juce::MouseEvent& e) override     { over = nodeAt (e.position); repaint(); }
    void mouseExit (const juce::MouseEvent&) override       { over = -1; repaint(); }

    void mouseDown (const juce::MouseEvent& e) override
    {
        held = nodeAt (e.position);
        if (held < 0) return;
        const auto& d = nodes[(size_t) held];
        plugin.edit.getUndoManager().beginNewTransaction (plugin.getName());
        gesture.begin (plugin.param (d.freq));
        if (d.gain >= 0) gesture.begin (plugin.param (d.gain));
        grab = position (held) - e.position;
    }

    void mouseDrag (const juce::MouseEvent& e) override
    {
        if (held < 0) return;
        const auto r = area();
        const auto p = e.position + grab;
        const auto& d = nodes[(size_t) held];
        const auto& f = plugin.info().params[(size_t) d.freq];
        plugin.param (d.freq).setParameter (juce::jlimit (f.min, f.max, (float) fOf (p.x, r)), juce::sendNotification);

        if (d.gain >= 0 && ! e.mods.isShiftDown())
        {
            float db = juce::jlimit (-18.0f, 18.0f, (r.getCentreY() - p.y) / (r.getHeight() * 0.5f - 6.0f) * range);
            plugin.param (d.gain).setParameter (std::abs (db) < 0.25f ? 0.0f : db, juce::sendNotification);
        }

        repaint();
    }

    void mouseUp (const juce::MouseEvent&) override         { gesture.end(); held = -1; repaint(); }

    void mouseDoubleClick (const juce::MouseEvent& e) override
    {
        if (const int n = nodeAt (e.position); n >= 0)
        {
            const auto& d = nodes[(size_t) n];
            const int i = d.gain >= 0 ? d.gain : d.freq;
            plugin.edit.getUndoManager().beginNewTransaction (plugin.getName());
            plugin.param (i).setParameter (plugin.info().params[(size_t) i].def, juce::sendNotification);
        }
    }

    void mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& w) override
    {
        if (const int n = nodeAt (e.position); n >= 0 && nodes[(size_t) n].q >= 0)
        {
            const int i = nodes[(size_t) n].q;
            const auto& q = plugin.info().params[(size_t) i];
            plugin.param (i).setParameter (juce::jlimit (q.min, q.max, plugin.get (i) * std::exp2 (w.deltaY * 1.5f)), juce::sendNotification);
            repaint();
        }
    }

    const std::vector<Node> nodes;
    int over = -1, held = -1;
    juce::Point<float> grab;
    Gesture gesture;
};

struct EqDisplay : public CurveDisplay
{
    explicit EqDisplay (BasicPlugin& p)
        : CurveDisplay (p, { { 0, -1, -1, "C", bandColours[0] }, { 2, 3, -1, "G", bandColours[1] }, { 4, 5, 6, "1", bandColours[2] }, { 7, 8, 9, "2", bandColours[3] },
                             { 10, 11, 12, "3", bandColours[4] }, { 13, 14, -1, "A", bandColours[5] }, { 15, -1, -1, "C", bandColours[6] } }),
          eq (dynamic_cast<BasicEq&> (p)) {}

    int filters (basics::Eq::Filters& f) override       { return basics::Eq::design (eq.settings(), plugin.rate(), f); }

    bool active (int i) const override
    {
        const auto& d = nodes[(size_t) i];
        return d.gain >= 0 ? std::abs (plugin.get (d.gain)) > 0.05f : i == 0 ? plugin.get (0) > 20.5f : plugin.get (15) < 19900.0f;
    }

    BasicEq& eq;
};

/** Hasta donde puede llegar cada banda (en su color) y lo que hace ahora (la curva). A la derecha, lo que mide cada una. */
struct DynamicEqDisplay : public CurveDisplay
{
    static constexpr float side = 128.0f;

    explicit DynamicEqDisplay (BasicPlugin& p)
        : CurveDisplay (p, { { 0, 3, 1, "1", bandColours[2] }, { 4, 7, 5, "2", bandColours[3] }, { 8, 11, 9, "3", bandColours[4] } }) {}

    juce::Rectangle<float> area() const override        { return CurveDisplay::area().withTrimmedRight (side); }
    bool active (int i) const override                  { return std::abs (plugin.get (nodes[(size_t) i].gain)) > 0.05f; }
    juce::String extra (int i) const override           { return T ("   ahora ") + BasicPlugin::text (plugin.info().params[3], plugin.bandGain[(size_t) i]); }

    int filters (basics::Eq::Filters& f) override
    {
        for (int i = 0; i < 3; ++i) f[(size_t) i] = one (i, plugin.bandGain[(size_t) i]);
        return 3;
    }

    basics::Coeffs one (int i, float db) const          { return basics::Coeffs::bell (plugin.get (nodes[(size_t) i].freq), db, plugin.get (nodes[(size_t) i].q), plugin.rate()); }

    void behind (juce::Graphics& g, juce::Rectangle<float> r) override
    {
        for (int i = 0; i < 3; ++i)
            if (active (i))
            {
                basics::Eq::Filters f;
                f[0] = one (i, plugin.get (nodes[(size_t) i].gain));
                const auto p = curveOf (f, 1, r);
                g.setColour (nodes[(size_t) i].colour.withAlpha (0.14f));
                g.fillPath (filled (p, r));
                g.setColour (nodes[(size_t) i].colour.withAlpha (0.55f));
                g.strokePath (p, juce::PathStrokeType (1.0f));
            }
    }

    void draw (juce::Graphics& g, juce::Rectangle<float> r) override
    {
        CurveDisplay::draw (g, r);
        auto s = r.removeFromRight (side);
        g.setColour (juce::Colours::white.withAlpha (0.08f));
        g.drawVerticalLine ((int) s.getX(), r.getY(), r.getBottom());
        s = s.reduced (10.0f, 8.0f);
        g.setColour (txui::dim);
        g.setFont (juce::FontOptions (11.0f));
        g.drawText (T ("Nivel y umbral"), s.removeFromTop (16.0f), juce::Justification::centred, false);
        auto foot = s.removeFromBottom (30.0f);

        for (int i = 0; i < 3; ++i)
        {
            auto c = juce::Rectangle<float> (s.getX() + s.getWidth() * (float) i / 3.0f, s.getY(), s.getWidth() / 3.0f, s.getHeight()).withSizeKeepingCentre (14.0f, s.getHeight());
            const auto y = [&] (float db) { return juce::jmap (juce::jlimit (-72.0f, 0.0f, db), -72.0f, 0.0f, c.getBottom(), c.getY()); };
            const float level = plugin.bandLevel[(size_t) i], threshold = plugin.get (4 * i + 2);
            const auto colour = nodes[(size_t) i].colour.withAlpha (active (i) ? 1.0f : 0.35f);
            g.setColour (juce::Colour (0xff07090b));
            g.fillRoundedRectangle (c, 2.0f);
            g.setColour (level > threshold ? colour : colour.withMultipliedAlpha (0.5f));
            g.fillRect (c.withTop (y (level)));
            g.setColour (txui::text);
            g.fillRect (c.expanded (4.0f, 0.0f).withY (y (threshold) - 1.0f).withHeight (2.0f));
            auto t = foot.withX (c.getCentreX() - 20.0f).withWidth (40.0f);
            g.setColour (colour);
            g.setFont (juce::FontOptions (11.5f, juce::Font::bold));
            g.drawText (nodes[(size_t) i].letter, t.removeFromTop (14.0f), juce::Justification::centred, false);
            g.setColour (txui::text.withAlpha (0.9f));
            g.setFont (juce::FontOptions (10.5f));
            const float now = plugin.bandGain[(size_t) i];
            g.drawText (std::abs (now) < 0.05f ? "0" : (now > 0 ? "+" : "") + juce::String (now, 1).replaceCharacter ('.', ','), t.removeFromTop (13.0f), juce::Justification::centred, false);
        }
    }
};

//==============================================================================
/** Lo que se ha medido y lo que se ha bajado en los ultimos segundos. */
struct History
{
    History()       { input.fill (-70.0f); reduction.fill (0.0f); }

    void tick (float in, float down)
    {
        std::rotate (input.begin(), input.begin() + 1, input.end());
        std::rotate (reduction.begin(), reduction.begin() + 1, reduction.end());
        input.back() = in;
        reduction.back() = down;
        shown = juce::jmax (down, shown - 0.6f);
    }

    void draw (juce::Graphics& g, juce::Rectangle<float> r, float threshold, float full, const juce::String& text, juce::Colour colour) const
    {
        const float dash[] { 4.0f, 4.0f };
        const auto at = [] (float db) { return juce::jmap (juce::jlimit (-60.0f, 0.0f, db), -60.0f, 0.0f, 0.0f, 1.0f); };
        auto meter = r.removeFromRight (64.0f).reduced (14.0f, 24.0f);
        r = r.reduced (8.0f, 12.0f);
        juce::Path in, down;
        in.startNewSubPath (r.getBottomLeft());
        down.startNewSubPath (r.getTopLeft());

        for (size_t i = 0; i < input.size(); ++i)
        {
            const float x = r.getX() + r.getWidth() * (float) i / (float) (input.size() - 1);
            in.lineTo (x, r.getBottom() - at (input[i]) * r.getHeight());
            down.lineTo (x, r.getY() + juce::jmin (1.0f, reduction[i] / full) * r.getHeight());
        }

        in.lineTo (r.getBottomRight());
        in.closeSubPath();
        down.lineTo (r.getTopRight());
        down.closeSubPath();
        g.setColour (colour.withAlpha (0.25f));
        g.fillPath (in);
        g.setColour (txui::warm.withAlpha (0.35f));
        g.fillPath (down);
        g.setColour (txui::warm);
        g.strokePath (down, juce::PathStrokeType (1.5f));
        g.setColour (txui::accent.withAlpha (0.6f));
        const float ty = r.getBottom() - at (threshold) * r.getHeight();
        g.drawDashedLine ({ r.getX(), ty, r.getRight(), ty }, dash, 2, 1.0f);
        Display::note (g, text, r.expanded (8.0f, 12.0f), juce::Justification::bottomLeft);

        txui::drawWell (g, meter, 4.0f);
        g.setColour (txui::warm);
        g.fillRoundedRectangle (meter.reduced (2.0f).withHeight (juce::jmax (0.0f, (meter.getHeight() - 4.0f) * juce::jmin (1.0f, shown / full))), 2.0f);
        g.setColour (txui::text);
        g.setFont (juce::FontOptions (12.0f, juce::Font::bold));
        g.drawText (shown < 0.05f ? "0 dB" : "-" + juce::String (shown, 1).replaceCharacter ('.', ',') + " dB", meter.withY (meter.getBottom() + 3.0f).withHeight (16.0f).expanded (14.0f, 0), juce::Justification::centred, false);
        g.setColour (txui::dim);
        g.setFont (juce::FontOptions (11.0f));
        g.drawText (T ("Baja"), meter.withY (meter.getY() - 18.0f).withHeight (14.0f).expanded (14.0f, 0), juce::Justification::centred, false);
    }

    std::array<float, 240> input, reduction;
    float shown = 0.0f;
};

/** A la izquierda, los dos sonidos a la vez; a la derecha, cuando baja uno por culpa del otro. */
struct DuckerDisplay : public SpectrumDisplay
{
    explicit DuckerDisplay (BasicPlugin& p) : SpectrumDisplay (p), ducker (dynamic_cast<BasicDucker&> (p)) {}

    void tick() override
    {
        history.tick (plugin.hasKey ? plugin.inputLevel.load() : -70.0f, plugin.activity);
        SpectrumDisplay::tick();
    }

    void draw (juce::Graphics& g, juce::Rectangle<float> r) override
    {
        const auto s = ducker.settings();
        auto left = r.removeFromLeft (r.getWidth() * 0.55f);
        frequencyGrid (g, left);
        drawSpectra (g, left);
        drawLegend (g, left);
        g.setColour (juce::Colours::white.withAlpha (0.10f));
        g.drawVerticalLine ((int) left.getRight(), r.getY(), r.getBottom());
        history.draw (g, r, s.threshold, juce::jmax (12.0f, s.amount * 1.25f), T ("Llave (rosa) y lo que baja (naranja)"), otherColour);

        if (name.isEmpty())
        {
            g.setColour (txui::warm);
            g.setFont (juce::FontOptions (14.0f, juce::Font::bold));
            g.drawFittedText (T ("Falta la llave: elige arriba la pista que hace bajar a esta"), left.reduced (20.0f).toNearestInt(), juce::Justification::centred, 2);
        }
    }

    BasicDucker& ducker;
    History history;
};

//==============================================================================
struct CompressorDisplay : public Display
{
    explicit CompressorDisplay (BasicPlugin& p) : Display (p), comp (dynamic_cast<BasicCompressor&> (p)) {}

    void tick() override
    {
        history.tick (plugin.inputLevel, plugin.activity);
        repaint();
    }

    void draw (juce::Graphics& g, juce::Rectangle<float> r) override
    {
        const auto s = comp.settings();
        auto left = r.removeFromLeft (r.getHeight()).reduced (12.0f);
        const auto at = [&left] (float db) { return juce::jmap (juce::jlimit (-60.0f, 0.0f, db), -60.0f, 0.0f, 0.0f, 1.0f); };
        const auto px = [&] (float db) { return left.getX() + at (db) * left.getWidth(); };
        const auto py = [&] (float db) { return left.getBottom() - at (db) * left.getHeight(); };

        for (int db = -48; db < 0; db += 12)
        {
            g.setColour (juce::Colours::white.withAlpha (0.05f));
            g.drawVerticalLine ((int) px ((float) db), left.getY(), left.getBottom());
            g.drawHorizontalLine ((int) py ((float) db), left.getX(), left.getRight());
        }

        g.setColour (juce::Colours::white.withAlpha (0.14f));
        g.drawLine (px (-60), py (-60), px (0), py (0), 1.0f);
        g.setColour (txui::warm.withAlpha (0.5f));
        const float dash[] { 4.0f, 4.0f };
        g.drawDashedLine ({ px (s.threshold), left.getY(), px (s.threshold), left.getBottom() }, dash, 2, 1.0f);

        juce::Path curve;
        for (float db = -60.0f; db <= 0.0f; db += 0.5f)
        {
            const juce::Point<float> p (px (db), py (basics::Compressor::curve (db, s)));
            extend (curve, p);
        }
        g.setColour (txui::accent.brighter (0.2f));
        g.strokePath (curve, juce::PathStrokeType (2.0f));

        if (history.input.back() > -59.0f)
        {
            const auto dot = juce::Rectangle<float> (9.0f, 9.0f).withCentre ({ px (history.input.back()), py (basics::Compressor::curve (history.input.back(), s)) });
            g.setColour (juce::Colours::white);
            g.fillEllipse (dot);
        }

        note (g, "Entrada > salida", left.expanded (12.0f));

        history.draw (g, r, s.threshold, 24.0f, plugin.hasKey ? T ("Llave (rosa) y reducción (naranja)") : T ("Entrada (gris) y reducción (naranja)"), plugin.hasKey ? otherColour : txui::dim);
    }

    BasicCompressor& comp;
    History history;
};

//==============================================================================
struct ReverbDisplay : public Display
{
    using Display::Display;

    void draw (juce::Graphics& g, juce::Rectangle<float> r) override
    {
        const auto s = dynamic_cast<BasicReverb&> (plugin).settings();
        const auto full = r;
        r = r.reduced (14.0f, 22.0f);
        const float seconds = juce::jlimit (0.6f, 11.0f, s.decay * 1.15f + s.preDelay * 0.001f);
        const auto x = [&] (float t) { return r.getX() + r.getWidth() * t / seconds; };
        const float step = seconds <= 1.5f ? 0.25f : seconds <= 3.0f ? 0.5f : seconds <= 6.0f ? 1.0f : 2.0f;

        for (float t = 0; t < seconds; t += step)
        {
            g.setColour (juce::Colours::white.withAlpha (0.06f));
            g.drawVerticalLine ((int) x (t), full.getY(), full.getBottom());
            g.setColour (txui::dim.withAlpha (0.8f));
            g.setFont (juce::FontOptions (11.0f));
            g.drawText (juce::String (t, t < 1.0f && t > 0.0f ? 2 : step < 1.0f ? 1 : 0).replaceCharacter ('.', ',') + " s", juce::Rectangle<float> (x (t) + 3, full.getBottom() - 16, 50, 14), juce::Justification::left, false);
        }

        // Directo, primeras reflexiones y cola: los graves duran «Duracion»; los agudos, menos
        g.setColour (txui::text);
        g.fillRect (x (0), r.getY(), 3.0f, r.getHeight());
        const float start = s.preDelay * 0.001f, scale = 0.4f + 0.012f * s.size;

        if (s.type != basics::Reverb::plate)
        {
            static constexpr float at[] { 7.1f, 13.3f, 19.7f, 27.9f, 37.1f, 49.3f }, height[] { 0.80f, 0.66f, 0.56f, 0.46f, 0.36f, 0.28f };
            g.setColour (txui::warm);
            for (int i = 0; i < 6; ++i)
                g.fillRect (juce::Rectangle<float> (x (start + at[i] * scale * 0.001f), r.getBottom() - height[i] * r.getHeight(), 2.0f, height[i] * r.getHeight()));
        }

        const auto tail = [&] (float decay, juce::Colour c)
        {
            juce::Path p;
            const float rise = 0.012f * scale;
            p.startNewSubPath (x (start), r.getBottom());

            for (float t = 0; t <= seconds - start; t += seconds / 300.0f)
                p.lineTo (x (start + t), r.getBottom() - r.getHeight() * 0.72f * (1.0f - std::exp (-t / rise)) * juce::jmax (0.0f, 1.0f - t / decay));

            p.lineTo (x (seconds), r.getBottom());
            p.closeSubPath();
            g.setColour (c.withAlpha (0.18f));
            g.fillPath (p);
            g.setColour (c);
            g.strokePath (p, juce::PathStrokeType (1.5f));
        };

        tail (s.decay, txui::accent);
        tail (juce::jmax (0.08f, s.decay * juce::jlimit (0.15f, 0.95f, std::log2 (s.damping / 700.0f) / 4.6f)), juce::Colour (0xffb678e0));
        note (g, T ("Cola: graves y medios (azul), agudos (morado)"), full, juce::Justification::topRight);
    }
};

//==============================================================================
struct DelayDisplay : public Display
{
    using Display::Display;

    void draw (juce::Graphics& g, juce::Rectangle<float> r) override
    {
        auto& d = dynamic_cast<BasicDelay&> (plugin);
        const auto s = d.settings (plugin.edit.tempoSequence.getBpmAt (plugin.edit.getTransport().getPosition()));
        const auto full = r;
        r = r.reduced (16.0f, 26.0f);
        const float centre = r.getCentreY(), half = r.getHeight() * 0.5f;
        const float seconds = juce::jlimit (0.25f, 8.0f, s.timeMs * 0.001f * (s.feedback < 5.0f ? 2.2f : 6.4f));
        const auto x = [&] (float t) { return r.getX() + r.getWidth() * t / seconds; };
        g.setColour (juce::Colours::white.withAlpha (0.12f));
        g.drawHorizontalLine ((int) centre, full.getX(), full.getRight());
        g.setColour (txui::text);
        g.fillRoundedRectangle (juce::Rectangle<float> (6.0f, r.getHeight()).withCentre ({ x (0) + 3.0f, centre }), 2.0f);
        float level = 1.0f;

        for (int i = 1; i < 60 && level > 0.02f; ++i)
        {
            const float t = s.timeMs * 0.001f * (float) i;
            if (t > seconds) break;
            const bool left = i % 2 == 1;
            auto bar = juce::Rectangle<float> (6.0f, r.getHeight() * level * 0.85f).withCentre ({ x (t) + 3.0f, centre });

            if (s.pingPong)
                bar = juce::Rectangle<float> (6.0f, half * level * 0.85f).withX (x (t)).withY (left ? centre - half * level * 0.85f : centre);

            g.setColour ((s.pingPong && ! left ? juce::Colour (0xffb678e0) : txui::accent).withAlpha (0.35f + 0.65f * level));
            g.fillRoundedRectangle (bar, 2.0f);
            // En ping-pong el nivel solo baja al volver a entrar, cada dos ecos
            if (! s.pingPong || ! left) level *= s.feedback * 0.01f;
            if (s.feedback < 0.5f && ! (s.pingPong && left)) break;
        }

        note (g, T ("Un eco cada ") + juce::String (juce::roundToInt (s.timeMs)) + " ms", full);
        if (s.pingPong) note (g, T ("Arriba, izquierda; abajo, derecha"), full, juce::Justification::topRight);
    }
};

//==============================================================================
struct ChorusDisplay : public Display
{
    using Display::Display;

    void draw (juce::Graphics& g, juce::Rectangle<float> r) override
    {
        const auto s = dynamic_cast<BasicChorus&> (plugin).settings();
        const auto full = r;
        r = r.reduced (8.0f, 24.0f);
        const double now = plugin.activity, span = 2.0 * juce::MathConstants<double>::twoPi;
        const float most = 58.0f;

        for (int v = 0; v < s.voices; ++v)
        {
            juce::Path p;
            const auto y = [&] (double phase) { return r.getBottom() - basics::Chorus::delayOf (v, phase, s) / most * r.getHeight(); };

            for (float i = 0; i <= 1.0f; i += 0.005f)
            {
                const juce::Point<float> at (r.getX() + i * r.getWidth(), y (now + (i - 1.0) * span));
                extend (p, at);
            }

            g.setColour (bandColours[(size_t) (4 + v) % 7].withAlpha (0.9f));
            g.strokePath (p, juce::PathStrokeType (2.0f));
            g.fillEllipse (juce::Rectangle<float> (8.0f, 8.0f).withCentre ({ r.getRight(), y (now) }));
        }

        g.setColour (txui::text.withAlpha (0.7f));
        g.drawHorizontalLine ((int) r.getBottom(), full.getX(), full.getRight());
        note (g, T ("Retardo de cada voz"), full);
        note (g, T ("Señal original"), full, juce::Justification::bottomRight);
    }
};

struct PhaserDisplay : public Display
{
    using Display::Display;

    void draw (juce::Graphics& g, juce::Rectangle<float> r) override
    {
        const auto s = dynamic_cast<BasicPhaser&> (plugin).settings();
        frequencyGrid (g, r);

        for (int side = 1; side >= 0; --side)
        {
            const double phase = plugin.activity + side * s.spread * juce::MathConstants<double>::pi / 180.0;
            juce::Path p;

            for (float x = r.getX(); x <= r.getRight(); x += 1.5f)
            {
                const double db = 20.0 * std::log10 (juce::jmax (1.0e-4, basics::Phaser::response (juce::jmin (fOf (x, r), 0.49 * plugin.rate()), phase, s, plugin.rate())));
                const float y = juce::jmap ((float) juce::jlimit (-36.0, 12.0, db), -36.0f, 12.0f, r.getBottom() - 18.0f, r.getY() + 8.0f);
                extend (p, { x, y });
            }

            g.setColour (side == 0 ? txui::accent.brighter (0.2f) : juce::Colour (0xffb678e0).withAlpha (0.7f));
            g.strokePath (p, juce::PathStrokeType (2.0f));
        }

        note (g, T ("Izquierda (azul) y derecha (morado)"), r);
    }
};

//==============================================================================
struct BasicEditor : public te::Plugin::EditorComponent,
                     private juce::Timer
{
    static constexpr int headerH = 44, helpH = 48;

    explicit BasicEditor (BasicPlugin& p) : plugin (p)
    {
        setLookAndFeel (&look());
        ++plugin.viewers;

        if (dynamic_cast<BasicEq*> (&p) != nullptr)              display = std::make_unique<EqDisplay> (p);
        else if (dynamic_cast<BasicDynamicEq*> (&p) != nullptr)  display = std::make_unique<DynamicEqDisplay> (p);
        else if (dynamic_cast<BasicDucker*> (&p) != nullptr)     display = std::make_unique<DuckerDisplay> (p);
        else if (dynamic_cast<BasicCompressor*> (&p) != nullptr) display = std::make_unique<CompressorDisplay> (p);
        else if (dynamic_cast<BasicReverb*> (&p) != nullptr)     display = std::make_unique<ReverbDisplay> (p);
        else if (dynamic_cast<BasicDelay*> (&p) != nullptr)      display = std::make_unique<DelayDisplay> (p);
        else if (dynamic_cast<BasicChorus*> (&p) != nullptr)     display = std::make_unique<ChorusDisplay> (p);
        else                                                     display = std::make_unique<PhaserDisplay> (p);

        addAndMakeVisible (*display);

        for (int i = 0; i < (int) p.info().params.size(); ++i)
            addAndMakeVisible (cells.add (new Cell (p, i)));

        if (dynamic_cast<BasicEq*> (&p) != nullptr)     // una columna por banda
            groups = { { { 0, 1 }, 1, bandColours[0] }, { { 2, 3 }, 1, bandColours[1] }, { { 4, 5, 6 }, 1, bandColours[2] }, { { 7, 8, 9 }, 1, bandColours[3] },
                       { { 10, 11, 12 }, 1, bandColours[4] }, { { 13, 14 }, 1, bandColours[5] }, { { 15, 16 }, 1, bandColours[6] }, { { 17 }, 1, {} } };
        else if (dynamic_cast<BasicDynamicEq*> (&p) != nullptr)
            groups = { { { 0, 1, 2, 3 }, 2, bandColours[2] }, { { 4, 5, 6, 7 }, 2, bandColours[3] }, { { 8, 9, 10, 11 }, 2, bandColours[4] }, { { 12, 13 }, 1, {} }, { { 14, 15 }, 1, {} } };
        else
            for (int i = 0; i < cells.size(); ++i) groups.push_back ({ { i }, 1, {} });

        for (auto& c : groups) rows = juce::jmax (rows, ((int) c.cells.size() + c.across - 1) / c.across);

        if (dynamic_cast<BasicEq*> (&p) != nullptr)
        {
            compare.setTooltip (T ("Comparar con otra pista: se ve su espectro encima y dónde se tapan. No cambia el sonido."));
            compare.setWantsKeyboardFocus (false);
            compare.onChange = [this]
            {
                const int i = compare.getSelectedId() - 2;
                auto t = juce::isPositiveAndBelow (i, others.size()) ? te::findAudioTrackForID (plugin.edit, others[i]) : nullptr;
                plugin.state.setProperty (compareId, t != nullptr ? t->itemID.toString() : juce::String(), nullptr);
                spectra()->listener.listen (t);
            };
            addAndMakeVisible (compare);
            spectra()->listener.listen (te::findAudioTrackForID (p.edit, te::EditItemID::fromVar (p.state[compareId])));
        }

        presets.setTextWhenNothingSelected (T ("Ajustes de fábrica"));
        presets.setWantsKeyboardFocus (false);
        for (int i = 0; i < (int) p.info().presets.size(); ++i) presets.addItem (utf (p.info().presets[(size_t) i].name), i + 1);
        presets.onChange = [this]
        {
            if (const int i = presets.getSelectedId() - 1; i >= 0)
                plugin.apply (plugin.info().presets[(size_t) i]);
            presets.setSelectedId (0, juce::dontSendNotification);
        };
        addAndMakeVisible (presets);

        on.setButtonText (T ("Activo"));
        on.setWantsKeyboardFocus (false);
        on.onClick = [this] { plugin.setEnabled (on.getToggleState()); };
        addAndMakeVisible (on);

        limits.setMinimumSize (700, headerH + 130 + rows * 78 + helpH);
        limits.setMaximumSize (1800, 1200);
        setSize (rows > 1 ? 860 : 780, headerH + (rows > 1 ? 260 : 220) + rows * (rows > 1 ? 80 : 104) + helpH + 12);
        timerCallback();
        startTimerHz (30);
    }

    ~BasicEditor() override
    {
        --plugin.viewers;
        setLookAndFeel (nullptr);
    }

    bool allowWindowResizing() override                                 { return true; }
    juce::ComponentBoundsConstrainer* getBoundsConstrainer() override   { return &limits; }

    void timerCallback() override
    {
        for (auto c : cells) c->refresh();
        on.setToggleState (plugin.isEnabled(), juce::dontSendNotification);
        display->setAlpha (plugin.isEnabled() ? 1.0f : 0.45f);
        display->tick();
        updateCompare();

        // Con el tempo puesto, el tiempo en milisegundos no cuenta
        if (dynamic_cast<BasicDelay*> (&plugin) != nullptr)
            cells[1]->setAlpha (plugin.get (0) < 0.5f ? 1.0f : 0.4f);

        juce::String now = utf (plugin.info().help), who;

        for (auto c : cells)
            if (c->isMouseOver (true)) { now = utf (c->def.help); who = utf (c->def.name); }

        if (now != help) { help = now; about = who; repaint (0, getHeight() - helpH, getWidth(), helpH); }
    }

    SpectrumDisplay* spectra() const    { return dynamic_cast<SpectrumDisplay*> (display.get()); }

    void updateCompare()
    {
        if (! compare.isVisible() || compare.isPopupActive())
            return;

        juce::String now;
        auto listened = spectra()->listener.track();

        for (auto t : te::getAudioTracks (plugin.edit))
            now << t->itemID.toString() << t->getName() << (t == listened ? "*" : "") << "|";

        if (now == compared)
            return;

        compared = now;
        compare.clear (juce::dontSendNotification);
        others.clear();
        compare.addItem (T ("Comparar con…"), 1);
        int chosen = 1;

        for (auto t : te::getAudioTracks (plugin.edit))
        {
            if (t == plugin.getOwnerTrack()) continue;
            others.add (t->itemID);
            compare.addItem (t->getName(), others.size() + 1);
            if (t == listened) chosen = others.size() + 1;
        }

        compare.setSelectedId (chosen, juce::dontSendNotification);
    }

    void paint (juce::Graphics& g) override
    {
        g.setGradientFill (juce::ColourGradient (txui::bgTop, 0, 0, txui::bgBottom, 0, (float) getHeight(), false));
        g.fillAll();
        auto head = getLocalBounds().removeFromTop (headerH).reduced (14, 0);
        g.setFont (juce::FontOptions (18.0f, juce::Font::bold));
        g.setColour (txui::text);
        const int w = juce::GlyphArrangement::getStringWidthInt (juce::FontOptions (18.0f, juce::Font::bold), plugin.getName()) + 12;
        g.drawText (plugin.getName(), head.removeFromLeft (w), juce::Justification::centredLeft, false);
        g.setFont (juce::FontOptions (12.0f));
        g.setColour (txui::accent);
        g.drawText ("TxSound", head.removeFromLeft (70), juce::Justification::centredLeft, false);

        for (auto& p : panels)
            txui::drawPanel (g, p, 8.0f);

        for (size_t i = 0; i < panels.size(); ++i)
            if (! groups[i].colour.isTransparent()) { g.setColour (groups[i].colour); g.fillRoundedRectangle (panels[i].toFloat().removeFromTop (3.0f).reduced (8.0f, 0.0f), 1.5f); }

        auto foot = getLocalBounds().removeFromBottom (helpH);
        g.setColour (juce::Colour (0xff17191d));
        g.fillRect (foot);
        g.setColour (txui::border);
        g.drawHorizontalLine (foot.getY(), 0, (float) getWidth());
        juce::AttributedString s;
        if (about.isNotEmpty()) s.append (about + "   ", juce::FontOptions (13.5f, juce::Font::bold), txui::text);
        s.append (help, juce::FontOptions (13.5f), txui::text.withAlpha (0.85f));
        s.setJustification (juce::Justification::centredLeft);
        s.draw (g, foot.reduced (14, 4).toFloat());
    }

    void resized() override
    {
        auto r = getLocalBounds();
        r.removeFromBottom (helpH);
        auto head = r.removeFromTop (headerH).reduced (12, 9);
        on.setBounds (head.removeFromRight (100));
        head.removeFromRight (10);
        presets.setBounds (head.removeFromRight (210));
        if (compare.isVisible()) { head.removeFromRight (8); compare.setBounds (head.removeFromRight (170)); }
        r = r.reduced (10, 0).withTrimmedBottom (8);
        const int controls = rows > 1 ? rows * 80 + 8 : 108;
        auto low = r.removeFromBottom (controls);
        display->setBounds (r.withTrimmedBottom (8));
        panels.clear();
        int across = 0, from = 0;
        for (auto& c : groups) across += c.across;

        for (auto& group : groups)
        {
            const int x = low.getX() + low.getWidth() * from / across, to = low.getX() + low.getWidth() * (from += group.across) / across;
            auto c = low.withX (x).withRight (to);
            panels.push_back (c.reduced (2, 0));
            c = c.reduced (4, 5);
            const int h = rows > 1 ? 78 : c.getHeight();

            for (size_t k = 0; k < group.cells.size(); ++k)
                cells[group.cells[k]]->setBounds (c.getX() + c.getWidth() * ((int) k % group.across) / group.across, c.getY() + h * ((int) k / group.across), c.getWidth() / group.across, h);
        }
    }

    BasicPlugin& plugin;
    std::unique_ptr<Display> display;
    juce::OwnedArray<Cell> cells;
    struct Group { std::vector<int> cells; int across; juce::Colour colour; };      // cada recuadro de controles
    std::vector<Group> groups;
    juce::ComboBox compare;
    juce::Array<te::EditItemID> others;
    juce::String compared;
    const juce::Identifier compareId { "txCompare" };
    std::vector<juce::Rectangle<int>> panels;
    int rows = 1;
    juce::ComboBox presets;
    juce::ToggleButton on;
    juce::ComponentBoundsConstrainer limits;
    juce::String help, about;
};
}

std::unique_ptr<te::Plugin::EditorComponent> createBasicEditor (BasicPlugin& p)     { return std::make_unique<BasicEditor> (p); }

} // namespace txs
