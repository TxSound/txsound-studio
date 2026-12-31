#pragma once

#include "AafImport.h"

/**
    Material de un trabajo en una carpeta o en un zip (0.48): se mira que trae, se saca si hace falta y se prepara para repartirlo en
    una sesion nueva hecha con una plantilla.
*/
namespace txs::Intake
{
struct Contents
{
    juce::File source;
    bool zip = false;
    juce::String name;                      // el de la carpeta o el del zip: se propone para la sesion
    juce::StringArray aafs, videos, audios, documents;     // rutas, dentro de la carpeta o del zip
    juce::StringArray others;                               // lo que Studio no abre: se dice, para que nada se pierda sin saberlo

    bool empty() const                      { return aafs.isEmpty() && videos.isEmpty() && audios.isEmpty() && documents.isEmpty(); }
    bool onlyScript() const                 { return ! documents.isEmpty() && aafs.isEmpty() && videos.isEmpty() && audios.isEmpty(); }
    juce::String describe() const;          // «1 AAF, 1 vídeo y 3 audios»
};

/** Mira dentro, sin sacar nada. */
juce::Result look (const juce::File&, Contents&);

/** Un zip, a esa carpeta (nueva). Al cancelar o fallar no deja nada. Cualquier hilo. */
/** Un archivo que no sale no para a los demas (0.71.1): va a failed, con el motivo. Solo falla del todo si no sale ninguno o se cancela. */
juce::Result unpack (const Contents&, const juce::File& to, const std::function<bool (double)>& progress, juce::StringArray* failed = nullptr);


/** Audios sueltos como si vinieran en un AAF: cada uno en una pista con el nombre de su carpeta. El que lleva TC (BWF) y cae en la
    sesion va a su sitio; el que no, al principio. Devuelve los que no se pueden leer. */
juce::Array<juce::File> fromLoose (te::Edit&, const juce::Array<juce::File>&, Aaf::Document&);

/** Los audios que no usa ningun AAF: cada uno en su pista, con su nombre, al principio de la sesion, en silencio y en color de aviso.
    Devuelve los que no se pueden leer. */
juce::Array<juce::File> asSpare (te::Edit&, const juce::Array<juce::File>&, Aaf::Document&);
extern const juce::Colour spareColour;

/** Los audios que ese AAF no usa. root: la carpeta del trabajo. Si el AAF ha encontrado su audio en otro sitio de este equipo, la copia
    identica que venga en la carpeta tambien cuenta como usada. */
juce::Array<juce::File> unused (const Aaf::Document&, const juce::Array<juce::File>&, const juce::File& root = {});

//==============================================================================
/** Un AAF o un video, para emparejarlos. */
struct Piece
{
    juce::String name;                      // de archivo
    double seconds = 0.0;                   // 0: no se sabe
    juce::String video;                     // de un AAF: el nombre del video que lleva escrito
};

/** El video de cada AAF (por su orden en videos), o -1. Uno como mucho para cada uno. */
struct Match { int video = -1; juce::String doubt; };       // doubt: por que hay que mirarlo; vacio si esta claro
std::vector<Match> match (const std::vector<Piece>& aafs, const std::vector<Piece>& videos);

/** Lo que se parecen dos nombres de archivo, de 0 a 1: por sus palabras y sus numeros, sin las que no dicen nada (video, final, v2...). */
double likeness (const juce::String&, const juce::String&);
} // namespace txs::Intake
