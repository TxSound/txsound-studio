#pragma once

#include <tracktion_engine/tracktion_engine.h>

namespace te = tracktion;

/**
    Plugins desactivados (0.50): no salen en las listas y Studio no los carga, tampoco en las sesiones que los llevan (sus ajustes
    se conservan). Los desactiva el usuario, uno a uno, o la busqueda, cuando uno falla o se cuelga.
*/
namespace txs::PluginShelf
{
enum class Why { user, crashed, hung, skipped };

struct Entry
{
    juce::String id;                        // el de la descripcion o, si no se ha llegado a leer, su archivo
    juce::String name, maker, file;
    Why why = Why::user;
    juce::int64 when = 0;                   // ms
};

std::vector<Entry> disabled (te::Engine&);
bool isDisabled (te::Engine&, const juce::PluginDescription&);
bool isDisabled (te::Engine&, const juce::String& id);

void disable (te::Engine&, const juce::PluginDescription&);
void disableFile (te::Engine&, const juce::String& file, Why);
void enable (te::Engine&, const juce::String& id);

/** Los que se pueden usar. */
juce::Array<juce::PluginDescription> available (te::Engine&);

juce::String text (Why);                    // «Se colgó al buscarlo»
juce::String nameOf (const juce::String& file);
} // namespace txs::PluginShelf
