#include "engine/Reference.h"
#include "MeterStyle.h"
#include "Dialogs.h"
#include "LevelMeter.h"
#include "Notice.h"
#include "engine/Templates.h"
#include "engine/TrackGain.h"

namespace txs
{

namespace MeterStyle
{
const std::vector<Unit>& units()
{
    using Kind = MeterDetector::Kind;
    static const std::vector<Unit> u {
        { "dbfs",  "dBFS (0 = tope digital)",                          "dBFS", 0 },
        { "ebu",   "dBu, alineación EBU (0 dBFS = +18 dBu)",           "dBu",  18 },
        { "smpte", "dBu, alineación SMPTE (0 dBFS = +24 dBu)",         "dBu",  24 },
        { "ref20", "Referencia -20 (0 = -20 dBFS)",                    "-20",  20 },
        { "ref18", "Referencia -18 (0 = -18 dBFS)",                    "-18",  18 },
        { "ref14", "Referencia -14 (0 = -14 dBFS)",                    "-14",  14 },
        { "ref12", "Referencia -12 (0 = -12 dBFS)",                    "-12",  12 },

        { "rms",   "RMS, 300 ms (dBFS)",                               "RMS",  0,  "RMS y K-System", Kind::rms },
        { "k20",   "K-20 (0 = -20 dBFS): mezcla con mucha dinámica",   "K-20", 20, "RMS y K-System", Kind::kSystem, -60.0f, -30.0f, 0.0f, 0.30f, -20.0f, -16.0f },
        { "k14",   "K-14 (0 = -14 dBFS): música",                      "K-14", 14, "RMS y K-System", Kind::kSystem, -54.0f, -24.0f, 0.0f, 0.30f, -14.0f, -10.0f },
        { "k12",   "K-12 (0 = -12 dBFS): radio y emisión",             "K-12", 12, "RMS y K-System", Kind::kSystem, -52.0f, -22.0f, 0.0f, 0.30f, -12.0f, -8.0f },

        { "lufsm", "LUFS momentánea (400 ms)",                         "LUFS M", 0, "Sonoridad", Kind::momentary, -54.0f, -36.0f, 0.0f, 0.25f },
        { "lufss", "LUFS a corto plazo (3 s)",                         "LUFS S", 0, "Sonoridad", Kind::shortTerm, -54.0f, -36.0f, 0.0f, 0.25f },

        { "vu18",  "VU (0 VU = -18 dBFS, EBU)",                        "VU",   18, "VU y PPM", Kind::vu, -40.0f, -25.0f, -13.0f, 0.35f, -21.0f, -18.0f },
        { "vu20",  "VU (0 VU = -20 dBFS, SMPTE)",                      "VU",   20, "VU y PPM", Kind::vu, -42.0f, -27.0f, -15.0f, 0.35f, -23.0f, -20.0f },
        { "ppm",   "PPM EBU, tipo II (0 = -18 dBFS)",                  "PPM",  18, "VU y PPM", Kind::ppmEbu, -36.0f, -30.0f, -2.0f, 0.15f, -18.0f, -9.0f },
        { "ppmdin", "PPM DIN, tipo I (dBFS)",                          "PPM",  0,  "VU y PPM", Kind::ppmDin, -60.0f, -20.0f, 3.0f, 0.45f, -18.0f, -9.0f },
    };
    return u;
}

const std::vector<Palette>& palettes()
{
    static const std::vector<Palette> p {
        { "tx",     "Verde, amarillo y rojo",                 0xff4fc987, 0xffe8c547, 0xffff5a4f },
        { "cyan",   "Cian, amarillo y rojo",                  0xff3fb8d8, 0xffe8c547, 0xffff5a4f },
        { "safe",   "Azul, amarillo y naranja (daltonismo)",  0xff4f8be0, 0xfff0e060, 0xffff8c1a },
        { "mono",   "Gris, blanco y rojo",                    0xff7d8894, 0xffe6e9ec, 0xffff5a4f },
    };
    return p;
}

static Settings& current()                      { static Settings s; return s; }
const Settings& get()                           { return current(); }
juce::ChangeBroadcaster& changes()              { static juce::ChangeBroadcaster b; return b; }
int channelWidth()                              { constexpr int w[] { 34, 54, 76 }; return w[juce::jlimit (0, 2, get().width)]; }

const Unit& unit()
{
    for (auto& u : units())
        if (get().unit == u.id)
            return u;

    return units().front();
}

static float& loudnessTarget()                  { static float t = -23.0f; return t; }
void setLoudnessTarget (float t)                { loudnessTarget() = t; }

juce::Range<float> zones()
{
    auto& u = unit();

    if (MeterDetector::isLoudness (u.kind))
        return { loudnessTarget() - 1.0f, loudnessTarget() + 1.0f };        // amarillo: en el objetivo

    return u.highFrom != u.midFrom ? juce::Range<float> (u.midFrom, u.highFrom) : juce::Range<float> (get().midFrom, get().highFrom);
}

float Unit::toProportion (float db) const
{
    // Escala de mesa: mas resolucion arriba
    db = juce::jlimit (bottom, top, db);
    return db >= knee ? juce::jmap (db, knee, top, kneeAt, 1.0f) : juce::jmap (db, bottom, knee, 0.0f, kneeAt);
}

//==============================================================================
static const juce::Identifier txMeterUnit ("txMeterUnit"), txMeterTarget ("txMeterTarget");       // en la pista; en la sesion, el master

static juce::ValueTree stateOf (const Channel& c)      { return c.track != nullptr ? c.track->state : c.edit != nullptr ? c.edit->state : juce::ValueTree(); }

Look look()                                             { return { &unit(), false, {}, zones() }; }

Look look (const Channel& c)
{
    const auto state = stateOf (c);
    const auto id = state[txMeterUnit].toString();

    if (id.isNotEmpty())
        for (auto& u : units())
            if (id == u.id)
            {
                Look l { &u, true, {}, {} };
                const bool loud = MeterDetector::isLoudness (u.kind);

                if (state.hasProperty (txMeterTarget))
                    l.target = (float) state[txMeterTarget];
                else if (loud && Templates::hasLoudnessTarget (*c.edit))
                    l.target = Templates::getLoudnessTarget (*c.edit);

                if (l.target)
                    l.zone = loud ? juce::Range<float> (*l.target - 1.0f, *l.target + 1.0f)
                                  : juce::Range<float> (*l.target - 0.5f, *l.target + 3.0f);        // color de aviso al llegar; el de peligro, 3 dB mas alla
                else if (loud)
                    l.zone = { loudnessTarget() - 1.0f, loudnessTarget() + 1.0f };
                else
                    l.zone = u.highFrom != u.midFrom ? juce::Range<float> (u.midFrom, u.highFrom) : juce::Range<float> (MeterStyle::get().midFrom, MeterStyle::get().highFrom);

                return l;
            }

    return look();
}

void setLook (const Channel& c, const juce::String& id, std::optional<float> target)
{
    auto state = stateOf (c);
    if (! state.isValid()) return;
    auto* um = &c.edit->getUndoManager();

    if (id.isEmpty()) state.removeProperty (txMeterUnit, um);
    else              state.setProperty (txMeterUnit, id, um);

    if (target && id.isNotEmpty()) state.setProperty (txMeterTarget, *target, um);
    else                           state.removeProperty (txMeterTarget, um);
}

const std::vector<Preset>& presets()
{
    static const std::vector<Preset> p {
        { "Percusión: pico, -10 dBFS",                    "dbfs",  -10.0f },
        { "Instrumentos: RMS, -18 dBFS",                  "rms",   -18.0f },
        { "Master: LUFS, el objetivo de la sesión",       "lufss", {} },
    };
    return p;
}

static juce::String numberText (const Unit& u, float db)
{
    const float shown = db + (float) u.offset;
    return juce::String (shown, std::abs (shown - std::round (shown)) < 0.05f ? 0 : 1).replaceCharacter ('.', ',');
}

juce::String targetText (const Look& l)
{
    if (! l.target) return T ("sin objetivo");
    return numberText (*l.unit, *l.target) + " " + (MeterDetector::isLoudness (l.unit->kind) ? "LUFS" : l.unit->kind == MeterDetector::Kind::rms ? "dBFS" : T (l.unit->label));
}

juce::PopupMenu unitMenu (std::function<void (juce::String)> choose, const Unit* chosen)
{
    juce::PopupMenu m;
    juce::String group ("-");

    for (auto& u : units())
    {
        if (group != u.group)
        {
            group = u.group;
            m.addSectionHeader (group.isEmpty() ? T ("Pico") : T (u.group));
        }

        m.addItem (T (u.name), true, (chosen != nullptr ? chosen : &unit()) == &u, [choose, id = juce::String (u.id)] { choose (id); });
    }

    return m;
}

static Settings checked (Settings s)
{
    s.width = juce::jlimit (0, 2, s.width);
    s.midFrom = juce::jlimit (-50.0f, -1.0f, s.midFrom);
    s.highFrom = juce::jlimit (s.midFrom + 0.5f, 0.0f, juce::jmax (s.highFrom, s.midFrom + 0.5f));
    return s;
}

void set (const Settings& s, juce::PropertiesFile& props)
{
    current() = checked (s);
    MeterDetector::setKind (unit().kind);
    auto& c = current();
    props.setValue ("txMeters", juce::StringArray { juce::String (c.width), c.unit, c.low.toString(), c.mid.toString(), c.high.toString(),
                                                    juce::String (c.midFrom), juce::String (c.highFrom), c.gradient ? "1" : "0" }.joinIntoString (";"));
    changes().sendChangeMessage();
}

void load (juce::PropertiesFile& props)
{
    current() = {};
    const auto v = juce::StringArray::fromTokens (props.getValue ("txMeters"), ";", {});

    if (v.size() == 8)
        current() = checked ({ v[0].getIntValue(), v[1], juce::Colour::fromString (v[2]).withAlpha (1.0f), juce::Colour::fromString (v[3]).withAlpha (1.0f),
                               juce::Colour::fromString (v[4]).withAlpha (1.0f), v[5].getFloatValue(), v[6].getFloatValue(), v[7] == "1" });

    MeterDetector::setKind (unit().kind);
}

static bool isPalette (const Palette& p)
{
    return get().low == juce::Colour (p.low) && get().mid == juce::Colour (p.mid) && get().high == juce::Colour (p.high);
}

static const char* widthNames[] { "Estrecho", "Ancho", "Muy ancho" };

static void addGeneral (AppContext& ctx, juce::PopupMenu& menu, bool channel)
{
    auto& props = ctx.studio.getEngine().getPropertyStorage().getPropertiesFile();
    auto change = [&props] (auto edit) { auto s = get(); edit (s); set (s, props); };
    juce::PopupMenu widths, colours;

    for (int i = 0; i < 3; ++i)
        widths.addItem (widthNames[i], true, get().width == i, [change, i] { change ([i] (auto& s) { s.width = i; }); });

    for (auto& p : palettes())
        colours.addItem (T (p.name), true, isPalette (p), [change, &p]
        {
            change ([&p] (auto& s) { s.low = juce::Colour (p.low); s.mid = juce::Colour (p.mid); s.high = juce::Colour (p.high); });
        });

    menu.addSubMenu ("Ancho de los medidores", widths);
    menu.addSubMenu (channel ? T ("Unidades de los demás canales") : juce::String ("Unidades"), unitMenu ([change] (juce::String id) { change ([id] (auto& s) { s.unit = id; }); }));
    menu.addSubMenu ("Colores", colours);
    menu.addSeparator();
    menu.addItem (T ("Ajustes de medidores…"), [&ctx] { Dialogs::showSettings (ctx, Dialogs::SettingsTab::meters, {}); });
}

void showMenu (AppContext& ctx)
{
    juce::PopupMenu menu;
    addGeneral (ctx, menu, false);
    menu.showMenuAsync ({});
}

//==============================================================================
std::vector<Channel> channelsFor (AppContext& ctx, Channel c)
{
    std::vector<Channel> r;

    if (c.track != nullptr && ctx.selectedTracks != nullptr)
        if (const auto chosen = ctx.selectedTracks(); chosen.contains (c.track))
            for (auto t : chosen) r.push_back ({ &t->edit, t });

    if (r.empty()) r.push_back (c);
    return r;
}

/** Lo que se guarda en un menu o en una ventana: las pistas se cogen, para que no desaparezcan mientras. */
struct Held
{
    explicit Held (AppContext& c, const std::vector<Channel>& l) : ctx (c), list (l), edit (l.front().edit)
    {
        for (auto& i : list) if (i.track != nullptr) tracks.add (i.track);
    }

