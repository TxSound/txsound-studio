#pragma once

#include "ScriptPlan.h"
#include "SilenceCut.h"
#include "Versions.h"

/**
    Repartir una locucion grabada (0.72): un archivo largo con todas las frases y los cierres. Se separa por los silencios, cada
    trozo se empareja con el guion y se propone donde va: las frases de la pieza, en la locucion, sobre la de referencia; los
    cierres de las demas versiones, en su pista. Es solo una propuesta: no se pone nada hasta que se acepta.
*/
namespace txs::VoiceSplit
{
/** Un trozo que suena, en segundos del archivo, con lo que dice. */
struct Part { double start = 0.0, end = 0.0; juce::String heard; };

/** La primera pieza de una duracion, con los tramos en los que habla su locucion de referencia (segundos de la sesion). */
struct Place { int seconds = 0; double start = 0.0, end = 0.0; std::vector<Speech::Segment> reference; };

enum class To { piece, versions, nowhere };

struct Row
{
    std::vector<int> parts;                 // los trozos, seguidos en el archivo: guardan su distancia
    juce::String heard, line;               // lo que se oye y la linea del guion
    To to = To::nowhere;
    int seconds = 0, version = 0;           // pieza a la que va; version del cierre
    double at = 0.0;                        // donde empieza en la sesion
    bool sure = false;
    juce::String why;
};

struct Proposal { std::vector<Part> parts; std::vector<Row> rows; };

/** Entre dos cierres puede no haber casi pausa: el corte lo decide lo que dice el guion, y el silencio mas cercano lo afina.
    sounding y words, en segundos del archivo. places: de mayor a menor duracion. Los cierres van solo a la primera. */
Proposal propose (const std::vector<Speech::Segment>& sounding, const std::vector<ScriptText::Word>& words, const ScriptPlan::Plan&, const std::vector<Place>& places);

/** Los tramos en los que suena una pista entre dos instantes, por el nivel de sus clips. Lee los archivos: por detras. */
struct Source { juce::File file; double offset = 0.0, length = 0.0, at = 0.0; };
std::vector<Source> sourcesIn (te::AudioTrack&, double from, double to);
std::vector<Speech::Segment> speaking (const std::vector<Source>&, double pause, const std::function<bool()>& shouldStop = {});

/** Pone los trozos en sus pistas y deja el original en Mute. El paso de deshacer lo abre quien llama. */
struct Applied { int placed = 0; juce::StringArray problems; };
Applied apply (te::Edit&, te::AudioClipBase& original, const std::vector<Part>&, const std::vector<Row>&, te::AudioTrack& narration, te::AudioTrack& versions);
} // namespace txs::VoiceSplit
