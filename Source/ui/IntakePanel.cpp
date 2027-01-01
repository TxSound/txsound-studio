#include "IntakePanel.h"
#include "MainKey.h"
#include "UiScale.h"
#include "engine/SessionName.h"
#include "WindowPlace.h"
#include "Notice.h"
#include "AafImportPanel.h"
#include "VideoImport.h"
#include "ScriptPlanPanel.h"
#include "engine/Markers.h"
#include "engine/PieceCopy.h"
#include "engine/Transcriber.h"
#include "engine/SessionTimecode.h"
#include "engine/Templates.h"
#include "engine/UserTemplates.h"
#include "engine/Video.h"
#include "engine/Texts.h"
#include "engine/ScriptText.h"

namespace txs
{

namespace
{
const char* const templateKey = "txIntakeTemplate";
const char* const profileKey = "txIntakeProfile";
const char* const folderKey = "txIntakeFolder";

void tell (const juce::String& text)
{
    txs::notice (juce::MessageBoxIconType::WarningIcon, T ("Proyecto desde carpeta o zip"), text);
}

/** Pone en la sesion todo lo que trae un trabajo, por orden, y cuenta donde ha quedado. Regla (0.58): nada se queda fuera.
    Los AAF, uno detras de otro, cada uno con su video y un marcador con su nombre; los videos sin AAF, despues; y los audios que no usa
    ningun AAF, en silencio y en pistas propias. Vive mientras dura la cadena de importaciones. */
struct Placer : public std::enable_shared_from_this<Placer>
{
    struct Aafs { juce::String path; std::shared_ptr<Aaf::Document> doc; juce::String error; int video = -1; juce::String doubt; bool says = false; };      // says: el AAF lo nombra
    struct Videos { juce::String path; VideoImport::Prepared prepared; juce::String error; bool withAudio = false, paired = false; };

    explicit Placer (AppContext& c) : ctx (c), session (c.studio.getSessionFile()) {}

    AppContext& ctx;
    Intake::Contents contents;
    juce::String profile;
    IntakeUi::Hooks hooks;
    juce::File session, root;
    std::vector<Aafs> aafs;                 // solo los que tienen clips
    std::vector<Videos> videos;
    juce::StringArray entered, doubts, review, notPlaced;      // doubts: lo que puede estar mal puesto; va antes que lo demas
    juce::StringArray silentVideos, otherTc;
    std::optional<ScriptPlan::Plan> plan;   // el guion, ya corregido
    juce::String scriptFile;                // los documentos de los que sale, para ensenarlo
    juce::StringArray scripts, repeated, badScripts, notUnpacked;     // sus rutas; los que dicen lo mismo en otro formato; y los que no se pueden leer, con el porque
    int versions = 1;                       // de cada duracion, si no hay guion

    static bool saysVideo (const Aaf::Document& d, const juce::String& path)
    {
        const auto n = path.replaceCharacter ('\\', '/').fromLastOccurrenceOf ("/", false, false);
        return d.video && (d.video->file.getFileName().equalsIgnoreCase (n) || d.video->name.equalsIgnoreCase (n)
                           || Aaf::pathOf (d.video->original).fromLastOccurrenceOf ("/", false, false).equalsIgnoreCase (n));
    }

    void start()
    {
        for (auto& v : videos)
            if (v.error.isNotEmpty()) notPlaced.add (T ("Vídeo ") + v.path + ": " + v.error);

        if (plan)
        {
            if (auto* e = edit()) ScriptPlanUi::store (*e, *plan);
            versions = plan->versions;
            juce::StringArray d;
            for (int x : plan->durations) d.add (juce::String (x) + "\"");
            entered.add (T ("Guion ") + scriptFile + ": " + (d.isEmpty() ? T ("sin duraciones") : d.joinIntoString (", ")) + " · " + juce::String (versions) + T (versions == 1 ? " versión" : " versiones de cada una"));
            for (auto& w : plan->warnings) review.add (T ("Guion: ") + w);
            if (! Transcriber::Tools::find (ctx.studio.getEngine()).isValid())
                review.add (T ("No está instalada la transcripción: los audios se reparten por su nombre y por cómo suenan, sin cotejarlos con el guion."));
        }
        else if (badScripts.isEmpty() && (! contents.audios.isEmpty() || ! aafs.empty()))
            review.add (T ("No hay guion que se entienda: los audios se reparten por su nombre y por cómo suenan."));

        for (auto& f : repeated) entered.add (T ("Documento ") + f + T (": el mismo guion en otro formato; no se repite."));
        for (auto& f : contents.documents) if (! scripts.contains (f) && ! repeated.contains (f)) notPlaced.add (T ("Documento: ") + root.getChildFile (f).getFullPathName());
        for (auto& f : contents.others)    notPlaced.add (T ("Otro archivo, que Studio no abre: ") + f);

        planPieces();
        if (aafs.empty()) withoutAaf(); else nextAaf();
    }

private:
    static constexpr double gap = 5.0;      // entre versiones y entre duraciones
    double at = 0.0;                        // donde empieza la siguiente
    size_t index = 0;
    bool anyVideo = false;

    //==============================================================================
    // Las piezas: primero la duracion mas larga; de cada una, sitio para todas sus versiones
    struct Slot { double start = 0.0; int seconds = 0, version = 1; bool taken = false; double length = 0.0; };
    std::vector<Slot> slots;
    std::vector<int> slotOf;                // de cada AAF o video suelto, por su orden

    /** El primer segundo justo del timecode (cuadro 00) a partir de ese instante. */
    static double wholeSecond (const te::Edit& e, double t)
    {
        auto f = SessionTc::frameAt (e, t);
        if (SessionTc::timelineOf (e, f) < t - 0.001) ++f;
        const auto& rate = SessionTc::rate (e);
        for (int i = 0; i < rate.nominal * 2 && ! juce::String (tc::toString (f, rate)).endsWith ("00"); ++i) ++f;
        return SessionTc::timelineOf (e, f);
    }
    static double afterGap (const te::Edit& e, double end)      { return wholeSecond (e, end + gap); }

    /** Lo que ocupa una pieza: su duracion exacta. Una cola que se pasa un poco cabe en el hueco; si es mas larga, se le deja sitio. */
    static double room (int seconds, double length)             { return seconds > 0 && length <= seconds + gap - 1.0 ? (double) seconds : juce::jmax ((double) seconds, length); }