    bool alive() const
    {
        if (ctx.edit() != edit) return false;
        for (auto& t : tracks) if (te::findTrackForID (*edit, t->itemID) != t) return false;
        return true;
    }

    AppContext& ctx;
    std::vector<Channel> list;
    te::Edit* edit;
    juce::ReferenceCountedArray<te::AudioTrack> tracks;
};

static void apply (const Held& h, const juce::String& unit, std::optional<float> target)
{
    if (! h.alive()) return;
    h.edit->getUndoManager().beginNewTransaction (T ("Medidor del canal"));
    for (auto& c : h.list) setLook (c, unit, target);
}

static te::PluginList& pluginsOf (const Channel& c)     { return c.track != nullptr ? c.track->pluginList : c.edit->getMasterPluginList(); }

static void askNumber (const juce::String& title, const juce::String& text, const juce::String& now, std::function<void (float)> then)
{
    auto* w = new juce::AlertWindow (title, text, juce::MessageBoxIconType::NoIcon);
    w->addTextEditor ("v", now);
    w->addButton (T ("Aceptar"), 1, juce::KeyPress (juce::KeyPress::returnKey));
    w->addButton (T ("Cancelar"), 0, juce::KeyPress (juce::KeyPress::escapeKey));
    w->enterModalState (true, juce::ModalCallbackFunction::create ([w, then] (int r)
    {
        const auto t = w->getTextEditorContents ("v").trim().replaceCharacter (',', '.').replace (juce::String::fromUTF8 ("−"), "-");
        if (r != 0 && t.containsAnyOf ("0123456789")) then (t.getFloatValue());
    }), true);
}

static juce::PopupMenu unitsFor (const Held& h, const Look& l)
{
    juce::PopupMenu r;
    r.addItem (T ("La general (") + T (unit().label) + ")", true, ! l.own, [h] { apply (h, {}, {}); });
    for (juce::PopupMenu::MenuItemIterator i (unitMenu ([h] (juce::String id) { apply (h, id, {}); }, l.own ? l.unit : nullptr)); i.next();)
    {
        auto item = i.getItem();
        if (! l.own) item.isTicked = false;
        r.addItem (item);
    }
    return r;
}

void showUnits (AppContext& ctx, Channel c, juce::Component& target)
{
    juce::PopupMenu general;
    auto& props = ctx.studio.getEngine().getPropertyStorage().getPropertiesFile();
    for (juce::PopupMenu::MenuItemIterator i (unitMenu ([&props] (juce::String id) { auto s = get(); s.unit = id; set (s, props); })); i.next();)
        general.addItem (i.getItem());

    const auto at = juce::PopupMenu::Options().withTargetComponent (&target);
    if (c.edit == nullptr) return general.showMenuAsync (at);

    const Held h (ctx, channelsFor (ctx, c));
    auto menu = unitsFor (h, look (c));
    menu.addSeparator();
    menu.addSubMenu (T ("Cambiar la general, la de todos los medidores"), general);
    menu.showMenuAsync (at);
}

void showMenu (AppContext& ctx, Channel c, juce::Component& target)
{
    if (c.edit == nullptr) return showMenu (ctx);

    const Held h (ctx, channelsFor (ctx, c));
    const auto l = look (c);
    const bool loud = MeterDetector::isLoudness (l.unit->kind);
    const auto unitId = juce::String (l.unit->id);
    juce::PopupMenu menu, targets, ready;
    const auto unitsOfIt = unitsFor (h, l);

    menu.addSectionHeader (h.list.size() > 1 ? juce::String (h.list.size()) + T (" pistas elegidas") : c.track != nullptr ? c.track->getName() : juce::String ("Master"));

    const bool pinned = l.own && stateOf (c).hasProperty (txMeterTarget);
    if (loud) targets.addItem (T ("El de la sesión"), true, l.own && ! pinned, [h, unitId] { apply (h, unitId, {}); });
    else      targets.addItem (T ("Sin objetivo"), true, ! l.target, [h, unitId] { apply (h, unitId, {}); });

    using Kind = MeterDetector::Kind;
    const std::vector<float> values = loud ? std::vector<float> { -8.0f, -14.0f, -16.0f, -18.0f, -23.0f, -27.0f }
                                    : l.unit->kind == Kind::peak || l.unit->kind == Kind::ppmDin ? std::vector<float> { -3.0f, -6.0f, -10.0f, -12.0f, -18.0f }
                                    : l.unit->kind == Kind::rms ? std::vector<float> { -12.0f, -16.0f, -18.0f, -20.0f, -23.0f }
                                    : std::vector<float> { (float) -l.unit->offset };
    for (float v : values)
        targets.addItem (targetText ({ l.unit, true, v, {} }), true, pinned && std::abs (*l.target - v) < 0.05f, [h, unitId, v] { apply (h, unitId, v); });

    targets.addSeparator();
    targets.addItem (T ("Otro valor…"), [h, unitId, u = l.unit, now = l.target ? numberText (*l.unit, *l.target) : juce::String()]
    {
        askNumber (T ("Objetivo del medidor"), T (u->name), now, [h, unitId, u] (float v) { apply (h, unitId, juce::jlimit (-60.0f, 0.0f, v - (float) u->offset)); });
    });

    for (auto& p : presets())
        ready.addItem (T (p.name), true, l.own && unitId == p.unit && (p.target ? pinned && std::abs (*l.target - *p.target) < 0.05f : ! pinned),
                       [h, &p] { apply (h, p.unit, p.target); });

    menu.addSubMenu (T ("Unidad: ") + (l.own ? T (l.unit->label) : T ("la general")), unitsOfIt);
    menu.addSubMenu (T ("Objetivo: ") + targetText (l), targets);
    menu.addSubMenu (T ("Preajustes"), ready);
    menu.addItem (T ("Ajustar al objetivo"), std::any_of (h.list.begin(), h.list.end(), [] (auto& x) { return look (x).target.has_value(); }), false,
                  [h] { if (h.alive()) fit (h.ctx, h.list); });

    const float gain = TrackGain::get (pluginsOf (c));
    auto setGain = [h] (float db)
    {
        if (! h.alive()) return;
        h.edit->getUndoManager().beginNewTransaction (T ("Ganancia de entrada"));
        for (auto& x : h.list) TrackGain::set (pluginsOf (x), db);
    };
    menu.addItem (T ("Ganancia de entrada: ") + Fmt::db (gain).replaceCharacter ('.', ',') + T (" dB…"), [setGain, gain]
    {
        askNumber (T ("Ganancia de entrada"), T ("Antes de los plugins, aparte del fader. De -24 a 24 dB:"), juce::String (gain, 1).replaceCharacter ('.', ','), setGain);
    });
    if (std::any_of (h.list.begin(), h.list.end(), [] (auto& x) { return TrackGain::get (pluginsOf (x)) != 0.0f; }))
        menu.addItem (T ("Quitar la ganancia de entrada"), [setGain] { setGain (0.0f); });

    menu.addSeparator();
    addGeneral (ctx, menu, true);
    menu.showMenuAsync (juce::PopupMenu::Options().withDeletionCheck (target));
}

void fit (AppContext& ctx, const std::vector<Channel>& channels)
{
    auto e = ctx.edit();
    std::vector<TrackGain::Item> items;

    for (auto& c : channels)
        if (const auto l = look (c); c.edit == e && l.target && (c.track == nullptr || ! Reference::is (*c.track)))
            items.push_back ({ c.track, l.unit->kind, *l.target });

    if (e == nullptr || items.empty())
        return;

    if (e->getTransport().isRecording())
        return notice (juce::MessageBoxIconType::InfoIcon, T ("Ajustar al objetivo"), T ("Se está grabando. Para primero la grabación."));

    const auto r = TrackGain::fit (*e, items);

    if (r.cancelled) return;
    if (r.failed)
        return notice (juce::MessageBoxIconType::WarningIcon, T ("Ajustar al objetivo"), T ("No se ha podido medir. No se ha cambiado nada."));

    juce::StringArray silent, stuck;
    for (auto& o : r.items)
        if (o.silent)       silent.add (o.name);
        else if (o.stuck)   stuck.add (o.name + T (": se queda en ") + juce::String (o.after, 1).replaceCharacter ('.', ',') + T (", con ") + Fmt::db (o.gain).replaceCharacter ('.', ',') + " dB");

    juce::String text;
    if (! silent.isEmpty()) text << T ("No suena nada, y no se han tocado: ") << silent.joinIntoString (", ") << T (".\nMira si están en silencio, o si hay otra pista en solo.");
    if (! stuck.isEmpty())
        text << (text.isEmpty() ? "" : "\n\n") << T ("No llegan al objetivo:\n") << stuck.joinIntoString ("\n")
             << T ("\nLa ganancia no pasa de 24 dB, y un limitador o un compresor pueden no dejar subir más. Para eso está el fader.");
    if (text.isNotEmpty())
        notice (juce::MessageBoxIconType::InfoIcon, T ("Ajustar al objetivo"), text);
}
} // namespace MeterStyle

//==============================================================================
struct MeterSettings::ColourButton : juce::Button, private juce::ChangeListener
{
    ColourButton (juce::String t, juce::Colour MeterStyle::Settings::* f, AppContext& c) : Button (t), field (f), ctx (c) {}

