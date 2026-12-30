#include "Guide.h"
#include "Exporter.h"
#include "Markers.h"
#include "Routing.h"
#include "Sidechain.h"
#include "Templates.h"
#include "TrackHelpers.h"
#include "Video.h"
#include "ClipGain.h"
#include "ui/Text.h"
#include "BinaryData.h"

namespace txs::Guide
{
using tx::T;

static Step readStep (const juce::var& v, const juce::var& common)
{
    // Un nombre, un paso entero o un paso comun con condiciones propias («usa»)
    const auto base = v.isString() ? v.toString() : v["usa"].toString();
    const auto shared = base.isNotEmpty() ? common[juce::Identifier (base)] : juce::var();
    auto get = [&] (const char* key) { return (v.hasProperty (key) ? v[key] : shared[key]).toString(); };

    Step s;
    s.id = v.isString() ? base : v["id"].toString();
    s.title = get ("titulo");       s.text = get ("texto");         s.why = get ("porque");
    s.done = get ("hecho");         s.alreadyDone = get ("yaEsta"); s.view = get ("vista");
    s.target = get ("senala");      s.track = get ("pista");        s.command = get ("orden");
    s.when = v["si"];
    return s;
}

const std::vector<Route>& routes()
{
    static const auto all = []
    {
        std::vector<Route> list;
        const auto root = juce::JSON::parse (juce::String::fromUTF8 (BinaryData::rutas_json, BinaryData::rutas_jsonSize));

        if (auto rs = root["rutas"].getArray())
            for (auto& r : *rs)
            {
                Route route { r["id"].toString(), r["nombre"].toString(), r["resumen"].toString(), r["plantilla"].toString(),
                              r["voz"].toString(), r["musica"].toString(), r["sonoridad"], {}, {} };

                if (auto qs = r["preguntas"].getArray())
                    for (auto& q : *qs)
                    {
                        Question question { q["id"].toString(), q["texto"].toString(), {} };

                        if (auto os = q["opciones"].getArray())
                            for (auto& o : *os)
                                question.options.push_back ({ o["id"].toString(), o["texto"].toString(), o["nota"].toString(),
                                                              o["plantilla"].toString(), o["sonoridad"] });

                        route.questions.push_back (question);
                    }

                if (auto ss = r["pasos"].getArray())
                    for (auto& s : *ss)
                        route.steps.push_back (readStep (s, root["pasos"]));

                list.push_back (std::move (route));
            }

        return list;
    }();

    return all;
}

const Route* find (const juce::String& id)
{
    for (auto& r : routes())
        if (r.id == id)
            return &r;

    return nullptr;
}

//==============================================================================
const Question* Progress::nextQuestion() const
{
    if (auto r = find (route))
        for (auto& q : r->questions)
            if (std::none_of (q.options.begin(), q.options.end(), [&] (const Option& o) { return o.id == answers[q.id]; }))
                return &q;

    return nullptr;
}

bool Progress::isAnswered() const                   { return isValid() && nextQuestion() == nullptr; }

static const Option* chosen (const Progress& p, const std::function<bool (const Option&)>& has)
{
    if (auto r = find (p.route))
        for (auto& q : r->questions)
            for (auto& o : q.options)
                if (o.id == p.answers[q.id] && has (o))
                    return &o;

    return nullptr;
}

juce::String Progress::templateId() const
{
    if (auto o = chosen (*this, [] (const Option& x) { return x.templateId.isNotEmpty(); })) return o->templateId;
    auto r = find (route);
    return r != nullptr ? r->templateId : juce::String();
}

juce::var Progress::loudness() const
{
    if (auto o = chosen (*this, [] (const Option& x) { return x.loudness.isArray(); })) return o->loudness;
    auto r = find (route);
    return r != nullptr ? r->loudness : juce::var();
}

std::vector<Step> Progress::steps() const
{
    std::vector<Step> list;
    auto r = find (route);
    if (r == nullptr) return list;

    const auto level = loudness();
    auto number = [] (const juce::var& v) { return juce::String (juce::roundToInt ((double) v)).replaceCharacter ('-', (juce::juce_wchar) 0x2212); };
    const auto* t = Templates::find (templateId());
    // La misma ruta con otra plantilla puede no tener esa pista («Voz dinámico» en Banda, «Voz» en Voz)
    auto voice = r->voice;
    if (t != nullptr && ! t->tracks.empty() && std::none_of (t->tracks.begin(), t->tracks.end(), [&] (auto& d) { return d.name == voice; })) voice = t->tracks.front().name;
    const auto ducker = t != nullptr && t->ducking.track.isNotEmpty() ? t->ducking.track : r->music;
    const auto fill = [&, templateName = t != nullptr ? t->name : juce::String()] (juce::String& s)
    {
        s = s.replace ("{voz}", voice).replace ("{ducker}", ducker).replace ("{musica}", r->music).replace ("{plantilla}", templateName);
        if (level.isArray()) s = s.replace ("{lufs}", number (level[0])).replace ("{pico}", number (level[1]));
    };

    for (auto s : r->steps)
    {
        bool applies = true;

        if (auto conditions = s.when.getDynamicObject())
            for (auto& c : conditions->getProperties())
                applies = applies && juce::StringArray::fromTokens (c.value.toString(), "|", {}).contains (answers[c.name.toString()]);

        if (! applies) continue;

        for (auto* text : { &s.title, &s.text, &s.why, &s.alreadyDone, &s.track, &s.done }) fill (*text);
        list.push_back (std::move (s));
    }

    return list;
}

//==============================================================================
static const juce::Identifier guideTag ("TXSGUIA"), routeProp ("ruta"), stepProp ("paso"), answersProp ("respuestas");

void save (te::Edit& e, const Progress& p)
{
    auto v = e.state.getOrCreateChildWithName (guideTag, nullptr);
    juce::StringArray a;
    for (auto& k : p.answers.getAllKeys()) a.add (k + "=" + p.answers[k]);
    const auto joined = a.joinIntoString (";");

    if (v[routeProp] == juce::var (p.route) && (int) v[stepProp] == p.step && v[answersProp] == juce::var (joined))
        return;

    v.setProperty (routeProp, p.route, nullptr);
    v.setProperty (stepProp, p.step, nullptr);
    v.setProperty (answersProp, joined, nullptr);
    e.markAsChanged();
}

Progress load (te::Edit& e)
{
    Progress p;
    const auto v = e.state.getChildWithName (guideTag);
    p.route = v[routeProp].toString();
    p.step = (int) v[stepProp];

    for (auto& pair : juce::StringArray::fromTokens (v[answersProp].toString(), ";", {}))
        if (pair.containsChar ('=')) p.answers.set (pair.upToFirstOccurrenceOf ("=", false, false), pair.fromFirstOccurrenceOf ("=", false, false));

    // Una ruta que ya no existe, o con preguntas nuevas: se empieza otra vez
    if (! p.isAnswered()) return {};
    p.step = juce::jlimit (0, juce::jmax (0, (int) p.steps().size() - 1), p.step);
    return p;
}

void forget (te::Edit& e)
{
    if (auto v = e.state.getChildWithName (guideTag); v.isValid())
    {
        e.state.removeChild (v, nullptr);
        e.markAsChanged();
    }
}

//==============================================================================
te::AudioTrack* track (te::Edit& e, const juce::String& name)
{
    for (auto t : te::getAudioTracks (e))
        if (t->getName() == name)
            return t;

    return nullptr;
}

static int countClips (te::AudioTrack& t)
{
    int n = 0;
    for (auto c : t.getClips()) if (dynamic_cast<te::WaveAudioClip*> (c) != nullptr) ++n;
    return n;
}

static int countClips (te::Edit& e)
{
    int n = 0;
    for (auto t : te::getAudioTracks (e)) n += countClips (*t);
    return n;
}

static const juce::Identifier exportedProp ("txGuiaExportado");
static juce::String exportMark (te::Edit& e)        { return e.state[exportedProp].toString(); }
void exported (te::Edit& e)                         { e.state.setProperty (exportedProp, juce::String (juce::Time::currentTimeMillis()), nullptr); }

Snapshot look (te::Edit* e)
{
    return e != nullptr ? Snapshot { countClips (*e), exportMark (*e) } : Snapshot {};
}

std::optional<bool> isDone (te::Edit* e, const Step& s, const Snapshot& before)
{
    if (s.done.isEmpty()) return {};
    if (e == nullptr) return false;
    if (s.done == "sesion") return true;

    const auto what = s.done.upToFirstOccurrenceOf (":", false, false), arg = s.done.fromFirstOccurrenceOf (":", false, false);
    auto* here = track (*e, s.track);

    auto anyTrack = [&] (const std::function<bool (te::AudioTrack&)>& f)
    {
        for (auto t : te::getAudioTracks (*e)) if (f (*t)) return true;
        return false;
    };
    // En la pista del paso si esta; si se ha cambiado de nombre, en cualquiera
    auto there = [&] (te::AudioTrack* t, const std::function<bool (te::AudioTrack&)>& f) { return t != nullptr ? f (*t) : anyTrack (f); };
    auto anyClip = [&] (const std::function<bool (te::WaveAudioClip&)>& f)
    {
        return anyTrack ([&] (te::AudioTrack& t)
        {
            for (auto c : t.getClips()) if (auto w = dynamic_cast<te::WaveAudioClip*> (c); w != nullptr && f (*w)) return true;
            return false;
        });
    };

    if (what == "clips")      return arg.isEmpty() ? countClips (*e) > 0 : there (track (*e, arg), [] (te::AudioTrack& t) { return countClips (t) > 0; });
    if (what == "grabado")    return ! e->getTransport().isRecording() && countClips (*e) > before.clips;
    if (what == "video")      return ! Video::clips (*e).isEmpty();
    if (what == "marcadores") return ! Markers::getAll (*e).isEmpty();
    if (what == "entrada")    return there (here, [] (te::AudioTrack& t) { return TrackHelpers::getAssignedInput (t) != nullptr; });
    if (what == "armada")     return there (here, [] (te::AudioTrack& t) { return TrackHelpers::isArmed (t); });
    if (what == "ciclo")      return e->getTransport().looping.get();
    if (what == "claqueta")   return e->clickTrackEnabled.get();
    if (what == "envio")      return there (here, [] (te::AudioTrack& t) { return ! Routing::getSends (t).isEmpty(); });
    if (what == "fundidos")   return anyClip ([] (te::WaveAudioClip& c) { return c.getFadeIn().inSeconds() > 0.0 || c.getFadeOut().inSeconds() > 0.0; });
    if (what == "nivelada")   return anyClip ([] (te::WaveAudioClip& c) { return ClipGain::hasAny (c); });
    if (what == "exportado")  return exportMark (*e) != before.lastExport;

    if (what == "llave" || what == "insert")
    {
        const auto names = juce::StringArray::fromTokens (arg, "|", {});
        return there (here, [&] (te::AudioTrack& t)
        {
            for (auto p : TrackHelpers::getInserts (t.pluginList))
            {
                if (what == "llave") { if (Sidechain::source (*p) != nullptr) return true; continue; }
                const auto words = juce::StringArray::fromTokens (p->getName().toLowerCase(), " -_", {});
                for (auto& n : names) if (words.contains (n) || (n.containsChar (' ') && p->getName().containsIgnoreCase (n))) return true;
            }
            return false;
        });
    }

    jassertfalse;       // falta en rutas.json o aqui
    return {};
}
} // namespace txs::Guide
