#include "OfflineChain.h"
#include "Basics.h"
#include "ui/Text.h"

using tx::T;

namespace txs::OfflineChain
{

static const juce::Identifier txOffline ("TXOFFLINE"), txStep ("TXSTEP"), sourceId ("source"), startId ("start"), endId ("end"),
                              beforeId ("before"), afterId ("after"), uidId ("uid"), typeId ("type"), onId ("on"), nameId ("name"), pluginId ("plugin");

//==============================================================================
const std::vector<Info>& types()
{
    static const std::vector<Info> v
    {
        { "normalise", "Normalizar", "Lleva el clip al nivel que elijas: sonoridad (LUFS), pico o RMS. Mide lo que sale de los pasos de antes.",
          { { "mode", "Medida", 0, 2, 0, 1, "", "LUFS|Pico (dBFS)|RMS (dBFS)" }, { "target", "Objetivo", -60, 0, -23, 0.1f, "", nullptr } } },
        { "level", "Nivelar voz", "Iguala frases y palabras y lleva el conjunto al objetivo. En automático elige él cuánto.",
          { { "auto", "Ajuste", 0, 1, 0, 1, "", "Automático|Manual" }, { "target", "Objetivo", -40, -5, -23, 0.1f, "LUFS", nullptr },
            { "uniformity", "Uniformidad", 0, 100, 70, 1, "%", nullptr }, { "breaths", "Respiraciones", 0, 2, 1, 1, "", "Dejarlas|Bajarlas|Quitarlas" },
            { "breathDb", "Bajarlas", 0, 30, 8, 0.5f, "dB", nullptr } } },
        { "declick", "De-click", "Rehace los chasquidos cortos: cortes digitales, cables, estática.",
          { { "auto", "Ajuste", 0, 3, 1, 1, "", "Automático suave|Automático|Automático a fondo|Manual" }, { "sensitivity", "Sensibilidad", 0, 100, 50, 1, "%", nullptr },
            { "maxMs", "Duración máxima", 0.2f, 5, 2, 0.1f, "ms", nullptr } } },
        { "demouth", "De-mouth click", "Rehace los ruidos de boca y de saliva sin tocar los graves de la voz.",
          { { "auto", "Ajuste", 0, 3, 1, 1, "", "Automático suave|Automático|Automático a fondo|Manual" }, { "sensitivity", "Sensibilidad", 0, 100, 50, 1, "%", nullptr },
            { "maxMs", "Duración máxima", 0.5f, 20, 10, 0.1f, "ms", nullptr } } },
        { "gain", "Ganancia", "Sube o baja el nivel.", { { "db", "Ganancia", -40, 24, 0, 0.1f, "dB", nullptr } } },
        { "polarity", "Invertir la polaridad", "Da la vuelta a la onda.", {} }
    };

    return v;
}

const Info* infoOf (const juce::String& type)
{
    for (auto& i : types()) if (type == i.type) return &i;
    return nullptr;
}

float Step::get (const char* id) const
{
    if (auto v = values.find (id); v != values.end()) return v->second;
    if (auto i = infoOf (type)) for (auto& p : i->params) if (juce::String (p.id) == id) return p.def;
    return 0.0f;
}

juce::String Step::title() const
{
    if (isPlugin()) return name;
    auto i = infoOf (type);
    return i != nullptr ? T (i->name) : type;
}

juce::String Step::summary() const
{
    auto number = [] (float v) { return juce::String (v, std::abs (v - std::round (v)) < 0.05f ? 0 : 1).replaceCharacter ('-', '-'); };

    if (type == "normalise")
    {
        const int m = (int) get ("mode");
        return number (get ("target")) + (m == 0 ? " LUFS" : m == 1 ? " dBFS" : " dB RMS");
    }
    if (type == "level")                            return number (get ("target")) + " LUFS";
    if (type == "gain")                             return (get ("db") > 0 ? "+" : "") + number (get ("db")) + " dB";
    if (type == "declick" || type == "demouth")     return get ("auto") > 2.5f ? T ("Manual") : T ("Automático");
    return {};
}

Step make (const juce::String& type, std::map<juce::String, float> values)
{
    Step s;
    s.uid = juce::Uuid().toString().substring (0, 12);
    s.type = type;
    s.values = std::move (values);
    return s;
}

juce::String stateOf (te::Plugin& p)
{
    // A mano, sin volcar en su arbol: eso dejaria pasos de deshacer que no hacen nada
    auto v = p.state.createCopy();

    if (auto x = dynamic_cast<te::ExternalPlugin*> (&p))
    {
        if (auto pi = x->getAudioPluginInstance())
        {
            juce::MemoryBlock chunk;
            pi->getStateInformation (chunk);
            v.setProperty (te::IDs::state, chunk.toBase64Encoding(), nullptr);
            v.setProperty (te::IDs::programNum, pi->getCurrentProgram(), nullptr);
        }
    }
    else if (auto b = dynamic_cast<BasicPlugin*> (&p))
    {
        for (int i = 0; i < (int) b->info().params.size(); ++i)
            v.setProperty (b->info().params[(size_t) i].id, b->get (i), nullptr);
    }

    v.removeProperty (te::IDs::id, nullptr);

    for (int i = v.getNumProperties(); --i >= 0;)
        if (const auto n = v.getPropertyName (i); n.toString().startsWith ("window"))
            v.removeProperty (n, nullptr);

    return v.toXmlString (juce::XmlElement::TextFormat().singleLine().withoutHeader());
}

Step makePlugin (te::Plugin& p)
{
    auto s = make ("plugin");
    s.name = p.getName();
    s.plugin = stateOf (p);
    return s;
}

te::Plugin::Ptr createPlugin (te::Edit& e, const Step& s)
{
    auto v = juce::ValueTree::fromXml (s.plugin);

    if (! v.isValid())
        return {};

    auto p = e.getPluginCache().createNewPlugin (v);

    if (auto x = dynamic_cast<te::ExternalPlugin*> (p.get()); x != nullptr && x->getAudioPluginInstance() == nullptr)
        return {};

    return p;
}

//==============================================================================
static juce::ValueTree toTree (const Step& s)
{
    juce::ValueTree v (txStep);
    v.setProperty (uidId, s.uid, nullptr);
    v.setProperty (typeId, s.type, nullptr);
    v.setProperty (onId, s.on, nullptr);

    if (s.isPlugin())
    {
        v.setProperty (nameId, s.name, nullptr);
        v.setProperty (pluginId, s.plugin, nullptr);
    }

    for (auto& [id, x] : s.values) v.setProperty ("p_" + id, x, nullptr);
    return v;
}

static Step fromTree (const juce::ValueTree& v)
{
    Step s;
    s.uid = v[uidId].toString();
    s.type = v[typeId].toString();
    s.on = v.getProperty (onId, true);
    s.name = v[nameId].toString();
    s.plugin = v[pluginId].toString();

    for (int i = 0; i < v.getNumProperties(); ++i)
        if (const auto n = v.getPropertyName (i).toString(); n.startsWith ("p_"))
            s.values[n.substring (2)] = (float) v[v.getPropertyName (i)];

    return s;
}

juce::var toVar (const Steps& steps)
{
    juce::Array<juce::var> a;

    for (auto& s : steps)
    {
        auto* o = new juce::DynamicObject();
        o->setProperty ("type", s.type);
        o->setProperty ("on", s.on);
        if (s.isPlugin()) { o->setProperty ("name", s.name); o->setProperty ("plugin", s.plugin); }

        auto* values = new juce::DynamicObject();
        for (auto& [id, x] : s.values) values->setProperty (id, x);
        o->setProperty ("values", juce::var (values));
        a.add (juce::var (o));
    }

    return a;
}

Steps fromVar (const juce::var& v)
{
    Steps r;

    if (auto* a = v.getArray())
        for (auto& x : *a)
        {
            auto s = make (x["type"].toString());
            s.on = x.getProperty ("on", true);
            s.name = x["name"].toString();
            s.plugin = x["plugin"].toString();
            if (auto* o = x["values"].getDynamicObject()) for (auto& p : o->getProperties()) s.values[p.name.toString()] = (float) p.value;
            if (s.isPlugin() || infoOf (s.type) != nullptr) r.push_back (std::move (s));
        }

    return r;
}

//==============================================================================
/** «voz.proc-0123456789abcdef.wav»: el archivo que hace el servicio. El nombre sin eso, o vacio si no lo es. */
static juce::String stemOf (const juce::File& f)
{
    const auto n = f.getFileNameWithoutExtension();
    const int at = n.lastIndexOf (".proc-");
    return at > 0 && n.length() == at + 22 && n.substring (at + 6).containsOnly ("0123456789abcdef") ? n.substring (0, at) : juce::String();
}

static juce::ValueTree treeOf (const te::Clip& c)       { return c.state.getChildWithName (txOffline); }
static juce::File sourceIn (const te::Clip& c, const juce::ValueTree& v)     { return te::SourceFileReference::findFileFromString (c.edit, v[sourceId].toString()); }

/** De que audio sale cada archivo hecho: si al deshacer desaparece la cadena, el clip vuelve a el. */
static std::map<juce::String, juce::File>& origins()    { static std::map<juce::String, juce::File> m; return m; }

bool isActive (const te::Clip& c)
{
    const auto v = treeOf (c);
    if (! v.isValid()) return false;
    const auto own = ClipFormat::ownFile (c), source = sourceIn (c, v);
    return own == source || stemOf (own) == source.getFileNameWithoutExtension();
}

Chain get (const te::Clip& c)
{
    Chain r;

    if (isActive (c))
    {
        const auto v = treeOf (c);
        r.before = v.getProperty (beforeId, r.before);
        r.after = v.getProperty (afterId, r.after);
        for (auto s : v) if (s.hasType (txStep)) r.steps.push_back (fromTree (s));
    }

    return r;
}

juce::File sourceOf (const te::Clip& c)
{
    if (isActive (c)) return sourceIn (c, treeOf (c));
    const auto own = ClipFormat::ownFile (c);
    if (! treeOf (c).isValid() && stemOf (own).isNotEmpty())
        if (auto o = origins().find (own.getFullPathName()); o != origins().end()) return o->second;
    return own;
}

Range rangeOf (const te::Clip& c)
{
    auto w = dynamic_cast<const te::WaveAudioClip*> (&c);
    auto audioClip = dynamic_cast<const te::AudioClipBase*> (&c);
    const double length = audioClip != nullptr ? audioClip->getSourceLength().inSeconds() : 0.0;

    // Del reves o en bucle, lo que suena no va seguido en el archivo: entero
    if (w == nullptr || w->isLooping() || w->getIsReversed())
        return { 0.0, length };

    const auto p = c.getPosition();
    const double a = ClipGain::toSource (c, p.getStart().inSeconds()), b = ClipGain::toSource (c, p.getEnd().inSeconds());
    return { juce::jmax (0.0, a), juce::jmax (0.0, a) + juce::jmax (0.001, b - juce::jmax (0.0, a)) };
}

juce::Result set (te::Clip& c, const Chain& chain)
{
    auto* um = &c.edit.getUndoManager();
    const bool active = isActive (c);
    const auto source = sourceOf (c);

    if (chain.steps.empty())
    {
        if (! active) return juce::Result::ok();

        if (const auto own = ClipFormat::ownFile (c); own != source)
            if (auto r = ClipFormat::replaceFile (c, own, source, um); r.failed()) return r;

        c.state.removeChild (treeOf (c), um);
        return juce::Result::ok();
    }

    if (! source.existsAsFile())
        return juce::Result::fail (T ("No se encuentra ") + source.getFileName());

    ClipGain::ensure (c);           // por ahi entra la escucha en directo
    const auto range = rangeOf (c);
    juce::ValueTree v (txOffline);
    v.setProperty (sourceId, te::SourceFileReference::findPathFromFile (c.edit, source, c.edit.editFileRetriever().existsAsFile()), nullptr);
    v.setProperty (startId, range.start, nullptr);
    v.setProperty (endId, range.end, nullptr);
    v.setProperty (beforeId, juce::jlimit (0.0, 30.0, chain.before), nullptr);
    v.setProperty (afterId, juce::jlimit (0.0, 30.0, chain.after), nullptr);
    for (auto& s : chain.steps) v.appendChild (toTree (s), nullptr);

    c.state.removeChild (treeOf (c), um);
    c.state.appendChild (v, um);

    if (auto s = Service::active()) s->changed();
    return juce::Result::ok();
}

Steps append (Steps a, const Steps& more)
{
    if (more.size() == 1 && more[0].type == "normalise" && ! a.empty() && a.back().type == "normalise")
        a.pop_back();

    for (auto s : more)
    {
        s.uid = juce::Uuid().toString().substring (0, 12);
        a.push_back (std::move (s));
    }

    return a;
}

juce::Result fix (te::Clip& c)
{
    const auto own = ClipFormat::ownFile (c);

    if (! isActive (c) || stemOf (own).isEmpty() || ! own.existsAsFile())
        return juce::Result::fail (T ("El procesado todavía no está hecho."));

    // Con nombre propio: los que hace el servicio se borran cuando sobran
    const auto kept = own.getParentDirectory().getNonexistentChildFile (stemOf (own) + ".procesado", ".wav", false);

    if (! own.copyFileTo (kept))
        return juce::Result::fail (T ("No se puede escribir en ") + own.getParentDirectory().getFullPathName());

    auto* um = &c.edit.getUndoManager();
    if (auto r = ClipFormat::replaceFile (c, own, kept, um); r.failed()) return r;
    c.state.removeChild (treeOf (c), um);
    return juce::Result::ok();
}

//==============================================================================
namespace
{
/** Un trozo en memoria, leido como un archivo. */
struct BufferReader : juce::AudioFormatReader
{
    BufferReader (const juce::AudioBuffer<float>& b, double sr) : juce::AudioFormatReader (nullptr, "memoria"), buffer (b)
    {
        sampleRate = sr;
        bitsPerSample = 32;
        lengthInSamples = b.getNumSamples();
        numChannels = (unsigned int) b.getNumChannels();
        usesFloatingPointData = true;
    }

