#include "Identify.h"
#include "AafImport.h"
#include "ClipFormat.h"
#include "Intake.h"
#include "Routing.h"
#include "SessionTimecode.h"
#include "TrackHelpers.h"
#include "ui/Text.h"
#include <juce_dsp/juce_dsp.h>

namespace txs::Identify
{
using tx::T;
using ScriptPlan::Use;

juce::String nameOf (Role r)
{
    switch (r)
    {
        case Role::totales:     return T ("Totales");
        case Role::narration:   return T ("Locución");
        case Role::original:    return T ("Totales VO");
        case Role::reference:   return T ("Locución de referencia");
        case Role::music:       return T ("Música");
        case Role::effects:     break;
    }
    return T ("Efectos");
}

juce::String nameOf (Trust t)   { return T (t == Trust::high ? "Alta" : t == Trust::medium ? "Media" : "Baja"); }

//==============================================================================
std::vector<Decision> decide (const std::vector<Heard>& all, const ScriptPlan::Plan& plan, const juce::String& wanted)
{
    const auto totales = plan.textOf (Use::totales), narration = plan.textOf (Use::narration), spoken = plan.spokenText();
    const auto language = wanted.isNotEmpty() ? wanted : ScriptPlan::languageOf (spoken.joinIntoString (" "));
    std::vector<int> spokenUse;             // de cada linea hablada: 1, Totales
    for (auto& l : plan.lines) if (l.use != Use::silent) spokenUse.push_back (l.use == Use::totales ? 1 : 0);

    struct State { bool foreign = false; int line = -1; };
    std::vector<Decision> r (all.size());
    std::vector<State> s (all.size());

    auto percent = [] (double x) { return juce::String (juce::roundToInt (x * 100.0)) + " %"; };
    auto isVoiceRole = [] (Role x) { return x == Role::totales || x == Role::narration || x == Role::original || x == Role::reference; };

    // --- 1. Lo que se parece al guion
    for (size_t i = 0; i < all.size(); ++i)
    {
        auto& h = all[i];
        auto& d = r[i];
        d.role = h.before;

        if (! h.voice)
        {
            d.trust = Trust::medium;
            d.why = T ("Por su nombre y por cómo suena, como siempre.");
            continue;
        }
        if (h.words.empty())
        {
            d.why = h.listened ? T ("Parece voz, pero no se entiende nada. Se queda donde estaba.") : T ("No se ha podido escuchar. Se queda donde estaba.");
            continue;
        }

        const double t = ScriptText::found (h.words, totales), n = ScriptText::found (h.words, narration), best = juce::jmax (t, n);
        const bool brief = h.words.size() < 3;
        const bool other = language.isNotEmpty() && h.language.isNotEmpty() && h.language != language;

        if (best >= (other ? 0.75 : 0.6))
        {
            ScriptText::found (h.words, spoken, &s[i].line);
            const bool both = std::abs (t - n) < 0.12;
            d.role = both ? (h.before == Role::totales || h.before == Role::narration ? h.before : t >= n ? Role::totales : Role::narration) : t > n ? Role::totales : Role::narration;
            d.trust = both ? Trust::low : best >= 0.75 && ! brief && best - juce::jmin (t, n) >= 0.25 ? Trust::high : Trust::medium;
            d.why = both ? T ("Lo que dice está igual en Totales y en Locución.")
                         : T ("Coincide con el guion en ") + nameOf (d.role) + " (" + percent (best) + ").";
        }
        else if (other)
        {
            s[i].foreign = true;
        }
        else if (t + n >= 0.75 && juce::jmin (t, n) >= 0.25)
        {
            d.why = T ("Lleva Totales y Locución juntos. Se queda donde estaba: puede hacer falta dividirlo.");
        }
        else
        {
            if (! isVoiceRole (h.before)) d.role = Role::narration;
            d.why = T ("Es voz, pero lo que dice no está en el guion.");
        }
    }

    // --- 2. En otro idioma: por su sitio
    auto shared = [&all] (size_t a, size_t b)
    {
        const double o = juce::jmin (all[a].end, all[b].end) - juce::jmax (all[a].start, all[b].start);
        return juce::jmax (0.0, o) / juce::jmax (0.05, juce::jmin (all[a].end - all[a].start, all[b].end - all[b].start));
    };

    std::vector<size_t> open;
    for (size_t i = 0; i < all.size(); ++i)
    {
        if (! s[i].foreign) continue;
        auto& d = r[i];
        double overT = 0.0, overN = 0.0;
        int partner = -1;

        for (size_t k = 0; k < all.size(); ++k)
        {
            if (k == i || s[k].foreign || ! all[k].voice || s[k].line < 0) continue;
            const double o = shared (i, k);
            if (r[k].role == Role::totales && o > overT) { overT = o; partner = (int) k; }
            if (r[k].role == Role::narration) overN = juce::jmax (overN, o);
        }

        const auto said = T ("Voz en otro idioma (") + all[i].language + ")";
        if (overT >= 0.5 && overT > overN + 0.2)
        {
            d.role = Role::original;
            d.partner = partner;
            d.trust = overT >= 0.7 ? Trust::high : Trust::medium;
            d.why = said + T (", a la vez que un Total doblado.");
            continue;
        }
        if (overN >= 0.5 && overN > overT + 0.2)
        {
            d.role = Role::reference;
            d.trust = overN >= 0.7 ? Trust::high : Trust::medium;
            d.why = said + T (", donde va la Locución.");
            continue;
        }

        // Entre la voz reconocida de antes y la de despues: que pide el guion en medio
        int before = -1, after = -1;
        double tb = -1.0e9, ta = 1.0e9;
        for (size_t k = 0; k < all.size(); ++k)
        {
            if (s[k].line < 0 || s[k].foreign) continue;
            const double middle = (all[i].start + all[i].end) * 0.5, m = (all[k].start + all[k].end) * 0.5;
            if (m <= middle && m > tb && middle - m < 40.0) { tb = m; before = s[k].line; }
            if (m > middle && m < ta && m - middle < 40.0)  { ta = m; after = s[k].line; }
        }

        int mostly = -1;                    // 1 Totales, 0 Locucion, 2 de las dos
        auto look = [&] (int from, int to) { for (int x = juce::jmax (0, from); x < juce::jmin (to, (int) spokenUse.size()); ++x) mostly = mostly < 0 || mostly == spokenUse[(size_t) x] ? spokenUse[(size_t) x] : 2; };
        if (before >= 0 && after > before + 1) look (before + 1, after);
        else if (before < 0 && after > 0)      look (after - 1, after);
        else if (before >= 0 && after < 0)     look (before + 1, before + 2);

        if (mostly == 0 || mostly == 1)
        {
            d.role = mostly == 1 ? Role::original : Role::reference;
            d.trust = Trust::medium;
            d.why = said + T (", en el sitio donde el guion pone ") + T (mostly == 1 ? "Totales." : "Locución.");
            continue;
        }
        open.push_back (i);
    }

    // Todo en otro idioma: si hay tantos clips como lineas habladas de una pieza, van en su orden
    if (! open.empty())
    {
        std::vector<size_t> order;
        for (size_t i = 0; i < all.size(); ++i) if (s[i].foreign) order.push_back (i);
        std::sort (order.begin(), order.end(), [&] (size_t a, size_t b) { return all[a].start < all[b].start; });
        std::vector<int> uses;
        int seconds = -1, version = -1;
        for (auto& l : plan.lines)
        {
            if (l.use == Use::silent) continue;
            if (seconds < 0) { seconds = l.seconds; version = l.version; }
            if (l.seconds == seconds && (l.version == version || l.version == 0)) uses.push_back (l.use == Use::totales ? 1 : 0);
        }

        if (! uses.empty() && order.size() == open.size() && open.size() == uses.size())
        {
            for (size_t k = 0; k < order.size(); ++k)
            {
                auto& d = r[order[k]];
                d.role = uses[k] == 1 ? Role::original : Role::reference;
                d.trust = Trust::medium;
                d.why = T ("Voz en otro idioma (") + all[order[k]].language + T ("): hay tantas como líneas del guion, y por orden le toca ") + T (uses[k] == 1 ? "Totales." : "Locución.");
            }
            open.clear();
        }
    }

    // La voz que se repite ayuda, pero no es prueba
    for (auto i : open)
    {
        auto& d = r[i];
        int votes[2] {};
        for (size_t k = 0; k < all.size(); ++k)
        {
            if (! s[k].foreign || std::find (open.begin(), open.end(), k) != open.end()) continue;
            const bool sameFile = all[k].file == all[i].file && all[i].file.isNotEmpty();
            const bool samePitch = all[k].pitch > 0.0 && all[i].pitch > 0.0 && std::abs (std::log2 (all[k].pitch / all[i].pitch)) < 0.08;
            if (sameFile || samePitch) ++votes[r[k].role == Role::original ? 1 : 0];
        }

        const auto said = T ("Voz en otro idioma (") + all[i].language + ")";
        if (votes[0] != votes[1])
        {
            d.role = votes[1] > votes[0] ? Role::original : Role::reference;
            d.why = said + T (". Su sitio no lo aclara; se parece a otra voz que es ") + nameOf (d.role) + ".";
        }
        else
        {
            d.role = all[i].before == Role::totales || all[i].before == Role::original ? Role::original : Role::reference;
            d.why = said + T (". Su sitio no aclara si es Totales VO o locución de referencia.");
        }
    }

    // Una pista de referencia y los VO, callados hasta saber mas
    for (auto& d : r) d.mute = d.role == Role::reference || d.role == Role::original;
    return r;
}

//==============================================================================
std::vector<float> readMono (const juce::File& f, double start, double length)
{
    juce::AudioFormatManager fm;
    fm.registerBasicFormats();
    std::unique_ptr<juce::AudioFormatReader> r (fm.createReaderFor (f));
    if (r == nullptr || r->sampleRate <= 0.0 || length <= 0.0) return {};

    const double ratio = r->sampleRate / 16000.0;
    const int n = (int) (length * 16000.0), in = (int) (n * ratio) + 8;
    juce::AudioBuffer<float> b (2, in);
    b.clear();
    r->read (&b, 0, in, (juce::int64) (start * r->sampleRate), true, true);
    auto* x = b.getWritePointer (0);
    juce::FloatVectorOperations::add (x, b.getReadPointer (1), in);
    juce::FloatVectorOperations::multiply (x, 0.5f, in);
    if (ratio > 1.0)
        for (int k = 0; k < 2; ++k)
        {
            juce::IIRFilter low;
            low.setCoefficients (juce::IIRCoefficients::makeLowPass (r->sampleRate, 6500.0));
            low.processSamples (x, in);
        }

    std::vector<float> out ((size_t) n);
    for (int i = 0; i < n; ++i)
    {
        const double p = i * ratio;
        const int k = (int) p;
        out[(size_t) i] = x[k] + (x[k + 1] - x[k]) * (float) (p - k);
    }
    return out;
}

double pitchOf (const std::vector<float>& x, double rate)
{
    const int size = (int) (rate * 0.04), step = (int) juce::jmax (rate * 0.02, (double) x.size() / 200.0), low = (int) (rate / 400.0), high = (int) (rate / 70.0);
    std::vector<double> found;

    for (size_t at = 0; at + (size_t) (size + high) < x.size(); at += (size_t) step)
    {
        double e0 = 0.0;
        for (int i = 0; i < size; ++i) e0 += x[at + (size_t) i] * x[at + (size_t) i];
        if (e0 / size < 1.0e-5) continue;
        double best = 0.0;
        int lag = 0;
        for (int k = low; k <= high; ++k)
        {
            double c = 0.0, e = 0.0;
            for (int i = 0; i < size; i += 2) { c += x[at + (size_t) i] * x[at + (size_t) (i + k)]; e += x[at + (size_t) (i + k)] * x[at + (size_t) (i + k)]; }
            const double v = 2.0 * c / std::sqrt (e0 * 2.0 * e + 1.0e-12);
            if (v > best * 1.05) { best = v; lag = k; }     // a igualdad, el mas corto: no la octava de abajo
        }
        if (best > 0.6 && lag > low) found.push_back (rate / lag);
    }

    if (found.size() < 8) return 0.0;
    std::nth_element (found.begin(), found.begin() + (std::ptrdiff_t) (found.size() / 2), found.end());
    return found[found.size() / 2];
}

Blend blendOf (const std::vector<float>& mix, const std::vector<float>& inside, double rate, const std::function<bool()>& stop)
{
    Blend b;
    const size_t n = juce::jmin (mix.size(), inside.size(), (size_t) (rate * 30.0));
    if (n < (size_t) (rate * 0.7)) return b;            // demasiado corto para saberlo

    double ei = 0.0, em = 0.0;
    for (size_t i = 0; i < n; ++i) { ei += inside[i] * inside[i]; em += mix[i] * mix[i]; }
    if (ei / (double) n < 1.0e-8 || em / (double) n < 1.0e-8) return b;

    int order = 1;
    while (((size_t) 1 << order) < n * 2) ++order;
    const size_t size = (size_t) 1 << order;
    juce::dsp::FFT fft (order);
    std::vector<float> a (size * 2, 0.0f), c (size * 2, 0.0f);
    std::copy_n (mix.begin(), n, a.begin());
    std::copy_n (inside.begin(), n, c.begin());
    fft.performRealOnlyForwardTransform (a.data());
    if (stop && stop()) return b;
    fft.performRealOnlyForwardTransform (c.data());

    // Correlacion con el espectro igualado: si va dentro, un pico muy fino en su sitio
    const size_t from = (size_t) (150.0 / rate * (double) size), to = (size_t) (5000.0 / rate * (double) size);
    std::vector<float> x (size * 2, 0.0f);
    for (size_t k = from; k < juce::jmin (to, size / 2); ++k)
    {
        const std::complex<float> m (a[k * 2], a[k * 2 + 1]), v (c[k * 2], c[k * 2 + 1]);
        const auto z = m * std::conj (v);
        const float w = std::abs (z);
        if (w < 1.0e-20f) continue;
        const auto u = z / w;
        x[k * 2] = u.real(); x[k * 2 + 1] = u.imag();
        x[(size - k) * 2] = u.real(); x[(size - k) * 2 + 1] = -u.imag();
    }
    fft.performRealOnlyInverseTransform (x.data());

    const int reach = (int) (rate * 0.5);
    double sum = 0.0;
    float peak = 0.0f;
    int lag = 0;
    for (int k = -reach; k <= reach; ++k)
    {
        const float v = x[(size_t) ((k + (int) size) % (int) size)];
        sum += v * v;
        if (v > peak) { peak = v; lag = k; }
    }
    b.clarity = peak / std::sqrt (sum / (2 * reach + 1) + 1.0e-30);

    // Y a que nivel va
    double cross = 0.0, own = 0.0;
    for (size_t i = 0; i < n; ++i)
    {
        const auto j = (std::ptrdiff_t) i + lag;
        if (j < 0 || j >= (std::ptrdiff_t) n) continue;
        cross += mix[(size_t) j] * inside[i];
        own += inside[i] * inside[i];
    }
    b.level = juce::Decibels::gainToDecibels (cross / juce::jmax (1.0e-12, own), -100.0);
    b.state = b.clarity > 9.0 && b.level > -30.0 ? Blend::State::yes : b.clarity < 6.5 ? Blend::State::no : Blend::State::doubt;
    return b;
}

//==============================================================================
Role roleOfTrack (const juce::String& track, const WorkProfile& p)
{
    const auto w = WorkProfile::wordsOf (track);
    auto has = [&w] (std::initializer_list<const char*> list) { for (auto* x : list) for (auto& k : w) if (k.startsWith (x)) return true; return false; };

    if (has ({ "ref", "guia", "scratch" }) && ! has ({ "mus" })) return Role::reference;
    if (has ({ "tot", "sot", "dialog", "entrevista", "directo" }))
        return w.contains ("vo") || w.contains ("original") ? Role::original : Role::totales;
    if (has ({ "loc", "narra", "voz" }) || w.contains ("off") || w.contains ("vo")) return Role::narration;

    for (int n = 0; n < 2; ++n)
        if (auto* d = p.find (n == 0 ? track : track.trimCharactersAtEnd ("0123456789 ")))
            return d->kind == AudioKind::music ? Role::music : d->kind == AudioKind::voice ? Role::narration : Role::effects;

    return has ({ "mus", "bso", "tema", "sintonia" }) ? Role::music : Role::effects;
}

juce::String trackFor (Role r, const WorkProfile& p)
{
    for (auto& d : p.destinations) if (roleOfTrack (d.track, p) == r) return d.track;
    return r == Role::reference ? T ("Loc referencia") : nameOf (r);
}

static const juce::Identifier mutedId ("txIdentifiedMute"), gainId ("txIdentifiedGain");

static juce::Result put (te::Edit& e, Entry& x, const WorkProfile& p)
{
    auto* clip = dynamic_cast<te::AudioClipBase*> (te::findClipForID (e, x.clip));
    if (clip == nullptr) return juce::Result::fail (T ("El clip ya no está."));
    auto* from = dynamic_cast<te::AudioTrack*> (clip->getTrack());
    if (from == nullptr) return juce::Result::fail (T ("El clip ya no está."));
    auto* um = &e.getUndoManager();
    const auto to = trackFor (x.decision.role, p);
    const double a = clip->getPosition().getStart().inSeconds(), z = clip->getPosition().getEnd().inSeconds();
    auto isOne = [&] (const juce::String& name) { return name.trim().equalsIgnoreCase (to) || (name.trim().startsWithIgnoreCase (to + " ") && name.trim().substring (to.length()).trim().containsOnly ("0123456789")); };

    if (! isOne (from->getName()))
    {
        te::AudioTrack* target = nullptr;
        int used = 0;
        for (auto* t : te::getAudioTracks (e))
        {
            if (! isOne (t->getName()) || ! Routing::isSourceTrack (*t) || TrackHelpers::isInstrumentTrack (*t)) continue;
            ++used;
            bool free = target == nullptr;
            for (auto* k : t->getClips()) free = free && (k->getPosition().getEnd().inSeconds() <= a + 0.0005 || k->getPosition().getStart().inSeconds() >= z - 0.0005);
            if (free) target = t;
        }

        const bool fresh = target == nullptr;
        if (fresh)
        {
            const auto* d = p.find (to);
            target = TrackHelpers::addAudioTrack (e, TrackHelpers::isStereo (*from), used == 0 ? to : to + " " + juce::String (used + 1), d != nullptr ? juce::Colour (d->colour) : juce::Colour());
        }
        if (target == nullptr) return juce::Result::fail (T ("No se puede crear la pista."));
        if (fresh && x.decision.role == Role::reference) Routing::setOutput (*target, { Routing::Output::Type::none, {}, {} });
        const auto r = ClipFormat::move ({ { clip, target } });
        if (r.failed()) { if (fresh) e.deleteTrack (target); return r; }
        clip->state.setProperty (Aaf::sortedToId, to, um);

        // Se quita la pista vacia de los audios sin usar (en naranja y en Mute, puesta por Studio para el). Una del usuario, nunca
        if (from->isMuted (false) && from->getClips().isEmpty() && from->getColour() == Intake::spareColour
             && TrackHelpers::getInserts (from->pluginList).isEmpty() && Routing::getSends (*from).isEmpty()) e.deleteTrack (from);
    }

    // En una pista «Sin salida» no suena: no hace falta callar el clip
    if (auto* at = dynamic_cast<te::AudioTrack*> (clip->getTrack()); at != nullptr && x.decision.role == Role::reference) x.decision.mute = ! Routing::isNoOutput (*at);

    // El silencio y el nivel que ponemos nosotros se pueden quitar luego; los del usuario no se tocan
    const bool ours = clip->state[mutedId];
    if (x.decision.mute && ! clip->isMuted()) { clip->setMuted (true); clip->state.setProperty (mutedId, true, um); }
    else if (! x.decision.mute && ours)       { clip->setMuted (false); clip->state.removeProperty (mutedId, um); }

    const float was = clip->state[gainId];
    if (std::abs (was - x.decision.gainDb) > 0.001f)
    {
        clip->setGainDB (clip->getGainDB() - was + x.decision.gainDb);
        if (x.decision.gainDb != 0.0f) clip->state.setProperty (gainId, x.decision.gainDb, um); else clip->state.removeProperty (gainId, um);
    }
    return juce::Result::ok();
}

juce::StringArray apply (te::Edit& e, std::vector<Entry>& all, const WorkProfile& p)
{
    juce::StringArray problems;
    for (auto& x : all)
        if (x.heard.voice)                  // la musica y los efectos se quedan como estan
            if (const auto r = put (e, x, p); r.failed()) problems.add (x.heard.name + ": " + r.getErrorMessage());
    return problems;
}

juce::Result change (te::Edit& e, Entry& x, Role role, const WorkProfile& p)
{
    auto was = x.decision;
    x.decision.role = role;
    x.decision.mute = role == Role::reference;
    x.decision.gainDb = role == Role::original ? was.gainDb : 0.0f;
    if (role == Role::original && was.role != Role::original) x.decision.mute = true;
    x.decision.trust = Trust::high;
    x.decision.why = T ("Lo has elegido tú.");
    const auto r = put (e, x, p);
    if (r.failed()) x.decision = was;
    return r;
}

juce::String report (te::Edit& e, const std::vector<Entry>& all)
{
    juce::String s;
    for (auto& x : all)
        s << SessionTc::format (e, x.heard.start) << "  " << x.heard.name << T (" → ") << nameOf (x.decision.role) << T (" · seguridad ") << nameOf (x.decision.trust).toLowerCase()
          << (x.decision.mute ? T (" · en Mute") : x.decision.role == Role::reference ? T (" · Sin salida") : juce::String()) << " · " << x.decision.why << "\n";
    return s;
}

//==============================================================================
Listener::Listener() : Thread ("Identificar audios") {}

Listener::~Listener()
{
    onFinish = nullptr;
    cancel();
    stopThread (15000);
    cancelPendingUpdate();
}

void Listener::cancel()
{
    cancelled = true;
    signalThreadShouldExit();
    transcriber.cancel();
}

double Listener::getProgress() const    { return step == Step::words ? 0.1 + 0.8 * transcriber.getProgress() : step == Step::kinds ? 0.1 * progress : 0.9 + 0.1 * progress; }
juce::String Listener::getStage() const { return step == Step::words ? transcriber.getStage() : T (step == Step::kinds ? "Buscando qué clips son voz…" : "Comprobando si la VO ya va mezclada…"); }

juce::Result Listener::start (te::Edit& e, const Transcriber::Tools& t, const ScriptPlan::Plan& p, const WorkProfile& profile, const juce::String& lang, const std::set<juce::uint64>& only)
{
    if (running)            return juce::Result::fail (T ("Ya se están identificando los audios."));
    if (! t.isValid())      return juce::Result::fail (T ("Falta la transcripción: instala «Transcripción para TxSound Studio»."));
    if (p.isEmpty())        return juce::Result::fail (T ("Hace falta un guion para saber qué es cada voz."));

    edit = e.getWeakRef();
    tools = t;
    plan = p;
    language = lang;
    underDub = profile.originalUnderDub;
    items.clear();
    decisions.clear();

    for (auto* track : te::getAudioTracks (e))
        for (auto* c : track->getClips())
            if (auto* a = dynamic_cast<te::AudioClipBase*> (c); a != nullptr && (only.empty() || only.count (c->itemID.getRawID()) > 0))
            {
                Item i;
                i.file = ClipFormat::ownFile (*a);
                const auto pos = a->getPosition();
                const double speed = a->getSpeedRatio();
                i.heard.clip = c->itemID;
                i.heard.name = c->getName();
                i.heard.file = i.file.getFullPathName();
                i.heard.start = pos.getStart().inSeconds();
                i.heard.end = pos.getEnd().inSeconds();
                i.heard.before = roleOfTrack (track->getName(), profile);
                i.offset = pos.getOffset().inSeconds() * speed;
                i.length = pos.getLength().inSeconds() * speed;
                i.gain = juce::Decibels::decibelsToGain (a->getGainDB());
                i.named = i.heard.before != Role::music && i.heard.before != Role::effects;
                items.push_back (std::move (i));
            }

    if (items.empty())      return juce::Result::fail (T ("No hay audio en la sesión."));
    cancelled = false;
    running = true;
    step = Step::kinds;
    progress = 0.0;
    startThread (juce::Thread::Priority::low);
    return juce::Result::ok();
}

void Listener::run()
{
    if (step == Step::kinds)
    {
        juce::AudioFormatManager fm;
        fm.registerBasicFormats();
        for (size_t i = 0; i < items.size() && ! threadShouldExit(); ++i)
        {
            auto& x = items[i];
            if (std::unique_ptr<juce::AudioFormatReader> r { fm.createReaderFor (x.file) }; r != nullptr && x.length > 0.25)
            {
                const auto kind = kindOf (listenTo (*r, x.offset, x.length, [this] { return threadShouldExit(); }));
                // Lo que ya estaba con las voces se escucha siempre; lo demas, solo si suena a voz
                x.heard.voice = kind == AudioKind::voice || (x.named && kind != AudioKind::music);
                if (x.heard.voice) x.heard.pitch = pitchOf (readMono (x.file, x.offset, juce::jmin (12.0, x.length)), 16000.0);
            }
            progress = (double) (i + 1) / (double) items.size();
        }
    }
    else
    {
        for (size_t i = 0; i < items.size() && ! threadShouldExit(); ++i)
        {
            progress = (double) i / (double) items.size();
            auto& d = decisions[i];
            if (d.role != Role::original) continue;
            if (d.partner < 0)
            {
                d.why << T (" No hay doblaje a la vez con el que compararlo: en Mute.");
                continue;
            }

            const auto &vo = items[i], &dub = items[(size_t) d.partner];
            // blendOf mira 30 s: leer mas solo gasta memoria (una hora de entrevista, mas de 1 GB)
            const double a = juce::jmax (vo.heard.start, dub.heard.start), z = juce::jmin (vo.heard.end, dub.heard.end, a + 30.0);
            const auto r = blendOf (readMono (dub.file, dub.offset + a - dub.heard.start, z - a), readMono (vo.file, vo.offset + a - vo.heard.start, z - a), 16000.0, [this] { return threadShouldExit(); });

            if (r.state == Blend::State::yes)
                d.why << T (" Ya va mezclado por debajo del doblaje: en Mute, para no doblarlo.");
            else if (r.state == Blend::State::no)
            {
                d.mute = false;
                d.gainDb = underDub;
                d.why << T (" No va mezclado en el doblaje: se pone por debajo, a ") << juce::String (underDub, 0) << " dB.";
            }
            else
            {
                d.trust = juce::jmin (d.trust, Trust::medium);
                d.why << T (" No está claro si ya va mezclado en el doblaje: en Mute. Escúchalo.");
            }
        }
    }
    triggerAsyncUpdate();
}

void Listener::handleAsyncUpdate()
{
    stopThread (15000);
    if (cancelled) return finish (juce::Result::fail (T ("Identificación cancelada. Los audios se quedan como estaban.")));
    if (step == Step::blends) return finish (juce::Result::ok());

    step = Step::words;
    progress = 0.0;
    juce::Array<Transcriber::Source> sources;
    for (auto& i : items) if (i.heard.voice) sources.add ({ {}, i.heard.name, {}, i.heard.clip });
    if (sources.isEmpty()) return transcribed (juce::Result::ok(), {});

    transcriber.onFinish = [this] (juce::Result r, std::vector<Transcriber::Done> d) { transcribed (r, std::move (d)); };
    auto* e = dynamic_cast<te::Edit*> (edit.get());
    if (e == nullptr) return finish (juce::Result::fail (T ("La sesión se ha cerrado.")));
    if (const auto r = transcriber.start (*e, tools, sources, "auto"); r.failed()) finish (r);
}

void Listener::transcribed (juce::Result r, std::vector<Transcriber::Done> done)
{
    if (r.failed() || cancelled) return finish (cancelled ? juce::Result::fail (T ("Identificación cancelada. Los audios se quedan como estaban.")) : r);

    for (auto& d : done)
        for (auto& i : items)
            if (i.heard.clip == d.source.clip) { i.heard.words = d.words; i.heard.language = d.language; i.heard.listened = true; }

    std::vector<Heard> all;
    for (auto& i : items) all.push_back (i.heard);
    decisions = decide (all, plan, language);
    step = Step::blends;
    progress = 0.0;
    startThread (juce::Thread::Priority::low);
}

void Listener::finish (juce::Result r)
{
    running = false;
    std::vector<Entry> all;
    if (r.wasOk()) for (size_t i = 0; i < items.size(); ++i) all.push_back ({ items[i].heard.clip, items[i].heard, decisions[i] });
    if (onFinish) onFinish (r, std::move (all));
}

} // namespace txs::Identify
