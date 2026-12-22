#pragma once

#include "AppContext.h"
#include "engine/Markers.h"

namespace txs::TrackColours
{
    /** Paleta de colores de pista (pensada para fondo oscuro). */
    struct Swatch { juce::Colour colour; const char* name; };
    const std::vector<Swatch>& palette();

    /** Color de la paleta para la pista numero n (se reparten en orden). */
    juce::Colour forIndex (int n);

    /** Color con el que se dibuja la pista (el suyo o, si no tiene, el acento). */
    juce::Colour of (const te::Track&);

    /** Texto legible sobre un fondo de ese color. */
    juce::Colour textOn (juce::Colour);

    /** Menu de colores (paleta + «Otro color…»), para esa pista o para todas las de «all». El cambio se puede deshacer. */
    void addToMenu (juce::PopupMenu&, te::Track&, juce::Component* calloutTarget, const juce::Array<te::AudioTrack*>& all = {});

    /** Color con el que se dibuja un marcador: el suyo o, si no tiene, naranja (simple) o cian (de ciclo). */
    juce::Colour of (const te::MarkerClip&);

    /** Color de uno o varios marcadores (paleta, «El de siempre» y «Otro color…»). El cambio se puede deshacer. */
    juce::PopupMenu markerMenu (const juce::Array<te::MarkerClip*>&, std::function<void()> onChange, juce::Component* calloutTarget);

    /** Color propio de los clips (paleta + «Como la pista»). El cambio se puede deshacer. */
    void addToMenu (juce::PopupMenu&, const juce::Array<te::Clip*>&);
}
