#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

namespace txs
{

/**
    Ayuda contextual: que es cada elemento y como se llama en Pro Tools y en Nuendo/Cubase.
    Los textos estan en Resources/help/es.json (seccion "studio") y se editan sin tocar el codigo.

    Un componente se asocia a una entrada con HelpCatalog::tag (componente, "mix.fader").
*/
class HelpCatalog
{
public:
    HelpCatalog();

    struct Entry
    {
        juce::String title, text, proTools, nuendo;
        bool isValid() const { return title.isNotEmpty(); }
    };

    Entry get (const juce::String& id) const;
    juce::StringArray ids() const;

    static void tag (juce::Component&, const juce::String& id);
    static juce::String findTag (juce::Component*);
    static bool isTagged (const juce::Component&, const juce::String& id);      // el mismo, no el de quien lo contiene

private:
    juce::var root;
};

} // namespace txs
