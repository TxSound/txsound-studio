#include "UserPresets.h"

namespace txs::UserPresets
{
static juce::String key (const juce::String& family)        { return "txPresets." + family; }

static void store (juce::PropertiesFile& p, const juce::String& family, const std::vector<Preset>& all)
{
    juce::Array<juce::var> list;

    for (auto& x : all)
    {
        auto* o = new juce::DynamicObject();
        o->setProperty ("name", x.name);
        o->setProperty ("values", x.values);
        list.add (juce::var (o));
    }

    p.setValue (key (family), juce::JSON::toString (juce::var (list), true));
}

std::vector<Preset> load (juce::PropertiesFile& p, const juce::String& family)
{
    std::vector<Preset> r;

    if (const auto v = juce::JSON::parse (p.getValue (key (family))); auto* a = v.getArray())
        for (auto& x : *a)
            if (const auto n = x["name"].toString(); n.isNotEmpty())
                r.push_back ({ n, x["values"] });

    return r;
}

bool save (juce::PropertiesFile& p, const juce::String& family, const juce::String& rawName, const juce::var& values)
{
    const auto name = rawName.trim();

    if (name.isEmpty())
        return false;

    auto all = load (p, family);
    auto it = std::find_if (all.begin(), all.end(), [&] (auto& x) { return x.name.equalsIgnoreCase (name); });

    if (it != all.end()) *it = { name, values };
    else                 all.push_back ({ name, values });

    store (p, family, all);
    return true;
}

void remove (juce::PropertiesFile& p, const juce::String& family, const juce::String& name)
{
    auto all = load (p, family);
    all.erase (std::remove_if (all.begin(), all.end(), [&] (auto& x) { return x.name == name; }), all.end());
    store (p, family, all);
}
}
