#pragma once

#include <tracktion_engine/tracktion_engine.h>

namespace te = tracktion;

/**
    Enlace con TxSound Connect: el que tiene abierto Studio (ConnectStation) o el insertado en la sesion.

    Connect sigue siendo un plugin VST3 aparte, sin codigo comun con Studio. Desde la 0.8.0 exporta unas pocas funciones C
    («txConnectApi») para el programa que lo tiene cargado: hablar por el talkback y darle la imagen del video. Aqui solo
    esta la declaracion de esas funciones (la misma que en src/api_studio.h de Connect).
*/
namespace txs::Connect
{
struct Api
{
    std::int32_t version, size;
    std::int32_t (*listeners) ();                                   // suma de Who; -1: sin TxSound Connect Envio
    void (*talk) (std::int32_t on, float dimDb);
    void (*talkAudio) (const float* mono, std::int32_t frames, double sampleRate);      // hilo de audio
    void (*video) (const std::uint8_t* bgra, std::int32_t width, std::int32_t height, std::int32_t strideBytes, const char* nameUtf8);

    // Desde Connect 0.9.0 (ver hasDirectionLevel): a que nivel oye la Locucion a las dos Direcciones. 0: cerrado
    void (*directionToTalent) (float gain);
};

/** Las versiones anteriores no la tienen: la Locucion oye siempre a las Direcciones. */
bool hasDirectionLevel (const Api*);

enum Who { direction = 1, direction2 = 2, voice = 4 };

enum class State
{
    absent,         // no hay ningun plugin de Connect en la sesion
    old,            // lo hay, pero anterior a la 0.8.0
    noSender,       // falta insertar «TxSound Connect Envio»
    ready
};

/** El de la sesion. Hilo de la interfaz. Las funciones siguen siendo validas hasta que se cierra Studio. */
const Api* api (te::Edit*);
State state (te::Edit*);

/** Quien esta conectado: suma de Who. 0 si nadie, o sin Connect. */
int listeners (te::Edit*);
juce::String listenersText (int who);           // «Locución, Dirección y Dirección 2»

/** La imagen, en BGRA y copiada. Imagen nula: negro (fuera del video). */
void sendPicture (const Api&, const juce::Image&);
void stopPicture (const Api&);

/** El plugin que Studio tiene cargado por su cuenta (ver ConnectStation). Vacio: ninguno. */
void setStation (const juce::String& path);

/** Solo para pruebas: sustituye al plugin. nullptr: volver al de verdad. */
void setTestApi (const Api*);
} // namespace txs::Connect
