#include "Templates.h"
#include "TrackHelpers.h"
#include "Folders.h"
#include "PluginShelf.h"
#include "Routing.h"
#include "Sidechain.h"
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
                           bat = 0xffe5533d, bajo = 0xff52c48a, gtr = 0xffe8c547, total = 0xff4f8fe0, rev = 0xff9b6fd6;
}

const std::vector<Template>& getAll()
{
    using enum Type;
    const auto reverb = BasicReverb::xmlTypeName;
    const auto delay = BasicDelay::xmlTypeName;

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
          T ("Dos locutores en mono y la música en estéreo, que baja sola cuando alguien habla."),
          { { T ("Locutor 1"), mono, col::voz, T ("Voces") }, { T ("Locutor 2"), mono, col::voz, T ("Voces") },
            { T ("Música"), stereo, col::musica },
            { T ("Voces"), group, col::voz } },
          120.0, false, -16.0f, -1.0f, T ("Podcast (-16 LUFS)"), false,
          { T ("Música"), { T ("Locutor 1"), T ("Locutor 2") } } },

        { T ("banda"), T ("Banda"),
          T ("Grabación de una banda: batería en su carpeta, bajo, guitarras y voz. Con metrónomo, y una reverb para la voz."),
          { { T ("Batería"), folder, col::bat },
            { T ("Bombo"), mono, col::bat, T ("Batería") }, { T ("Caja"), mono, col::bat, T ("Batería") }, { T ("OH"), stereo, col::bat, T ("Batería") },
            { T ("Bajo"), mono, col::bajo }, { T ("Guitarra 1"), mono, col::gtr }, { T ("Guitarra 2"), mono, col::gtr },
            { T ("Voz"), mono, col::voz, {}, T ("Reverb"), -12.0f },
            { T ("Reverb"), fx, col::rev, {}, {}, 0.0f, reverb } },
          120.0, true, -14.0f, -1.0f, T ("Música en plataformas (-14 LUFS)"), true },

        { T ("mezcla"), T ("Mezcla musical"),
          T ("Para importar un multipista y mezclarlo: batería y voces en carpetas, que son también sus stems, y reverb y delay por envío."),
          { { T ("Batería"), folder, col::bat },
            { T ("Bombo"), mono, col::bat, T ("Batería") }, { T ("Caja"), mono, col::bat, T ("Batería") }, { T ("OH"), stereo, col::bat, T ("Batería") },
            { T ("Bajo"), mono, col::bajo }, { T ("Guitarras"), stereo, col::gtr }, { T ("Teclados"), stereo, col::musica },
            { T ("Voces"), folder, col::voz },
            { T ("Voz"), mono, col::voz, T ("Voces"), T ("Reverb"), -12.0f }, { T ("Coros"), stereo, col::voz, T ("Voces"), T ("Reverb"), -12.0f },
            { T ("Reverb"), fx, col::rev, {}, {}, 0.0f, reverb }, { T ("Delay"), fx, col::rev, {}, {}, 0.0f, delay } },
          120.0, false, -14.0f, -1.0f, T ("Música en plataformas (-14 LUFS)"), true },

        { T ("spot"), T ("Spot de TV"),
          T ("Pieza de emisión en timecode: totales, locución, efectos y música, cada uno con su stem. La música baja sola con la voz."),
          { { T ("Totales"), stereo, col::total, T ("Stem Voces") }, { T ("Locución"), mono, col::voz, T ("Stem Voces") },
            { T ("Efectos"), stereo, col::fx, T ("Stem Efectos") }, { T ("Música"), stereo, col::musica, T ("Stem Música") },
            { T ("Stem Voces"), group, col::voz }, { T ("Stem Efectos"), group, col::fx }, { T ("Stem Música"), group, col::musica } },
          120.0, false, -23.0f, -1.0f, T ("Emisión TV, EBU R128 (-23 LUFS, -1 dBTP)"), false,
          { T ("Música"), { T ("Locución"), T ("Totales") } } },

        { T ("cuna"), T ("Cuña de radio"),
          T ("Una voz, efectos y música para una cuña de 20 o 30 segundos. La música baja sola con la voz."),
          { { T ("Locución"), mono, col::voz }, { T ("Efectos"), stereo, col::fx }, { T ("Música"), stereo, col::musica } },
          120.0, false, -18.0f, -1.0f, T ("Cuña de radio (-18 LUFS)"), false,
          { T ("Música"), { T ("Locución") } } },

        { T ("documental"), T ("Documental"),
          T ("Pieza larga en timecode, con un stem de cada familia. La música baja sola con las voces."),
          { { T ("Narración"), mono, col::voz, T ("Stem Voces") }, { T ("Entrevista 1"), mono, col::total, T ("Stem Voces") }, { T ("Entrevista 2"), mono, col::total, T ("Stem Voces") },
            { T ("Sonido directo"), stereo, col::gtr, T ("Stem Ambientes") }, { T ("Ambientes"), stereo, col::bajo, T ("Stem Ambientes") },
            { T ("Efectos"), stereo, col::fx, T ("Stem Efectos") }, { T ("Música"), stereo, col::musica, T ("Stem Música") },
            { T ("Stem Voces"), group, col::voz }, { T ("Stem Ambientes"), group, col::bajo }, { T ("Stem Efectos"), group, col::fx }, { T ("Stem Música"), group, col::musica } },
          120.0, false, -23.0f, -1.0f, T ("Emisión TV, EBU R128 (-23 LUFS, -1 dBTP)"), false,
          { T ("Música"), { T ("Narración"), T ("Entrevista 1"), T ("Entrevista 2") } } },

        { T ("programa"), T ("Programa de TV"),
          T ("Programa en timecode, con un stem de cada familia. La música baja sola con las voces."),
          { { T ("Presentador"), mono, col::voz, T ("Stem Voces") }, { T ("Invitado 1"), mono, col::voz, T ("Stem Voces") }, { T ("Invitado 2"), mono, col::voz, T ("Stem Voces") },
            { T ("Locución"), mono, col::voz, T ("Stem Voces") }, { T ("Vídeos"), stereo, col::total, T ("Stem Vídeos") }, { T ("Público"), stereo, col::bajo, T ("Stem Ambientes") },
            { T ("Efectos"), stereo, col::fx, T ("Stem Efectos") }, { T ("Sintonías"), stereo, col::rev, T ("Stem Música") }, { T ("Música"), stereo, col::musica, T ("Stem Música") },
            { T ("Stem Voces"), group, col::voz }, { T ("Stem Vídeos"), group, col::total }, { T ("Stem Ambientes"), group, col::bajo },
            { T ("Stem Efectos"), group, col::fx }, { T ("Stem Música"), group, col::musica } },
          120.0, false, -23.0f, -1.0f, T ("Emisión TV, EBU R128 (-23 LUFS, -1 dBTP)"), false,
          { T ("Música"), { T ("Presentador"), T ("Invitado 1"), T ("Invitado 2"), T ("Locución") } } },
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
    auto line = [&] (const juce::String& title, std::initializer_list<Type> types)
    {
        juce::StringArray names;

        for (auto& d : t.tracks)
            if (std::find (types.begin(), types.end(), d.type) != types.end())
                names.add (d.name);

        if (! names.isEmpty())
            s << title << names.joinIntoString (", ") << "\n";
    };

    line (T ("Pistas mono: "), { Type::mono });
    line (T ("Pistas estéreo: "), { Type::stereo });
    line ("Carpetas: ", { Type::folder });
    line ("Grupos: ", { Type::group });
    line ("Efectos por envío: ", { Type::fx });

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
                    b->apply (b->info().presets.back());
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
    }

    const auto warning = t->ducking.track.isNotEmpty() ? applyDucking (edit, t->ducking) : juce::String();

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
