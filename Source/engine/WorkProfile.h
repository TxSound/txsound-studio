#pragma once

#include "AudioKind.h"
#include <juce_core/juce_core.h>
#include <map>

/**
    Perfil de trabajo (0.47): como reparte cada uno los clips de un AAF, y lo que Studio va aprendiendo de sus correcciones.

    Studio trae uno, General. Los propios son carpetas en Documentos/TxSound Studio/Perfiles, con un perfil.json que se puede
    escribir a mano (docs/PERFILES.md) y un aprendido.json que escribe Studio. Son de cada usuario: no van con el programa ni
    en su repositorio.
*/
namespace txs
{
struct WorkProfile
{
    /** Una pista de destino. */
    struct Destination
    {
        juce::String track;                     // nombre de la pista en la sesion
        AudioKind kind = AudioKind::unknown;    // la primera de cada tipo recibe lo que solo se conoce por como suena
        juce::StringArray names;                // palabras que la senalan: «loc», «voz en off», «amb*»
        juce::uint32 colour = 0;                // 0: el siguiente de la paleta
    };

    juce::String name;
    std::vector<Destination> destinations;
    std::map<juce::String, juce::String> learned;       // nombre de clip, sin numeros -> pista
    juce::File folder;
    float originalUnderDub = -12.0f;                    // Totales de la version original, por debajo de su doblaje («vo_db» en perfil.json)

    //==============================================================================
    static juce::File root();
    static void setRootForTests (const juce::File&);
    static juce::StringArray names();                   // General y las carpetas que haya. Sin perfil.json, reparten como el General
    static juce::String general();
    static WorkProfile load (const juce::String& name, juce::String* problem = nullptr);     // si no esta o no vale, el General

    juce::Result save() const;                          // perfil.json
    juce::Result saveLearned() const;

    /** A que pista va un clip. source: como se llama su pista en el AAF. Vacio si no se sabe. */
    juce::String trackFor (const juce::String& clip, const juce::String& source, AudioKind) const;
    const Destination* find (const juce::String& track) const;

    /** El usuario lo ha movido a mano. Devuelve false si el nombre no dice nada («Audio 3»). */
    bool learn (const juce::String& clip, const juce::String& track);

    //==============================================================================
    /** Las palabras de un nombre, sin extension, acentos, mayusculas ni numeros: «LOC_Ref-02.wav» -> loc, ref. */
    static juce::StringArray wordsOf (const juce::String&);

    /** Una pista de voz que solo sirve de guia («Loc referencia», «Voz guía»): no va en la mezcla. */
    static bool isGuide (const juce::String& track);
};
} // namespace txs
