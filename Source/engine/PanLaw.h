#pragma once

#include <tracktion_engine/tracktion_engine.h>

namespace te = tracktion;

/**
    Ley de panorama de la sesion (0.65): cuanto baja en el centro una pista mono respecto a sonar entera por un lado. Solo cuenta
    en las pistas de audio mono: las estereo, los buses y el master no cambian. Se elige al crear la sesion; las anteriores no
    la guardan y siguen como siempre (0 dB en el centro y +6 en los lados).
*/
namespace txs::PanLaw
{
struct Choice { te::PanLaw law; const char* name; };
const std::vector<Choice>& choices();           // la primera, la de siempre

bool isStored (const te::Edit&);
te::PanLaw of (const te::Edit&);

/** La guarda y la pone en las pistas que ya hay. */
void set (te::Edit&, te::PanLaw);

/** La que toca a esa pista, al crearla o al cambiarla de formato. Sin ley guardada no hace nada. */
void applyTo (te::AudioTrack&, bool monoAudio);
} // namespace txs::PanLaw
