#include "UserTemplates.h"
#include "Markers.h"
#include "SessionTimecode.h"
#include "StudioEngine.h"
#include "ui/Text.h"

using tx::T;

namespace txs::UserTemplates
{

namespace
{
const char* const sessionsFolder = "Plantillas";
const char* const exportsFolder = "Exportaciones";
const juce::Identifier rateId ("txPlantillaFps"), startId ("txPlantillaInicio"), tracksId ("txPlantillaPistas");

std::vector<Entry> all (const char* folder, const juce::String& pattern)
{
    std::vector<Entry> r;
    auto profiles = WorkProfile::root().findChildFiles (juce::File::findDirectories, false);
    std::sort (profiles.begin(), profiles.end(), [] (auto& a, auto& b) { return a.getFileName().compareNatural (b.getFileName()) < 0; });

    for (auto& p : profiles)
    {
        auto files = p.getChildFile (folder).findChildFiles (juce::File::findFiles, false, pattern);
        std::sort (files.begin(), files.end(), [] (auto& a, auto& b) { return a.getFileName().compareNatural (b.getFileName()) < 0; });
        for (auto& f : files) r.push_back ({ f.getFileNameWithoutExtension(), p.getFileName(), f });
    }

    return r;
}

/** Fuera lo que es de un trabajo concreto: clips, marcadores, tomas, video, automatizacion y el reparto de un AAF. */
void strip (juce::ValueTree v)
{
    static const juce::StringArray gone { "WAVECLIP", "AUDIOCLIP", "MIDICLIP", "STEPCLIP", "CHORDCLIP", "EDITCLIP", "CONTAINERCLIP", "MARKERCLIP", "ARRANGERCLIP",
                                          "AUDIOFILE", "TXVIDEO", "TXSGUIA", "AUTOMATIONCURVE" };

    for (int i = v.getNumChildren(); --i >= 0;)
    {
        const auto c = v.getChild (i);

        if (gone.contains (c.getType().toString())) v.removeChild (i, nullptr);
        else                                        strip (c);
    }
}

Exporter::Type typeFrom (const juce::String& s)
{
    return s == "aiff" ? Exporter::Type::aiff : s == "flac" ? Exporter::Type::flac : s == "ogg" ? Exporter::Type::ogg : s == "mp3" ? Exporter::Type::mp3 : Exporter::Type::wav;
}

const char* idOf (Exporter::Type t)
{
    return t == Exporter::Type::aiff ? "aiff" : t == Exporter::Type::flac ? "flac" : t == Exporter::Type::ogg ? "ogg" : t == Exporter::Type::mp3 ? "mp3" : "wav";
}

juce::File sessionFolder (te::Edit& e)      { return e.editFileRetriever().getParentDirectory(); }

juce::File profileFolder (const juce::String& profile)
{
    return WorkProfile::root().getChildFile (juce::File::createLegalFileName (profile.isEmpty() ? WorkProfile::general() : profile));
}
} // namespace

juce::Result checkName (const juce::String& n)
{
    if (n.trim().isEmpty())
        return juce::Result::fail (T ("Escribe un nombre para la plantilla."));

    if (juce::File::createLegalFileName (n.trim()) != n.trim())
        return juce::Result::fail (T ("El nombre no puede llevar ninguno de estos signos: \\ / : * ? \" < > |"));

    return juce::Result::ok();
}

//==============================================================================
std::vector<Entry> sessions()       { return all (sessionsFolder, juce::String ("*") + StudioEngine::sessionExtension); }

std::optional<Entry> findSession (const juce::String& id)
{
    for (auto& e : sessions())
        if (e.id() == id) return e;

    return {};
}

juce::Result saveSession (te::Edit& e, const juce::String& profile, const juce::String& name)
{
    if (auto r = checkName (name); r.failed())
        return r;

    e.flushState();
    auto v = e.state.createCopy();
    strip (v);
    juce::StringArray tracks;
    for (auto* t : te::getAudioTracks (e)) tracks.add (t->getName());
    v.setProperty (rateId, juce::String (SessionTc::rate (e).id), nullptr);
    v.setProperty (startId, SessionTc::startText (e), nullptr);
    v.setProperty (tracksId, tracks.joinIntoString (", "), nullptr);
    v.removeProperty ("projectID", nullptr);

    const auto f = profileFolder (profile).getChildFile (sessionsFolder).getChildFile (name.trim() + StudioEngine::sessionExtension);

    if (auto r = f.getParentDirectory().createDirectory(); r.failed())
        return r;

    const auto xml = v.createXml();
    return xml != nullptr && xml->writeTo (f) ? juce::Result::ok() : juce::Result::fail (T ("No se puede escribir ") + f.getFullPathName());
}

Info infoOf (const Entry& e)
{
    // Solo la cabecera: con plugins, el archivo puede ser grande
    if (auto x = juce::XmlDocument (e.file).getDocumentElement (true))
        return { x->getStringAttribute (rateId), x->getStringAttribute (startId), x->getStringAttribute (tracksId) };

    return {};
}

//==============================================================================
std::vector<Entry> exports()        { return all (exportsFolder, "*.json"); }

juce::Result saveExport (te::Edit& e, const std::vector<Exporter::Job>& jobs, const juce::String& profile, const juce::String& name)
{
    if (auto r = checkName (name); r.failed())
        return r;

    if (jobs.empty())
        return juce::Result::fail (T ("No hay nada que guardar."));

    juce::Array<juce::var> list;

    for (auto& j : jobs)
    {
        auto* o = new juce::DynamicObject();
        juce::Array<juce::var> tracks;
        for (auto id : j.tracks)
            if (auto* t = te::findTrackForID (e, id)) tracks.add (t->getName());

        o->setProperty ("piezas", j.what == Exporter::What::cycles ? "marcadores" : "sesion");
        o->setProperty ("mezcla", j.mix);
        o->setProperty ("pistas", tracks);
        o->setProperty ("formato", idOf (j.format.type));
        o->setProperty ("bits", j.format.bits);
        o->setProperty ("frecuencia", j.format.rate);
        o->setProperty ("mono", j.format.mono);
        o->setProperty ("carpeta", j.folder.isAChildOf (sessionFolder (e)) ? j.folder.getRelativePathFrom (sessionFolder (e)).replaceCharacter ('\\', '/')
                                     : j.folder == sessionFolder (e) ? juce::String (".") : j.folder.getFullPathName());
        o->setProperty ("nombre", j.pattern);
        o->setProperty ("sustituir", j.replace);
        o->setProperty ("cola", j.tail);
        o->setProperty ("cola_max", j.tailSeconds);
        if (j.format.type == Exporter::Type::mp3) o->setProperty ("kbps", j.format.kbps);
        o->setProperty ("nivel", j.level == Exporter::Level::loudness ? "sonoridad" : j.level == Exporter::Level::peak ? "pico" : "ninguno");
        o->setProperty ("normalizar", j.level == Exporter::Level::loudness);        // para las versiones de antes
        o->setProperty ("lufs", juce::roundToInt (j.lufs * 10.0f) / 10.0);
        o->setProperty ("pico", juce::roundToInt (j.truePeak * 10.0f) / 10.0);
        list.add (juce::var (o));
    }

    auto* o = new juce::DynamicObject();
    o->setProperty ("version", 1);
    o->setProperty ("trabajos", list);
    const auto f = profileFolder (profile).getChildFile (exportsFolder).getChildFile (name.trim() + ".json");

    if (auto r = f.getParentDirectory().createDirectory(); r.failed())
        return r;

    return f.replaceWithText (juce::JSON::toString (juce::var (o))) ? juce::Result::ok() : juce::Result::fail (T ("No se puede escribir ") + f.getFullPathName());
}

namespace
{
struct General { const char* name; void (*fill) (Exporter::Job&); };

const std::vector<General>& general()
{
    using namespace Exporter;
    static const std::vector<General> all {
        { "Emisión TV: WAV 24 bits, -23 LUFS",              [] (Job& j) { j.level = Level::loudness; j.lufs = -23.0f; } },
        { "Cuña de radio: WAV 24 bits, -18 LUFS",           [] (Job& j) { j.level = Level::loudness; j.lufs = -18.0f; } },
        { "Podcast: MP3 192 kbps, -16 LUFS",                [] (Job& j) { j.format.type = Type::mp3; j.format.kbps = 192; j.level = Level::loudness; j.lufs = -16.0f; } },
        { "Música para plataformas: WAV 24 bits, -14 LUFS", [] (Job& j) { j.level = Level::loudness; j.lufs = -14.0f; j.tail = true; } },
        { "Mezcla para masterizar: WAV 32 bits, sin tocar el nivel", [] (Job& j) { j.format.bits = 32; j.tail = true; } },
        { "Para escuchar: MP3 320 kbps",                    [] (Job& j) { j.format.type = Type::mp3; j.level = Level::peak; } } };
    return all;
}
} // namespace

std::vector<Entry> generalExports()
{
    std::vector<Entry> r;
    for (auto& g : general()) r.push_back ({ T (g.name), {}, {} });
    return r;
}

std::vector<Exporter::Job> loadExport (te::Edit& e, const Entry& entry, juce::StringArray& missing)
{
    std::vector<Exporter::Job> r;

    if (entry.isGeneral())
    {
        for (auto& g : general())
            if (T (g.name) == entry.name)
            {
                Exporter::Job j;
                j.folder = sessionFolder (e).getChildFile (exportsFolder);
                g.fill (j);
                r.push_back (j);
            }
        return r;
    }

    const auto v = juce::JSON::parse (entry.file);

    if (auto* list = v["trabajos"].getArray())
        for (auto& x : *list)
        {
            Exporter::Job j;
            j.what = x["piezas"].toString() == "marcadores" ? Exporter::What::cycles : Exporter::What::session;

            if (j.what == Exporter::What::cycles)
                for (auto* m : Markers::getCycles (e)) j.cycles.add (m->itemID);

            j.mix = x.getProperty ("mezcla", true);

            if (auto* tracks = x["pistas"].getArray())
                for (auto& n : *tracks)
                {
                    te::AudioTrack* found = nullptr;
                    for (auto* t : te::getAudioTracks (e))
                        if (found == nullptr && t->getName().trim().equalsIgnoreCase (n.toString().trim())) found = t;

                    if (found != nullptr) j.tracks.addIfNotAlreadyThere (found->itemID);
                    else                  missing.addIfNotAlreadyThere (n.toString());
                }

            j.format.type = typeFrom (x["formato"].toString().toLowerCase());
            const int bits = x.getProperty ("bits", 24);
            j.format.bits = bits == 16 || bits == 32 ? bits : 24;
            j.format.rate = juce::jlimit (44100.0, 96000.0, (double) x.getProperty ("frecuencia", 48000.0));
            j.format.mono = x["mono"];
            const auto folder = x["carpeta"].toString().trim();
            j.folder = juce::File::isAbsolutePath (folder) ? juce::File (folder) : sessionFolder (e).getChildFile (folder.isEmpty() ? juce::String (exportsFolder) : folder);
            if (const auto p = x["nombre"].toString(); p.isNotEmpty()) j.pattern = p;
            j.replace = x["sustituir"];
            j.tail = x["cola"];             // las de antes de la 0.70 no lo dicen: cortan donde acaba el ultimo clip, como entonces
            j.tailSeconds = juce::jlimit (0.1, 120.0, (double) x.getProperty ("cola_max", 10.0));
            j.format.kbps = juce::jlimit (64, 320, (int) x.getProperty ("kbps", 320));
            const auto level = x["nivel"].toString().trim().toLowerCase();
            j.level = level == "sonoridad" ? Exporter::Level::loudness : level == "pico" ? Exporter::Level::peak
                    : level.isEmpty() && (bool) x["normalizar"] ? Exporter::Level::loudness : Exporter::Level::none;
            j.lufs = juce::jlimit (-60.0f, 0.0f, (float) (double) x.getProperty ("lufs", -16.0));
            j.truePeak = juce::jlimit (-20.0f, 0.0f, (float) (double) x.getProperty ("pico", -1.0));
            r.push_back (j);
        }

    return r;
}

} // namespace txs::UserTemplates