    void paintButton (juce::Graphics& g, bool over, bool) override
    {
        auto r = getLocalBounds().toFloat().reduced (1.0f);
        const auto c = MeterStyle::get().*field;
        g.setColour (c);
        g.fillRoundedRectangle (r, 4.0f);
        g.setColour (over ? juce::Colours::white : txui::border);
        g.drawRoundedRectangle (r, 4.0f, 1.0f);
        g.setColour (c.getPerceivedBrightness() > 0.62f ? juce::Colour (0xff101215) : juce::Colours::white);
        g.setFont (juce::FontOptions (14.0f, juce::Font::bold));
        g.drawText (getName(), r, juce::Justification::centred);
    }

    void clicked() override
    {
        auto sel = std::make_unique<juce::ColourSelector> (juce::ColourSelector::showColourAtTop | juce::ColourSelector::showSliders | juce::ColourSelector::showColourspace);
        sel->setCurrentColour (MeterStyle::get().*field, juce::dontSendNotification);
        sel->addChangeListener (this);
        sel->setSize (300, 280);
        juce::CallOutBox::launchAsynchronously (std::move (sel), getScreenBounds(), nullptr);
    }

    void changeListenerCallback (juce::ChangeBroadcaster* b) override
    {
        if (auto sel = dynamic_cast<juce::ColourSelector*> (b))
        {
            auto s = MeterStyle::get();
            s.*field = sel->getCurrentColour().withAlpha (1.0f);
            MeterStyle::set (s, ctx.studio.getEngine().getPropertyStorage().getPropertiesFile());
            if (onChanged) onChanged();
        }
    }

