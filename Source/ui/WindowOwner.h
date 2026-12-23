#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

namespace txs::WindowOwner
{
    /** «window» pasa a depender de «owner»: Windows la mantiene siempre delante de ella (no de los demas programas) y la
        minimiza con ella. En otro sistema no hace nada. */
    void set (juce::Component& window, juce::Component* owner);
    juce::Component* get (juce::Component& window);

    /** Si a esta delante de b en la pantalla. */
    bool isAbove (juce::Component& a, juce::Component& b);
}
