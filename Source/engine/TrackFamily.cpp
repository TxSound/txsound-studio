#include "TrackFamily.h"
#include "Folders.h"
#include "Listen.h"
#include "Routing.h"
#include "TrackHelpers.h"
#include "WorkProfile.h"
#include <map>

namespace txs::TrackFamily
{
juce::String key (const juce::String& name)
{
    static const std::map<juce::String, juce::String> same {
        { "tot", "totales" }, { "total", "totales" }, { "loc", "locucion" }, { "locutor", "locucion" }, { "locutora", "locucion" }, { "narracion", "locucion" }, { "narrador", "locucion" },
        { "ref", "referencia" }, { "fx", "efectos" }, { "sfx", "efectos" }, { "efecto", "efectos" }, { "mus", "musica" }, { "music", "musica" },
        { "vers", "versiones" }, { "dialogo", "dialogos" }, { "ambiente", "ambientes" }, { "amb", "ambientes" }, { "entrevistas", "entrevista" } };
    juce::StringArray w;
    for (auto& x : WorkProfile::wordsOf (name))
    {
        if (x == "de" || x == "sp" || x == "la" || x == "el") continue;
        const auto known = same.find (x);
        w.addIfNotAlreadyThere (known != same.end() ? known->second : x);
    }
    w.sort (false);
    return w.joinIntoString (" ");
}

static int number (const juce::String& name)
{
    const auto n = name.trim();
    const auto tail = n.substring (n.trimCharactersAtEnd ("0123456789").length());
    return tail.isEmpty() ? 1 : tail.getIntValue();
}

static juce::String base (const juce::String& name)     { return name.trim().trimCharactersAtEnd ("0123456789").trim(); }

static bool usable (te::AudioTrack& t)                  { return Routing::isSourceTrack (t) && ! TrackHelpers::isInstrumentTrack (t); }

bool isOne (const te::AudioTrack& t, const juce::String& destination)
{
    const auto k = key (destination);
    return k.isNotEmpty() ? key (t.getName()) == k : base (t.getName()).equalsIgnoreCase (base (destination));
}

juce::Array<te::AudioTrack*> of (te::Edit& e, const juce::String& destination)
{
    juce::Array<te::AudioTrack*> r;
    for (auto* t : te::getAudioTracks (e)) if (usable (*t) && isOne (*t, destination)) r.add (t);

    if (r.isEmpty())
    {
        const auto k = key (destination);
        const juce::StringArray instead = k == "totales" ? juce::StringArray { "entrevista", "dialogos" } : k == "locucion" ? juce::StringArray { "voz" } : juce::StringArray();
        for (auto& x : instead)
            if (r.isEmpty())
                for (auto* t : te::getAudioTracks (e)) if (usable (*t) && key (t->getName()) == x) r.add (t);
    }

    std::stable_sort (r.begin(), r.end(), [] (auto* a, auto* b) { return number (a->getName()) < number (b->getName()); });
    return r;
}

juce::String nextName (te::Edit& e, const juce::String& destination, const juce::StringArray& taken)
{
    const auto there = of (e, destination);
    const auto name = there.isEmpty() ? destination : base (there.getFirst()->getName());
    juce::StringArray used (taken);
    for (auto* t : te::getAudioTracks (e)) used.add (t->getName().trim());

    for (int n = there.isEmpty() ? 1 : juce::jmax (2, number (there.getLast()->getName()) + 1); ; ++n)
        if (const auto x = n == 1 ? name : name + " " + juce::String (n); ! used.contains (x, true)) return x;
}

void settle (te::AudioTrack& fresh, const juce::String& destination)
{
    auto there = of (fresh.edit, destination);
    there.removeAllInstancesOf (&fresh);
    if (there.isEmpty()) return;
    auto& like = *there.getLast();
    auto* parent = Folders::parentOf (like);
    if (parent != nullptr) Folders::move (fresh, &like, parent);
    else Folders::move (fresh, &like, nullptr);
    Routing::setOutput (fresh, Routing::currentOutput (like));
    fresh.setColour (like.getColour());

    for (auto* s : Routing::getSends (like))
        if (auto* to = Routing::sendDestination (*s); to != nullptr && Routing::getSends (fresh).size() < Routing::maxSends)
            if (auto* mine = Routing::addSend (fresh, *to))
            {
                mine->setGainDb (s->getGainDb());
                if (Routing::isPreFader (*s)) Routing::setPreFader (*mine, true);
            }

    if (isLowered (like))
        if (auto *a = like.getVolumePlugin(), *b = fresh.getVolumePlugin(); a != nullptr && b != nullptr) b->setVolumeDb (a->getVolumeDb());
}

bool isLowered (te::AudioTrack& t)
{
    auto* v = t.getVolumePlugin();
    return v != nullptr && v->getVolumeDb() <= -6.0f && juce::StringArray::fromTokens (key (t.getName()), " ", {}).contains ("vo");
}
} // namespace txs::TrackFamily