    std::function<void()> onChanged;
    juce::Colour MeterStyle::Settings::* field;
    AppContext& ctx;
};

namespace
{
    /** Sube y baja sola por toda la escala para ver los colores. */
    struct Preview : juce::Component
    {
        Preview()
        {
            meter.source = [this] (int c)
            {
                phase += 0.012f;
                return juce::jmap (0.5f + 0.5f * std::sin (phase + (float) c * 0.4f), -50.0f, 1.0f);
            };
            meter.reading = [this] (int c) { return juce::jmap (0.5f + 0.5f * std::sin (phase + (float) c * 0.4f), MeterStyle::unit().bottom, MeterStyle::unit().top - 2.0f); };
            addAndMakeVisible (meter);
        }

        void resized() override
        {
            meter.setBounds (getLocalBounds().withSizeKeepingCentre (MeterStyle::channelWidth(), getHeight()));
        }

        LevelMeter meter;
        float phase = 0.0f;
    };
}

MeterSettings::MeterSettings (AppContext& c) : ctx (c)
{
    for (int i = 0; i < 3; ++i) width.addItem (MeterStyle::widthNames[i], i + 1);
    juce::String group;
    for (auto& u : MeterStyle::units())
    {
        if (group != u.group) unit.addSectionHeading (T (u.group));
        group = u.group;
        unit.addItem (T (u.name), unit.getNumItems() + 1);
    }

    for (auto& p : MeterStyle::palettes()) palette.addItem (T (p.name), palette.getNumItems() + 1);

    for (auto* s : { &mid, &high })
    {
        s->setSliderStyle (juce::Slider::LinearHorizontal);
        s->setTextBoxStyle (juce::Slider::TextBoxRight, false, 60, 24);
        s->setRange (s == &mid ? -50.0 : -49.0, s == &mid ? -1.0 : 0.0, 0.5);
        s->onValueChange = [this] { apply(); };
    }

    colours.add (new ColourButton ("Normal", &MeterStyle::Settings::low, c));
    colours.add (new ColourButton ("Aviso", &MeterStyle::Settings::mid, c));
    colours.add (new ColourButton ("Peligro", &MeterStyle::Settings::high, c));
    for (auto b : colours) { b->onChanged = [this] { refresh(); }; addAndMakeVisible (b); }

    width.onChange = unit.onChange = [this] { apply(); };
    palette.onChange = [this]
    {
        const int i = palette.getSelectedItemIndex();
        if (! juce::isPositiveAndBelow (i, (int) MeterStyle::palettes().size())) return;
        auto& p = MeterStyle::palettes()[(size_t) i];
        auto s = MeterStyle::get();
        s.low = juce::Colour (p.low); s.mid = juce::Colour (p.mid); s.high = juce::Colour (p.high);
        MeterStyle::set (s, ctx.studio.getEngine().getPropertyStorage().getPropertiesFile());
        refresh();
    };
    gradient.onClick = [this] { apply(); };
    info.setText (T ("Valen para todos los canales, el master y la escucha. En RMS y K-System, la raya blanca es el pico. En LUFS, "
                     "el amarillo marca el objetivo de la sesión (±1 LU). K-System, VU y PPM traen sus propias zonas de color. La luz de arriba avisa de que se ha llegado a 0 dBFS (clic en el medidor: apagarla)."), juce::dontSendNotification);
    info.setColour (juce::Label::textColourId, txui::dim);
    info.setJustificationType (juce::Justification::topLeft);
    preview = std::make_unique<Preview>();

    for (juce::Component* k : { (juce::Component*) &widthLabel, (juce::Component*) &unitLabel, (juce::Component*) &paletteLabel, (juce::Component*) &midLabel, (juce::Component*) &highLabel,
                                (juce::Component*) &info, (juce::Component*) &width, (juce::Component*) &unit, (juce::Component*) &palette, (juce::Component*) &mid,
                                (juce::Component*) &high, (juce::Component*) &gradient, preview.get() })
        addAndMakeVisible (k);

    refresh();
}

MeterSettings::~MeterSettings() = default;

void MeterSettings::apply()
{
    auto s = MeterStyle::get();
    s.width = juce::jmax (0, width.getSelectedItemIndex());
    s.unit = MeterStyle::units()[(size_t) juce::jmax (0, unit.getSelectedItemIndex())].id;
    s.midFrom = (float) mid.getValue();
    s.highFrom = (float) high.getValue();
    s.gradient = gradient.getToggleState();
    MeterStyle::set (s, ctx.studio.getEngine().getPropertyStorage().getPropertiesFile());
    refresh();
}

void MeterSettings::refresh()
{
    auto& s = MeterStyle::get();
    width.setSelectedItemIndex (s.width, juce::dontSendNotification);
    unit.setSelectedItemIndex ((int) (&MeterStyle::unit() - MeterStyle::units().data()), juce::dontSendNotification);
    for (auto* k : { &mid, &high }) k->setEnabled (MeterStyle::unit().midFrom == MeterStyle::unit().highFrom && ! MeterDetector::isLoudness (MeterStyle::unit().kind));
    mid.setValue (s.midFrom, juce::dontSendNotification);
    high.setValue (s.highFrom, juce::dontSendNotification);
    gradient.setToggleState (s.gradient, juce::dontSendNotification);
    palette.setSelectedId (0, juce::dontSendNotification);
    palette.setTextWhenNothingSelected ("Propios");

    for (size_t i = 0; i < MeterStyle::palettes().size(); ++i)
        if (MeterStyle::isPalette (MeterStyle::palettes()[i]))
            palette.setSelectedId ((int) i + 1, juce::dontSendNotification);

    preview->resized();
    repaint();
}

void MeterSettings::resized()
{
    auto r = getLocalBounds().reduced (18);
    preview->setBounds (r.removeFromRight (110));
    r.removeFromRight (20);

    auto line = [&r] (juce::Component& l, juce::Component& c)
    {
        auto row = r.removeFromTop (30);
        l.setBounds (row.removeFromLeft (150));
        c.setBounds (row.reduced (0, 1));
        r.removeFromTop (8);
    };
    line (widthLabel, width);
    line (unitLabel, unit);
    line (paletteLabel, palette);

    auto row = r.removeFromTop (32).withTrimmedLeft (150);
    const int w = row.getWidth() / 3;
    for (auto b : colours) b->setBounds (row.removeFromLeft (w).reduced (2, 0));
    r.removeFromTop (8);
    line (midLabel, mid);
    line (highLabel, high);
    gradient.setBounds (r.removeFromTop (30).withTrimmedLeft (146));
    r.removeFromTop (12);
    info.setBounds (r.removeFromTop (130));
}

} // namespace txs