    bool readSamples (int* const* dest, int numDest, int offset, juce::int64 start, int num) override
    {
        for (int c = 0; c < numDest; ++c)
            if (dest[c] != nullptr)
                for (int i = 0; i < num; ++i)
                {
                    const auto at = start + i;
                    reinterpret_cast<float*> (dest[c])[offset + i] = at >= 0 && at < lengthInSamples && c < buffer.getNumChannels() ? buffer.getSample (c, (int) at) : 0.0f;
                }

        return true;
    }

    const juce::AudioBuffer<float>& buffer;
};

void removeClicks (juce::AudioBuffer<float>& b, double sr, int first, int num, const Step& s, const std::function<bool()>& stop)
{
    const auto kind = s.type == "declick" ? ClickRepair::Kind::click : ClickRepair::Kind::mouth;
    ClickRepair::Settings settings { kind, s.get ("sensitivity"), s.get ("maxMs") };

    if (const int mode = (int) s.get ("auto"); mode < 3)
    {
        // Escucha un minuto y medio como mucho, repartido por lo que suena
        const int piece = (int) (10.0 * sr), step = juce::jmax (piece, num / 9);
        std::vector<float> excess;

        for (int at = 0; at < num && ! (stop && stop()); at += step)
            for (int c = 0; c < b.getNumChannels(); ++c)
                ClickRepair::collect (b.getReadPointer (c, first + at), juce::jmin (piece, num - at), sr, kind, excess, stop);

        settings = ClickRepair::Settings::defaults (kind);
        settings.sensitivity = ClickRepair::suggest (std::move (excess), kind, (float) (mode - 1));
    }

    // Por trozos con algo de sobra, como al buscarlos en un archivo
    const int step = (int) (20.0 * sr), margin = (int) (0.5 * sr), total = b.getNumSamples();

    for (int c = 0; c < b.getNumChannels(); ++c)
    {
        std::vector<ClickRepair::Click> found;

        for (int at = 0; at < total && ! (stop && stop()); at += step)
        {
            const int from = juce::jmax (0, at - margin), to = juce::jmin (total, at + step + margin);

            for (auto k : ClickRepair::detect (b.getReadPointer (c, from), to - from, sr, settings, stop))
                if (const int centre = from + (k.start + k.end) / 2; centre >= at && centre < at + step)
                {
                    k.start += from;
                    k.end += from;
                    found.push_back (k);
                }
        }

        if (! found.empty() && ! (stop && stop()))
            ClickRepair::repair (b.getWritePointer (c), total, sr, found, kind, stop);
    }
}

void applyLine (juce::AudioBuffer<float>& b, double sr, const std::vector<ClipGain::Range>& line)
{
    const auto points = ClipGain::toPoints (line);
    constexpr int step = 32;
    float g0 = juce::Decibels::decibelsToGain (ClipGain::interpolate (points, 0.0), -100.0f);

    for (int i = 0; i < b.getNumSamples(); i += step)
    {
        const int n = juce::jmin (step, b.getNumSamples() - i);
        const float g1 = juce::Decibels::decibelsToGain (ClipGain::interpolate (points, (i + n) / sr), -100.0f);
        b.applyGainRamp (i, n, g0, g1);
        g0 = g1;
    }
}

bool runPlugin (juce::AudioBuffer<float>& b, double sr, double from, Live& live, const std::function<bool()>& stop)
{
    // Lo que se retrasa el plugin se le pide de mas al final y se quita del principio
    const int total = b.getNumSamples(), late = juce::jlimit (0, (int) (10.0 * sr), juce::roundToInt (live.plugin->getLatencySeconds() * sr)), chans = b.getNumChannels();
    juce::AudioBuffer<float> block (juce::jmax (2, chans), live.block);
    const auto layout = juce::AudioChannelSet::canonicalChannelSet (block.getNumChannels());

    for (int at = 0; at < total + late; at += live.block)
    {
        if (stop && stop()) return false;

        // Al plugin le llega siempre estereo: uno mono, por los dos lados. Asi suena igual que en directo
        const int num = juce::jmin (live.block, total + late - at), have = juce::jlimit (0, num, total - at);
        block.clear();
        for (int c = 0; c < block.getNumChannels(); ++c)
            if (have > 0) block.copyFrom (c, 0, b, juce::jmin (c, chans - 1), at, have);

        const auto t = te::TimePosition::fromSeconds (from + at / sr);
        live.plugin->applyToBuffer (te::PluginRenderContext (&block, layout, 0, num, nullptr, 0.0, te::TimeRange (t, te::TimeDuration::fromSeconds (num / sr)), true, false, true, false));

        if (chans == 1)     // y sale la media
        {
            block.addFrom (0, 0, block, 1, 0, num);
            block.applyGain (0, 0, num, 0.5f);
        }

        const int skip = juce::jlimit (0, num, late - at);
        for (int c = 0; c < chans; ++c)
            if (num > skip) b.copyFrom (c, at + skip - late, block, c, skip, num - skip);
    }

    return true;
}
} // namespace

juce::Result process (juce::AudioBuffer<float>& b, double sr, double from, Range measured, const Steps& steps,
                      std::map<juce::String, Live>& plugins, Analysis& analysis, const std::function<bool()>& stop, const std::function<void (double)>& progress)
{
    const int first = juce::jlimit (0, b.getNumSamples(), (int) std::llround ((measured.start - from) * sr));
    const int num = juce::jlimit (0, b.getNumSamples() - first, (int) std::llround ((measured.end - measured.start) * sr));
    int at = 0;

    for (auto& s : steps)
    {
        if (stop && stop()) return juce::Result::fail (T ("Cancelado."));
        if (progress) progress ((double) at++ / (double) steps.size());
        if (! s.on) continue;

        if (s.type == "gain")
        {
            b.applyGain (juce::Decibels::decibelsToGain (s.get ("db")));
        }
        else if (s.type == "polarity")
        {
            b.applyGain (-1.0f);
        }
        else if (s.type == "normalise")
        {
            const int m = (int) s.get ("mode");
            const Normalize::Settings settings { m == 0 ? Normalize::Mode::lufs : m == 1 ? Normalize::Mode::peak : Normalize::Mode::rms, s.get ("target") };
            BufferReader r (b, sr);

            if (auto found = Normalize::measure (r, first, num))
                if (auto db = Normalize::gainFor (*found, settings))
                {
                    b.applyGain (juce::Decibels::decibelsToGain (*db));
                    analysis.gains[s.uid] = *db;
                }
        }
        else if (s.type == "level")
        {
            BufferReader r (b, sr);

            if (auto audio = VoiceLevel::analyse (r, first / sr, (first + num) / sr, stop))
            {
                VoiceLevel::Settings settings;
                settings.target = s.get ("target");
                settings.uniformity = s.get ("uniformity");
                settings.breaths = (VoiceLevel::Breaths) (int) s.get ("breaths");
                settings.breathDb = s.get ("breathDb");
                const std::vector<VoiceLevel::Item> items { { std::move (*audio), 0.0f, {}, false } };
                if (s.get ("auto") < 0.5f) settings = VoiceLevel::suggest (items, settings);

                if (auto result = VoiceLevel::compute (items, settings); result && ! result->clips.empty())
                {
                    auto line = result->clips[0].line;
                    applyLine (b, sr, line);
                    for (auto& x : line) { x.start += from; x.end += from; }
                    analysis.lines[s.uid] = std::move (line);
                }
            }
        }
        else if (s.type == "declick" || s.type == "demouth")
        {
            removeClicks (b, sr, first, num, s, stop);
        }
        else if (s.isPlugin())
        {
            auto p = plugins.find (s.uid);

            if (p == plugins.end() || p->second.plugin == nullptr)
                return juce::Result::fail (T ("Falta el plugin ") + s.name);

            if (! runPlugin (b, sr, from, p->second, stop))
                return juce::Result::fail (T ("Cancelado."));
        }
    }

    return stop && stop() ? juce::Result::fail (T ("Cancelado.")) : juce::Result::ok();
}

//==============================================================================
struct Service::Job : juce::ThreadPoolJob
{
    Job (te::Edit& e, std::atomic<double>& d) : juce::ThreadPoolJob ("TxSound procesado"), engine (e.engine), done (d) {}

