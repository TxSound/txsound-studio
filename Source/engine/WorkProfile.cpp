#include "WorkProfile.h"
#include "ui/Text.h"

using tx::T;

namespace txs
{

namespace
{
juce::File& override()          { static juce::File f; return f; }

const char* const fileName = "perfil.json";
const char* const learnedName = "aprendido.json";

juce::String idOf (AudioKind k)
{
    return k == AudioKind::voice ? "voz" : k == AudioKind::music ? "musica" : k == AudioKind::effect ? "efectos" : "";
}

AudioKind kindFrom (const juce::String& s)
{
    const auto w = WorkProfile::wordsOf (s)[0];
    return w == "voz" ? AudioKind::voice : w == "musica" ? AudioKind::music : w == "efectos" || w == "efecto" ? AudioKind::effect : AudioKind::unknown;
}

/** Palabras que no dicen que es: las pone el programa de edicion. */
bool saysNothing (const juce::StringArray& words)
{
    static const juce::StringArray empty { "audio", "clip", "track", "pista", "mono", "stereo", "estereo", "new", "nuevo", "nueva", "copy", "copia", "merged", "sync",
                                           "sequence", "secuencia", "nested", "l", "r", "canal", "take", "toma", "recording", "untitled", "wav", "final", "v" };
    for (auto& w : words)
        if (w.length() > 1 && ! empty.contains (w)) return false;
    return true;
}

bool sameWord (const juce::String& word, const juce::String& wanted)
{
    return wanted.endsWithChar ('*') ? word.startsWith (wanted.dropLastCharacters (1)) : word == wanted;
}

/** Cuanto casa: el numero de palabras seguidas del patron, o 0. */
int match (const juce::StringArray& words, const juce::String& pattern)
{
    const auto wanted = WorkProfile::wordsOf (pattern);
    if (wanted.isEmpty()) return 0;

    for (int at = 0; at + wanted.size() <= words.size(); ++at)
    {
        bool all = true;
        for (int i = 0; i < wanted.size() && all; ++i) all = sameWord (words[at + i], wanted[i]);
        if (all) return wanted.size();
    }

    return 0;
}

WorkProfile factory()
{
    using K = AudioKind;
    WorkProfile p;
    p.name = WorkProfile::general();
    p.folder = WorkProfile::root().getChildFile (p.name);
    p.destinations = {
        { T ("Totales"), K::unknown, { "tot", "total", "totales", "sot", "entrevista*", "interview*", "dialog*", "directo*", "corte de voz" }, 0xffe8a33d },
        { T ("Locución"), K::voice, { "loc", "locu*", "voz en off", "off", "vo", "voiceover", "voice over", "narra*", "voz" }, 0xffd9534f },
        { T ("Loc referencia"), K::unknown, { "loc ref*", "locu* ref*", "ref loc*", "scratch", "voz guia", "guia voz", "voz ref*" }, 0xff8c6f6f },
        { T ("Efectos"), K::effect, { "fx", "sfx", "efecto*", "effect*", "whoosh*", "hit", "hits", "impact*", "riser*", "boom*", "swoosh*", "amb*", "foley", "transicion*" }, 0xff8e6fd8 },
        { T ("Música"), K::music, { "mus", "mus*", "music", "bso", "score", "cancion", "song", "tema", "sintonia", "cortinilla", "jingle", "beat", "instrumental" }, 0xff45b36b },
    };
    return p;
}
} // namespace

//==============================================================================
juce::File WorkProfile::root()
{
    return override() != juce::File() ? override()
                                      : juce::File::getSpecialLocation (juce::File::userDocumentsDirectory).getChildFile ("TxSound Studio").getChildFile ("Perfiles");
}

void WorkProfile::setRootForTests (const juce::File& f)     { override() = f; }
juce::String WorkProfile::general()                         { return "General"; }

juce::StringArray WorkProfile::names()
{
    juce::StringArray r;

    for (auto& f : root().findChildFiles (juce::File::findDirectories, false))
        if (! f.getFileName().equalsIgnoreCase (general()))
            r.add (f.getFileName());

    r.sortNatural();
    r.insert (0, general());
    return r;
}

bool WorkProfile::isGuide (const juce::String& track)
{
    bool guide = false;
    for (auto& w : wordsOf (track))
    {
        if (w.startsWith ("mus")) return false;
        guide = guide || w == "ref" || w == "guia" || w == "scratch" || w.startsWith ("referenc");
    }
    return guide;
}

juce::StringArray WorkProfile::wordsOf (const juce::String& raw)
{
    auto s = raw.trim();

    for (auto* x : { ".wav", ".wave", ".aif", ".aiff", ".aifc", ".bwf", ".mp3", ".mxf", ".mov", ".mp4", ".flac", ".ogg", ".m4a" })
        if (s.endsWithIgnoreCase (x)) { s = s.dropLastCharacters ((int) std::strlen (x)); break; }

    s = s.toLowerCase().replaceCharacters (juce::String::fromUTF8 ("áéíóúàèìòùäëïöüâêîôûãõç"), "aeiouaeiouaeiouaeiouaoc");

    juce::String clean;
    for (auto p = s.getCharPointer(); ! p.isEmpty(); ++p)
        clean << (juce::CharacterFunctions::isLetter (*p) || *p == '*' ? juce::String::charToString (*p) : juce::String (" "));

    juce::StringArray words;
    words.addTokens (clean, " ", {});
    words.removeEmptyStrings();
    return words;
}

//==============================================================================
WorkProfile WorkProfile::load (const juce::String& wanted, juce::String* problem)
{
    auto p = factory();

    if (wanted.isNotEmpty() && ! wanted.equalsIgnoreCase (general()))
    {
        const auto folder = root().getChildFile (juce::File::createLegalFileName (wanted));
        juce::var v;
        const auto r = juce::JSON::parse (folder.getChildFile (fileName).loadFileAsString(), v);
        std::vector<Destination> list;

        if (auto* all = v["reparto"].getArray())
            for (auto& x : *all)
            {
                Destination d;
                d.track = x["pista"].toString().trim();
                d.kind = kindFrom (x["tipo"].toString());
                d.colour = (juce::uint32) x["color"].toString().trimCharactersAtStart ("#").getHexValue32();
                if (d.colour != 0) d.colour |= 0xff000000;

                if (auto* n = x["nombres"].getArray())
                    for (auto& w : *n) d.names.add (w.toString());

                if (d.track.isNotEmpty()) list.push_back (d);
            }

        if (folder.isDirectory() && ! folder.getChildFile (fileName).existsAsFile())     // solo tiene plantillas
        {
            p.name = wanted;
            p.folder = folder;
        }
        else if (r.failed() || list.empty())
        {
            if (problem != nullptr)
                *problem = T ("No se puede usar el perfil «") + wanted + T ("»: ")
                             + (! folder.getChildFile (fileName).existsAsFile() ? T ("no está en la carpeta de perfiles.") : r.failed() ? r.getErrorMessage() : T ("no tiene ningún reparto."))
                             + T (" Se usa el General.");
        }
        else
        {
            p.name = wanted;
            p.folder = folder;
            p.destinations = list;
        }
    }

    if (const auto own = juce::JSON::parse (p.folder.getChildFile (fileName)); own.hasProperty ("vo_db"))
        p.originalUnderDub = juce::jlimit (-60.0f, 0.0f, (float) own["vo_db"]);

    const auto l = juce::JSON::parse (p.folder.getChildFile (learnedName));

    if (auto* o = l["clips"].getDynamicObject())
        for (auto& x : o->getProperties())
            p.learned[x.name.toString()] = x.value.toString();

    return p;
}

static juce::Result write (const juce::File& f, const juce::var& v)
{
    if (auto r = f.getParentDirectory().createDirectory(); r.failed())
        return r;

    return f.replaceWithText (juce::JSON::toString (v)) ? juce::Result::ok() : juce::Result::fail (T ("No se puede escribir ") + f.getFullPathName());
}

juce::Result WorkProfile::save() const
{
    juce::Array<juce::var> all;

    for (auto& d : destinations)
    {
        auto* o = new juce::DynamicObject();
        o->setProperty ("pista", d.track);
        if (d.kind != AudioKind::unknown) o->setProperty ("tipo", idOf (d.kind));
        if (d.colour != 0) o->setProperty ("color", "#" + juce::String::toHexString ((int) (d.colour & 0xffffff)).paddedLeft ('0', 6));
        juce::Array<juce::var> n;
        for (auto& w : d.names) n.add (w);
        o->setProperty ("nombres", n);
        all.add (juce::var (o));
    }

    auto* o = new juce::DynamicObject();
    o->setProperty ("version", 1);
    o->setProperty ("reparto", all);
    o->setProperty ("vo_db", originalUnderDub);
    return write (folder.getChildFile (fileName), juce::var (o));
}

juce::Result WorkProfile::saveLearned() const
{
    auto* clips = new juce::DynamicObject();
    for (auto& [k, v] : learned) clips->setProperty (k, v);
    auto* o = new juce::DynamicObject();
    o->setProperty ("version", 1);
    o->setProperty ("clips", juce::var (clips));
    return write (folder.getChildFile (learnedName), juce::var (o));
}

//==============================================================================
const WorkProfile::Destination* WorkProfile::find (const juce::String& track) const
{
    for (auto& d : destinations)
        if (d.track.equalsIgnoreCase (track)) return &d;

    return nullptr;
}

bool WorkProfile::learn (const juce::String& clip, const juce::String& track)
{
    const auto words = wordsOf (clip);

    if (words.isEmpty() || saysNothing (words) || track.trim().isEmpty())
        return false;

    learned[words.joinIntoString (" ")] = track.trim();
    return true;
}

juce::String WorkProfile::trackFor (const juce::String& clip, const juce::String& source, AudioKind kind) const
{
    const auto words = wordsOf (clip);

    // 1. Ese nombre ya se corrigio
    if (auto i = learned.find (words.joinIntoString (" ")); i != learned.end() && ! words.isEmpty())
        return i->second;

    // 2. Las reglas, por el nombre del clip y luego por el de su pista. Gana la que casa mas palabras: «loc ref» antes que «loc»
    auto byName = [this] (const juce::StringArray& w)
    {
        const Destination* best = nullptr;
        int top = 0;

        for (auto& d : destinations)
            for (auto& n : d.names)
                if (const int m = match (w, n); m > top) { top = m; best = &d; }

        return best != nullptr ? best->track : juce::String();
    };

    if (auto t = byName (words); t.isNotEmpty())
        return t;

    // 3. Una palabra que siempre ha acabado en la misma pista, corregida en dos nombres distintos por lo menos
    {
        juce::String found;
        bool clash = false;

        for (auto& w : words)
        {
            if (w.length() < 3 || saysNothing ({ w })) continue;
            int times = 0;
            juce::String where;
            bool mixed = false;

            for (auto& [k, v] : learned)
                if (juce::StringArray::fromTokens (k, " ", {}).contains (w))
                {
                    mixed = mixed || (where.isNotEmpty() && ! where.equalsIgnoreCase (v));
                    where = v;
                    ++times;
                }

            if (times < 2 || mixed) continue;
            clash = clash || (found.isNotEmpty() && ! found.equalsIgnoreCase (where));
            found = where;
        }

        if (found.isNotEmpty() && ! clash)
            return found;
    }

    if (auto t = byName (wordsOf (source)); t.isNotEmpty())
        return t;

    // 4. Como suena
    if (kind != AudioKind::unknown)
        for (auto& d : destinations)
            if (d.kind == kind) return d.track;

    return {};
}

} // namespace txs
