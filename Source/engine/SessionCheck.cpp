#include "SessionCheck.h"
#include "AafSort.h"
#include "ClipFormat.h"
#include "ClipGain.h"
#include "Exporter.h"
#include "Identify.h"
#include "Listen.h"
#include "Markers.h"
#include "Reference.h"
#include "Routing.h"
#include "Templates.h"
#include "Versions.h"
#include "WorkProfile.h"
#include "ui/Text.h"

using tx::T;

namespace txs::SessionCheck
{
int Report::count (Grade g) const       { return (int) std::count_if (notices.begin(), notices.end(), [g] (auto& n) { return n.grade == g; }); }

static juce::String num (double v, int decimals = 1)      { return juce::String (v, decimals).replaceCharacter ('.', ',').replaceCharacter ('-', (juce::juce_wchar) 0x2212); }
static juce::String quoted (const juce::String& s)        { return T ("«") + s + T ("»"); }

namespace
{
/** Lo que se entrega: las piezas. Sin ellas, los marcadores de ciclo; sin ninguno, toda la sesion. */
struct Part { juce::String name; double start = 0.0, end = 0.0; int seconds = 0; };

std::vector<Part> partsOf (te::Edit& e)
{
    std::vector<Part> r;
    auto pieces = Versions::pieces (e);
    if (pieces.empty()) pieces = Versions::piecesByName (e);
    for (auto& p : pieces)
        if (auto* m = dynamic_cast<te::MarkerClip*> (te::findClipForID (e, p.marker))) r.push_back ({ m->getName(), p.start, p.end, p.seconds });
    if (r.empty()) for (auto* m : Markers::getCycles (e)) r.push_back ({ m->getName(), Markers::timeOf (*m), Markers::endOf (*m), 0 });
    std::stable_sort (r.begin(), r.end(), [] (auto& a, auto& b) { return a.start < b.start; });
    return r;
}

double contentEnd (te::Edit& e)
{
    double z = 0.0;
    for (auto* t : te::getAudioTracks (e)) if (! Reference::is (*t) && ! Listen::is (*t)) for (auto* c : t->getClips()) z = juce::jmax (z, c->getPosition().getEnd().inSeconds());
    return z;
}

/** Las que suenan en la mezcla. */
juce::Array<te::AudioTrack*> sourcesOf (te::Edit& e)
{
    juce::Array<te::AudioTrack*> r;
    for (auto* t : te::getAudioTracks (e))
        if (Routing::isSourceTrack (*t) && ! Reference::is (*t) && ! Listen::is (*t) && ! Routing::isNoOutput (*t) && ! WorkProfile::isGuide (t->getName())) r.add (t);
    return r;
}

/** Hay sonido en el archivo justo en ese borde: cortar ahi sin fundido hace un clic. */
bool loudAt (juce::AudioFormatReader& r, double at, bool start)
{
    juce::AudioBuffer<float> b ((int) juce::jmax (1u, r.numChannels), 32);
    const auto s = (juce::int64) std::llround (at * r.sampleRate) - (start ? 0 : 32);
    if (s < 0 || s + 32 > r.lengthInSamples || ! r.read (&b, 0, 32, s, true, true)) return false;
    float most = 0.0f;
    for (int c = 0; c < b.getNumChannels(); ++c) most = juce::jmax (most, std::abs (b.getSample (c, start ? 0 : 31)));
    return most > 0.01f;            // -40 dBFS
}

/** Energia en la banda de las palabras (400 a 4000 Hz), cada 50 ms. */
struct Band
{
    explicit Band (double rate) : hop ((int) (rate * 0.05))
    {
        for (auto& f : high) f.setCoefficients (juce::IIRCoefficients::makeHighPass (rate, 400.0));
        for (auto& f : low)  f.setCoefficients (juce::IIRCoefficients::makeLowPass (rate, 4000.0));
    }
    void add (const float* l, const float* r, int n)
    {
        for (int i = 0; i < n; ++i)
        {
            const float a = low[0].processSingleSampleRaw (high[0].processSingleSampleRaw (l[i])), b = low[1].processSingleSampleRaw (high[1].processSingleSampleRaw (r[i]));
            sum += (double) a * a + (double) b * b;
            if (++count == hop) { energy.push_back ((float) (sum / hop)); sum = 0.0; count = 0; }
        }
    }
    juce::IIRFilter high[2], low[2];
    int hop, count = 0;
    double sum = 0.0;
    std::vector<float> energy;
};

/** El pico cada 10 ms. */
struct Peaks
{
    explicit Peaks (double rate) : hop ((int) (rate * 0.01)) {}
    void add (const float* l, const float* r, int n)
    {
        for (int i = 0; i < n; ++i)
        {
            top = juce::jmax (top, std::abs (l[i]), std::abs (r[i]));
            if (++count == hop) { level.push_back (top); top = 0.0f; count = 0; }
        }
    }
    int hop, count = 0;
    float top = 0.0f;
    std::vector<float> level;
};

/** La parte de la mezcla que toca a una pieza, a un WAV para medirla igual que al entregar. */
struct Part2File
{
    juce::TemporaryFile temp { ".wav" };
    std::unique_ptr<juce::AudioFormatWriter> writer;
    juce::int64 from = 0, to = 0;
};
} // namespace

//==============================================================================
std::vector<Span> gaps (const std::vector<float>& level, double least)
{
    std::vector<Span> r;
    constexpr float quiet = 0.001f;
    int since = -1;
    bool sounded = false;
    for (int i = 0; i < (int) level.size(); ++i)
    {
        if (level[(size_t) i] >= quiet)
        {
            if (sounded && since >= 0 && (i - since) * 0.01 >= least - 1.0e-9) r.push_back ({ since * 0.01, i * 0.01 });
            sounded = true;
            since = -1;
        }
        else if (since < 0) since = i;
    }
    return r;
}

std::vector<Span> masked (const std::vector<float>& voice, const std::vector<float>& music)
{
    std::vector<Span> r;
    const auto n = juce::jmin (voice.size(), music.size());
    // Lo que es voz: a menos de 20 dB de lo mas fuerte que dice
    float loud = 0.0f;
    for (size_t i = 0; i < n; ++i) loud = juce::jmax (loud, voice[i]);
    if (loud <= 1.0e-9f) return r;
    const float speaking = juce::jmax (1.0e-7f, loud * 0.01f);

    // Con medias de medio segundo: una silaba floja no cuenta
    constexpr int window = 10;
    int from = -1;
    auto close = [&] (int to) { if (from >= 0) { if (! r.empty() && from * 0.05 - r.back().end < 1.0) r.back().end = to * 0.05; else r.push_back ({ from * 0.05, to * 0.05 }); } from = -1; };
    for (int i = 0; i + window <= (int) n; i += window / 2)
    {
        double v = 0.0, m = 0.0;
        int talks = 0;
        for (int k = i; k < i + window; ++k) if (voice[(size_t) k] > speaking) { v += voice[(size_t) k]; m += music[(size_t) k]; ++talks; }
        if (talks >= window / 2 && m > v * 0.25) { if (from < 0) from = i; }
        else close (i + window / 2);
    }
    close ((int) n);
    return r;
}

Clipped clipped (juce::AudioFormatReader& r, double start, double end, const std::function<bool()>& stop)
{
    Clipped c;
    const auto chans = (int) juce::jmax (1u, r.numChannels);
    constexpr int block = 65536;
    juce::AudioBuffer<float> b (chans, block);
    std::vector<int> run ((size_t) chans, 0);
    const auto a = juce::jmax ((juce::int64) 0, (juce::int64) (start * r.sampleRate)), z = juce::jmin (r.lengthInSamples, (juce::int64) (end * r.sampleRate));
    for (auto at = a; at < z && ! (stop && stop()); at += block)
    {
        const int num = (int) juce::jmin ((juce::int64) block, z - at);
        if (! r.read (&b, 0, num, at, true, true)) break;
        for (int k = 0; k < chans; ++k)
        {
            const auto* x = b.getReadPointer (k);
            for (int i = 0; i < num; ++i)
            {
                // Tres o mas seguidas en el tope. Un pico suelto que llega justo no es recorte
                const bool full = std::abs (x[i]) >= 0.99985f && (run[(size_t) k] == 0 || i == 0 || std::abs (x[i] - x[i - 1]) < 1.0e-4f);
                if (! full) { run[(size_t) k] = 0; continue; }
                if (++run[(size_t) k] != 3) continue;
                if (++c.runs == 1) c.first = (double) (at + i) / r.sampleRate;
            }
        }
    }
    return c;
}

//==============================================================================
std::vector<Notice> look (te::Edit& e)
{
    std::vector<Notice> r;
    const auto parts = partsOf (e);
    const auto profile = WorkProfile::load (AafSort::profileOf (e));
    const auto sources = sourcesOf (e);
    auto inPart = [&] (const te::Clip& c)
    {
        if (parts.empty()) return true;
        const double a = c.getPosition().getStart().inSeconds(), z = c.getPosition().getEnd().inSeconds();
        return std::any_of (parts.begin(), parts.end(), [&] (auto& p) { return a < p.end - 0.001 && z > p.start + 0.001; });
    };

    for (auto* t : te::getAudioTracks (e))
        if (t->isSolo (false)) r.push_back ({ Grade::wrong, quoted (t->getName()) + T (" está en Solo."), T ("Al exportar solo sale lo que está en Solo: faltaría todo lo demás."), -1.0, -1.0, t->itemID, {} });

    for (auto* t : sources)
        if (t->isMuted (true) && ! Versions::isTrackName (t->getName()))
            for (auto* c : t->getClips())
                if (inPart (*c)) { r.push_back ({ Grade::look, quoted (t->getName()) + T (" está en Mute y tiene clips."), T ("No sonará en ninguna mezcla. Si es a propósito, está bien."), c->getPosition().getStart().inSeconds(), -1.0, t->itemID, {} }); break; }

    // Un plugin que falta: la mezcla no es la que se hizo
    std::map<juce::String, te::Plugin*> absent;
    for (auto* p : te::getAllPlugins (e, true))
        if (auto* x = dynamic_cast<te::ExternalPlugin*> (p); x != nullptr && x->isMissing() && x->isEnabled()) absent.try_emplace (x->getName(), x);
    for (auto& [name, p] : absent)
    {
        auto* t = p->getOwnerTrack();
        r.push_back ({ Grade::wrong, T ("Falta el plugin ") + quoted (name) + (t != nullptr ? T (" en ") + quoted (t->getName()) : juce::String()) + ".", T ("La mezcla suena sin él: no es la que se hizo. Instálalo, o quítalo si ya no hace falta."), -1.0, -1.0, t != nullptr ? t->itemID : te::EditItemID(), {} });
    }

    // Las piezas: que duren lo suyo, que tengan algo y que tengan locucion
    juce::Array<te::AudioTrack*> voices;
    for (auto* t : sources) if (! Versions::isTrackName (t->getName()) && Identify::roleOfTrack (t->getName(), profile) == Identify::Role::narration) voices.add (t);
    auto sounds = [] (te::AudioTrack& t, const Part& p)
    {
        for (auto* c : t.getClips()) if (! c->isMuted() && c->getPosition().getStart().inSeconds() < p.end - 0.001 && c->getPosition().getEnd().inSeconds() > p.start + 0.001) return ! t.isMuted (true);
        return false;
    };
    const bool anyVoice = std::any_of (parts.begin(), parts.end(), [&] (auto& p) { return std::any_of (voices.begin(), voices.end(), [&] (auto* t) { return sounds (*t, p); }); });
    for (auto& p : parts)
    {
        if (p.seconds > 0 && std::abs (p.end - p.start - p.seconds) > 0.0005)
            r.push_back ({ Grade::wrong, quoted (p.name) + " dura " + num (p.end - p.start, 3) + " s, no " + juce::String (p.seconds) + ".", T ("En emisión, una pieza que no dura lo suyo se corta o deja un hueco."), p.start, p.end, {}, {} });
        if (std::none_of (sources.begin(), sources.end(), [&] (auto* t) { return sounds (*t, p); }))
            r.push_back ({ Grade::wrong, quoted (p.name) + T (" está vacía."), T ("Saldría un archivo en silencio. ¿Falta montar esa versión?"), p.start, p.end, {}, {} });
        else if (anyVoice && std::none_of (voices.begin(), voices.end(), [&] (auto* t) { return sounds (*t, p); }))
            r.push_back ({ Grade::wrong, quoted (p.name) + T (" no tiene locución."), T ("Las otras sí la llevan: puede faltar ese cierre o estar en Mute."), p.start, p.end, {}, {} });
    }

    // Cortes sin fundido, donde el audio no esta en silencio
    for (auto* t : sources)
        for (auto* k : t->getClips())
        {
            auto* c = dynamic_cast<te::WaveAudioClip*> (k);
            if (c == nullptr || c->isMuted() || ! inPart (*c)) continue;
            const auto file = c->getOriginalFile();
            std::unique_ptr<juce::AudioFormatReader> reader (te::AudioFileUtils::createReaderFor (e.engine, file));
            if (reader == nullptr)
            {
                r.push_back ({ Grade::wrong, quoted (c->getName()) + T (" no se puede leer."), T ("Falta su archivo de audio o está dañado: ese clip no suena."), c->getPosition().getStart().inSeconds(), -1.0, t->itemID, c->itemID });
                continue;
            }
            const double a = c->getPosition().getStart().inSeconds(), z = c->getPosition().getEnd().inSeconds();
            for (bool start : { true, false })
            {
                const double edge = start ? a : z;
                if ((start ? c->getFadeIn() : c->getFadeOut()).inSeconds() > 0.0005) continue;
                // Pegado a otro que sigue por el mismo sitio del mismo archivo: no hay corte. Con uno encima, su fundido manda
                bool joined = false;
                for (auto* o : t->getClips())
                {
                    if (o == c) continue;
                    const double oa = o->getPosition().getStart().inSeconds(), oz = o->getPosition().getEnd().inSeconds();
                    if (edge > oa + 0.0005 && edge < oz - 0.0005) joined = true;
                    else if (std::abs ((start ? oz : oa) - edge) < 0.0005)
                        if (auto* w = dynamic_cast<te::WaveAudioClip*> (o); w != nullptr && w->getOriginalFile() == file && std::abs (ClipGain::toSource (*w, edge) - ClipGain::toSource (*c, edge)) < 0.0005) joined = true;
                }
                if (joined || ! loudAt (*reader, ClipGain::toSource (*c, edge), start)) continue;
                r.push_back ({ Grade::look, quoted (c->getName()) + (start ? T (" empieza") : T (" acaba")) + T (" de golpe, sin fundido."), T ("Cortar donde hay sonido deja un clic. Con un fundido de 5 a 10 ms basta."), edge, -1.0, t->itemID, c->itemID });
            }
        }
    return r;
}

Report run (te::Edit& e)
{
    Report report;
    auto& r = report.notices;
    r = look (e);

    auto parts = partsOf (e);
    if (parts.empty())
    {
        const double end = contentEnd (e);
        if (end <= 0.0) { report.error = T ("No hay audio en la sesión."); return report; }
        parts.push_back ({ T ("Toda la sesión"), 0.0, end, 0 });
    }

    // Clips recortados: en su archivo, solo lo que se usa
    for (auto* t : sourcesOf (e))
        for (auto* k : t->getClips())
        {
            auto* c = dynamic_cast<te::WaveAudioClip*> (k);
            if (c == nullptr || c->isMuted()) continue;
            std::unique_ptr<juce::AudioFormatReader> reader (te::AudioFileUtils::createReaderFor (e.engine, c->getOriginalFile()));
            if (reader == nullptr) continue;
            const auto x = clipped (*reader, ClipGain::toSource (*c, c->getPosition().getStart().inSeconds()), ClipGain::toSource (*c, c->getPosition().getEnd().inSeconds()));
            if (x.runs > 0)
                r.push_back ({ Grade::look, quoted (c->getName()) + T (" viene recortado: ") + juce::String (x.runs) + (x.runs == 1 ? T (" pico plano.") : T (" picos planos.")), T ("Se grabó o se exportó por encima de 0 dBFS. Bajarlo no lo arregla: si se oye, pide el audio otra vez."), ClipGain::toEdit (*c, x.first), -1.0, t->itemID, c->itemID });
        }

    // La mezcla, la voz y la musica, tal como llegan al master
    const double rate = 48000.0;
    const auto profile = WorkProfile::load (AafSort::profileOf (e));
    auto isMusic = [&] (te::AudioTrack& t) { return Identify::roleOfTrack (t.getName(), profile) == Identify::Role::music; };
    auto reaches = [] (te::AudioTrack& t, te::AudioTrack& bus)
    {
        auto* x = t.getOutput().getDestinationTrack();
        for (int k = 0; x != nullptr && k < 16; ++k, x = x->getOutput().getDestinationTrack()) if (x == &bus) return true;
        return false;
    };
    juce::Array<te::AudioTrack*> voices, musics;
    for (auto* t : sourcesOf (e))
    {
        if (t->isMuted (true) || t->getClips().isEmpty()) continue;
        const auto role = Identify::roleOfTrack (t->getName(), profile);
        if (role != Identify::Role::narration && role != Identify::Role::totales && role != Identify::Role::music) continue;
        // Si sale por un bus de los suyos, el bus: ahi va el Ducker
        auto* last = t;
        for (int k = 0; k < 8; ++k)
        {
            auto* bus = last->getOutput().getDestinationTrack();
            if (bus == nullptr) break;
            // Con algo de otra clase dentro, aunque llegue por otro bus, ya no es solo suyo
            bool own = true;
            for (auto* o : te::getAudioTracks (e))
                if (! o->getClips().isEmpty() && reaches (*o, *bus) && isMusic (*o) != (role == Identify::Role::music)) own = false;
            if (! own) break;
            last = bus;
        }
        (role == Identify::Role::music ? musics : voices).addIfNotAlreadyThere (last);
    }

    std::vector<std::unique_ptr<Part2File>> files;
    juce::WavAudioFormat wav;
    for (auto& p : parts)
    {
        auto f = std::make_unique<Part2File>();
        f->from = (juce::int64) std::llround (p.start * rate);
        f->to = (juce::int64) std::llround (p.end * rate);
        auto out = f->temp.getFile().createOutputStream();
        if (out != nullptr) f->writer.reset (wav.createWriterFor (out.get(), rate, 2, 32, {}, 0));
        if (f->writer != nullptr) out.release();
        else { report.error = T ("No se puede escribir en la carpeta temporal: ¿está lleno el disco?"); return report; }
        files.push_back (std::move (f));
    }

    Peaks peaks (rate);
    juce::int64 at = 0;
    const auto master = [&] (const float* l, const float* right, int n)
    {
        peaks.add (l, right, n);
        for (auto& f : files)
        {
            const auto a = juce::jmax (at, f->from), z = juce::jmin (at + n, f->to);
            if (z <= a) continue;
            const float* chans[] { l + (a - at), right + (a - at) };
            f->writer->writeFromFloatArrays (chans, 2, (int) (z - a));
        }
        at += n;
    };
    std::map<te::EditItemID, Exporter::Listener> taps;
    std::map<te::EditItemID, std::shared_ptr<Band>> bands;
    for (auto* list : { &voices, &musics })
        for (auto* t : *list)
        {
            auto b = std::make_shared<Band> (rate);
            bands[t->itemID] = b;
            taps[t->itemID] = [b] (const float* l, const float* right, int n) { b->add (l, right, n); };
        }

    const auto heard = Exporter::listen (e, T ("Comprobando la sesión"), rate, taps, master);
    for (auto& f : files) f->writer.reset();
    if (heard == Exporter::Heard::cancelled) { report.cancelled = true; return report; }
    if (heard == Exporter::Heard::failed)    { report.error = T ("No se ha podido escuchar la mezcla."); return report; }

    // Sonoridad y pico por version
    const bool aims = Templates::hasLoudnessTarget (e);
    const float aim = aims ? Templates::getLoudnessTarget (e) : 0.0f, ceiling = aims ? Templates::getTruePeakCeiling (e) : 0.0f;
    std::vector<float> all;
    for (size_t i = 0; i < parts.size(); ++i)
    {
        const auto& p = parts[i];
        float lufs = -100.0f, peak = -100.0f;
        double length = 0.0;
        Exporter::measureFile (files[i]->temp.getFile(), lufs, peak, length);
        if (lufs <= -70.0f) continue;                   // vacia: ya se ha dicho
        all.push_back (lufs);
        const auto said = quoted (p.name) + ": " + num (lufs) + T (" LUFS, pico ") + num (peak) + " dBTP.";
        if (peak > 0.0f)
            r.push_back ({ Grade::wrong, said, T ("El pico pasa de 0: puede distorsionar. Baja el master o entrega con techo de pico."), p.start, p.end, {}, {} });
        else if (aims && std::abs (lufs - aim) > 1.0f)
            r.push_back ({ Grade::look, said, T ("El objetivo de la sesión es ") + num (aim) + T (" LUFS. Al exportar con ese nivel se corrige sola la ganancia") + (lufs < aim && peak + aim - lufs > ceiling ? T (", pero el pico no deja llegar: hace falta un limitador.") : juce::String (".")), p.start, p.end, {}, {} });
        else
            r.push_back ({ Grade::good, said, aims ? T ("En el objetivo de la sesión (") + num (aim) + " LUFS, ±1)." : T ("La sesión no tiene objetivo de sonoridad: se elige pulsando «Objetivo» en el master."), p.start, p.end, {}, {} });
    }
    if (all.size() > 1)
        if (const auto [lo, hi] = std::minmax_element (all.begin(), all.end()); *hi - *lo > 1.0f)
            r.push_back ({ Grade::look, T ("Entre la versión más floja y la más fuerte hay ") + num (*hi - *lo) + " LU.", T ("Las versiones de una misma pieza deberían sonar igual de altas."), -1.0, -1.0, {}, {} });

    // Silencios raros y musica que tapa
    std::vector<float> voice, music;
    auto sum = [&] (std::vector<float>& to, const juce::Array<te::AudioTrack*>& from)
    {
        for (auto* t : from) { auto& x = bands[t->itemID]->energy; if (to.size() < x.size()) to.resize (x.size(), 0.0f); for (size_t i = 0; i < x.size(); ++i) to[i] += x[i]; }
    };
    // Las tomas empiezan donde empieza lo escuchado: con el master, en 0
    sum (voice, voices);
    sum (music, musics);
    auto cut = [] (const std::vector<float>& v, double a, double z, double hop) { const auto i = juce::jmin (v.size(), (size_t) (a / hop)), k = juce::jmin (v.size(), (size_t) (z / hop)); return std::vector<float> (v.begin() + (std::ptrdiff_t) i, v.begin() + (std::ptrdiff_t) juce::jmax (i, k)); };
    for (auto& p : parts)
    {
        for (auto& g : gaps (cut (peaks.level, p.start, p.end, 0.01), 0.8))
            r.push_back ({ Grade::look, quoted (p.name) + T (" se queda en silencio ") + num (g.end - g.start) + " s.", T ("No suena nada en ninguna pista. Puede ser un hueco entre clips o un fundido demasiado largo."), p.start + g.start, p.start + g.end, {}, {} });

        // Un aviso por pieza, en el tramo mas largo. Menos de un segundo en total no es para avisar
        double total = 0.0;
        Span m;
        const auto spans = masked (cut (voice, p.start, p.end, 0.05), cut (music, p.start, p.end, 0.05));
        for (auto& x : spans) { total += x.end - x.start; if (x.end - x.start > m.end - m.start) m = x; }
        if (total >= 1.0)
            r.push_back ({ Grade::look, T ("La música tapa la voz en ") + quoted (p.name) + ", " + num (total) + " s" + (spans.size() > 1 ? T (" en ") + juce::String ((int) spans.size()) + T (" sitios. Te lleva al más largo.") : juce::String (".")), T ("En la zona de las palabras (400 a 4000 Hz) queda a menos de 6 dB de la voz. Bájala ahí o usa un Ducker."), p.start + m.start, p.start + m.end, musics.isEmpty() ? te::EditItemID() : musics[0]->itemID, {} });
    }

    std::stable_sort (r.begin(), r.end(), [] (auto& a, auto& b) { return (int) a.grade != (int) b.grade ? (int) a.grade > (int) b.grade : a.start < b.start; });
    return report;
}
} // namespace txs::SessionCheck