    /** La sesion empieza en el timecode del material, en un segundo justo. */
    void setSessionStart (te::Edit& e, const juce::String& startTc, const tc::Rate& rate, const juce::String& whose)
    {
        auto f = tc::parse (startTc.toStdString(), rate);
        if (! f) f = SessionTc::startFrame (e);
        auto whole = *f;
        for (int i = 0; i < rate.nominal && whole > 0 && ! juce::String (tc::toString (whole, rate)).endsWith ("00"); ++i) --whole;
        if (whole != *f)
            review.add (whose + T (" empieza en ") + tc::toString (*f, rate) + T (", que no es un segundo justo. La sesión empieza en ") + tc::toString (whole, rate) + T (" para que cada pieza empiece en el cuadro 00."));
        SessionTc::change (e, *tc::findRate (rate.id), whole, false);
    }

    /** De cuantos segundos es: la del guion que dice su nombre o la que mas se acerca; sin guion, una de las habituales. 0: no se sabe. */
    int nominal (const juce::String& path, double length) const
    {
        const auto name = stem (path);
        std::vector<int> known { 5, 6, 8, 10, 12, 15, 20, 25, 30, 35, 40, 45, 50, 60, 75, 90, 120, 180 };
        if (plan && ! plan->durations.empty()) known = plan->durations;

        for (int k : known)                 // el nombre lo dice, y cabe dentro
        {
            juce::String now;
            for (auto c : name + "_")
                if (juce::CharacterFunctions::isDigit (c)) now << juce::String::charToString (c);
                else { if (now.isNotEmpty() && now.length() <= 3 && now.getIntValue() == k && std::abs (length - k) <= juce::jmax (1.0, k * 0.35)) return k; now = {}; }
        }

        int best = 0;
        double off = plan ? 1.6 : 0.6;
        for (int k : known) if (std::abs (length - k) < off) { off = std::abs (length - k); best = k; }
        return best;
    }

    void planPieces()
    {
        auto* e = edit();
        if (e == nullptr) return;
        struct Thing { size_t index; int seconds, version; double length; };
        std::vector<Thing> things;

        if (! aafs.empty())
            for (size_t i = 0; i < aafs.size(); ++i)
            {
                auto& a = aafs[i];
                double length = a.doc->end();
                for (auto& m : a.doc->markers) length = juce::jmax (length, m.start + m.length);
                const double video = a.video >= 0 ? videos[(size_t) a.video].prepared.info.seconds() : 0.0;
                things.push_back ({ i, nominal (a.path, video > 0.0 ? video : a.doc->end()), ScriptPlan::versionIn (stem (a.path).replaceCharacters ("_-.", "   ")), juce::jmax (length, video) });
            }
        else
            for (size_t i = 0; i < videos.size(); ++i)
                if (videos[i].error.isEmpty())
                {
                    const double length = videos[i].prepared.info.seconds();
                    things.push_back ({ i, nominal (videos[i].path, length), ScriptPlan::versionIn (stem (videos[i].path).replaceCharacters ("_-.", "   ")), length });
                }

        auto rank = [] (const Thing& t) { return t.seconds > 0 ? (double) t.seconds : t.length; };
        std::stable_sort (things.begin(), things.end(), [&] (auto& a, auto& b) { return std::abs (rank (a) - rank (b)) > 0.01 ? rank (a) > rank (b) : a.version < b.version; });

        slotOf.assign (juce::jmax (aafs.size(), videos.size()), -1);
        std::vector<size_t> order;
        double t = 0.0;

        // Las duraciones del guion de las que no ha venido nada tienen su sitio, en su orden
        constexpr auto nothing = std::numeric_limits<size_t>::max();
        if (plan)
            for (int d : plan->durations)
                if (std::none_of (things.begin(), things.end(), [d] (auto& x) { return x.seconds == d; }))
                    things.insert (std::find_if (things.begin(), things.end(), [&] (auto& x) { return rank (x) < d; }), { nothing, d, 0, (double) d });

        // El timecode de la sesion, el del primero que trae material
        for (auto& x : things)
        {
            if (x.index == nothing) continue;
            if (! aafs.empty()) setSessionStart (*e, aafs[x.index].doc->startTc, aafs[x.index].doc->rate, "AAF " + aafs[x.index].path);
            else if (const auto& info = videos[x.index].prepared.info; ordered() && info.startTc.isNotEmpty()) setSessionStart (*e, info.startTc, SessionTc::rate (*e), T ("El vídeo ") + videos[x.index].path);
            break;
        }

        for (size_t i = 0; i < things.size();)
        {
            size_t end = i + 1;
            while (end < things.size() && things[i].seconds > 0 && things[end].seconds == things[i].seconds) ++end;
            double length = things[i].seconds;
            for (size_t k = i; k < end; ++k) length = juce::jmax (length, room (things[i].seconds, things[k].length));
            const int n = things[i].seconds > 0 ? juce::jmax (versions, (int) (end - i)) : 1;
            const size_t first = slots.size();

            for (int v = 0; v < n; ++v)
            {
                slots.push_back ({ t, things[i].seconds, v + 1, false, length });
                t = afterGap (*e, t + length);
            }

            // Cada uno en su version, si la dice su nombre; los demas, por orden
            for (int round = 0; round < 2; ++round)
                for (size_t k = i; k < end; ++k)
                {
                    if (things[k].index == nothing || slotOf[things[k].index] >= 0) continue;
                    if (round == 0 && (things[k].version < 1 || things[k].version > n || slots[first + (size_t) things[k].version - 1].taken)) continue;
                    size_t s = round == 0 ? first + (size_t) things[k].version - 1 : first;
                    while (slots[s].taken) ++s;
                    slots[s].taken = true;
                    slotOf[things[k].index] = (int) s;
                }
            i = end;
        }

        // Los AAF, en el orden en que quedan
        if (! aafs.empty())
        {
            std::vector<int> index (aafs.size());
            for (size_t i = 0; i < index.size(); ++i) index[i] = (int) i;
            std::stable_sort (index.begin(), index.end(), [&] (int a, int b) { return slotOf[(size_t) a] < slotOf[(size_t) b]; });
            std::vector<Aafs> sorted;
            std::vector<int> places;
            for (int i : index) { sorted.push_back (std::move (aafs[(size_t) i])); places.push_back (slotOf[(size_t) i]); }
            aafs = std::move (sorted);
            slotOf = places;
        }
        tail = t;
    }

