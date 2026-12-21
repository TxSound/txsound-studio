#include "Takes.h"
#include "ui/Text.h"

using tx::T;

namespace txs::Takes
{

static const juce::Identifier txTakes ("TXTAKES"), txTake ("TXTAKE"), lengthId ("length");

static juce::ValueTree tree (const te::Clip& c)     { return c.state.getChildWithName (txTakes); }

std::vector<Take> list (const te::Clip& c)
{
    std::vector<Take> r;

    for (auto t : tree (c))
        r.push_back ({ te::SourceFileReference::findFileFromString (c.edit, t[te::IDs::source].toString()),
                       t[te::IDs::name].toString(), (double) t[lengthId] });

    return r;
}

int count (const te::Clip& c)       { return tree (c).getNumChildren(); }

int current (const te::Clip& c)
{
    auto takes = tree (c);
    const auto src = c.state[te::IDs::source].toString();

    for (int i = 0; i < takes.getNumChildren(); ++i)
        if (takes.getChild (i)[te::IDs::source].toString() == src)
            return i;

    return -1;
}

bool select (te::Clip& c, int index)
{
    auto t = tree (c).getChild (index);

    if (! t.isValid() || index == current (c)
         || ! te::SourceFileReference::findFileFromString (c.edit, t[te::IDs::source].toString()).existsAsFile())
        return false;

    c.state.setProperty (te::IDs::source, t[te::IDs::source], &c.edit.getUndoManager());
    return true;
}

void flatten (te::Clip& c)          { c.state.removeChild (tree (c), &c.edit.getUndoManager()); }

void set (te::WaveAudioClip& c, const juce::Array<juce::File>& files, double needed)
{
    auto* um = &c.edit.getUndoManager();
    juce::ValueTree takes (txTakes);
    int chosen = -1;
    double longest = 0.0;

    for (int i = 0; i < files.size(); ++i)
    {
        juce::ValueTree t (txTake);
        te::SourceFileReference (c.edit, t, te::IDs::source).setToDirectFileReference (files[i], c.edit.editFileRetriever().existsAsFile());
        const double len = te::AudioFile (c.edit.engine, files[i]).getLength();
        t.setProperty (te::IDs::name, T ("Toma ") + juce::String (i + 1), nullptr);
        t.setProperty (lengthId, len, nullptr);
        takes.appendChild (t, nullptr);

        if (len >= needed - 0.1 || (longest < needed - 0.1 && len > longest))
        {
            chosen = i;
            longest = len;
        }
    }

    c.state.removeChild (tree (c), um);
    c.state.appendChild (takes, um);
    select (c, chosen);
}

} // namespace txs::Takes
