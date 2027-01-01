#pragma once

#include "Exporter.h"
#include "WorkProfile.h"

/**
    Plantillas de cada uno (0.48), en la carpeta de su perfil de trabajo:

        Perfiles/<perfil>/Plantillas/<nombre>.txstudio     una sesion sin clips: pistas, plugins, envios, salidas y niveles
        Perfiles/<perfil>/Exportaciones/<nombre>.json      uno o varios trabajos de exportacion, con las pistas por su nombre
*/
namespace txs::UserTemplates
{
struct Entry
{
    juce::String name, profile;
    juce::File file;

    juce::String id() const                 { return "perfil:" + profile + "/" + name; }
    juce::String label() const              { return profile.isEmpty() ? name : name + juce::String::fromUTF8 ("  \xc2\xb7  ") + profile; }
    bool isGeneral() const                  { return profile.isEmpty(); }       // viene con Studio: no tiene archivo ni se puede borrar
};

//==============================================================================
/** De proyecto. */
std::vector<Entry> sessions();
std::optional<Entry> findSession (const juce::String& id);

/** La sesion tal como esta, sin clips, marcadores, video ni automatizacion. */
juce::Result saveSession (te::Edit&, const juce::String& profile, const juce::String& name);

/** Fps e inicio con los que se guardo, y sus pistas en una linea. */
struct Info { juce::String rateId, startTc, tracks; };
Info infoOf (const Entry&);

//==============================================================================
/** De exportacion. */
std::vector<Entry> exports();
/** Las que trae Studio, para cualquiera. Salen siempre, ademas de las del perfil. */
std::vector<Entry> generalExports();
juce::Result saveExport (te::Edit&, const std::vector<Exporter::Job>&, const juce::String& profile, const juce::String& name);

/** Los trabajos, para esta sesion. missing: las pistas que pide y no estan. */
std::vector<Exporter::Job> loadExport (te::Edit&, const Entry&, juce::StringArray& missing);

/** Nombre valido para el archivo, o el motivo por el que no lo es. */
juce::Result checkName (const juce::String&);
} // namespace txs::UserTemplates
