#pragma once

#include "ClipGain.h"
#include "SpeechSegments.h"

/**
    «Nivelar voz»: iguala la sonoridad de las palabras y las frases con puntos en la linea de ganancia del clip, y lleva el
    conjunto a una sonoridad integrada. Encuentra tambien las respiraciones, para no subirlas, bajarlas o callarlas.

    El audio no se toca nunca: todo son tramos de la linea de ganancia, que despues se mueven o se borran a mano.
    Nada de esto depende del motor: se mide y se calcula en cualquier hilo.
*/
namespace txs::VoiceLevel
{
enum class Breaths { keep, lower, mute };

struct Settings
{
    float target = -23.0f;          // LUFS integrados
    float uniformity = 70.0f;       // 0 a 100 %: a la mitad iguala sobre todo frases; al maximo, tambien cada palabra
    float maxUp = 9.0f, maxDown = 9.0f;
    float threshold = -20.0f;       // dB respecto a la voz: lo que este por debajo no se sube
    float rampMs = 40.0f;
    Breaths breaths = Breaths::lower;
    float breathDb = 8.0f;          // cuanto se bajan
    bool protectPeaks = true;       // sin pasar de -1 dBFS, aunque no se llegue al objetivo
    bool automatic = false;         // uniformidad, topes, umbral y rampa los elige suggest() para cada voz
};

struct Breath
{
    double start = 0.0, end = 0.0;  // segundos del archivo
    bool on = true;                 // desmarcada: no se trata como respiracion
};

/** Lo medido en un trozo de archivo. */
struct Audio
{
    double start = 0.0, end = 0.0;                  // segundos del archivo
    std::vector<float> energy, peak;                // cada Speech::hopSeconds: energia con ponderacion K (suma de canales) y pico
    bool mono = false;                              // cuenta una vez o dos segun Normalize::monoAsInMix
    std::vector<Speech::Segment> words;             // sin las respiraciones
    std::vector<Breath> breaths;
};

/** Lee y mide [start, end) del archivo. Sin valor: no se puede leer, o se ha pedido parar. */
std::optional<Audio> analyse (const juce::File&, double start, double end, const std::function<bool()>& shouldStop = {});

std::optional<Audio> analyse (juce::AudioFormatReader&, double start, double end, const std::function<bool()>& shouldStop = {});

/** Un clip, o el trozo seleccionado de un clip. */
struct Item
{
    Audio audio;
    float clipGain = 0.0f;
    std::vector<ClipGain::Range> line;              // la que tiene ahora
    bool whole = true;                              // el clip entero: la normalizacion va a su ganancia; si no, a la linea
};

struct Result
{
    struct Clip { std::vector<ClipGain::Range> line; float clipGain = 0.0f; };
    std::vector<Clip> clips;                        // en el orden de entrada
    float before = -100.0f, after = -100.0f;        // LUFS integrados del conjunto
    float peak = -100.0f;                           // dBFS, despues
    bool limited = false;                           // no llega al objetivo por no pasar de -1 dBFS
    int words = 0, breaths = 0;
};

/** Sin valor: no hay voz que medir. */
std::optional<Result> compute (const std::vector<Item>&, const Settings&);

/** Modo automatico: mide cuanto varian las frases y las palabras y elige uniformidad, topes, umbral y rampa. El objetivo, las
    respiraciones y el pico se quedan como estan. Sin voz, devuelve lo mismo. */
Settings suggest (const std::vector<Item>&, Settings);

/** Preajustes de fabrica: el primero, el automatico. No cambian el objetivo. Los del usuario, en UserPresets, familia «nivelar». */
struct Preset { juce::String name, note; Settings settings; };
std::vector<Preset> presets();
bool sameTreatment (const Settings&, const Settings&);      // iguales, sin contar el objetivo (en automatico, sin lo que se mide)
juce::var toVar (const Settings&);
Settings fromVar (const juce::var&);

Settings load (juce::PropertiesFile&);
void save (juce::PropertiesFile&, const Settings&);
} // namespace txs::VoiceLevel
