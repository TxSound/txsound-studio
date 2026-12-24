#include "PluginShelf.h"
#include "ui/Text.h"

using tx::T;

namespace txs::PluginShelf
{

namespace
{
const char* const key = "txPluginsOff";

struct Cache { te::Engine* engine = nullptr; std::vector<Entry> list; };
Cache& cache()      { static Cache c; return c; }

std::vector<Entry>& list (te::Engine& e)
{
    auto& c = cache();

    if (c.engine != &e)
    {
        c.engine = &e;
        c.list.clear();
        const auto v = juce::JSON::parse (e.getPropertyStorage().getPropertiesFile().getValue (key));

        if (auto* a = v.getArray())
            for (auto& x : *a)
                c.list.push_back ({ x["id"].toString(), x["name"].toString(), x["maker"].toString(), x["file"].toString(),
                                    (Why) juce::jlimit (0, 3, (int) x["why"]), (juce::int64) x["when"] });
    }

    return c.list;
}

void store (te::Engine& e)
{
    juce::Array<juce::var> a;

    for (auto& x : list (e))
    {
        auto* o = new juce::DynamicObject();
        o->setProperty ("id", x.id);
        o->setProperty ("name", x.name);
        o->setProperty ("maker", x.maker);
        o->setProperty ("file", x.file);
        o->setProperty ("why", (int) x.why);
        o->setProperty ("when", x.when);
        a.add (juce::var (o));
    }

    auto& p = e.getPropertyStorage().getPropertiesFile();
    p.setValue (key, juce::JSON::toString (juce::var (a), true));
    p.saveIfNeeded();           // si lo siguiente se lleva Studio por delante, ya esta apuntado
}

void add (te::Engine& e, Entry x)
{
    auto& l = list (e);
    l.erase (std::remove_if (l.begin(), l.end(), [&x] (auto& y) { return y.id == x.id; }), l.end());
    x.when = juce::Time::currentTimeMillis();
    l.push_back (std::move (x));
    store (e);
}
} // namespace

std::vector<Entry> disabled (te::Engine& e)     { return list (e); }

bool isDisabled (te::Engine& e, const juce::String& id)
{
    auto& l = list (e);
    return std::any_of (l.begin(), l.end(), [&id] (auto& x) { return x.id == id; });
}

bool isDisabled (te::Engine& e, const juce::PluginDescription& d)
{
    return ! list (e).empty() && (isDisabled (e, d.createIdentifierString()) || isDisabled (e, d.fileOrIdentifier));
}

void disable (te::Engine& e, const juce::PluginDescription& d)
{
    add (e, { d.createIdentifierString(), d.name, d.manufacturerName, d.fileOrIdentifier, Why::user, 0 });
}

void disableFile (te::Engine& e, const juce::String& file, Why why)
{
    add (e, { file, nameOf (file), {}, file, why, 0 });
}

void enable (te::Engine& e, const juce::String& id)
{
    auto& l = list (e);
    l.erase (std::remove_if (l.begin(), l.end(), [&id] (auto& x) { return x.id == id; }), l.end());
    e.getPluginManager().knownPluginList.removeFromBlacklist (id);
    store (e);
}

juce::Array<juce::PluginDescription> available (te::Engine& e)
{
    auto all = e.getPluginManager().knownPluginList.getTypes();
    all.removeIf ([&e] (auto& d) { return isDisabled (e, d); });
    return all;
}

juce::String text (Why w)
{
    return w == Why::crashed ? T ("Falló al buscarlo") : w == Why::hung ? T ("Se colgó al buscarlo") : w == Why::skipped ? T ("Saltado a mano al buscarlo") : T ("Desactivado por ti");
}

juce::String nameOf (const juce::String& file)
{
    return juce::File::isAbsolutePath (file) ? juce::File (file).getFileNameWithoutExtension() : file;
}

} // namespace txs::PluginShelf
