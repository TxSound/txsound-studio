#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

namespace txs
{

/**
    La barra espaciadora reproduce y para desde cualquier ventana de Studio: Mezcla, Video, Exportar, los navegadores,
    los dialogos y las ventanas de plugins, tambien de otras marcas (0.61). No, si se esta escribiendo en un texto.

    Se mira cada tecla que llega al hilo de la interfaz antes de repartirla (Windows): muchos plugins de otras marcas se
    quedan con el foco del teclado y JUCE no llega a verla. Los hechos con JUCE la devuelven si no la usan, y se les deja.
    Solo cuenta si en el perfil de atajos la barra es la tecla de Reproducir / Parar.
*/
class PlayKey
{
public:
    /** «wanted»: si la barra es ahora la tecla de reproducir y hay sesion. «toggle»: reproducir o parar. */
    PlayKey (std::function<bool()> wanted, std::function<void()> toggle);
    ~PlayKey();

    /** Un componente que quiere todas las teclas (el que espera una para un atajo). */
    static void keepsKeys (juce::Component&);

    /** Se esta escribiendo, o hay un menu abierto: la barra es suya. */
    static bool isBusy();

private:
    struct Hook;
    std::unique_ptr<Hook> hook;
};

} // namespace txs
