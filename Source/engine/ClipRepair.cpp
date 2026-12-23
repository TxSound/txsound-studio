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
static juce::String key (Kind k)        { return k == Kind::click ? "declick" : "demouth"; }

ClickRepair::Settings load (juce::PropertiesFile& p, Kind k)
{
    auto s = ClickRepair::Settings::defaults (k);
    s.sensitivity = juce::jlimit (0.0f, 100.0f, (float) p.getDoubleValue (key (k) + "Sensitivity", s.sensitivity));
    s.maxMs = juce::jlimit (0.2f, 20.0f, (float) p.getDoubleValue (key (k) + "MaxMs", s.maxMs));
    return s;
}

void save (juce::PropertiesFile& p, const ClickRepair::Settings& s)
{
    p.setValue (key (s.kind) + "Sensitivity", (double) s.sensitivity);
    p.setValue (key (s.kind) + "MaxMs", (double) s.maxMs);
}

} // namespace txs::ClipRepair
