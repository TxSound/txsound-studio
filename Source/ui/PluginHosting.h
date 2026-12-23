#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

/** Convivir con plugins de otros: los hay que tardan en cargar, que preguntan cosas con un aviso de Windows y que no
    saben descargarse. */
namespace txs::PluginHosting
{
    /** Hace algo que puede dejar la interfaz parada (cargar un instrumento) con un «Cargando…» a la vista. */
    void load (const juce::String& name, juce::Component* over, std::function<void()> work);
    bool isLoading();

    /** Los avisos de Windows que abre un plugin, delante de Studio: detras no se ven, y parece colgado. Se llama a menudo. */
    void raiseDialogs();

    /** Lo ultimo al salir. Los plugins siguen cargados (ver el parche de JUCE), y algunos fallan si Windows los descarga
        con sus hilos ya parados: el proceso se termina sin pasar por ahi. Todo tiene que estar guardado. */
    void finishProcess (int exitCode);
}
