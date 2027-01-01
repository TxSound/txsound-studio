#include "Texts.h"
#include "SessionTimecode.h"
#include "Video.h"
#include "ui/Text.h"

namespace txs::Texts
{
using tx::T;
static const juce::Identifier trackTag ("TXTEXTS"), kindTag ("KIND"), itemTag ("TEXT"), idId ("id"), nameId ("name"), colourId ("colour"),
                              textId ("text"), whichId ("kind"), startId ("start"), lengthId ("length"), shownId ("txTextTrack");
static const char* kindsKey = "txTextKinds";

juce::String Item::id() const       { return state[idId]; }
juce::String Item::text() const     { return state[textId]; }
juce::String Item::kind() const     { return state[whichId]; }
double Item::start() const          { return state[startId]; }
double Item::length() const         { return state[lengthId]; }

static juce::ValueTree trackOf (const te::Edit& e)      { return e.state.getChildWithName (trackTag); }

//==============================================================================
static juce::ValueTree kindTree (const Kind& k)
{
    juce::ValueTree s (kindTag);
    s.setProperty (idId, k.id, nullptr);
    s.setProperty (nameId, k.name, nullptr);
    s.setProperty (colourId, k.colour.toString(), nullptr);
    return s;
}

static Kind kindFrom (const juce::ValueTree& s)
{
    return { s[idId].toString(), s[nameId].toString(), juce::Colour::fromString (s[colourId].toString()) };
}

static juce::Array<Kind> defaultKinds (const te::Edit& e)
{
    juce::Array<Kind> r;

    if (auto x = juce::parseXML (e.engine.getPropertyStorage().getPropertiesFile().getValue (kindsKey)))
        for (auto s : juce::ValueTree::fromXml (*x))
            if (s.hasType (kindTag))
                r.add (kindFrom (s));

    if (r.isEmpty())
        { r.add ({ "totales", T ("Totales"), juce::Colour (0xffffc94d) }); r.add ({ "locucion", T ("Locución"), juce::Colour (0xff5ec8ff) }); }

    return r;
}

juce::Array<Kind> kinds (const te::Edit& e)
{
    juce::Array<Kind> r;

    for (auto s : trackOf (e))
        if (s.hasType (kindTag))
            r.add (kindFrom (s));

    return r.isEmpty() ? defaultKinds (e) : r;
}

Kind kindOf (const te::Edit& e, const juce::String& id)
{
    const auto all = kinds (e);
    for (auto& k : all) if (k.id == id) return k;
    return all.getFirst();
}

/** Los tipos pasan a la sesion la primera vez que se tocan, o al poner el primer texto: asi se ve igual en otro equipo. */
static juce::ValueTree ownKinds (te::Edit& e)
{
    auto um = &e.getUndoManager();
    auto track = e.state.getOrCreateChildWithName (trackTag, um);

    if (! track.getChildWithName (kindTag).isValid())
    {
        int n = 0;
        for (auto& k : defaultKinds (e)) track.addChild (kindTree (k), n++, um);
    }

    return track;
}

static void rememberKinds (te::Edit& e)
{
    juce::ValueTree all (trackTag);
    for (auto& k : kinds (e)) all.appendChild (kindTree (k), nullptr);
    e.engine.getPropertyStorage().getPropertiesFile().setValue (kindsKey, all.toXmlString (juce::XmlElement::TextFormat().singleLine()));
}

Kind addKind (te::Edit& e, const juce::String& name, juce::Colour c)
{
    auto track = ownKinds (e);
    Kind k { juce::Uuid().toString(), name.trim().isEmpty() ? T ("Tipo nuevo") : name.trim(), c.withAlpha (1.0f) };
    track.addChild (kindTree (k), kinds (e).size(), &e.getUndoManager());
    rememberKinds (e);
    return k;
}

void setKind (te::Edit& e, const Kind& k)
{
    auto track = ownKinds (e);

    if (auto s = track.getChildWithProperty (idId, k.id); s.hasType (kindTag))
    {
        if (k.name.trim().isNotEmpty()) s.setProperty (nameId, k.name.trim(), &e.getUndoManager());
        s.setProperty (colourId, k.colour.withAlpha (1.0f).toString(), &e.getUndoManager());
        rememberKinds (e);
    }
}

bool removeKind (te::Edit& e, const juce::String& id)
{
    auto track = ownKinds (e);
    auto s = track.getChildWithProperty (idId, id);

    if (! s.hasType (kindTag) || kinds (e).size() < 2)
        return false;

    track.removeChild (s, &e.getUndoManager());
    const auto first = kinds (e).getFirst().id;
    for (auto& i : items (e)) if (i.kind() == id) setKind (e, i, first);
    rememberKinds (e);
    return true;
}

//==============================================================================
juce::Array<Item> items (const te::Edit& e)
{
    juce::Array<Item> r;
    for (auto s : trackOf (e)) if (s.hasType (itemTag)) r.add (Item (s));
    std::stable_sort (r.begin(), r.end(), [] (const Item& a, const Item& b) { return a.start() < b.start(); });
    return r;
}

juce::Array<Item> itemsAt (const te::Edit& e, double t)
{
    juce::Array<Item> r;
    for (auto& i : items (e)) if (t >= i.start() - 1.0e-6 && t < i.end() - 1.0e-6) r.add (i);
    return r;
}

Item find (const te::Edit& e, const juce::String& id)
{
    auto s = trackOf (e).getChildWithProperty (idId, id);
    return s.hasType (itemTag) ? Item (s) : Item();
}

static double oneFrame (const te::Edit& e)      { return tc::frameToSeconds (1, SessionTc::rate (e)); }

Item add (te::Edit& e, double start, double length, const juce::String& text, const juce::String& kind)
{
    auto track = ownKinds (e);
    juce::ValueTree s (itemTag);
    s.setProperty (idId, juce::Uuid().toString(), nullptr);
    s.setProperty (textId, text.trim(), nullptr);
    s.setProperty (whichId, kindOf (e, kind).id, nullptr);
    const double a = Video::toFrame (e, juce::jmax (0.0, start));
    s.setProperty (startId, a, nullptr);
    s.setProperty (lengthId, juce::jmax (oneFrame (e), Video::toFrame (e, juce::jmax (0.0, start) + length) - a), nullptr);
    track.appendChild (s, &e.getUndoManager());
    return Item (s);
}

void remove (te::Edit& e, Item i)                                   { if (i.isValid()) i.state.getParent().removeChild (i.state, &e.getUndoManager()); }
void setText (te::Edit& e, Item i, const juce::String& t)           { i.state.setProperty (textId, t.trim(), &e.getUndoManager()); }
void setKind (te::Edit& e, Item i, const juce::String& kind)        { i.state.setProperty (whichId, kindOf (e, kind).id, &e.getUndoManager()); }

void setRange (te::Edit& e, Item i, double start, double length)
{
    const double a = Video::toFrame (e, juce::jmax (0.0, start)), b = Video::toFrame (e, juce::jmax (0.0, start) + length);
    i.state.setProperty (startId, a, &e.getUndoManager());
    i.state.setProperty (lengthId, juce::jmax (oneFrame (e), b - a), &e.getUndoManager());
}

Item split (te::Edit& e, Item i, double t)
{
    t = Video::toFrame (e, t);
    if (! i.isValid() || t <= i.start() + 1.0e-6 || t >= i.end() - 1.0e-6) return {};

    const auto words = juce::StringArray::fromTokens (i.text(), " \n", {});
    const int total = i.text().length();
    juce::String left, right;

    for (auto& w : words)       // cada palabra cae al lado en el que esta su centro
    {
        const double at = total > 0 ? (left.length() + right.length() + w.length() * 0.5) / total : 0.0;
        auto& to = right.isEmpty() && at * i.length() < t - i.start() ? left : right;
        to << (to.isEmpty() ? "" : " ") << w;
    }

    const double end = i.end();
    const auto kind = i.kind();
    setText (e, i, left);
    setRange (e, i, i.start(), t - i.start());
    return add (e, t, end - t, right, kind);
}

bool joinNext (te::Edit& e, Item i)
{
    for (auto& n : items (e))
        if (n.start() > i.start() + 1.0e-6 && n.kind() == i.kind())
        {
            setText (e, i, i.text() + " " + n.text());
            setRange (e, i, i.start(), juce::jmax (i.end(), n.end()) - i.start());
            remove (e, n);
            return true;
        }

    return false;
}

juce::StringArray script (const te::Edit& e)
{
    const auto s = e.state["txTextScript"].toString();
    return s.isEmpty() ? juce::StringArray() : juce::StringArray::fromLines (s);
}

void setScript (te::Edit& e, const juce::StringArray& lines)
{
    const auto s = lines.joinIntoString ("\n");
    if (s != e.state["txTextScript"].toString()) e.state.setProperty ("txTextScript", s, nullptr);
}

double readingTime (const juce::String& t)      { return juce::jlimit (0.8, 60.0, 0.4 + t.trim().length() / 15.0); }

bool isTrackShown (const te::Edit& e)
{
    return e.state.hasProperty (shownId) ? (bool) e.state[shownId] : trackOf (e).getChildWithName (itemTag).isValid();
}

void showTrack (te::Edit& e, bool on)           { e.state.setProperty (shownId, on, nullptr); }

//==============================================================================
Style Style::load (juce::PropertiesFile& p)
{
    Style s;
    s.on = p.getBoolValue ("txTextsOn", true);
    s.top = p.getBoolValue ("txTextsTop", false);
    s.box = p.getBoolValue ("txTextsBox", true);
    s.next = p.getBoolValue ("txTextsNext", false);
    s.size = juce::jlimit (0, 3, p.getIntValue ("txTextsSize", 1));
    s.cue = (Cue) juce::jlimit (0, 3, p.getIntValue ("txTextsCue", (int) Cue::streamer));
    s.cueSeconds = juce::jlimit (0.5, 5.0, p.getDoubleValue ("txTextsCueSeconds", 2.0));
    s.show = (Show) juce::jlimit (0, 2, p.getIntValue ("txTextsShow", 0));
    return s;
}

void Style::save (juce::PropertiesFile& p) const
{
    p.setValue ("txTextsOn", on);
    p.setValue ("txTextsTop", top);
    p.setValue ("txTextsBox", box);
    p.setValue ("txTextsNext", next);
    p.setValue ("txTextsSize", size);
    p.setValue ("txTextsCue", (int) cue);
    p.setValue ("txTextsCueSeconds", cueSeconds);
    p.setValue ("txTextsShow", (int) show);
}

/** Si ese texto sale en la imagen. Los dos tipos de siempre, por su identificador aunque les hayan cambiado el nombre; los demas, por el nombre. */
static bool isShown (const te::Edit& e, const Item& i, const Style& s)
{
    if (s.show == Style::Show::all) return true;
    const auto k = kindOf (e, i.kind());
    const auto n = k.name.trim().toLowerCase();
    const bool totales = k.id == "totales" || (k.id != "locucion" && n.startsWith ("total"));
    const bool narration = k.id == "locucion" || (k.id != "totales" && (n.startsWith ("loc") || n.startsWith ("narr")));
    return s.show == Style::Show::totales ? totales : narration;
}

static juce::Array<Item> shownAt (const te::Edit& e, double t, const Style& s)
{
    auto r = itemsAt (e, t);
    r.removeIf ([&] (const Item& i) { return ! isShown (e, i, s); });
    return r;
}

/** El que esta a punto de entrar. Si justo antes hay otro sonando del mismo tipo, tambien avisa: el siguiente es de la misma voz. */
static Item comingAt (const te::Edit& e, double t, double within, const Style& s)
{
    for (auto& i : items (e))
        if (i.start() > t + 1.0e-6 && isShown (e, i, s))
            return i.start() - t <= within ? i : Item();

    return {};
}

juce::String lookAt (const te::Edit& e, double t, const Style& s)
{
    if (! s.on) return {};
    juce::String r;

    auto describe = [&] (const Item& i)
    {
        const auto k = kindOf (e, i.kind());
        r << "|" << i.id() << i.text() << k.colour.toString() << k.name;
    };

    for (auto& i : shownAt (e, t, s)) describe (i);

    if (s.next)
        if (auto n = comingAt (e, t, 10.0, s); n.isValid()) { r << "|s"; describe (n); }

    if (s.cue != Style::Cue::none)
        if (auto n = comingAt (e, t, s.cueSeconds, s); n.isValid())
        {
            r << "|a" << (juce::int64) std::floor (t / oneFrame (e) + 1.0e-6);
            describe (n);
        }

    if (r.isNotEmpty())
        r << "|" << (int) s.top << (int) s.box << s.size << (int) s.cue << s.cueSeconds;

    return r;
}

void draw (juce::Graphics& g, juce::Rectangle<float> pic, const te::Edit& e, double t, const Style& s)
{
    if (! s.on || pic.isEmpty()) return;

    const float scale[] { 0.045f, 0.06f, 0.08f, 0.105f };
    const float h = juce::jlimit (10.0f, 200.0f, pic.getHeight() * scale[s.size]), pad = h * 0.35f;
    const juce::Font font (juce::FontOptions (h, juce::Font::bold));

    struct Block { juce::TextLayout layout, outline; };
    std::vector<Block> blocks;

    auto addBlock = [&] (const Item& i, float alpha)
    {
        const auto colour = kindOf (e, i.kind()).colour;
        juce::AttributedString a;
        a.setJustification (juce::Justification::horizontallyCentred);
        a.setWordWrap (juce::AttributedString::byWord);
        a.append (i.text(), font, colour.withMultipliedAlpha (alpha));
        Block b;
        b.layout.createLayout (a, pic.getWidth() * 0.86f);
        a.setColour (juce::Colours::black.withAlpha (0.85f * alpha));
        b.outline.createLayout (a, pic.getWidth() * 0.86f);
        blocks.push_back (std::move (b));
    };

    const auto now = shownAt (e, t, s);
    for (auto& i : now) addBlock (i, 1.0f);

    const auto coming = s.cue != Style::Cue::none ? comingAt (e, t, s.cueSeconds, s) : Item();
    const auto after = s.next ? comingAt (e, t, 10.0, s) : Item();

    // El que va a entrar ya se puede leer: atenuado mientras dura el aviso
    if (coming.isValid())       addBlock (coming, 0.55f);
    else if (after.isValid())   addBlock (after, 0.4f);

    float total = 0.0f;
    for (auto& b : blocks) total += b.layout.getHeight() + pad * 2.0f + h * 0.15f;
    float y = s.top ? pic.getY() + h * 0.8f : pic.getBottom() - h * 0.8f - total;

    for (auto& b : blocks)
    {
        const float w = b.layout.getWidth(), bh = b.layout.getHeight() + pad;
        const auto box = juce::Rectangle<float> (pic.getCentreX() - w * 0.5f - h * 0.5f, y, w + h, bh);

        if (s.box)
        {
            g.setColour (juce::Colours::black.withAlpha (0.62f));
            g.fillRoundedRectangle (box, h * 0.2f);
        }

        const juce::Rectangle<float> where (pic.getCentreX() - pic.getWidth() * 0.43f, y + pad * 0.5f, pic.getWidth() * 0.86f, bh);

        if (! s.box)        // sin fondo, un borde oscuro para que se lea sobre lo claro
            for (int k = 0; k < 8; ++k)
            {
                const float a = juce::MathConstants<float>::twoPi * (float) k / 8.0f;
                b.outline.draw (g, where.translated (std::cos (a) * h * 0.055f, std::sin (a) * h * 0.055f));
            }

        b.layout.draw (g, where);
        y += bh + pad + h * 0.15f;
    }

    if (! coming.isValid()) return;

    const double left = coming.start() - t;
    const auto colour = kindOf (e, coming.kind()).colour;

    if (s.cue == Style::Cue::streamer || s.cue == Style::Cue::both)
    {
        // Una barra que cruza la imagen y llega al borde derecho justo en la entrada
        const float x = pic.getX() + pic.getWidth() * (float) juce::jlimit (0.0, 1.0, 1.0 - left / s.cueSeconds), w = juce::jmax (3.0f, pic.getWidth() * 0.008f);
        g.setGradientFill (juce::ColourGradient (colour.withAlpha (0.0f), x - w * 12.0f, 0.0f, colour.withAlpha (0.35f), x, 0.0f, false));
        g.fillRect (juce::Rectangle<float> (x - w * 12.0f, pic.getY(), w * 12.0f, pic.getHeight()).getIntersection (pic));
        g.setColour (colour);
        g.fillRect (juce::Rectangle<float> (x - w, pic.getY(), w, pic.getHeight()).getIntersection (pic));
    }

    if (s.cue == Style::Cue::count || s.cue == Style::Cue::both)
    {
        const float d = pic.getHeight() * 0.16f;
        const auto c = juce::Rectangle<float> (d, d).withCentre ({ pic.getRight() - d * 0.85f, s.top ? pic.getBottom() - d * 0.85f : pic.getY() + d * 0.85f });
        g.setColour (juce::Colours::black.withAlpha (0.6f));
        g.fillEllipse (c);
        juce::Path arc;
        arc.addCentredArc (c.getCentreX(), c.getCentreY(), d * 0.44f, d * 0.44f, 0.0f, 0.0f, juce::MathConstants<float>::twoPi * (float) juce::jlimit (0.0, 1.0, left / s.cueSeconds), true);
        g.setColour (colour);
        g.strokePath (arc, juce::PathStrokeType (d * 0.07f));
        g.setFont (juce::FontOptions (d * 0.55f, juce::Font::bold));
        g.drawText (juce::String ((int) std::ceil (left - 1.0e-6)), c, juce::Justification::centred, false);
    }
}

juce::Image burn (const juce::Image& in, const te::Edit& e, double t, const Style& s)
{
    auto out = in.isValid() ? in.createCopy() : juce::Image (juce::Image::RGB, 1280, 720, true);
    juce::Graphics g (out);
    draw (g, out.getBounds().toFloat(), e, t, s);
    return out;
}
} // namespace txs::Texts