    double tail = 0.0;                      // donde acaba todo lo reservado

    /** Si algo ha ocupado mas de lo previsto, lo que falta por poner se corre. */
    void pushAfter (te::Edit& e, int slot, double end)
    {
        if (slot + 1 >= (int) slots.size()) { tail = juce::jmax (tail, afterGap (e, end)); return; }
        const auto& own = slots[(size_t) slot];
        double from = afterGap (e, own.start + room (own.seconds, end - own.start));
        for (size_t i = (size_t) slot + 1; i < slots.size(); ++i)
        {
            if (slots[i].start >= from - 0.001) return;
            slots[i].start = from;
            from = afterGap (e, from + slots[i].length);
        }
        tail = from;

    }

    juce::String sourceIn (int slot) const
    {
        for (size_t i = 0; i < slotOf.size(); ++i)
            if (slotOf[i] == slot) return ! aafs.empty() ? (i < aafs.size() ? stem (aafs[i].path) : juce::String()) : stem (videos[i].path);
        return {};
    }

    juce::String nameOf (int version) const
    {
        if (! plan) return {};
        const auto i = plan->names.find (version);
        return i != plan->names.end() ? i->second : juce::String();
    }

    /** Un marcador de ciclo por pieza y version, con su duracion exacta. */
    void markPieces (te::Edit& e)
    {
        juce::StringArray empty;
        for (int i = 0; i < (int) slots.size(); ++i)
        {
            const auto& s = slots[(size_t) i];
            if (s.seconds <= 0) continue;
            PieceCopy::addPiece (e, s.start, s.seconds, s.version, sourceIn (i), nameOf (s.version));
            if (! s.taken) empty.add (PieceCopy::nameOf (s.seconds, s.version, nameOf (s.version)));
        }
        if (! empty.isEmpty() && ! onlyScript())
            review.add (T ("Sitio reservado, aún vacío, para ") + empty.joinIntoString (", ") + T (". Si salen de la primera: Promo > Montar las demás versiones copiando la primera."));
    }

    te::Edit* edit() const      { return ctx.studio.getSessionFile() == session ? ctx.edit() : nullptr; }
    juce::String tcOf (double t) const { return SessionTc::format (*ctx.edit(), t); }

    static juce::String stem (const juce::String& path)     { return juce::File::createLegalFileName (path.replaceCharacter ('\\', '/').fromLastOccurrenceOf ("/", false, false)).upToLastOccurrenceOf (".", false, false); }

    void leaveGapAfter (te::Edit& e, double end)            { at = afterGap (e, end); }

    /** Sin AAF: los videos van por piezas si hay guion, versiones o todos duran lo que dura una pieza. */
    bool ordered() const
    {
        if (plan || versions > 1) return true;
        int n = 0;
        for (auto& v : videos) if (v.error.isEmpty()) { ++n; if (nominal (v.path, v.prepared.info.seconds()) == 0) return false; }
        return n > 0;
    }
    bool onlyScript() const     { return plan && contents.aafs.isEmpty() && contents.videos.isEmpty() && contents.audios.isEmpty(); }

    /** Los textos del guion, en cada pieza y version, repartidos segun lo que se tarda en leerlos. */
    int writeTexts (te::Edit& e)
    {
        juce::String total, loc;
        for (auto& k : Texts::kinds (e)) (k.name.startsWithIgnoreCase ("tot") ? total : loc) = k.id;
        if (total.isEmpty()) total = Texts::kinds (e)[0].id;
        if (loc.isEmpty())   loc = Texts::kinds (e).getLast().id;
        int count = 0;
        for (auto& s : slots)
        {
            std::vector<const ScriptPlan::Line*> mine;
            double need = 0.0;
            for (auto& l : plan->lines)
                if (l.use != ScriptPlan::Use::silent && (l.seconds == 0 || l.seconds == s.seconds) && (l.version == 0 || l.version == s.version)) { mine.push_back (&l); need += juce::jmax (0.6, Texts::readingTime (l.text)); }
            if (mine.empty() || s.seconds <= 0) continue;
            const double scale = juce::jmin (1.0, s.seconds / need), pause = juce::jmin (0.6, juce::jmax (0.0, s.seconds - need) / (double) mine.size());
            double when = s.start;
            for (auto* l : mine)
            {
                const double length = juce::jmax (0.6, Texts::readingTime (l->text)) * scale;
                Texts::add (e, when, length, l->text, l->use == ScriptPlan::Use::totales ? total : loc);
                when += length + pause;
                ++count;
            }
        }
        if (count > 0) Texts::showTrack (e, true);
        return count;
    }


    double putVideo (te::Edit& e, Videos& v, double start, const juce::String& newSessionStart = {})
    {
        v.prepared.sound = v.paired ? VideoImport::Sound::muted : VideoImport::Sound::listen;
        VideoImport::apply (e, v.prepared, start, newSessionStart);
        Video::showTrack (e, true);
        anyVideo = true;
        if (v.prepared.info.audioChannels > 0 && ! v.withAudio) silentVideos.add (v.path);
        return start + v.prepared.info.seconds();
    }

    //==============================================================================
    void nextAaf()
    {
        auto* e = edit();
        if (e == nullptr) return;
        if (index >= aafs.size()) { at = juce::jmax (at, tail); return spareAudio(); }
        at = slots[(size_t) slotOf[index]].start;

        auto& a = aafs[index];
        AafImportPanel::Options o;
        o.profile = profile;
        o.where.followTemplate = true;
        o.where.start = at;
        o.where.video = a.video < 0;                    // mejor el que viene en la carpeta que la ruta del otro equipo

        AafImport::start (ctx, a.doc, o, [self = shared_from_this()] (const AafImport::Outcome& r) { self->aafDone (r); });
    }

