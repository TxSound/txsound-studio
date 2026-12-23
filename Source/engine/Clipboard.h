#pragma once

#include "Automation.h"
#include "Video.h"

/**
    Copiar, cortar y pegar clips de audio y de video, o un tramo de varias pistas (0.36).

    Guarda copias: lo que le pase despues a los originales (o a su sesion) no cuenta. Se puede pegar en otra sesion: los
    archivos de audio se copian a su carpeta Audio. Cada clip lleva su ganancia, su linea de ganancia, sus fundidos y
    sus tomas, y tambien su automatizacion si en la sesion la automatizacion sigue a los clips.
*/
namespace txs::Clipboard
{
/** Un tramo de la linea de tiempo. */
struct Span { double start = 0.0, end = 0.0; };

/** Copia esos clips. Con tramo, solo lo que cae dentro, y al pegar se respeta el hueco que haya antes de cada uno.
    No toca la sesion. false si no hay nada que copiar. */
bool copy (te::Edit&, const ClipOps::Clips&, const juce::Array<Video::Clip>&, std::optional<Span> = {});

/** Guarda lo copiado y lo devuelve al destruirse: para usar copy y paste sin que el usuario pierda lo suyo. */
class Keeper
{
public:
    Keeper();
    ~Keeper();

private:
    std::shared_ptr<void> kept;
    JUCE_DECLARE_NON_COPYABLE (Keeper)
};

bool isEmpty();
bool hasAudio();
void clear();

struct Pasted
{
    ClipOps::Clips audio;
    juce::Array<Video::Clip> video;
    double end = 0.0;               // donde acaba lo pegado: el sitio de la siguiente copia
};

/** Pega desde ese instante. Con los originales de esta sesion y una de sus pistas elegida, cada clip va a la suya; si no,
    van a la elegida y a las de debajo. Lo que hubiera en ese sitio se quita, como en Pro Tools. Si algo falla no cambia
    nada. El paso de deshacer lo abre quien llama. */
juce::Result paste (te::Edit&, te::AudioTrack* selected, double time, Pasted&);
} // namespace txs::Clipboard
