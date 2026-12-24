#include "ClipRepair.h"
#include "ui/Text.h"

using tx::T;

namespace txs::ClipRepair
{

static const juce::Identifier txRepaired ("TXREPAIRED"), txRepair ("TXREPAIR"), fileId ("file"), originalId ("original");

juce::String nameOf (Kind k)            { return k == Kind::click ? "De-click" : "De-mouth click"; }
double longest (Kind k)                 { return k == Kind::click ? 0.020 : 0.050; }

void tidy (std::vector<Mark>& v)
{
    std::sort (v.begin(), v.end(), [] (auto& a, auto& b) { return a.start < b.start; });
    std::vector<Mark> r;

    for (auto& m : v)
    {
        if (! r.empty() && m.start < r.back().end)
        {
            auto& p = r.back();
            p.end = juce::jmax (p.end, m.end);
            p.excessDb = juce::jmax (p.excessDb, m.excessDb);
            p.byHand = p.byHand || m.byHand;
            p.on = p.on && m.on;
            if (p.channel != m.channel) p.channel = -1;
        }
        else
        {
            r.push_back (m);
        }
    }

    v = std::move (r);
}

std::optional<std::vector<Mark>> scan (te::Engine& engine, const juce::File& file, double start, double end,
                                       const ClickRepair::Settings& settings, const ClickRepair::Stop& stop)
{
    std::unique_ptr<juce::AudioFormatReader> r (file.existsAsFile() ? te::AudioFileUtils::createReaderFor (engine, file) : nullptr);

    if (r == nullptr || r->sampleRate <= 0.0)
        return {};

    const double sr = r->sampleRate;
    const auto first = juce::jmax ((juce::int64) 0, (juce::int64) std::llround (start * sr)), last = juce::jmin (r->lengthInSamples, (juce::int64) std::llround (end * sr));
    const auto step = (juce::int64) (20.0 * sr), margin = (juce::int64) (0.5 * sr);
    const int chans = (int) r->numChannels;
    std::vector<Mark> found;
    juce::AudioBuffer<float> b;

    // A trozos, con algo de sobra a cada lado: una hora de audio no cabe entera
    for (auto at = first; at < last; at += step)
    {
        const auto to = juce::jmin (last, at + step), from = juce::jmax ((juce::int64) 0, at - margin), until = juce::jmin (r->lengthInSamples, to + margin);
        b.setSize (chans, (int) (until - from), false, false, true);

        if (! r->read (b.getArrayOfWritePointers(), chans, from, b.getNumSamples()))
            return {};

        for (int c = 0; c < chans; ++c)
        {
            for (auto& k : ClickRepair::detect (b.getReadPointer (c), b.getNumSamples(), sr, settings, stop))
                if (const auto centre = from + (k.start + k.end) / 2; centre >= at && centre < to)
                    found.push_back ({ (double) (from + k.start) / sr, (double) (from + k.end) / sr, chans > 1 ? c : -1, k.excessDb });

            if (stop && stop())
                return {};
        }
    }

    tidy (found);
    return found;
}

std::optional<float> suggest (te::Engine& engine, const juce::File& file, const std::vector<std::pair<double, double>>& ranges, Kind kind, float strength, const ClickRepair::Stop& stop)
{
    std::unique_ptr<juce::AudioFormatReader> r (file.existsAsFile() ? te::AudioFileUtils::createReaderFor (engine, file) : nullptr);

    if (r == nullptr || r->sampleRate <= 0.0)
        return {};

    double total = 0.0;
    for (auto& [a, b] : ranges) total += juce::jmax (0.0, b - a);

    // Trozos de 10 s: todos si caben en 90; si no, 9 repartidos
    constexpr double piece = 10.0;
    const double step = juce::jmax (piece, total / 9.0);
    std::vector<float> excess;
    juce::AudioBuffer<float> b;

    for (double at = 0.0; at < total - 0.02; at += step)
    {
        double left = at;

        for (auto& [a, z] : ranges)
        {
            const double length = juce::jmax (0.0, z - a);

            if (left >= length)
            {
                left -= length;
                continue;
            }

            const auto from = juce::jmax ((juce::int64) 0, (juce::int64) std::llround ((a + left) * r->sampleRate));
            const auto to = juce::jmin (r->lengthInSamples, (juce::int64) std::llround (juce::jmin (z, a + left + piece) * r->sampleRate));

            if (to > from)
            {
                b.setSize ((int) r->numChannels, (int) (to - from), false, false, true);

                if (! r->read (b.getArrayOfWritePointers(), b.getNumChannels(), from, b.getNumSamples()))
                    return {};

                for (int c = 0; c < b.getNumChannels(); ++c)
                    ClickRepair::collect (b.getReadPointer (c), b.getNumSamples(), r->sampleRate, kind, excess, stop);
            }

            break;
        }

        if (stop && stop())
            return {};
    }

    return ClickRepair::suggest (std::move (excess), kind, strength);
}

//==============================================================================
std::vector<Preset> presets (Kind k)
{
    auto manual = [k] (float sensitivity, float ms) { return ClickRepair::Settings { k, sensitivity, ms, false, 0.0f }; };
    auto automatic = [k] (float strength) { auto s = ClickRepair::Settings::defaults (k); s.automatic = true; s.strength = strength; return s; };

    if (k == Kind::click)
        return { { T ("Automático"),                    T ("Escucha la grabación y elige la sensibilidad."), automatic (0.0f) },
                 { T ("Automático suave"),              T ("Ante la duda, no toca nada."), automatic (-1.0f) },
                 { T ("Automático a fondo"),            T ("Repara también los dudosos. Repasa lo que se quita."), automatic (1.0f) },
                 { T ("Corte digital"),                 T ("Saltos de una muestra o poco más: ediciones sin fundido, errores de reloj."), manual (48.0f, 0.6f) },
                 { T ("Cable o electricidad estática"), T ("Chasquidos sueltos de conectores y cables."), manual (60.0f, 2.0f) },
                 { T ("Disco de vinilo"),               T ("Crepitación continua: muchos y pequeños."), manual (76.0f, 3.5f) } };

    return { { T ("Automático"),               T ("Escucha la grabación y elige la sensibilidad."), automatic (0.0f) },
             { T ("Automático suave"),         T ("Ante la duda, no toca nada: para voces muy secas o con mucho carácter."), automatic (-1.0f) },
             { T ("Automático a fondo"),       T ("Repara también los dudosos. Repasa lo que se quita."), automatic (1.0f) },
             { T ("Locución de cerca"),        T ("Micro pegado: ruidos cortos de labios y saliva entre palabras."), manual (60.0f, 8.0f) },
             { T ("Boca seca"),                T ("Chasquidos más largos y pegajosos."), manual (68.0f, 14.0f) },
             { T ("Susurro o voz muy baja"),   T ("Todo está más cerca del ruido: hace falta más sensibilidad."), manual (76.0f, 12.0f) },
             { T ("Solo los más fuertes"),     T ("Quita los que saltan al oído y deja el resto."), manual (32.0f, 10.0f) } };
}

juce::String familyOf (Kind k)          { return k == Kind::click ? "declick" : "demouth"; }

juce::var toVar (const ClickRepair::Settings& s)
{
    auto* o = new juce::DynamicObject();
    o->setProperty ("sensitivity", s.sensitivity);
    o->setProperty ("maxMs", s.maxMs);
    o->setProperty ("automatic", s.automatic);
    o->setProperty ("strength", s.strength);
    return juce::var (o);
}

ClickRepair::Settings fromVar (const juce::var& v, Kind k)
{
    auto s = ClickRepair::Settings::defaults (k);
    s.sensitivity = juce::jlimit (0.0f, 100.0f, (float) v.getProperty ("sensitivity", s.sensitivity));
    s.maxMs = juce::jlimit (0.2f, k == Kind::click ? 5.0f : 20.0f, (float) v.getProperty ("maxMs", s.maxMs));
    s.automatic = v.getProperty ("automatic", false);
    s.strength = juce::jlimit (-1.0f, 1.0f, (float) v.getProperty ("strength", 0.0f));
    return s;
}

juce::Result write (te::Engine& engine, const juce::File& source, const juce::File& folder, const std::vector<Mark>& marks, Kind kind, bool removed,
                    juce::File& result, const ClickRepair::Stop& stop)
{
    std::unique_ptr<juce::AudioFormatReader> r (source.existsAsFile() ? te::AudioFileUtils::createReaderFor (engine, source) : nullptr);

    if (r == nullptr || r->sampleRate <= 0.0)
        return juce::Result::fail (T ("No se puede leer ") + source.getFileName());

    struct Patch { juce::int64 start; int channel; std::vector<float> now, before; };
    std::vector<Patch> patches;
    const double sr = r->sampleRate;
    const auto around = (juce::int64) (0.030 * sr);
    const int chans = (int) r->numChannels;

    for (int c = 0; c < chans; ++c)
    {
        std::vector<std::pair<juce::int64, juce::int64>> mine;

        for (auto& m : marks)
            if (m.on && (m.channel < 0 || m.channel == c))
            {
                const auto a = juce::jlimit ((juce::int64) 0, r->lengthInSamples, (juce::int64) std::llround (m.start * sr));
                const auto b = juce::jlimit ((juce::int64) 0, r->lengthInSamples, (juce::int64) std::llround (m.end * sr));
                if (b > a) mine.push_back ({ a, b });
            }

        std::sort (mine.begin(), mine.end());

        // Los que estan cerca se reparan juntos: cada uno se rehace con lo que tiene al lado, ya limpio
        for (size_t i = 0; i < mine.size();)
        {
            size_t j = i + 1;
            while (j < mine.size() && mine[j].first - mine[j - 1].second < around && mine[j].second - mine[i].first < (juce::int64) (5.0 * sr)) ++j;

            const auto from = juce::jmax ((juce::int64) 0, mine[i].first - around), to = juce::jmin (r->lengthInSamples, mine[j - 1].second + around);
            juce::AudioBuffer<float> b (chans, (int) (to - from));

            if (! r->read (b.getArrayOfWritePointers(), chans, from, b.getNumSamples()))
                return juce::Result::fail (T ("No se puede leer ") + source.getFileName());

            std::vector<float> clean (b.getReadPointer (c), b.getReadPointer (c) + b.getNumSamples());
            std::vector<ClickRepair::Click> clicks;
            for (size_t k = i; k < j; ++k) clicks.push_back ({ (int) (mine[k].first - from), (int) (mine[k].second - from) });
            ClickRepair::repair (clean.data(), (int) clean.size(), sr, clicks, kind, stop);

            for (auto& k : clicks)
                patches.push_back ({ from + k.start, c, { clean.begin() + k.start, clean.begin() + k.end },
                                     { b.getReadPointer (c) + k.start, b.getReadPointer (c) + k.end } });
            i = j;
        }
    }

    std::sort (patches.begin(), patches.end(), [] (auto& a, auto& b) { return a.start < b.start; });
    size_t next = 0;

    return ClipFormat::rewrite (engine, source, folder, removed ? ".quitado" : kind == Kind::click ? ".declick" : ".demouth", result,
                                [&] (juce::AudioBuffer<float>& b, juce::int64 at, int num)
    {
        if (stop && stop())
            return false;

        if (removed)
            b.clear();

        // Ninguno dura mas de unos milisegundos: el que acaba antes de este bloque ya no vuelve
        while (next < patches.size() && patches[next].start + (juce::int64) sr < at) ++next;

        for (size_t i = next; i < patches.size() && patches[i].start < at + num; ++i)
            for (size_t k = 0; k < patches[i].now.size(); ++k)
                if (const auto s = patches[i].start + (juce::int64) k - at; s >= 0 && s < num)
                    b.setSample (patches[i].channel, (int) s, removed ? patches[i].before[k] - patches[i].now[k] : patches[i].now[k]);

        return true;
    });
}

//==============================================================================
static juce::File fileAt (const te::Clip& c, const juce::ValueTree& v, const juce::Identifier& id)
{
    return te::SourceFileReference::findFileFromString (c.edit, v[id].toString());
}

juce::File originalOf (const te::Clip& c)
{
    const auto own = ClipFormat::ownFile (c);

    for (auto v : c.state.getChildWithName (txRepaired))
        if (fileAt (c, v, fileId) == own)
            return fileAt (c, v, originalId);

    return {};
}

juce::Result apply (te::Clip& c, const juce::File& own, const juce::File& repaired)
{
    auto* um = &c.edit.getUndoManager();
    const auto before = originalOf (c);         // reparado dos veces: el original es el primero
    const bool relative = c.edit.editFileRetriever().existsAsFile();

    if (auto r = ClipFormat::replaceFile (c, own, repaired, um); r.failed())
        return r;

    auto list = c.state.getOrCreateChildWithName (txRepaired, um);
    juce::ValueTree v (txRepair);
    v.setProperty (fileId, te::SourceFileReference::findPathFromFile (c.edit, repaired, relative), nullptr);
    v.setProperty (originalId, te::SourceFileReference::findPathFromFile (c.edit, before != juce::File() ? before : own, relative), nullptr);
    list.appendChild (v, um);
    return juce::Result::ok();
}

juce::Result revert (te::Clip& c)
{
    const auto original = originalOf (c);

    if (! original.existsAsFile())
        return juce::Result::fail (T ("No se encuentra el archivo original"));

    return ClipFormat::replaceFile (c, ClipFormat::ownFile (c), original, &c.edit.getUndoManager());
}

//==============================================================================
static juce::String key (Kind k)        { return familyOf (k); }

ClickRepair::Settings load (juce::PropertiesFile& p, Kind k)
{
    auto s = ClickRepair::Settings::defaults (k);
    s.sensitivity = juce::jlimit (0.0f, 100.0f, (float) p.getDoubleValue (key (k) + "Sensitivity", s.sensitivity));
    s.maxMs = juce::jlimit (0.2f, 20.0f, (float) p.getDoubleValue (key (k) + "MaxMs", s.maxMs));
    s.automatic = p.getBoolValue (key (k) + "Automatic", true);
    s.strength = juce::jlimit (-1.0f, 1.0f, (float) p.getDoubleValue (key (k) + "Strength", 0.0));
    return s;
}

void save (juce::PropertiesFile& p, const ClickRepair::Settings& s)
{
    p.setValue (key (s.kind) + "Sensitivity", (double) s.sensitivity);
    p.setValue (key (s.kind) + "MaxMs", (double) s.maxMs);
    p.setValue (key (s.kind) + "Automatic", s.automatic);
    p.setValue (key (s.kind) + "Strength", (double) s.strength);
}

} // namespace txs::ClipRepair
