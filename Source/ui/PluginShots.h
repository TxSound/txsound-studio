#pragma once

#include <tracktion_engine/tracktion_engine.h>

namespace te = tracktion;

/** La imagen de cada plugin: se saca sola la primera vez que se abre su ventana y se guarda con los ajustes de Studio. */
namespace txs::PluginShots
{
juce::File folder (te::Engine&);
juce::File fileFor (te::Engine&, const juce::String& id);          // id: el de PluginCatalog
juce::String idOf (te::Plugin&);
bool has (te::Engine&, const juce::String& id);
juce::Image get (te::Engine&, const juce::String& id);              // vacia si aun no hay
void forget (te::Engine&, const juce::String& id);                  // se saca otra la proxima vez que se abra

/** Al abrir una ventana de plugin. Espera a que se haya pintado; si sale vacia, lo vuelve a intentar. */
void windowOpened (juce::Component& window, juce::Component& editor, te::Plugin&);

/** La imagen de «editor» tal como se ve dentro de su ventana. */
juce::Image grab (juce::Component& window, juce::Component& editor);
bool isBlank (const juce::Image&);
bool save (te::Engine&, const juce::String& id, const juce::Image&);

juce::ChangeBroadcaster& changes();
} // namespace txs::PluginShots