    // En el hilo de la interfaz, que es donde se crean y se sueltan los plugins
    juce::Result prepare (te::Edit& e)
    {
        std::unique_ptr<juce::AudioFormatReader> r (te::AudioFileUtils::createReaderFor (engine, source));
        if (r == nullptr || r->sampleRate <= 0.0) return juce::Result::fail (T ("No se puede leer ") + source.getFileName());

        for (auto& s : steps)
            if (s.on && s.isPlugin())
            {
                Live live { createPlugin (e, s), r->sampleRate, 512 };
                if (live.plugin == nullptr) return juce::Result::fail (T ("Falta el plugin ") + s.name);
                if (auto x = dynamic_cast<te::ExternalPlugin*> (live.plugin.get())) x->getAudioPluginInstance()->setNonRealtime (true);
                live.plugin->baseClassInitialise ({ te::TimePosition(), live.sampleRate, live.block });
                plugins[s.uid] = live;
            }

        return juce::Result::ok();
    }

    ~Job() override     { for (auto& [uid, p] : plugins) if (p.plugin != nullptr) p.plugin->baseClassDeinitialise(); }

    JobStatus runJob() override
    {
        result = work();
        cancelled = result.failed() && shouldExit();
        finished = true;
        return jobHasFinished;
    }

    juce::Result work()
    {
        std::unique_ptr<juce::AudioFormatReader> r (te::AudioFileUtils::createReaderFor (engine, source));
        if (r == nullptr) return juce::Result::fail (T ("No se puede leer ") + source.getFileName());

        const double sr = r->sampleRate;
        const auto a = juce::jmax ((juce::int64) 0, (juce::int64) std::llround ((range.start - before) * sr));
        auto z = (juce::int64) std::llround ((range.end + after) * sr);
        if (plugins.empty()) z = juce::jmin (z, r->lengthInSamples);        // las colas son de los plugins
        const auto extra = juce::jmax ((juce::int64) 0, z - r->lengthInSamples);

        if (z <= a) return juce::Result::fail (T ("El clip está vacío."));
        if ((double) (z - a) / sr > Service::maxMinutes * 60.0)
            return juce::Result::fail (T ("El clip es demasiado largo: como mucho, ") + juce::String (juce::roundToInt (Service::maxMinutes)) + T (" minutos. Divídelo."));

        const int chans = (int) r->numChannels, n = (int) (z - a);
        juce::AudioBuffer<float> b (chans, n);
        if (! r->read (b.getArrayOfWritePointers(), chans, a, n)) return juce::Result::fail (T ("No se puede leer ") + source.getFileName());
        r.reset();

        auto stop = [this] { return shouldExit(); };
        if (auto ok = process (b, sr, (double) a / sr, range, steps, plugins, analysis, stop, [this] (double p) { done = p; }); ok.failed()) return ok;

        // Los bordes, fundidos con lo que hay antes y despues
        const int fade = juce::jmin (n / 2, (int) (0.005 * sr));
        const auto last = z - extra;
        juce::File made;

        auto ok = ClipFormat::rewrite (engine, source, dest.getParentDirectory(), ending, made, [&] (juce::AudioBuffer<float>& out, juce::int64 at, int num)
        {
            for (int i = 0; i < num; ++i)
                if (const auto k = at + i - a; k >= 0 && k < n)
                {
                    const float in = a > 0 && k < fade ? (float) k / (float) fade : 1.0f, away = z == last && last < sourceLength && n - k <= fade ? (float) (n - k) / (float) fade : 1.0f, w = juce::jmin (in, away);
                    for (int c = 0; c < chans; ++c)
                        out.setSample (c, i, w >= 1.0f ? b.getSample (c, (int) k) : out.getSample (c, i) * (1.0f - w) + b.getSample (c, (int) k) * w);
                }

            return ! shouldExit();
        }, extra);

        if (ok.wasOk() && made != dest) made.deleteFile();      // ya lo habia hecho otro
        return ok;
    }