    void aafDone (const AafImport::Outcome& r)
    {
        auto* e = edit();
        if (e == nullptr) return;
        auto& a = aafs[index];

        if (r.cancelled)
        {
            juce::StringArray left;
            for (size_t i = index; i < aafs.size(); ++i) left.add (aafs[i].path);
            for (auto& v : videos) if (v.error.isEmpty() && (! v.paired || ! isPlaced (v))) left.add (v.path);
            doubts.insert (0, T ("Has cancelado a medias. No se ha puesto: ") + left.joinIntoString (", ") + T (", ni los audios que no usa ningún AAF."));
            return finish();
        }

        if (! r.ok)
        {
            // Su video no se pierde: va con los que no tienen AAF
            notPlaced.add ("AAF " + a.path + ": " + r.error);
            if (a.video >= 0) videos[(size_t) a.video].paired = false;
            slots[(size_t) slotOf[index]].taken = false;
            slotOf.erase (slotOf.begin() + (std::ptrdiff_t) index);
            aafs.erase (aafs.begin() + (std::ptrdiff_t) index);
            return nextAaf();
        }

        juce::String line;
        double end = at + a.doc->end();
        for (auto& m : a.doc->markers) end = juce::jmax (end, at + m.start + m.length);
        Markers::add (*e, at, stem (a.path));
        line << "AAF " << a.path << T (" · desde ") << tcOf (at);

        if (index > 0 && juce::String (a.doc->rate.id) != SessionTc::rate (*e).id)
            review.add ("AAF " + a.path + T (": va a ") + juce::String::fromUTF8 (a.doc->rate.name) + T (" y la sesión, a ") + juce::String::fromUTF8 (SessionTc::rate (*e).name)
                        + T (". Suena igual, pero su timecode no coincide."));

        if (a.video >= 0)
        {
            auto& v = videos[(size_t) a.video];
            double start = at;

            if (a.says && a.doc->video->start >= 0.0 && a.doc->video->start < a.doc->end())
                start += a.doc->video->start;
            else if (const auto from = tc::parse (a.doc->startTc.toStdString(), a.doc->rate), own = tc::parse (v.prepared.info.startTc.toStdString(), a.doc->rate);
                     from && own && v.prepared.info.startTc.isNotEmpty())
            {
                const double d = tc::frameToSeconds (*own - *from, a.doc->rate);
                if (d >= 0.0 && d < a.doc->end()) start += d;
                else otherTc.add (v.path);
            }

            end = juce::jmax (end, putVideo (*e, v, start));
            placed.push_back (a.video);
            line << T (" · vídeo ") << v.path;
            if (v.withAudio) review.add (T ("El audio del vídeo ") + v.path + T (" está en su propia pista, en Mute: es el del montaje, que ya viene en el AAF."));
            if (a.doubt.isNotEmpty()) doubts.add (T ("Comprueba que el vídeo ") + v.path + T (" es el del AAF ") + a.path + ": " + a.doubt + ".");
        }
        else if (a.doc->video && a.doc->video->file.existsAsFile())
        {
            anyVideo = true;
            for (auto& k : Video::clips (*e)) end = juce::jmax (end, k.end());
            line << T (" · vídeo ") << a.doc->video->file.getFileName();
        }
        else if (! videos.empty())
            doubts.add ("AAF " + a.path + T (": se ha quedado sin vídeo."));

        entered.add (line);
        if (r.sorted.isNotEmpty()) entered.add ("    " + r.sorted);

        // Los audios que faltan, juntos; su ruta esta en el informe del AAF
        juce::StringArray lost;
        for (auto& s : a.doc->sources) if (s.missing()) lost.addIfNotAlreadyThere (s.name);
        if (! lost.isEmpty())
            doubts.add ("AAF " + a.path + T (": falta audio, y sus clips están en su sitio pero sin sonido: ") + lost.joinIntoString (", ")
                        + T (". Detalle en ") + r.report.getRelativePathFrom (session.getParentDirectory()) + ".");
        for (auto& w : r.warnings) if (! w.startsWith (T ("Falta el archivo "))) review.add (stem (a.path) + ": " + w);
        pushAfter (*e, slotOf[index], end);
        ++index;
        nextAaf();
    }

    std::vector<int> placed;
    bool isPlaced (const Videos& v) const       { return std::find (placed.begin(), placed.end(), (int) (&v - videos.data())) != placed.end(); }

    //==============================================================================
    /** Los audios que no usa ningun AAF. */
    void spareAudio()
    {
        auto* e = edit();
        if (e == nullptr) return;
        juce::Array<juce::File> rest;
        for (auto& a : contents.audios) rest.add (root.getChildFile (a));
        for (auto& a : aafs) rest = Intake::unused (*a.doc, rest, root);

        auto doc = std::make_shared<Aaf::Document>();
        const auto bad = Intake::asSpare (*e, rest, *doc);
        unreadable (bad);
        for (auto& f : bad) rest.removeAllInstancesOf (f);
        if (doc->numClips() == 0) return loneVideos();

        AafImportPanel::Options o;
        o.where.markers = o.where.video = false;
        AafImport::start (ctx, doc, o, [self = shared_from_this(), doc, rest] (const AafImport::Outcome& r)
        {
            if (self->edit() == nullptr) return;

            if (! r.ok)
                self->notPlaced.add (T ("Audios que no usa ningún AAF: ") + self->pathsOf (rest) + (r.cancelled ? T (". Lo has cancelado.") : ": " + r.error));
            else
            {
                self->entered.add (T ("Audios que no usa ningún AAF, cada uno en su pista, al principio, en silencio y en naranja: ") + self->pathsOf (rest));
                self->doubts.add (T ("Escucha los audios en naranja: pueden ser Totales doblados u otra versión. Quita el Mute de los que valgan y borra el resto."));
                for (auto& f : rest)
                    if (const auto tc = SessionTc::fileOriginSeconds (f); tc && *tc > 0.0)
                        self->review.add (f.getFileName() + T (" lleva timecode propio, ") + tc::toString (tc::nearestFrame (*tc, SessionTc::rate (*self->edit())), SessionTc::rate (*self->edit())) + T (", y se ha puesto al principio."));
                for (auto& w : r.warnings) self->review.add (w);
            }

            self->loneVideos();
        });
    }

