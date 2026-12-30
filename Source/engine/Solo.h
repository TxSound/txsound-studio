#pragma once

#include <tracktion_engine/tracktion_engine.h>

namespace te = tracktion;

/**
    Solo como en Nuendo (S2c):

    - Como en Pro Tools: clic, solo esa pista; con Mayus se suman. Desde una controladora, cada S suma la suya.
    - Encadenado por el enrutamiento: suenan la pista en solo, todo lo que hay detras (grupos y FX a los que
      llega, por salida o por envio) y lo que entra en ella por su salida (las pistas de un grupo en solo).
      Las pistas que solo llegan por un envio a una FX en solo se procesan sin sonar: se oye la reverb sola.
      Igual las que hacen de llave (sidechain) de un plugin de una pista que suena.
    - Solo safe (FX, grupos o cualquier pista): sigue sonando aunque haya otras en solo.
    - El mute manda siempre.

    El calculo va enganchado a Tracktion (ParcheTracktionStudio.cmake), asi que vale igual al reproducir y al exportar.
*/
namespace txs::Solo
{
/** Engancha el calculo al motor. Una vez, al arrancar. */
void install();

/** S de una pista. exclusive: quita los demas solos (y si ya era el unico, lo quita). */
void toggle (te::AudioTrack&, bool exclusive);
void clearAll (te::Edit&);
int count (te::Edit&);

bool isSafe (const te::AudioTrack&);
void setSafe (te::AudioTrack&, bool);

/** «El solo sigue al clip» (0.67): si hay alguna pista en solo, el solo pasa a esta (y a las que esten enlazadas con ella) y se
    quita de las demas. Sin ninguna en solo no hace nada, y tampoco si esta esta en solo safe o es de referencia. */
void follow (te::AudioTrack&);

/** Como se ve el boton S. */
enum class Light { off, solo, linked, safe };
Light light (te::AudioTrack&);

/** Vuelve a calcular que suena (tras cambiar el enrutamiento o el solo safe). */
void refresh (te::Edit&);

/** Mientras existe, recalcula el solo cuando cambian salidas, envios, pistas o el solo safe de la sesion. */
class Watcher : private juce::ValueTree::Listener,
                private juce::AsyncUpdater
{
public:
    explicit Watcher (te::Edit&);
    ~Watcher() override;

private:
    void valueTreePropertyChanged (juce::ValueTree&, const juce::Identifier&) override;
    void valueTreeChildAdded (juce::ValueTree&, juce::ValueTree&) override;
    void valueTreeChildRemoved (juce::ValueTree&, juce::ValueTree&, int) override;
    void handleAsyncUpdate() override;

    te::Edit& edit;
    juce::ValueTree state;
};
} // namespace txs::Solo
