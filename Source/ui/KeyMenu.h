#pragma once

#include "AppContext.h"
#include "engine/Sidechain.h"

namespace txs
{
/** Elegir la pista que hace de llave (sidechain) de un plugin. Las que formarian un bucle se ven, sin poder elegirse. */
inline juce::PopupMenu keyMenu (te::Plugin& plugin)
{
    juce::PopupMenu m;
    te::Plugin::Ptr p (&plugin);
    auto now = Sidechain::source (plugin);

    auto choose = [p] (te::AudioTrack::Ptr t)
    {
        p->edit.getUndoManager().beginNewTransaction (T ("Elegir llave"));
        Sidechain::setSource (*p, t.get());
    };

    m.addItem ("Ninguna", true, now == nullptr, [choose] { choose (nullptr); });
    m.addSeparator();

    for (auto t : te::getAudioTracks (plugin.edit))
    {
        if (t == plugin.getOwnerTrack())
            continue;

        const bool loop = Sidechain::createsLoop (plugin, *t);
        m.addItem (t->getName() + (loop ? " (bucle)" : ""), ! loop || t == now, t == now, [choose, t = te::AudioTrack::Ptr (t)] { choose (t); });
    }

    return m;
}
} // namespace txs
