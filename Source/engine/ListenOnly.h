#pragma once
#include <tracktion_engine/tracktion_engine.h>

/**
    «Solo escucha» en un insert del Master (0.75): suena al reproducir, pero ninguna exportacion, entrega ni medida pasa por el. Para una
    correccion de sala o un medidor que no tienen que ir en la mezcla. Va en la sesion y se puede deshacer.
*/
namespace txs::ListenOnly
{
namespace te = tracktion;
inline const juce::Identifier property ("txListenOnly");

/** Solo cuenta en el Master: si el plugin se lleva a una pista, vuelve a ser uno normal. */
inline bool is (const te::Plugin& p)        { return (bool) p.state[property] && p.edit.getMasterPluginList().contains (&p); }

inline void set (te::Plugin& p, bool on)
{
    auto* um = &p.edit.getUndoManager();
    if (on) p.state.setProperty (property, true, um);
    else    p.state.removeProperty (property, um);
}

/** Los que estan sonando asi. */
inline juce::StringArray names (te::Edit& e)
{
    juce::StringArray r;
    for (auto* p : e.getMasterPluginList().getPlugins()) if (p->isEnabled() && is (*p)) r.add (juce::String::fromUTF8 ("«") + p->getName() + juce::String::fromUTF8 ("»"));
    return r;
}

/** Una vez, al arrancar: los renders se los saltan. */
inline void install()                       { te::txsNotRendered = [] (te::Plugin& p) { return is (p); }; }
}
