#pragma once

#include "ScriptText.h"
#include <map>

/**
    El guion entendido (0.62): titulo, duraciones, versiones o cierres y, de cada linea, si es Totales, Locucion o no se dice.

    Se decide por la estructura (columnas, encabezados y etiquetas), con palabras genericas. Lo que se corrige a mano se guarda
    como «formato de guion» en el perfil de trabajo, en este equipo: el siguiente guion igual sale bien solo.
*/
namespace txs::ScriptPlan
{
enum class Use { totales, narration, silent };

juce::String nameOf (Use);                  // «Totales», «Locución», «No hablado»

struct Line
{
    juce::String text;                      // ya sin la etiqueta ni el TC
    Use use = Use::narration;
    int seconds = 0;                        // de que duracion es; 0: de todas o no se sabe
    int version = 0;                        // 0: de todas
    juce::String timecode;
    juce::String key;                       // por que se decidio: «etiqueta loc», «columna audio», «sin etiqueta»...
    bool sure = false;
};

struct Plan
{
    juce::String title;
    std::vector<int> durations;             // segundos, de mayor a menor
    int versions = 1;
    std::vector<Line> lines;
    juce::StringArray warnings;
    juce::String format;                    // el formato guardado que se ha usado; vacio si ninguno
    std::map<int, juce::String> names;      // el nombre corto de cada version (0.72): «EST SAB 9 ENE 0000»

    bool isEmpty() const                    { return lines.empty(); }
    juce::StringArray textOf (Use) const;
    juce::StringArray spokenText() const;   // Totales y Locucion, en su orden
    juce::String phraseOf (int version) const;      // la locucion que solo es de esa version; de la duracion mas larga que la tenga
    juce::StringArray phrases() const;              // la de todas, desde la primera
};

//==============================================================================
/** Las correcciones de un tipo de guion: a que va cada clave. Se reconoce porque el guion nuevo tiene casi las mismas claves. */
struct Format
{
    juce::String name;
    juce::StringArray keys;
    std::map<juce::String, Use> rules;
};

std::vector<Format> loadFormats (const juce::File& profileFolder);
juce::Result saveFormats (const juce::File& profileFolder, const std::vector<Format>&);

/** Aprende de un plan ya corregido. false si no habia nada que aprender. */
bool learn (std::vector<Format>&, const Plan& asRead, const Plan& corrected);

//==============================================================================
Plan read (const std::vector<ScriptText::Cell>&, const std::vector<Format>& = {});

/** Varios documentos de un mismo trabajo (uno por duracion o por version, o el mismo en dos formatos) en un solo plan. */
struct Source { juce::String name; Plan plan; };
struct Joined { Plan plan; juce::StringArray used, repeated, others; };      // others: no parecen un guion
Joined join (std::vector<Source>);

/** Vuelve a mirar si las versiones cuadran entre duraciones. */
void check (Plan&);

/** Las duraciones que dice un texto: «30"», «15 seg», «1 min»... */
std::vector<int> durationsIn (const juce::String&);

/** El numero de version que nombra un texto («Versión 2», «Cierre B»); 0 si ninguno. */
int versionIn (const juce::String&);

/** En que idioma esta (es, en, fr, it, pt, ca, de), por sus palabras mas corrientes. Vacio si no esta claro. */
juce::String languageOf (const juce::String&);
} // namespace txs::ScriptPlan
