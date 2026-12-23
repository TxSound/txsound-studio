#pragma once

#include <juce_core/juce_core.h>
#include <functional>

/**
    Para lo que guarda clips, pistas o marcadores de la sesion y puede seguir abierto al cerrarla (ventanas sueltas): al
    destruirse la sesion tiene que haberlos soltado ya. Uno que se libera despues escribe en memoria que ya no es suya, y
    Studio se cierra de golpe mas tarde, en cualquier otro sitio. Mirarlo en un timer llega tarde.
*/
namespace txs
{

class SessionGuard
{
public:
    explicit SessionGuard (std::function<void()> releaseEverything) : release (std::move (releaseEverything))   { all().add (this); }
    ~SessionGuard()                             { all().removeFirstMatchingValue (this); }

    /** Lo llama StudioEngine justo antes de destruir la sesion. */
    static void releaseAll()
    {
        for (auto* g : juce::Array<SessionGuard*> (all()))
            if (all().contains (g))
                g->release();
    }

private:
    static juce::Array<SessionGuard*>& all()    { static juce::Array<SessionGuard*> a; return a; }

    std::function<void()> release;
    JUCE_DECLARE_NON_COPYABLE (SessionGuard)
};

} // namespace txs
