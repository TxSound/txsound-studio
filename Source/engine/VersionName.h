#pragma once

#include <juce_core/juce_core.h>
#include <map>

/**
    El nombre corto de cada version (0.72), sacado de su frase del guion: «…, estreno el sábado 9 de enero a las 24:00» es
    «EST SAB 9 ENE 0000». Las reglas son genericas y se pueden cambiar en versiones.json, dentro del perfil de trabajo; alli queda
    tambien lo que se corrige a mano, para la siguiente frase igual, sea del dia que sea.
*/
namespace txs::VersionName
{
/** when: palabras seguidas. Valen {dia}, {num}, {mes}; a|b, una u otra; inicio*, lo que empiece asi; !x delante, si antes no va x.
    name: lo que se pone. Valen {DIA} (SAB), {DIAS} (SABADOS), {NUM}, {MES} (ENE) y {HORA}. */
struct Rule { juce::String when, name; };

struct Rules
{
    std::vector<Rule> first;                            // delante, en el orden en que salen en la frase: «estreno» -> EST
    std::vector<Rule> date;                             // la fecha: solo la primera regla que se cumpla
    std::map<juce::String, juce::String> learned;       // frase sin sus datos -> nombre sin sus datos
};

Rules factory();
Rules load (const juce::File& profileFolder);           // versiones.json; lo que falte, de fabrica
juce::Result save (const juce::File& profileFolder, const Rules&);

/** Vacio si la frase no dice nada que se sepa abreviar. */
juce::String of (const juce::String& phrase, const Rules&);

/** Lo corregido a mano. false si no habia nada que aprender. */
bool learn (Rules&, const juce::String& phrase, const juce::String& corrected);

/** Para un nombre de archivo y de marcador: mayusculas, sin tildes ni signos que Windows no admita. */
juce::String tidy (const juce::String&);
} // namespace txs::VersionName