    te::Engine& engine;
    std::atomic<double>& done;
    juce::File source, dest;
    juce::String ending;
    juce::int64 sourceLength = 0;
    Range range;
    double before = 0.0, after = 0.0;
    Steps steps;
    std::map<juce::String, Live> plugins;
    Analysis analysis;
    juce::Result result { juce::Result::ok() };
    std::atomic<bool> finished { false }, cancelled { false };
};

static Service* current = nullptr;

Service* Service::active()      { return current; }

Service::Service (te::Edit& e) : edit (e)
{
    current = this;
    origins().clear();
    startTimer (300);
}

Service::~Service()
{
    stopTimer();
    pool.removeAllJobs (true, 20000);
    jobs.clear();
    if (current == this) current = nullptr;
}

static juce::String keyOf (const juce::File& source, Range r, double before, double after, const Steps& steps)
{
    juce::String s;
    bool measured = false;
    s << "v1|" << source.getFileName() << "|" << source.getSize() << "|" << juce::roundToInt (r.start * 1000.0) << "|" << juce::roundToInt (r.end * 1000.0)
      << "|" << juce::roundToInt (before * 1000.0) << "|" << juce::roundToInt (after * 1000.0);

    for (auto& x : steps)
    {
        if (! x.on) continue;
        measured = measured || x.type == "normalise" || x.type == "level";
        s << "|" << x.type << x.plugin;
        if (auto i = infoOf (x.type)) for (auto& p : i->params) s << ";" << juce::String (x.get (p.id), 3);
    }

    if (measured && Normalize::monoAsInMix) s << "|mix";
    return juce::String::toHexString (s.hashCode64()).paddedLeft ('0', 16);
}

static bool doesNothing (const Steps& steps)    { return std::none_of (steps.begin(), steps.end(), [] (auto& s) { return s.on; }); }

Service::Wanted Service::wanted (const te::Clip& c, const Steps& steps, double before, double after) const
{
    const auto source = sourceOf (c);
    if (doesNothing (steps)) return { source, {} };

    const auto v = treeOf (c);
    const Range r = isActive (c) ? Range { v[startId], v[endId] } : rangeOf (c);
    const auto key = keyOf (source, r, before, after, steps);
    return { ClipFormat::audioFolderOf (edit).getChildFile (source.getFileNameWithoutExtension() + ".proc-" + key + ".wav"), key };
}

void Service::begin (const te::Clip& c, const Steps& steps, double before, double after, const Wanted& w)
{
    const auto path = w.file.getFullPathName();
    if (jobs.count (path) || errors.count (path)) return;

    auto j = std::make_shared<Job> (edit, done);
    const auto v = treeOf (c);
    j->source = sourceOf (c);
    j->dest = w.file;
    j->ending = ".proc-" + w.key;
    j->range = isActive (c) ? Range { v[startId], v[endId] } : rangeOf (c);
    j->before = before;
    j->after = after;
    j->steps = steps;
    if (std::unique_ptr<juce::AudioFormatReader> r { te::AudioFileUtils::createReaderFor (edit.engine, j->source) }) j->sourceLength = r->lengthInSamples;

    if (auto r = j->prepare (edit); r.failed())
    {
        errors[path] = r.getErrorMessage();
        return;
    }

    w.file.getParentDirectory().createDirectory();
    jobs[path] = j;
    pool.addJob (j.get(), false);
}

juce::File Service::request (const te::Clip& c, const Steps& steps, double before, double after, bool withAnalysis)
{
    const auto w = wanted (c, steps, before, after);
    if (w.key.isEmpty()) return w.file;

    const auto path = w.file.getFullPathName();
    origins()[path] = sourceOf (c);
    asked[path] = juce::Time::getMillisecondCounter();
    if (w.file.existsAsFile() && ! jobs.count (path) && (! withAnalysis || analyses.count (path))) return w.file;
    begin (c, steps, before, after, w);
    return {};
}

bool Service::hasAnalysis (const te::Clip& c, const Chain& k) const     { return analyses.count (wanted (c, k.steps, k.before, k.after).file.getFullPathName()) > 0; }

Analysis Service::analysisOf (const te::Clip& c, const Chain& k) const
{
    auto a = analyses.find (wanted (c, k.steps, k.before, k.after).file.getFullPathName());
    return a != analyses.end() ? a->second : Analysis();
}

bool Service::isPending (const te::Clip& c) const
{
    if (! isActive (c)) return false;
    const auto k = get (c);
    const auto path = wanted (c, k.steps, k.before, k.after).file;
    return jobs.count (path.getFullPathName()) > 0 || (path != ClipFormat::ownFile (c) && ! errors.count (path.getFullPathName()) && ! (held == c.itemID && path.existsAsFile()));
}

juce::String Service::errorOf (const te::Clip& c) const
{
    if (! isActive (c)) return {};
    const auto k = get (c);
    auto e = errors.find (wanted (c, k.steps, k.before, k.after).file.getFullPathName());
    return e != errors.end() ? e->second : juce::String();
}

void Service::retry()                       { errors.clear(); check(); }
int Service::numPending() const             { return (int) jobs.size(); }
void Service::hold (const te::Clip* c)      { held = c != nullptr ? c->itemID : te::EditItemID(); changed(); }

void Service::timerCallback()
{
    startTimer (jobs.empty() ? 300 : 60);

    // Con el raton pulsado se esta moviendo o recortando algo: al soltar
    if (juce::ModifierKeys::currentModifiers.isAnyMouseButtonDown() && jobs.empty()) return;
    check();
}

void Service::check()
{
    // Los acabados
    for (auto i = jobs.begin(); i != jobs.end();)
    {
        auto j = i->second;
        if (! j->finished || pool.contains (j.get())) { ++i; continue; }

        if (j->result.wasOk())
        {
            made.addIfNotAlreadyThere (j->dest);
            analyses[i->first] = std::move (j->analysis);
        }
        else if (! j->cancelled)            // interrumpido no es un error: si hace falta, se vuelve a pedir
            errors[i->first] = j->result.getErrorMessage();

        i = jobs.erase (i);
    }

    juce::StringArray needed;
    const auto now = juce::Time::getMillisecondCounter();
    for (auto i = asked.begin(); i != asked.end();)
        if (now - i->second > 3000) i = asked.erase (i);
        else                      { needed.add (i->first); ++i; }

    struct Pending { te::Clip::Ptr clip; Chain chain; Wanted want; };
    std::vector<Pending> todo;

    for (auto t : te::getAudioTracks (edit))
        for (auto c : t->getClips())
        {
            auto v = treeOf (*c);
            const auto own = ClipFormat::ownFile (*c);

            if (! v.isValid())
            {
                // Se ha deshecho la cadena: el audio, tambien
                if (stemOf (own).isNotEmpty())
                    if (auto o = origins().find (own.getFullPathName()); o != origins().end())
                        ClipFormat::replaceFile (*c, own, o->second, nullptr);
                continue;
            }

            if (! isActive (*c)) continue;
            const auto k = get (*c);

            // Se ha estirado mas alla de lo procesado: entra tambien ese trozo
            if (const auto r = rangeOf (*c); r.start < (double) v[startId] - k.before - 0.002 || r.end > (double) v[endId] + k.after + 0.002)
            {
                v.setProperty (startId, juce::jmin (r.start, (double) v[startId]), nullptr);
                v.setProperty (endId, juce::jmax (r.end, (double) v[endId]), nullptr);
            }

            const auto w = wanted (*c, k.steps, k.before, k.after);
            const auto path = w.file.getFullPathName();
            needed.addIfNotAlreadyThere (path);
            if (w.key.isNotEmpty()) origins()[path] = sourceOf (*c);

            const bool there = w.file.existsAsFile() && ! jobs.count (path);
            if (there && own != w.file && held != c->itemID) ClipFormat::replaceFile (*c, own, w.file, nullptr);
            else if (! there && w.key.isNotEmpty())          todo.push_back ({ c, k, w });
        }

    // Lo que ya no hace falta, fuera; y despues lo nuevo
    for (auto& [path, j] : jobs)
        if (! needed.contains (path)) j->signalJobShouldExit();

    for (auto& p : todo)
        begin (*p.clip, p.chain.steps, p.chain.before, p.chain.after, p.want);

    clean();
}

void Service::clean()
{
    // Cada retoque deja un archivo. Se guardan los que suenan y los diez ultimos: los demas, si vuelven a hacer falta, se rehacen
    if (made.size() <= 10) return;
    juce::StringArray used;

    for (auto t : te::getAudioTracks (edit))
        for (auto c : t->getClips())
        {
            used.add (ClipFormat::ownFile (*c).getFullPathName());
            if (isActive (*c)) { const auto k = get (*c); used.add (wanted (*c, k.steps, k.before, k.after).file.getFullPathName()); }
        }

    for (int i = 0; i < made.size() - 10;)
    {
        const auto f = made[i];
        if (used.contains (f.getFullPathName()) || asked.count (f.getFullPathName())) { ++i; continue; }
        f.deleteFile();                     // si algo lo tiene abierto, se queda: no pasa nada
        made.remove (i);
    }
}

//==============================================================================
LiveChain::~LiveChain()
{
    if (ready) for (auto& s : stages) if (s->plugin != nullptr) s->plugin->baseClassDeinitialise();
}

void LiveChain::prepare (const te::PluginInitialisationInfo& info)
{
    for (auto& s : stages)
        if (s->plugin != nullptr)
        {
            s->plugin->baseClassInitialise (info);
            if (ready) s->plugin->baseClassDeinitialise();      // cuenta las veces: que quede en una
        }

    ready = true;
    late = juce::roundToInt (latency() * info.sampleRate);
    at = 0;
    dry.setSize (8, juce::jmax (1, late));
    dry.clear();
}

double LiveChain::latency() const
{
    double t = 0.0;
    for (auto& s : stages) if (s->plugin != nullptr) t += s->plugin->getLatencySeconds();
    return t;
}

LiveChain::Stage* LiveChain::find (const juce::String& uid) const
{
    for (auto& s : stages) if (s->uid == uid) return s.get();
    return nullptr;
}

void LiveChain::process (const te::PluginRenderContext& rc, double sourceTime, double perSample)
{
    const bool out = bypass;

    if (late > 0)
    {
        const int chans = juce::jmin (rc.destBuffer->getNumChannels(), dry.getNumChannels()), n = rc.bufferNumSamples;
        int next = at;

        for (int c = 0; c < chans; ++c)
        {
            auto* x = rc.destBuffer->getWritePointer (c, rc.bufferStartSample);
            auto* d = dry.getWritePointer (c);
            next = at;

            for (int i = 0; i < n; ++i)
            {
                const float in = x[i];
                if (out) x[i] = d[next];
                d[next] = in;
                if (++next == late) next = 0;
            }
        }

        at = next;
    }

    if (out) return;

    for (auto& s : stages)
    {
        if (! s->on) continue;

        if (s->plugin != nullptr)
        {
            s->plugin->applyToBuffer (rc);
            continue;
        }

        const float wanted = s->gain;
        const int n = rc.bufferNumSamples;
        constexpr int step = 32;

        for (int i = 0; i < n; i += step)
        {
            const int len = juce::jmin (step, n - i);
            const juce::SpinLock::ScopedLockType l (s->lock);
            const float g1 = wanted * (s->line.empty() ? 1.0f : juce::Decibels::decibelsToGain (ClipGain::interpolate (s->line, sourceTime + (i + len) * perSample), -100.0f));
            const float g0 = s->last;
            for (int c = 0; c < rc.destBuffer->getNumChannels(); ++c) rc.destBuffer->applyGainRamp (c, rc.bufferStartSample + i, len, g0, g1);
            s->last = g1;
        }
    }
}

} // namespace txs::OfflineChain