    juce::String pathsOf (const juce::Array<juce::File>& files) const
    {
        juce::StringArray s;
        for (auto& f : files) s.add (f.getRelativePathFrom (root));
        return s.joinIntoString (", ");
    }

    void unreadable (const juce::Array<juce::File>& files)
    {
        for (auto& f : files) notPlaced.add (T ("Audio que no se puede leer: ") + f.getRelativePathFrom (root));
    }

    /** Los videos que no son de ningun AAF, detras de todo lo demas. */
    void loneVideos()
    {
        auto* e = edit();
        if (e == nullptr) return;

        for (auto& v : videos)
            if (v.error.isEmpty() && ! v.paired)
            {
                Markers::add (*e, at, stem (v.path));
                entered.add (T ("Vídeo ") + v.path + T (", sin AAF · desde ") + tcOf (at));
                doubts.add (T ("El vídeo ") + v.path + T (" no es de ningún AAF: está detrás de los demás."));
                if (v.withAudio) review.add (T ("El audio del vídeo ") + v.path + T (" suena en «Solo escucha»: se oye en los monitores y no llega al Master."));
                leaveGapAfter (*e, putVideo (*e, v, at));
            }

        finish();
    }

    //==============================================================================
    /** Sin AAF: el TC lo pone el primer video, y antes que los audios, que si llevan TC van a su sitio. */
    void withoutAaf()
    {
        auto* e = edit();
        if (e == nullptr) return;
        bool first = true;

        // Con varias piezas o versiones, cada video en el sitio de la suya
        const bool pieces = ordered();
        std::vector<size_t> order;
        for (size_t i = 0; i < videos.size(); ++i) if (videos[i].error.isEmpty()) order.push_back (i);
        if (pieces) std::stable_sort (order.begin(), order.end(), [this] (size_t a, size_t b) { return slotOf[a] < slotOf[b]; });

        for (auto n : order)
        {
            auto& v = videos[n];
            const auto& info = v.prepared.info;
            double start = pieces ? slots[(size_t) slotOf[n]].start : 0.0;

            if (! first && ! pieces)
            {
                // En su TC, si no pisa a otro video. Si no, detras
                const auto own = Video::originStart (*e, info);
                bool free = own && info.startTc.isNotEmpty() && *own >= 0.0 && *own < 3600.0;
                for (auto& k : Video::clips (*e)) free = free && (k.end() <= *own + 0.001 || k.start() >= *own + info.seconds() - 0.001);
                if (free) start = *own; else { leaveGapAfter (*e, Video::end (*e)); start = at; }
            }

            const double end = putVideo (*e, v, start, first && ! pieces ? info.startTc : juce::String());
            if (v.withAudio) review.add (T ("El audio del vídeo ") + v.path + T (" suena en «Solo escucha»: se oye en los monitores y no llega al Master."));
            if (videos.size() > 1) Markers::add (*e, start, stem (v.path));
            entered.add (T ("Vídeo ") + v.path + T (" · desde ") + tcOf (start));
            if (pieces) pushAfter (*e, slotOf[n], end);
            at = juce::jmax (at, end);
            first = false;
        }

        // Venia un AAF que no se puede usar: no se sabe que son los audios
        if (! contents.aafs.isEmpty()) return spareThenFinish();

        juce::Array<juce::File> audios;
        for (auto& a : contents.audios) audios.add (root.getChildFile (a));
        auto doc = std::make_shared<Aaf::Document>();
        unreadable (Intake::fromLoose (*e, audios, *doc));
        if (doc->numClips() == 0) return finish();

        AafImportPanel::Options o;
        o.profile = profile;
        o.where.followTemplate = true;
        AafImport::start (ctx, doc, o, [self = shared_from_this(), audios] (const AafImport::Outcome& r)
        {
            if (r.ok) { self->entered.add (T ("Audios: ") + r.sorted); for (auto& w : r.warnings) self->review.add (w); }
            else      self->notPlaced.add (T ("Audios: ") + self->pathsOf (audios) + (r.cancelled ? T (". Lo has cancelado.") : ": " + r.error));
            self->finish();
        });
    }

    void spareThenFinish()
    {
        for (auto& v : videos) v.paired = true;         // ya estan puestos
        spareAudio();
    }

    //==============================================================================
    void finish()
    {
        if (edit() == nullptr) return;
        if (! aafs.empty() || ordered()) markPieces (*edit());
        if (onlyScript())
        {
            const int n = writeTexts (*edit());
            entered.add (juce::String ((int) slots.size()) + T (slots.size() == 1 ? " pieza, con su marcador, y " : " piezas, con sus marcadores, y ") + juce::String (n) + T (" textos en la pista de textos."));
            review.add (T ("Solo ha venido el guion. Para usar los Totales de otro trabajo: Promo > Traer Totales de otro trabajo…"));
        }
        ctx.studio.saveSession();
        if (! otherTc.isEmpty())      review.add (T ("Vídeos con otro timecode que el de su AAF, puestos a su principio: ") + otherTc.joinIntoString (", "));
        if (! silentVideos.isEmpty()) review.add (T ("Vídeos que traen audio propio, que no se ha puesto: ") + silentVideos.joinIntoString (", ") + T (". Para tenerlo, Archivo > Importar > Importar vídeo, con «Traer también su audio»."));
        doubts.addArray (review);
        review = doubts;
        if (anyVideo && hooks.onVideo) hooks.onVideo();

        auto list = [] (const juce::StringArray& s, int most)
        {
            juce::String r;
            for (int i = 0; i < s.size() && i < most; ++i)
                r << "\n" << (s[i].startsWith (" ") ? juce::String() : juce::String::fromUTF8 ("· "))
                  << (s[i].length() > 260 && most < 1000 ? s[i].substring (0, 257) + T ("…") : s[i]);
            if (s.size() > most) r << "\n" << T ("…y ") << s.size() - most << T (" más.");
            return r;
        };
        auto text = [&] (int most)
        {
            juce::String r;
            if (! notUnpacked.isEmpty()) r << T ("NO HA SALIDO DEL ZIP") << list (notUnpacked, most) << "\n" << T ("Lo demás ha entrado. Pide que te lo manden otra vez, o sácalo tú del zip e impórtalo aparte.") << "\n\n";
            if (! badScripts.isEmpty()) r << T ("EL GUION NO SE HA PODIDO LEER") << list (badScripts, most) << "\n" << T ("Los audios se han repartido sin él. Ábrelo en Word o LibreOffice, guárdalo como .docx y cárgalo con Promo > Qué es cada audio > Guion…") << "\n\n";
            r << T ("HA ENTRADO") << (entered.isEmpty() ? "\n" + T ("Nada.") : list (entered, most));
            r << "\n\n" << T ("REVISA") << (review.isEmpty() ? "\n" + T ("Nada: todo está claro.") : list (review, most));
            if (! notPlaced.isEmpty()) r << "\n\n" << T ("NO VA EN LA LÍNEA DE TIEMPO") << list (notPlaced, most);
            return r;
        };

        const auto file = session.getParentDirectory().getChildFile (T ("Resumen de la importación.txt"));
        const bool saved = file.replaceWithText (T ("Material: ") + contents.source.getFileName() + "\n\n" + text (100000), false, false, "\r\n");
        if (hooks.onDone) hooks.onDone (text (8) + (saved ? "\n\n" + T ("Queda escrito entero en «") + file.getFileName() + T ("», en la carpeta de la sesión.") : juce::String()));
    }
};

/** Lo largo: sacar el zip, leer los AAF, mirar los videos y emparejarlos. Al acabar lo pone en la sesion. Se borra solo. */
struct Bringer : public juce::ThreadWithProgressWindow
{
    Bringer (AppContext& c, const Intake::Contents& x, const juce::String& p, IntakeUi::Hooks h)
        : ThreadWithProgressWindow (T ("Preparando el material"), true, true, 10000, T ("Cancelar")),
          ctx (c), job (std::make_shared<Placer> (c))
    {
        job->contents = x;
        job->profile = p;
        job->hooks = std::move (h);
        setStatusMessage (x.zip ? T ("Sacando el material del zip…") : T ("Leyendo el material…"));
    }

