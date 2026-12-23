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

    bool empty() const                      { return aafs.isEmpty() && videos.isEmpty() && audios.isEmpty() && documents.isEmpty(); }
    juce::String describe() const;          // «1 AAF, 1 vídeo y 3 audios»
};

/** Mira dentro, sin sacar nada. */
juce::Result look (const juce::File&, Contents&);

/** Un zip, a esa carpeta (nueva). Al cancelar o fallar no deja nada. Cualquier hilo. */
juce::Result unpack (const Contents&, const juce::File& to, const std::function<bool (double)>& progress);

/** Audios sueltos como si vinieran en un AAF: cada uno en una pista con el nombre de su carpeta. El que lleva TC (BWF) y cae en la
    sesion va a su sitio; el que no, al principio. */
void fromLoose (te::Edit&, const juce::Array<juce::File>&, Aaf::Document&);

/** Los audios que ese AAF no usa. */
juce::Array<juce::File> unused (const Aaf::Document&, const juce::Array<juce::File>&);
} // namespace txs::Intake
