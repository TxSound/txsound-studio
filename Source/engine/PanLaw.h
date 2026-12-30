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
struct Choice { te::PanLaw law; const char* name; const char* help; };
const std::vector<Choice>& choices();           // la primera, la de antes de la 0.65
constexpr te::PanLaw forNewSessions = te::PanLaw3dBCenter;      // la que viene puesta al crear una sesion (0.67)
int indexOf (te::PanLaw);

bool isStored (const te::Edit&);
te::PanLaw of (const te::Edit&);

/** La guarda y la pone en las pistas que ya hay. */
void set (te::Edit&, te::PanLaw);

//==============================================================================
/** Una pista de audio mono se mide antes del panorama: marca lo mismo este donde este, y no mas ni menos por la ley elegida. */
bool metersMono (const te::AudioTrack&);

/** Que lado leer detras del panorama (el que mas suena) y por cuanto multiplicarlo para saber lo que habia antes. */
struct Tap { int channel = 0; float gain = 1.0f; };
Tap beforePan (const te::VolumeAndPanPlugin&);          // vale en el hilo de audio

/** Lo mismo para los medidores de las controladoras. Una vez, al arrancar el motor. */
void install();

/** La que toca a esa pista, al crearla o al cambiarla de formato. Sin ley guardada no hace nada. */
void applyTo (te::AudioTrack&, bool monoAudio);
} // namespace txs::PanLaw