    void run() override
    {
        auto& contents = job->contents;
        auto& root = job->root;
        root = contents.source;

        if (contents.zip)
        {
            root = job->session.getParentDirectory().getNonexistentChildFile ("Material", {}, false);
            result = Intake::unpack (contents, root, [this] (double p) { setProgress (p * 0.9); return ! threadShouldExit(); }, &job->notUnpacked);
            if (result.failed()) return;

            // Lo que no ha salido ya se dice en el resumen: que no vuelva a fallar mas adelante
            for (auto* l : { &contents.aafs, &contents.videos, &contents.audios, &contents.documents })
                for (int i = l->size(); --i >= 0;) if (! root.getChildFile ((*l)[i]).existsAsFile()) l->remove (i);

            juce::Array<juce::File> files;
            for (auto& p : contents.audios) if (files.size() < 200) files.add (root.getChildFile (p));
            material = SessionFormat::propose (ctx.studio.getEngine(), files);
        }

        setProgress (-1.0);

        // El guion: todos los documentos que lo son. Puede venir uno por duracion o por version, o el mismo en dos formatos
        std::vector<ScriptPlan::Source> scripts;
        for (auto& path : contents.documents)
        {
            if (threadShouldExit()) return;
            setStatusMessage (T ("Leyendo ") + path + T ("…"));
            std::vector<ScriptText::Cell> cells;
            if (const auto r = ScriptText::readCells (root.getChildFile (path), cells); r.failed()) { job->badScripts.add (path + ": " + r.getErrorMessage()); continue; }
            ScriptPlan::Plan p;
            if (ScriptPlanUi::read (root.getChildFile (path), job->profile, p).wasOk()) scripts.push_back ({ path, p });
        }
        if (! scripts.empty())
        {
            const auto all = ScriptPlan::join (std::move (scripts));
            if (! all.plan.isEmpty() && ! all.used.isEmpty())
            {
                job->plan = all.plan;
                job->plan->names.clear();
                ScriptPlanUi::nameVersions (*job->plan, job->profile);
                job->scripts = all.used;
                job->repeated = all.repeated;
                job->scriptFile = all.used.joinIntoString (", ");
            }
        }

        for (auto& path : contents.aafs)
        {
            if (threadShouldExit()) return;
            setStatusMessage (T ("Leyendo ") + path + T (" y buscando su audio…"));
            auto doc = std::make_shared<Aaf::Document>();
            const auto r = Aaf::read (root.getChildFile (path), root, *doc);

            if (r.failed())                 job->notPlaced.add ("AAF " + path + ": " + r.getErrorMessage());
            else if (doc->numClips() == 0)  job->notPlaced.add ("AAF " + path + T (": no tiene clips de audio."));
            else                            job->aafs.push_back ({ path, doc, {}, -1, {} });
        }

        std::vector<Intake::Piece> a, v;
        std::vector<int> which;

        for (auto& path : contents.videos)
        {
            if (threadShouldExit()) return;
            setStatusMessage (T ("Mirando ") + path + T ("…"));
            Placer::Videos x;
            x.path = path;
            const auto r = VideoImport::prepare (root.getChildFile (path), job->session.getParentDirectory(), false, false, x.prepared,
                                                 [this] (double, const juce::String&) { return ! threadShouldExit(); });
            if (r.failed())                             x.error = r.getErrorMessage();
            else if (x.prepared.info.frames <= 0)       x.error = T ("no se puede abrir.");
            else { v.push_back ({ root.getChildFile (path).getFileName(), x.prepared.info.seconds(), {} }); which.push_back ((int) job->videos.size()); }
            job->videos.push_back (std::move (x));
        }

        for (auto& d : job->aafs)
        {
            juce::String own;
            if (d.doc->video) own = d.doc->video->file != juce::File() ? d.doc->video->file.getFileName() : Aaf::pathOf (d.doc->video->original).fromLastOccurrenceOf ("/", false, false);
            a.push_back ({ root.getChildFile (d.path).getFileName(), d.doc->end(), own });
        }

        const auto pairs = Intake::match (a, v);
        for (size_t i = 0; i < pairs.size(); ++i)
            if (pairs[i].video >= 0)
            {
                job->aafs[i].video = which[(size_t) pairs[i].video];
                job->aafs[i].doubt = pairs[i].doubt;
                auto& chosen = job->videos[(size_t) job->aafs[i].video];
                chosen.paired = true;

                if (auto& own = job->aafs[i].doc->video)
                {
                    job->aafs[i].says = Placer::saysVideo (*job->aafs[i].doc, chosen.path);
                    own->file = root.getChildFile (chosen.path);        // y no se avisa de que falta el otro
                }
            }

        // El audio de cada video, a su propia pista: en Mute si es de un AAF y, si no, en «Solo escucha»
        for (auto& x : job->videos)
            if (x.error.isEmpty() && x.prepared.info.audioChannels > 0)
            {
                setStatusMessage (T ("Sacando el audio de ") + x.path + T ("…"));
                VideoImport::Prepared p;
                const auto r = VideoImport::prepare (root.getChildFile (x.path), job->session.getParentDirectory(), false, true, p,
                                                     [this] (double, const juce::String&) { return ! threadShouldExit(); });
                if (threadShouldExit()) return;
                if (r.wasOk()) { x.prepared = p; x.withAudio = true; }
                else           job->review.add (T ("No se ha podido sacar el audio del vídeo ") + x.path + ": " + r.getErrorMessage());
            }
    }

