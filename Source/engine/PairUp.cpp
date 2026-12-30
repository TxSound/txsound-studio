#include "PairUp.h"
#include "ClipFormat.h"
#include "Routing.h"
#include "TrackHelpers.h"
#include "ui/Text.h"

using tx::T;

namespace txs::PairUp
{
int sideOf (const juce::String& name, juce::String& rest)
{
    auto s = name.trim();
    for (auto* x : { ".wav", ".wave", ".aif", ".aiff", ".bwf", ".mp3", ".mxf" })
        if (s.endsWithIgnoreCase (x)) { s = s.dropLastCharacters ((int) std::strlen (x)); break; }
    s = s.toLowerCase();
    rest = s;

    // «tema.L», «tema_R», «tema A1», «tema-02», «tema izq», «L tema»
    static const char* const left[]  { "l", "left", "izq", "izda", "izquierda", "a1", "ch1", "1", "01" };
    static const char* const right[] { "r", "right", "der", "dcha", "derecha", "a2", "ch2", "2", "02" };
    auto breaks = [] (juce::juce_wchar c) { return juce::String (" ._-()[]").containsChar (c); };
    s = s.trimCharactersAtEnd (" )]");
    int at = s.length();
    while (at > 0 && ! breaks (s[at - 1])) --at;
    const auto last = s.substring (at);

    if (at > 0)
        for (int k = 0; k < 9; ++k)
        {
            if (last != left[k] && last != right[k]) continue;
            rest = s.substring (0, at).trimCharactersAtEnd (" ._-([");
            return last == left[k] ? 0 : 1;
        }

    const auto first = s.initialSectionNotContaining (" ._-");
    if (first.length() < s.length())
        for (int k = 0; k < 5; ++k)
            if (first == left[k] || first == right[k])
            {
                rest = s.substring (first.length()).trimCharactersAtStart (" ._-");
                return first == left[k] ? 0 : 1;
            }
    return -1;
}

Likeness compare (const std::vector<float>& a, const std::vector<float>& b, double rate)
{
    Likeness r;
    const size_t n = juce::jmin (a.size(), b.size());
    if (n < 64) return r;
    double ab = 0.0, aa = 1.0e-12, bb = 1.0e-12;
    for (size_t i = 0; i < n; ++i) { ab += (double) a[i] * b[i]; aa += (double) a[i] * a[i]; bb += (double) b[i] * b[i]; }
    if (aa / (double) n < 1.0e-9 || bb / (double) n < 1.0e-9) return r;         // uno callado no se parece a nada
    r.wave = ab / std::sqrt (aa * bb);

    // Lo que queda al quitar de uno el otro, a su nivel: por debajo de -50 dB es el mismo
    const double g = ab / bb;
    double left = 0.0;
    for (size_t i = 0; i < n; ++i) { const double x = a[i] - g * b[i]; left += x * x; }
    r.identical = g > 0.0 && std::abs (juce::Decibels::gainToDecibels (g)) < 0.2 && left < aa * 1.0e-5;

    const size_t hop = juce::jmax ((size_t) 8, (size_t) (rate * 0.02));
    std::vector<double> x, y;
    double top = -200.0;
    for (size_t i = 0; i + hop <= n; i += hop)
    {
        double p = 1.0e-12, q = 1.0e-12;
        for (size_t k = i; k < i + hop; ++k) { p += a[k] * a[k]; q += b[k] * b[k]; }
        x.push_back (10.0 * std::log10 (p / (double) hop)); y.push_back (10.0 * std::log10 (q / (double) hop));
        top = juce::jmax (top, x.back(), y.back());
    }
    if (x.size() < 5) { r.envelope = r.wave; return r; }
    double mx = 0.0, my = 0.0;
    for (size_t i = 0; i < x.size(); ++i) { x[i] = juce::jmax (x[i], top - 50.0); y[i] = juce::jmax (y[i], top - 50.0); mx += x[i]; my += y[i]; }
    mx /= (double) x.size(); my /= (double) y.size();
    double xy = 0.0, xx = 1.0e-9, yy = 1.0e-9;
    for (size_t i = 0; i < x.size(); ++i) { xy += (x[i] - mx) * (y[i] - my); xx += (x[i] - mx) * (x[i] - mx); yy += (y[i] - my) * (y[i] - my); }
    r.envelope = xy / std::sqrt (xx * yy);
    // Una musica muy pareja casi no sube ni baja: ahi la envolvente no dice nada
    if (std::sqrt (juce::jmin (xx, yy) / (double) x.size()) < 0.4) r.envelope = juce::jmax (0.5, r.wave);
    return r;
}

namespace
{
/** Hasta 12 s de ese clip, a su frecuencia. */
std::vector<float> sound (juce::AudioFormatReader& r, double offset, double length)
{
    const int n = (int) (juce::jmin (12.0, length) * r.sampleRate);
    const auto from = (juce::int64) ((offset + juce::jmax (0.0, (length - 12.0) * 0.4)) * r.sampleRate);
    if (n <= 0) return {};
    juce::AudioBuffer<float> b (1, n);
    r.read (&b, 0, n, from, true, false);
    return { b.getReadPointer (0), b.getReadPointer (0) + n };
}
} // namespace

std::vector<Joined> join (te::Engine& engine, const Aaf::Document& d, Aaf::Prepared& p, AafSort::Kinds& kinds, const std::function<bool (double)>& progress)
{
    juce::ignoreUnused (d);
    std::vector<Joined> made;
    auto& formats = engine.getAudioFileFormatManager().readFormatManager;
    std::map<juce::String, std::shared_ptr<juce::AudioFormatReader>> open;
    auto reader = [&] (const juce::File& f)
    {
        auto& r = open[f.getFullPathName()];
        if (r == nullptr) r.reset (formats.createReaderFor (f));
        return r;
    };

    struct Ref { size_t lane, item; };
    struct Candidate { Ref l, r; double score; bool mono; };
    std::vector<Candidate> all;
    std::map<juce::String, juce::File> written;
    constexpr double near = 0.0006;

    auto nameOf = [&] (const Aaf::Clip& c) { return c.audio.empty() || ! juce::isPositiveAndBelow (c.audio[0].source, (int) d.sources.size()) ? juce::String() : d.sources[(size_t) c.audio[0].source].name; };

    for (size_t a = 0; a < p.lanes.size(); ++a)
    {
        if (! progress ((double) a / (double) p.lanes.size())) return made;
        for (size_t b = a + 1; b < p.lanes.size(); ++b)
            for (size_t i = 0; i < p.lanes[a].items.size(); ++i)
                for (size_t k = 0; k < p.lanes[b].items.size(); ++k)
                {
                    const auto &x = p.lanes[a].items[i], &y = p.lanes[b].items[k];
                    if (x.missing || y.missing) continue;
                    const auto &c = *x.clip, &e = *y.clip;
                    if (std::abs (c.start - e.start) > near || std::abs (c.length - e.length) > near) continue;
                    if (c.muted != e.muted || c.length < 0.04) continue;
                    const auto &ta = *p.lanes[a].track, &tb = *p.lanes[b].track;
                    if (ta.muted != tb.muted || ta.panAutomation || tb.panAutomation || ! ta.automation.empty() || ! tb.automation.empty() || ! c.automation.empty() || ! e.automation.empty()) continue;
                    if (std::abs (c.gainDb + ta.gainDb - e.gainDb - tb.gainDb) > 0.1f || std::abs (c.fadeIn - e.fadeIn) > near || std::abs (c.fadeOut - e.fadeOut) > near) continue;

                    auto rx = reader (x.file), ry = reader (y.file);
                    if (rx == nullptr || ry == nullptr || rx->numChannels != 1 || ry->numChannels != 1 || std::abs (rx->sampleRate - ry->sampleRate) > 0.5) continue;

                    // Los nombres: del archivo y del clip
                    juce::String restA, restB;
                    double score = 0.0;
                    int side = 0;                       // 1: x es L; -1: x es R
                    for (auto [na, nb] : { std::pair (nameOf (c), nameOf (e)), { c.name, e.name } })
                    {
                        const int sa = sideOf (na, restA), sb = sideOf (nb, restB);
                        if (sa >= 0 && sb >= 0 && sa != sb && restA == restB) { score += 2.0; if (side == 0) side = sa == 0 ? 1 : -1; }
                        else if (na.isNotEmpty() && na.equalsIgnoreCase (nb)) score += 0.5;
                    }
                    if (ta.pan * tb.pan < -0.2f) { score += 2.0; if (side == 0) side = ta.pan < tb.pan ? 1 : -1; }
                    if (std::abs (ta.number - tb.number) == 1) score += 1.0;

                    const auto like = compare (sound (*rx, c.offset, c.length), sound (*ry, e.offset, e.length), rx->sampleRate);
                    const auto kind = kinds.count (x.clip) ? kinds[x.clip] : AudioKind::unknown;

                    if (like.identical) score += 4.0;
                    else if (kind == AudioKind::voice)  // dos micros de la misma persona suben y bajan a la vez, pero no son un estereo
                    {
                        if (like.wave < 0.85) continue;
                        score += 2.0;
                    }
                    else
                    {
                        if (like.envelope < 0.55 && std::abs (like.wave) < 0.3) continue;
                        score += like.envelope > 0.9 ? 2.0 : like.envelope > 0.75 ? 1.0 : 0.0;
                        score += std::abs (like.wave) > 0.3 ? 1.0 : 0.0;
                        if (like.envelope > 0.97 && c.length > 1.0) score += 1.0;
                    }
                    if (score < 3.5) continue;
                    if (side >= 0) all.push_back ({ { a, i }, { b, k }, score, like.identical }); else all.push_back ({ { b, k }, { a, i }, score, like.identical });
                }
    }

    std::stable_sort (all.begin(), all.end(), [] (auto& a, auto& b) { return a.score > b.score; });
    std::set<std::pair<size_t, size_t>> used, drop;

    for (auto& c : all)
    {
        const std::pair<size_t, size_t> l { c.l.lane, c.l.item }, r { c.r.lane, c.r.item };
        if (used.count (l) || used.count (r)) continue;
        auto &x = p.lanes[l.first].items[l.second], &y = p.lanes[r.first].items[r.second];
        auto& clip = const_cast<Aaf::Clip&> (*x.clip);      // del Document que se esta preparando: es nuestro
        const auto left = clip.name, right = y.clip->name;

        if (! c.mono)
        {
            auto rx = reader (x.file), ry = reader (y.file);
            const double rate = rx->sampleRate;
            const auto sl = (juce::int64) std::llround (clip.offset * rate), sr = (juce::int64) std::llround (y.clip->offset * rate), lead = juce::jmin (sl, sr);
            const auto from = sl - lead, other = sr - lead;
            const auto key = x.file.getFullPathName() + "|" + y.file.getFullPathName() + "|" + juce::String (sl - sr);
            auto& f = written[key];

            if (f == juce::File())
            {
                juce::String rest;
                sideOf (x.file.getFileName(), rest);
                auto to = p.folder.getNonexistentChildFile (juce::File::createLegalFileName (rest.isNotEmpty() ? x.file.getFileNameWithoutExtension().substring (0, rest.length()) : x.file.getFileNameWithoutExtension()) + T (" (estéreo)"), ".wav");
                juce::WavAudioFormat wav;
                auto out = to.createOutputStream();
                std::unique_ptr<juce::AudioFormatWriter> w (out != nullptr ? wav.createWriterFor (out.get(), rate, 2, rx->usesFloatingPointData || ry->usesFloatingPointData ? 32 : (int) juce::jmax (rx->bitsPerSample, ry->bitsPerSample, 16u), {}, 0) : nullptr);
                if (w == nullptr) continue;
                out.release();
                const auto total = juce::jmax (rx->lengthInSamples - from, ry->lengthInSamples - other);
                juce::AudioBuffer<float> b (2, 65536), one (1, 65536);
                bool ok = true;
                for (juce::int64 at = 0; at < total && ok; at += b.getNumSamples())
                {
                    const int n = (int) juce::jmin ((juce::int64) b.getNumSamples(), total - at);
                    rx->read (&one, 0, n, from + at, true, false);  b.copyFrom (0, 0, one, 0, 0, n);
                    ry->read (&one, 0, n, other + at, true, false); b.copyFrom (1, 0, one, 0, 0, n);
                    ok = w->writeFromAudioSampleBuffer (b, 0, n);
                }
                w.reset();
                if (! ok) { to.deleteFile(); continue; }
                f = to;
            }
            x.file = f;
            clip.offset = (double) lead / rate;
        }
        clip.centred = true;
        used.insert (l); used.insert (r); drop.insert (r);
        made.push_back ({ left, right, c.mono });
    }

    for (size_t a = 0; a < p.lanes.size(); ++a)
    {
        auto& items = p.lanes[a].items;
        for (size_t i = items.size(); i-- > 0;) if (drop.count ({ a, i })) items.erase (items.begin() + (std::ptrdiff_t) i);
    }

    // Los mono que ya no usa nadie
    open.clear();
    std::set<juce::String> kept;
    for (auto& l : p.lanes) for (auto& i : l.items) kept.insert (i.file.getFullPathName());
    for (auto& [k, f] : written)
        for (auto& part : { k.upToFirstOccurrenceOf ("|", false, false), k.fromFirstOccurrenceOf ("|", false, false).upToFirstOccurrenceOf ("|", false, false) })
            if (kept.count (part) == 0 && juce::File (part).isAChildOf (p.folder)) juce::File (part).deleteFile();
    return made;
}

//==============================================================================
static te::AudioTrack* placeFor (te::Edit& e, te::AudioTrack& like, bool stereo, double a, double z, const te::AudioTrack* avoid)
{
    // Una pista del mismo tipo («Música», «Música 2»...) con sitio; si no, nueva
    const auto base = like.getName().trim().trimCharactersAtEnd ("0123456789").trim();
    int last = 1;
    for (auto* t : te::getAudioTracks (e))
    {
        const auto n = t->getName().trim();
        const bool same = n.equalsIgnoreCase (base) || (n.startsWithIgnoreCase (base + " ") && n.substring (base.length()).trim().containsOnly ("0123456789"));
        if (! same) continue;
        last = juce::jmax (last, n.substring (base.length()).getIntValue());
        if (t == avoid || TrackHelpers::isStereo (*t) != stereo || ! Routing::isSourceTrack (*t)) continue;
        bool free = true;
        for (auto* c : t->getClips()) free = free && (c->getPosition().getEnd().inSeconds() <= a + 0.0005 || c->getPosition().getStart().inSeconds() >= z - 0.0005);
        if (free) return t;
    }
    auto* t = TrackHelpers::addAudioTrack (e, stereo, base + " " + juce::String (last + 1), like.getColour());
    if (t != nullptr) Routing::setOutput (*t, Routing::currentOutput (like));
    return t;
}

juce::Result joinClips (te::Edit& e, const ClipOps::Clips& clips, ClipOps::Clips& made)
{
    if (! ClipFormat::canJoin (clips)) return juce::Result::fail (T ("Elige dos clips mono, de dos pistas y a la vez: uno será el izquierdo y otro el derecho."));
    auto* own = dynamic_cast<te::AudioTrack*> (clips.getFirst()->getTrack());
    if (own == nullptr) return juce::Result::fail (T ("El clip ya no está."));
    double a = 1.0e9, z = 0.0;
    for (auto* c : clips) { a = juce::jmin (a, c->getPosition().getStart().inSeconds()); z = juce::jmax (z, c->getPosition().getEnd().inSeconds()); }
    auto* to = placeFor (e, *own, true, a, z, nullptr);
    if (to == nullptr) return juce::Result::fail (T ("No se puede crear la pista."));
    return ClipFormat::join (clips, *to, made);
}

juce::Result separate (te::Edit& e, te::Clip& c, ClipOps::Clips& made)
{
    auto* own = dynamic_cast<te::AudioTrack*> (c.getTrack());
    if (own == nullptr || ClipFormat::channels (c) < 2) return juce::Result::fail (T ("Ese clip no es estéreo."));
    const double a = c.getPosition().getStart().inSeconds(), z = c.getPosition().getEnd().inSeconds();

    auto state = c.state.createCopy();
    te::EditItemID::remapIDs (state, nullptr, e);
    te::Clip::Ptr right (own->insertClipWithState (state));
    if (right == nullptr) return juce::Result::fail (T ("No se puede copiar el clip."));

    te::Clip::Ptr left (&c);
    auto* tl = placeFor (e, *own, false, a, z, nullptr);
    if (tl == nullptr) return juce::Result::fail (T ("No se puede crear la pista."));
    if (const auto r = ClipFormat::move ({ { left, tl } }); r.failed()) return r;
    auto* tr = placeFor (e, *own, false, a, z, tl);
    if (tr == nullptr) return juce::Result::fail (T ("No se puede crear la pista."));
    if (const auto r = ClipFormat::move ({ { right, tr } }); r.failed()) return r;
    ClipOps::Clips l, r;
    l.add (left.get()); r.add (right.get());
    if (const auto x = ClipFormat::setMono (l, ClipFormat::Mono::left); x.failed()) return x;
    if (const auto x = ClipFormat::setMono (r, ClipFormat::Mono::right); x.failed()) return x;
    made.add (left.get()); made.add (right.get());
    return juce::Result::ok();
}
} // namespace txs::PairUp
