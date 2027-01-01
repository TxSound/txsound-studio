#include "Templates.h"
#include "TrackHelpers.h"
#include "Folders.h"
#include "PluginShelf.h"
#include "Routing.h"
#include "Sidechain.h"
#include "Stems.h"
#include "TrackGroups.h"
#include "Basics.h"
#include "SessionTimecode.h"
#include "ui/Text.h"

using tx::T;

namespace txs::Templates
{

static const juce::Identifier noLoudId ("txNoLoudnessTarget"), loudId ("txLoudnessTarget"), tpId ("txTruePeak"), normId ("txLoudnessNorm"),
                              templateId ("txTemplate");

namespace col
{
    constexpr juce::uint32 voz = 0xff3cc8e6, musica = 0xff9b7be8, fx = 0xfff29a3c,
                           bat = 0xffe5533d, bajo = 0xff52c48a, gtr = 0xffe8c547, total = 0xff4f8fe0, rev = 0xff9b6fd6, stems = 0xff8a93a0, guia = 0xff8c6f6f;
}

/** Los mismos instrumentos para grabar y para mezclar. Al mezclar, cada uno lleva en su carpeta sus efectos, con el fader abajo:
    al abrir no suena nada procesado, y para oirlos basta con subir un fader. */
static std::vector<TrackDef> bandTracks (bool mix)
{
    using enum Type;
    constexpr float down = -100.0f;
    const auto reverb = BasicReverb::xmlTypeName, delay = BasicDelay::xmlTypeName, comp = BasicCompressor::xmlTypeName;
    std::vector<TrackDef> r;
    auto add = [&r] (TrackDef d) { r.push_back (std::move (d)); };
    auto fx1 = [&] (const char* name, const char* into, const char* plugin, const char* preset) { add (TrackDef { T (name), fx, col::rev, T (into) }.at (down).fxOf (plugin, preset)); };

    add ({ T ("Batería"), folder, col::bat });
    for (auto [n, pan, pair] : { std::tuple { "Bombo in", 0.0f, "" }, { "Bombo out", 0.0f, "" }, { "Caja arriba", 0.0f, "" }, { "Caja abajo", 0.0f, "" }, { "Hi-hat", 0.0f, "" },
                                 { "Tom 1", 0.0f, "" }, { "Tom 2", 0.0f, "" }, { "Tom base", 0.0f, "" }, { "OH L", -1.0f, "OH" }, { "OH R", 1.0f, "OH" }, { "Room L", -1.0f, "Room" }, { "Room R", 1.0f, "Room" } })
    {
        auto d = TrackDef { T (n), mono, col::bat, T ("Batería") }.side (pan, pair);
        const juce::String name (n);
        if (mix) d = d.send ("Batería paralelo");
        if (mix && (name.startsWith ("Caja") || name.startsWith ("Tom"))) d = d.send ("Batería room corta", -6.0f);
        add (d);
    }
    if (mix) { fx1 ("Batería paralelo", "Batería", comp, "Paralelo, muy comprimido"); fx1 ("Batería room corta", "Batería", reverb, "Room corta para FX"); }

    auto amp = [&] (const juce::String& name, const juce::String& into, juce::uint32 colour)
    {
        for (auto* n : { " DI", " on axis", " off axis" })
        {
            TrackDef d { name + n, mono, colour, into };
            if (mix) d = into == "Bajo" ? d.send ("Bajo paralelo") : d.send ("Guitarras reverb corta", -6.0f).send ("Guitarras delay", -6.0f);
            add (d);
        }
    };
    add ({ T ("Bajo"), folder, col::bajo });
    amp ("Bajo", "Bajo", col::bajo);
    if (mix) fx1 ("Bajo paralelo", "Bajo", comp, "Paralelo, muy comprimido");

    if (mix) add ({ T ("Guitarras"), folder, col::gtr });
    for (auto* g : { "Guitarra 1", "Guitarra 2" })
    {
        if (! mix) add ({ g, folder, col::gtr });
        amp (g, mix ? juce::String ("Guitarras") : juce::String (g), col::gtr);
    }
    if (mix) { fx1 ("Guitarras reverb corta", "Guitarras", reverb, "Room corta para FX"); fx1 ("Guitarras delay", "Guitarras", delay, "Para pista FX (100 %)"); }

    if (mix) add ({ T ("Teclas"), folder, col::musica });
    add ({ T ("Teclados"), stereo, col::musica, mix ? T ("Teclas") : juce::String() });

    for (auto [name, into] : { std::pair { "Voz", "Voces" }, { "Coros", "Coros" } })
    {
        const bool lead = juce::String (name) == "Voz";
        add ({ T (into), folder, col::voz });
        for (auto* n : { " dinámico", " condensador" })
        {
            TrackDef d { T (name) + T (n), mono, col::voz, T (into) };
            if (! mix) d = d.send ("Reverb de escucha", lead ? -10.0f : -14.0f);
            else if (lead) d = d.send ("Voz reverb", -6.0f).send ("Voz delay", -6.0f).send ("Voz paralelo");
            else d = d.send ("Coros reverb", -6.0f);
            add (d);
        }
        if (mix && lead) { fx1 ("Voz reverb", "Voces", reverb, "Para pista FX (100 %)"); fx1 ("Voz delay", "Voces", delay, "Para pista FX (100 %)"); fx1 ("Voz paralelo", "Voces", comp, "Paralelo, muy comprimido"); }
        if (mix && ! lead) fx1 ("Coros reverb", "Coros", reverb, "Para pista FX (100 %)");
    }

    if (! mix)
    {
        add (TrackDef { T ("Referencia"), stereo, col::guia }.only (TrackDef::Heard::listen).say ("La maqueta o la guía. Se oye al grabar; no va al master ni se exporta."));
        add (TrackDef { T ("Claqueta"), mono, col::guia }.only (TrackDef::Heard::listen).say ("Para una claqueta en archivo. El metrónomo suena aparte."));
        add (TrackDef { T ("Reverb de escucha"), fx, col::rev }.only (TrackDef::Heard::listen).fxOf (reverb, "Placa corta para la escucha").say ("Para que quien canta esté a gusto. No se graba ni se exporta."));
    }
    return r;
}

const std::vector<Template>& getAll()
{
    using enum Type;
    static const TrackDef dryStem = TrackDef { T ("Stem Música sin ducking"), fx, col::musica, T ("Stems") }.only (TrackDef::Heard::none).say ("La misma música, antes del Ducker. No va al master."),
                          meStem = TrackDef { T ("Stem M+E"), fx, col::fx, T ("Stems") }.only (TrackDef::Heard::none).say ("Música, efectos y ambientes, sin voces. No va al master.");

    static const std::vector<Template> all
    {
        { T ("vacia"), T ("Sesión vacía"),
          T ("Sin pistas. Crea tú las pistas que necesites."),
          {}, 120.0, false, -16.0f, -1.0f, T ("Locución / podcast (-16 LUFS)") },

        { T ("voz"), T ("Voz"),
          T ("Una pista mono para grabar una voz (locución, canción o doblaje) y editarla."),
          { { T ("Voz"), mono, col::voz } },
          120.0, false, -16.0f, -1.0f, T ("Locución / podcast (-16 LUFS)") },

        { T ("podcast"), T ("Podcast"),
          T ("Dos voces y, por parejas, efectos, música y otros. La música baja sola cuando alguien habla."),
          { { T ("Voz 1"), mono, col::voz, T ("Stem Voces") }, { T ("Voz 2"), mono, col::voz, T ("Stem Voces") },
            { T ("Efectos 1"), stereo, col::fx, T ("Stem Efectos") }, { T ("Efectos 2"), stereo, col::fx, T ("Stem Efectos") },
            { T ("Música 1"), stereo, col::musica, T ("Stem Música") }, { T ("Música 2"), stereo, col::musica, T ("Stem Música") },
            { T ("Otros 1"), stereo, col::total, T ("Stem Otros") }, { T ("Otros 2"), stereo, col::total, T ("Stem Otros") },
            { T ("Stems"), folder, col::stems },
            { T ("Stem Voces"), group, col::voz, T ("Stems") }, { T ("Stem Efectos"), group, col::fx, T ("Stems") },
            { T ("Stem Música"), group, col::musica, T ("Stems") }, { T ("Stem Otros"), group, col::total, T ("Stems") } },
          120.0, false, -16.0f, -1.0f, T ("Podcast (-16 LUFS)"), false,
          { T ("Stem Música"), { T ("Voz 1"), T ("Voz 2") } } },

        { T ("banda"), T ("Banda (grabar)"),
          T ("Para grabar una banda: batería de doce micros, y bajo y guitarras con DI y dos micros. Con metrónomo, y una reverb que solo se oye en la escucha."),
          bandTracks (false),
          120.0, true, -14.0f, -1.0f, T ("Música en plataformas (-14 LUFS)"), true },

        { T ("mezcla"), T ("Mezcla musical"),
          T ("Para importar un multipista y mezclarlo. Cada instrumento, en su carpeta con sus efectos. Los efectos llegan con el fader abajo: súbelo y se oyen."),
          bandTracks (true),
          120.0, false, -14.0f, -1.0f, T ("Música en plataformas (-14 LUFS)"), true },

        { T ("spot"), T ("Spot o promo de TV"),
          T ("Pieza de emisión en timecode, con sus stems en una carpeta. La música baja sola con la voz, y aparte se puede sacar la música sin ducking."),
          { { T ("Totales"), stereo, col::total, T ("Stem Totales") }, { T ("Totales 2"), stereo, col::total, T ("Stem Totales") },
            TrackDef { T ("Totales VO"), stereo, col::total, T ("Stem Totales") }.at (-12.0f).say ("Versión original, 12 dB por debajo de su doblaje."),
            { T ("Locución"), mono, col::voz, T ("Stem Locución") },
            TrackDef { T ("Locución versiones"), mono, col::voz, T ("Stem Locución") }.say ("Lo que cambia entre versiones: cierres, fechas."),
            TrackDef { T ("Locución de referencia"), stereo, col::guia }.only (TrackDef::Heard::listen).say ("Se oye y no llega a la mezcla ni se exporta."),
            { T ("Efectos"), stereo, col::fx, T ("Stem Efectos") }, { T ("Efectos 2"), stereo, col::fx, T ("Stem Efectos") },
            { T ("Música"), stereo, col::musica, T ("Stem Música") }, { T ("Música 2"), stereo, col::musica, T ("Stem Música") },
            { T ("Stems"), folder, col::stems },
            { T ("Stem Totales"), group, col::total, T ("Stems") }, { T ("Stem Locución"), group, col::voz, T ("Stems") },
            { T ("Stem Efectos"), group, col::fx, T ("Stems") }, { T ("Stem Música"), group, col::musica, T ("Stems") },
            dryStem },
          120.0, false, -23.0f, -1.0f, T ("Emisión TV, EBU R128 (-23 LUFS, -1 dBTP)"), false,
          { T ("Stem Música"), { T ("Stem Locución"), T ("Stem Totales") } }, { dryStem.name } },

        { T ("cuna"), T ("Cuña de radio"),
          T ("Totales, voz, efectos y música para una cuña de 20 o 30 segundos. La música baja sola con la voz."),
          { { T ("Totales"), stereo, col::total }, { T ("Locución"), mono, col::voz },
            TrackDef { T ("Locución versiones"), mono, col::voz }.say ("Lo que cambia entre versiones: cierres, fechas."),
            { T ("Efectos"), stereo, col::fx }, { T ("Música"), stereo, col::musica } },
          120.0, false, -18.0f, -1.0f, T ("Cuña de radio (-18 LUFS)"), false,
          { T ("Música"), { T ("Totales"), T ("Locución"), T ("Locución versiones") } } },

        { T ("documental"), T ("Documental"),
          T ("Pieza larga en timecode, con un stem de cada familia. La música baja sola con las voces. Aparte, música sin ducking y M+E."),
          { { T ("Narración"), mono, col::voz, T ("Stem Narrador") }, { T ("Entrevista 1"), mono, col::total, T ("Stem Diálogos") }, { T ("Entrevista 2"), mono, col::total, T ("Stem Diálogos") },
            TrackDef { T ("Sonido directo"), stereo, col::gtr, T ("Stem Diálogos") }.say ("Va con los diálogos: puede llevar voces, y el M+E no lleva ninguna."),
            { T ("Ambientes"), stereo, col::bajo, T ("Stem Efectos") },
            { T ("Efectos 1"), stereo, col::fx, T ("Stem Efectos") }, { T ("Efectos 2"), stereo, col::fx, T ("Stem Efectos") },
            { T ("Música 1"), stereo, col::musica, T ("Stem Música") }, { T ("Música 2"), stereo, col::musica, T ("Stem Música") },
            { T ("Stems"), folder, col::stems },
            { T ("Stem Narrador"), group, col::voz, T ("Stems") }, { T ("Stem Diálogos"), group, col::total, T ("Stems") },
            { T ("Stem Efectos"), group, col::fx, T ("Stems") }, { T ("Stem Música"), group, col::musica, T ("Stems") },
            dryStem, meStem },
          120.0, false, -23.0f, -1.0f, T ("Emisión TV, EBU R128 (-23 LUFS, -1 dBTP)"), false,
          { T ("Stem Música"), { T ("Narración"), T ("Entrevista 1"), T ("Entrevista 2") } }, { dryStem.name, meStem.name, { T ("Stem Efectos") } } },

        { T ("programa"), T ("Programa de TV"),
          T ("Programa en timecode: locutor, diálogos, totales, ambientes y música. La música baja sola con las voces. Aparte, música sin ducking y M+E."),
          { { T ("Locutor"), mono, col::voz, T ("Stem Diálogos") },
            { T ("Diálogos 1"), mono, col::voz, T ("Stem Diálogos") }, { T ("Diálogos 2"), mono, col::voz, T ("Stem Diálogos") }, { T ("Diálogos 3"), mono, col::voz, T ("Stem Diálogos") },
            { T ("Totales 1"), stereo, col::total, T ("Stem Diálogos") }, { T ("Totales 2"), stereo, col::total, T ("Stem Diálogos") },
            { T ("Ambientes 1"), stereo, col::bajo, T ("Stem Efectos") }, { T ("Ambientes 2"), stereo, col::bajo, T ("Stem Efectos") },
            { T ("Música 1"), stereo, col::musica, T ("Stem Música") }, { T ("Música 2"), stereo, col::musica, T ("Stem Música") },
            { T ("Stems"), folder, col::stems },
            { T ("Stem Diálogos"), group, col::voz, T ("Stems") }, { T ("Stem Efectos"), group, col::fx, T ("Stems") }, { T ("Stem Música"), group, col::musica, T ("Stems") },
            meStem, dryStem },
          120.0, false, -23.0f, -1.0f, T ("Emisión TV, EBU R128 (-23 LUFS, -1 dBTP)"), false,
          { T ("Stem Música"), { T ("Stem Diálogos") } }, { dryStem.name, meStem.name, { T ("Stem Efectos") } } },
    };

    return all;
}

const Template* find (const juce::String& id)
{
    for (auto& t : getAll())
        if (t.id == id)
            return &t;

    return nullptr;
}

juce::String describe (const Template& t)
{
    juce::String s;
    auto line = [&] (const juce::String& title, std::initializer_list<Type> types, bool apart = false)
    {
        juce::StringArray names;

        for (auto& d : t.tracks)
            if (std::find (types.begin(), types.end(), d.type) != types.end() && (d.heard != TrackDef::Heard::none) == ! apart && ! (d.type == Type::folder && d.name == "Stems"))
                names.add (d.name);

        if (! names.isEmpty())
            s << title << names.joinIntoString (", ") << "\n";
    };

    line (T ("Pistas mono: "), { Type::mono });
    line (T ("Pistas estéreo: "), { Type::stereo });
    line ("Carpetas: ", { Type::folder });
    line (T ("Stems: "), { Type::group });
    line (T ("Stems que no van al master: "), { Type::fx }, true);
    line (T ("Efectos por envío: "), { Type::fx });

    if (t.ducking.track.isNotEmpty())
        s << T ("Ducking: TxSound Ducker en ") << t.ducking.track << T (", con la llave de ") << (t.ducking.voices.size() > 1 ? t.ducking.voices.joinIntoString (", ", 0, t.ducking.voices.size() - 1) + " y " + t.ducking.voices.strings.getLast() : t.ducking.voices.joinIntoString ({})) << "\n";

    return s;
}

std::unique_ptr<juce::PluginDescription> findDucker (te::Engine& engine)
{
    std::unique_ptr<juce::PluginDescription> found;

    // El normal antes que el Pro: es el que tienen los alumnos, y la sesion se abre igual en todos los equipos
    for (auto& d : PluginShelf::available (engine))
        if (d.name == "TxSound Ducker" || (d.name == "TxSound Ducker Pro" && found == nullptr))
            found = std::make_unique<juce::PluginDescription> (d);

    return found;
}

static te::AudioTrack* byName (te::Edit& edit, const juce::String& name)
{
    for (auto t : te::getAudioTracks (edit))
        if (t->getName() == name)
            return t;

    return nullptr;
}

/** Bus «Llave» con las voces, y el Ducker en la musica. Sin Ducker, el bus queda hecho igualmente. */
static juce::String applyDucking (te::Edit& edit, const Ducking& d)
{
    auto music = byName (edit, d.track);
    auto bus = music != nullptr ? Routing::addKeyBus (edit) : nullptr;

    if (bus == nullptr)
        return {};

    for (auto& v : d.voices)
        if (auto voice = byName (edit, v))
            Routing::addSend (*voice, *bus);

    if (auto desc = findDucker (edit.engine))
        if (auto plugin = edit.getPluginCache().createNewPlugin (te::ExternalPlugin::xmlTypeName, *desc))
        {
            TrackHelpers::insertPluginAt (music->pluginList, plugin, 0, false);

            if (Sidechain::setSource (*plugin, bus))
                return {};

            plugin->removeFromParent();
            return T ("TxSound Ducker está instalado, pero no se ha podido abrir. La sesión tiene ya el bus «") + bus->getName()
                    + T ("» con las voces: cuando funcione, ponlo en la pista ") + d.track + T (" y elige «") + bus->getName()
                    + T ("» en Llave (clic derecho en el insert).");
        }

    return T ("No se ha encontrado TxSound Ducker, que es el que baja la música cuando hablan. Instálalo, o búscalo en Archivo > Ajustes > Plugins si ya lo tienes.\n\n"
              "La sesión tiene ya el bus «") + bus->getName() + T ("» con las voces: después, pon el Ducker en la pista ") + d.track
            + T (" y elige «") + bus->getName() + T ("» en Llave (clic derecho en el insert).");
}

/** La musica sin ducking y el M+E: la musica les llega antes del Ducker; lo demas, como sale de su stem. */
static void applyExtra (te::Edit& edit, te::AudioTrack& music, const Extra& x)
{
    for (auto& name : { x.me, x.dry })
        if (auto* to = byName (edit, name); to != nullptr && name.isNotEmpty())
            if (auto* s = Routing::addSend (music, *to)) Stems::setBeforeInserts (*s);

    if (auto* me = byName (edit, x.me); me != nullptr && x.me.isNotEmpty())
    {
        Stems::setMe (*me, music);
        for (auto& from : x.meFrom)
            if (auto* t = byName (edit, from)) Routing::addSend (*t, *me);
    }
}

juce::String idOf (const te::Edit& edit)    { return edit.state[templateId].toString(); }

juce::String apply (te::Edit& edit, const juce::String& id)
{
    auto t = find (id);

    if (t == nullptr)
        t = find ("vacia");

    edit.state.setProperty (templateId, t->id, nullptr);

    if (auto tempo = edit.tempoSequence.getTempo (0))
        tempo->setBpm (t->bpm);

    edit.clickTrackEnabled = t->click;
    edit.clickTrackEmphasiseBars = true;

    // Una sesion nueva de Tracktion trae una pista por defecto: se parte de cero
    for (auto existing : te::getAudioTracks (edit))
        edit.deleteTrack (existing);

    for (auto& def : t->tracks)
    {
        te::AudioTrack* track = nullptr;

        switch (def.type)
        {
            case Type::mono:
            case Type::stereo:  track = TrackHelpers::addAudioTrack (edit, def.type == Type::stereo, def.name, juce::Colour (def.colour)); break;
            case Type::fx:      track = Routing::addFxTrack (edit, def.name); break;
            case Type::group:   track = Routing::addGroupTrack (edit, def.name); break;
            case Type::folder:  track = Folders::add (edit, def.name); break;
        }

        if (track == nullptr)
            continue;

        track->setColour (juce::Colour (def.colour));

        if (def.insert != nullptr)
            if (auto plugin = edit.getPluginCache().createNewPlugin (def.insert, {}))
            {
                TrackHelpers::insertPluginAt (track->pluginList, plugin, 0, false);

                // Por envio: solo la senal con efecto; la directa ya suena en la pista. El ultimo ajuste es el de las pistas FX
                if (auto b = dynamic_cast<BasicPlugin*> (plugin.get()))
                {
                    auto* chosen = &b->info().presets.back();
                    if (def.preset != nullptr)
                        for (auto& x : b->info().presets) if (juce::String::fromUTF8 (def.preset) == juce::String::fromUTF8 (x.name)) chosen = &x;
                    b->apply (*chosen);
                }
            }
    }

    // Salidas y envios, con todas las pistas ya creadas
    for (auto& def : t->tracks)
    {
        auto track = byName (edit, def.name);

        if (track == nullptr)
            continue;

        if (auto dest = def.into.isNotEmpty() ? byName (edit, def.into) : nullptr)
        {
            if (Folders::isFolder (*dest))
                Folders::moveInto (*track, dest);
            else
                Routing::setOutput (*track, { Routing::Output::Type::group, dest->itemID.toString(), dest->getName() });
        }

        if (auto dest = def.sendTo.isNotEmpty() ? byName (edit, def.sendTo) : nullptr)
            if (auto send = Routing::addSend (*track, *dest))
                send->setGainDb (def.sendDb);

        for (auto& s : def.more)
            if (auto dest = byName (edit, s.to))
                if (auto send = Routing::addSend (*track, *dest))
                    send->setGainDb (s.db);

        if (def.heard != TrackDef::Heard::normal)
            Routing::setOutput (*track, { def.heard == TrackDef::Heard::listen ? Routing::Output::Type::listen : Routing::Output::Type::none, {}, {} });

        if (auto* v = track->getVolumePlugin())
        {
            if (def.level != 0.0f) v->setVolumeDb (def.level);
            if (def.pan != 0.0f) v->setPan (def.pan);
        }

        if (def.note.isNotEmpty()) track->state.setProperty ("txComment", def.note, nullptr);
        if (def.type == Type::folder && def.name == "Stems") Stems::setFolder (*track, true);
    }

    // Las parejas de micros, enlazadas
    juce::StringArray pairs;
    for (auto& def : t->tracks) if (def.pair.isNotEmpty()) pairs.addIfNotAlreadyThere (def.pair);
    for (auto& p : pairs)
    {
        TrackGroups::Tracks members;
        for (auto& def : t->tracks) if (def.pair == p) if (auto* x = byName (edit, def.name)) members.add (x);
        TrackGroups::create (edit, members, p);
    }

    const auto warning = t->ducking.track.isNotEmpty() ? applyDucking (edit, t->ducking) : juce::String();
    if (auto* music = byName (edit, t->ducking.track)) applyExtra (edit, *music, t->extra);

    // Master a 0 dB, como en Pro Tools y Nuendo (Tracktion lo crea a -3 dB)
    if (auto mv = edit.getMasterVolumePlugin())
        mv->setVolumeDb (0.0f);

    setLoudnessTarget (edit, t->loudnessTarget, t->truePeakCeiling, t->loudnessNorm);
    SessionTc::setDisplay (edit, t->barsDisplay ? SessionTc::Display::bars : SessionTc::Display::timecode);
    edit.getUndoManager().clearUndoHistory();
    return warning;
}

float getLoudnessTarget (te::Edit& e)        { return (float) e.state.getProperty (loudId, -16.0f); }
float getTruePeakCeiling (te::Edit& e)       { return (float) e.state.getProperty (tpId, -1.0f); }
juce::String getLoudnessNorm (te::Edit& e)   { return e.state.getProperty (normId, T ("Locución / podcast (-16 LUFS)")).toString(); }

void setLoudnessTarget (te::Edit& e, float lufs, float tp, const juce::String& norm)
{
    e.state.setProperty (loudId, lufs, nullptr);
    e.state.setProperty (tpId, tp, nullptr);
    e.state.setProperty (normId, norm, nullptr);
    e.state.removeProperty (noLoudId, nullptr);
}

bool hasLoudnessTarget (te::Edit& e)         { return ! (bool) e.state[noLoudId]; }

void setNoLoudnessTarget (te::Edit& e, float tp)
{
    e.state.setProperty (tpId, tp, nullptr);
    e.state.setProperty (noLoudId, true, nullptr);
}

} // namespace txs::Templates