    void threadComplete (bool cancelled) override
    {
        const std::unique_ptr<Bringer> self (this);

        if (cancelled || ctx.edit() == nullptr || ctx.studio.getSessionFile() != job->session) return;
        if (result.failed()) return tell (result.getErrorMessage());
        if (material && std::abs (material->format.rate - SessionFormat::of (*ctx.edit()).rate) > 0.5)
            job->review.add (T ("El material va a ") + SessionFormat::rateText (material->format.rate) + T (" y la sesión a ") + SessionFormat::rateText (SessionFormat::of (*ctx.edit()).rate) + T (": suena bien, pero si prefieres otra frecuencia, crea la sesión con ella."));
        if (! job->plan || ! job->hooks.checkScript) return job->start();
        job->hooks.checkScript (job->scriptFile, job->profile, *job->plan, [job = job] (std::optional<ScriptPlan::Plan> p)
        {
            job->plan = std::move (p);
            if (! job->plan) { job->scriptFile = {}; job->scripts.clear(); }
            job->start();
        });
    }

    AppContext& ctx;
    const std::shared_ptr<Placer> job;
    juce::Result result { juce::Result::ok() };
    std::optional<SessionFormat::Proposal> material;       // de un zip
};
} // namespace

//==============================================================================
IntakePanel::IntakePanel (AppContext& c, const Intake::Contents& x) : ctx (c), contents (x)
{
    auto style = [this] (juce::Label& l, const juce::String& text, juce::Colour colour, float size, bool bold = false)
    {
        l.setText (text, juce::dontSendNotification);
        l.setFont (juce::FontOptions (size, bold ? juce::Font::bold : juce::Font::plain));
        l.setColour (juce::Label::textColourId, colour);
        l.setJustificationType (juce::Justification::topLeft);
        l.setBorderSize ({ 1, 0, 1, 0 });
        addAndMakeVisible (l);
    };
    style (title, contents.source.getFileName(), txui::text, 15.0f, true);
    style (found, T ("Trae ") + contents.describe() + ".", txui::dim, 13.5f);
    style (nameLabel, T ("Nombre"), txui::text, 14.0f);
    style (templateLabel, T ("Plantilla"), txui::text, 14.0f);
    style (sortLabel, T ("Reparto"), txui::text, 14.0f);
    style (versionsLabel, T ("Versiones"), txui::text, 14.0f);
    style (note, T ("Crea la sesión con la plantilla y pone todo lo que trae, cada clip en su pista. Con un AAF, la sesión toma su timecode y sus fps. Si hay varios, van uno detrás de otro. "
                    "La carpeta o el zip de origen no se tocan."), txui::dim, 13.0f);

    auto& props = ctx.studio.getEngine().getPropertyStorage().getPropertiesFile();
    name.setText (contents.name, false);
    name.setSelectAllWhenFocused (true);
    addAndMakeVisible (name);
    dateFirst.setToggleState (props.getBoolValue (SessionName::dateFirstKey), juce::dontSendNotification);
    dateFirst.onClick = [this] { ctx.studio.getEngine().getPropertyStorage().getPropertiesFile().setValue (SessionName::dateFirstKey, dateFirst.getToggleState()); };
    HelpCatalog::tag (dateFirst, "start.date");
    addAndMakeVisible (dateFirst);

    for (auto& t : UserTemplates::sessions()) { ids.add (t.id()); templates.addItem (t.label(), ids.size()); }
    if (! ids.isEmpty()) templates.addSeparator();
    for (auto& t : Templates::getAll())       { ids.add (t.id);   templates.addItem (t.name, ids.size()); }
    // Solo el guion: casi siempre es una cuna de radio
    const int last = ids.indexOf (contents.onlyScript() ? juce::String ("cuna") : props.getValue (templateKey, "spot"));
    templates.setSelectedId (juce::jmax (0, last) + 1, juce::dontSendNotification);
    addAndMakeVisible (templates);

    const auto profiles = WorkProfile::names();
    for (int i = 0; i < profiles.size(); ++i) sorting.addItem (T ("Perfil ") + profiles[i], i + 1);
    sorting.setSelectedId (juce::jmax (0, profiles.indexOf (props.getValue (profileKey), true)) + 1, juce::dontSendNotification);
    addAndMakeVisible (sorting);

    for (int i = 1; i <= 12; ++i) versions.addItem (juce::String (i) + T (i == 1 ? " versión de cada duración" : " versiones de cada duración"), i);
    versions.setSelectedId (1, juce::dontSendNotification);
    if (! contents.documents.isEmpty()) versions.setTooltip (T ("Si el guion lo dice, manda el guion."));
    addAndMakeVisible (versions);
    HelpCatalog::tag (versions, "intake.versions");

    // El formato, segun lo que trae. Un zip aun no se puede leer: 48 kHz, y si no cuadra se dice al acabar
    style (rateLabel, T ("Muestreo"), txui::text, 14.0f);
    for (int r : { 44100, 48000, 88200, 96000 }) rate.addItem (SessionFormat::rateText (r), r);
    rate.setSelectedId (48000, juce::dontSendNotification);
    if (! contents.zip)
    {
        juce::Array<juce::File> files;
        for (auto& a : contents.audios) if (files.size() < 200) files.add (contents.source.getChildFile (a));
        // Un disco de red lento no deja la ventana congelada: medio segundo da para saberlo
        const auto until = juce::Time::getMillisecondCounter() + 500;
        if (const auto p = SessionFormat::propose (ctx.studio.getEngine(), files, [until] { return juce::Time::getMillisecondCounter() > until; }))
        {
            if (const int r = juce::roundToInt (p->format.rate); rate.indexOfItemId (r) >= 0) rate.setSelectedId (r, juce::dontSendNotification);
            bits = p->format.bits;
        }
    }
    addAndMakeVisible (rate);
    HelpCatalog::tag (rate, "session.sound");

    MainKey::accept (create);
    create.onClick = [this]
    {
        const auto o = getOptions();
        auto& p = ctx.studio.getEngine().getPropertyStorage().getPropertiesFile();
        if (! contents.onlyScript()) p.setValue (templateKey, o.templateId);     // la de las cunas no pasa a ser la de siempre
        p.setValue (profileKey, o.profile);
        if (onCreate) if (const auto r = onCreate (o); r.failed()) return tell (r.getErrorMessage());
        const auto f = onCreated;
        if (auto* w = findParentComponentOfClass<juce::DialogWindow>()) w->exitModalState (1);
        if (f) f (o);
    };
    cancel.onClick = [this] { if (auto* w = findParentComponentOfClass<juce::DialogWindow>()) w->exitModalState (0); };
    name.onTextChange = [this] { create.setEnabled (name.getText().trim().isNotEmpty()); };
    addAndMakeVisible (create);
    addAndMakeVisible (cancel);

    HelpCatalog::tag (*this, "intake");
    HelpCatalog::tag (templates, "start.template");
    HelpCatalog::tag (sorting, "aaf.sort");
    setSize (560, 408);
}

IntakePanel::Options IntakePanel::getOptions() const
{
    return { dateFirst.getToggleState() ? SessionName::withDate (name.getText().trim(), juce::Time::getCurrentTime()) : name.getText().trim(), ids[templates.getSelectedId() - 1], WorkProfile::names()[sorting.getSelectedId() - 1], versions.getSelectedId(), { (double) rate.getSelectedId(), bits } };
}

void IntakePanel::resized()
{
    auto r = getLocalBounds().reduced (18, 14);
    title.setBounds (r.removeFromTop (24));
    found.setBounds (r.removeFromTop (24));
    r.removeFromTop (8);

    for (auto [l, c] : { std::pair<juce::Component*, juce::Component*> (&nameLabel, &name), { &templateLabel, &templates }, { &sortLabel, &sorting }, { &versionsLabel, &versions }, { &rateLabel, &rate } })
    {
        auto row = r.removeFromTop (30);
        l->setBounds (row.removeFromLeft (92).withTrimmedTop (5));
        if (c == &name) dateFirst.setBounds (row.removeFromRight (108).withTrimmedLeft (8));
        c->setBounds (row);
        r.removeFromTop (8);
    }

    auto buttons = r.removeFromBottom (32);
    create.setBounds (buttons.removeFromRight (120));
    buttons.removeFromRight (8);
    cancel.setBounds (buttons.removeFromRight (100));
    r.removeFromTop (4);
    note.setBounds (r);
}

//==============================================================================
void IntakeUi::bring (AppContext& ctx, const Intake::Contents& c, const juce::String& profile, Hooks h, int versions)
{
    if (ctx.edit() == nullptr) return;
    auto* b = new Bringer (ctx, c, profile, std::move (h));
    b->job->versions = juce::jmax (1, versions);
    b->launchThread();
}

void IntakeUi::show (AppContext& ctx, const juce::File& f, Hooks h)
{
    Intake::Contents c;
    if (auto r = Intake::look (f, c); r.failed()) return tell (r.getErrorMessage());

    auto* panel = new IntakePanel (ctx, c);
    panel->onCreate = [h] (IntakePanel::Options o) { return h.createSession (o); };
    panel->onCreated = [&ctx, c, h] (IntakePanel::Options o) { bring (ctx, c, o.profile, h, o.versions); };

    juce::DialogWindow::LaunchOptions o;
    o.content.setOwned (UiScale::fitted (std::unique_ptr<juce::Component> (panel), UiScale::screenFor (juce::TopLevelWindow::getActiveTopLevelWindow())).release());
    o.dialogTitle = T ("Proyecto desde carpeta o zip");
    o.dialogBackgroundColour = juce::Colour (0xff1c2026);
    o.escapeKeyTriggersCloseButton = true;
    o.useNativeTitleBar = true;
    o.resizable = false;
    if (auto* w = o.launchAsync()) { w->setLookAndFeel (&ctx.lnf); WindowPlace::keep (*w, "IntakePanel"); }
}

void IntakeUi::choose (AppContext& ctx, juce::Component& nextTo, Hooks h)
{
    auto open = [&ctx, h] (bool folder)
    {
        auto& props = ctx.studio.getEngine().getPropertyStorage().getPropertiesFile();
        juce::File from (props.getValue (folderKey));
        if (! from.isDirectory()) from = juce::File::getSpecialLocation (juce::File::userHomeDirectory).getChildFile ("Downloads");
        auto chooser = std::make_shared<juce::FileChooser> (folder ? T ("La carpeta del trabajo") : T ("El zip del trabajo"), from, folder ? juce::String() : juce::String ("*.zip"));
        chooser->launchAsync (juce::FileBrowserComponent::openMode | (folder ? juce::FileBrowserComponent::canSelectDirectories : juce::FileBrowserComponent::canSelectFiles),
                              [&ctx, chooser, h] (const juce::FileChooser& fc)
        {
            const auto f = fc.getResult();
            if (f == juce::File()) return;
            ctx.studio.getEngine().getPropertyStorage().getPropertiesFile().setValue (folderKey, f.getParentDirectory().getFullPathName());
            show (ctx, f, h);
        });
    };

    juce::PopupMenu m;
    m.addItem (T ("Una carpeta…"), [open] { open (true); });
    m.addItem (T ("Un zip…"), [open] { open (false); });
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (nextTo));
}

} // namespace txs
