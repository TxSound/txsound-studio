#include "PluginCatalog.h"
#include "ConnectPanel.h"
#include "PluginHosting.h"
#include "engine/Basics.h"
#include "engine/PluginShelf.h"
#include "engine/PluginTypes.h"
#include "engine/TrackHelpers.h"

namespace txs::PluginCatalog
{
static const juce::String dragPrefix ("txplugin:");

std::vector<Entry> all (te::Engine& engine)
{
    std::vector<Entry> r;

    for (auto info : Basics::all())
    {
        Entry e;
        e.id = juce::String ("basic:") + info->type;
        e.name = juce::String::fromUTF8 (info->name);
        e.maker = "TxSound";
        e.type = PluginTypes::of (info->category, {}, false);
        e.tip = juce::String::fromUTF8 (info->help);
        e.kind = PluginPicker::Kind::basic;
        e.basic = info->type;
        r.push_back (std::move (e));
    }

    for (auto& d : PluginShelf::available (engine))
    {
        Entry e;
        e.id = d.createIdentifierString();
        e.name = d.name;
        e.maker = d.manufacturerName.isEmpty() ? T ("(Sin fabricante)") : d.manufacturerName;
        e.type = PluginTypes::of (d);
        e.tip = d.descriptiveName;
        e.kind = d.manufacturerName.containsIgnoreCase ("TxSound") || d.name.startsWithIgnoreCase ("TxSound") ? PluginPicker::Kind::txsound : PluginPicker::Kind::vst3;
        e.instrument = d.isInstrument;
        e.vst = d;
        r.push_back (std::move (e));
    }

    return r;
}

std::optional<Entry> find (te::Engine& engine, const juce::String& id)
{
    for (auto& e : all (engine))
        if (e.id == id) return e;

    return {};
}

void create (AppContext& ctx, const Entry& entry, std::function<void (te::Plugin::Ptr)> done)
{
    if (! entry.vst)
    {
        if (auto e = ctx.edit(); e != nullptr && entry.basic != nullptr)
            done (Basics::create (*e, entry.basic));
        return;
    }

    PluginHosting::load (entry.name, ctx.edit() != nullptr ? juce::TopLevelWindow::getActiveTopLevelWindow() : nullptr, [&ctx, d = *entry.vst, done]
    {
        if (auto e = ctx.edit())
        {
            done (e->getPluginCache().createNewPlugin (te::ExternalPlugin::xmlTypeName, d));

            if (d.name.startsWith ("TxSound Connect"))
                ConnectPanel::advise (ctx);
        }
    });
}

juce::String put (AppContext& ctx, const Entry& entry, te::AudioTrack* track, bool master, int slot)
{
    auto e = ctx.edit();

    if (e == nullptr)
        return T ("Abre antes una sesión.");

    if (entry.instrument)
    {
        if (master)
            return T ("Un instrumento va en una pista, no en el master.");

        // En la suya; si la elegida es de audio, no se toca y va a una nueva
        const bool own = track != nullptr && TrackHelpers::isInstrumentTrack (*track);

        create (ctx, entry, [&ctx, session = e, name = entry.name, target = te::Track::Ptr (own ? track : nullptr)] (te::Plugin::Ptr p)
        {
            if (p == nullptr || ctx.edit() != session) return;
            session->getUndoManager().beginNewTransaction ("Elegir instrumento");
            auto* t = target != nullptr ? dynamic_cast<te::AudioTrack*> (target.get()) : TrackHelpers::addInstrumentTrack (*session, name);
            if (t == nullptr) return;
            TrackHelpers::setInstrument (*t, p);
            p->showWindowExplicitly();
        });
        return {};
    }

    if (track == nullptr && ! master)
        return T ("Elige una pista, o arrástralo hasta ella.");

    if (TrackHelpers::getInserts (master ? e->getMasterPluginList() : track->pluginList).size() >= TrackHelpers::maxInserts)
        return T ("Esa pista ya tiene los cinco inserts ocupados.");

    create (ctx, entry, [&ctx, session = e, master, slot, target = te::Track::Ptr (master ? nullptr : track)] (te::Plugin::Ptr p)
    {
        if (p == nullptr || ctx.edit() != session) return;
        auto* t = dynamic_cast<te::AudioTrack*> (target.get());
        if (t == nullptr && ! master) return;
        auto& list = master ? session->getMasterPluginList() : t->pluginList;
        session->getUndoManager().beginNewTransaction ("Insertar plugin");
        TrackHelpers::insertPluginAt (list, p, slot >= 0 ? slot : juce::jmax (0, TrackHelpers::freeSlot (list)), master);
        p->showWindowExplicitly();
    });
    return {};
}

juce::var dragOf (const Entry& e)       { return dragPrefix + e.id; }
bool isDrag (const juce::var& v)        { return v.isString() && v.toString().startsWith (dragPrefix); }

std::optional<Entry> dropped (te::Engine& engine, const juce::var& v)
{
    return isDrag (v) ? find (engine, v.toString().substring (dragPrefix.length())) : std::nullopt;
}

} // namespace txs::PluginCatalog
