#include "OfflineFavourites.h"
#include "ui/Text.h"

using tx::T;

namespace txs::OfflineFavourites
{

namespace
{
struct Bank { juce::String name; std::array<Favourite, slots> items; };
using All = std::array<Bank, banks>;

juce::File& testFile()      { static juce::File f; return f; }

Bank factory (int i)
{
    Bank b;
    b.name = T ("Banco ") + juce::String (i + 1);
    if (i != 0) return b;

    int at = 0;
    for (float t : { -10.0f, -14.0f, -18.0f, -23.0f, -30.0f, -34.0f })
        b.items[(size_t) at++] = { "Norm " + juce::String ((int) t), { OfflineChain::make ("normalise", { { "mode", 0.0f }, { "target", t } }) }, false };

    b.items[(size_t) at++] = { "Clear", {}, true };

    b.items[9] = { "Norm -8", { OfflineChain::make ("normalise", { { "mode", 0.0f }, { "target", -8.0f } }) }, false };        // musica urbana

    // Quitar golpes y ruidos de boca, y los graves que no son voz
    auto eq = OfflineChain::make ("plugin");
    eq.name = "Ecualizador";
    eq.plugin = "<PLUGIN type=\"txeq\" enabled=\"1\" lowCut=\"80\" lowCutSlope=\"1\"/>";
    b.items[(size_t) at++] = { T ("Limpieza de voz"), { OfflineChain::make ("declick", { { "auto", 0.0f } }), OfflineChain::make ("demouth", { { "auto", 1.0f } }), eq }, false };
    return b;
}

All& all()
{
    static All a;
    static bool loaded = false;

    if (! loaded)
    {
        loaded = true;
        for (int i = 0; i < banks; ++i) a[(size_t) i] = factory (i);
        reload();
    }

    return a;
}

void store()
{
    juce::Array<juce::var> list;

    for (auto& b : all())
    {
        juce::Array<juce::var> items;

        for (auto& f : b.items)
        {
            auto* o = new juce::DynamicObject();
            o->setProperty ("name", f.name);
            if (f.clear) o->setProperty ("clear", true);
            if (! f.steps.empty()) o->setProperty ("steps", OfflineChain::toVar (f.steps));
            items.add (juce::var (o));
        }

        auto* o = new juce::DynamicObject();
        o->setProperty ("name", b.name);
        o->setProperty ("items", items);
        list.add (juce::var (o));
    }

    const auto f = file();
    f.getParentDirectory().createDirectory();
    f.replaceWithText (juce::JSON::toString (juce::var (list)));
}

bool valid (int bank, int slot)     { return juce::isPositiveAndBelow (bank, banks) && juce::isPositiveAndBelow (slot, slots); }
} // namespace

juce::File file()
{
    return testFile() != juce::File() ? testFile()
                                      : juce::File::getSpecialLocation (juce::File::userDocumentsDirectory).getChildFile ("TxSound Studio/Procesado/favoritos.json");
}

void setFileForTests (const juce::File& f)      { testFile() = f; for (int i = 0; i < banks; ++i) all()[(size_t) i] = factory (i); reload(); }

void reload()
{
    auto& a = all();
    const auto v = juce::JSON::parse (file());

    if (auto* list = v.getArray())
        for (int i = 0; i < juce::jmin (banks, list->size()); ++i)
        {
            auto& b = a[(size_t) i];
            const auto& x = list->getReference (i);
            if (const auto n = x["name"].toString(); n.isNotEmpty()) b.name = n;

            if (auto* items = x["items"].getArray())
                for (int k = 0; k < slots; ++k)
                    b.items[(size_t) k] = k < items->size() ? Favourite { (*items)[k]["name"].toString(), OfflineChain::fromVar ((*items)[k]["steps"]), (bool) (*items)[k]["clear"] } : Favourite();
        }
}

const Favourite& get (int bank, int slot)
{
    static const Favourite none;
    return valid (bank, slot) ? all()[(size_t) bank].items[(size_t) slot] : none;
}

void set (int bank, int slot, Favourite f)
{
    if (! valid (bank, slot)) return;
    if (f.name.trim().isEmpty()) f = {};
    all()[(size_t) bank].items[(size_t) slot] = std::move (f);
    store();
}

void swap (int bank, int a, int b)
{
    if (! valid (bank, a) || ! valid (bank, b) || a == b) return;
    auto& items = all()[(size_t) bank].items;
    std::swap (items[(size_t) a], items[(size_t) b]);
    store();
}

juce::String bankName (int bank)        { return valid (bank, 0) ? all()[(size_t) bank].name : juce::String(); }

void renameBank (int bank, const juce::String& n)
{
    if (! valid (bank, 0) || n.trim().isEmpty()) return;
    all()[(size_t) bank].name = n.trim();
    store();
}

void restore (int bank)
{
    if (! valid (bank, 0)) return;
    all()[(size_t) bank] = factory (bank);
    store();
}

} // namespace txs::OfflineFavourites
