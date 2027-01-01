#pragma once

#include "ClipRepair.h"
#include "Identify.h"
#include "Normalize.h"
#include "VoiceLevel.h"

/**
    Ordenes escritas (prototipo): «limpia los clics de las voces», «normaliza la música a -23». Se entienden por palabras y sinonimos, sin
    tildes y con alguna letra cambiada. Sin internet y sin modelos: si no esta claro, se ofrecen las mas parecidas y no se hace nada.

    Lo que cambia algo se prepara primero, se ensena, y solo se hace con el si. Un solo deshacer.
*/
namespace txs::Orders
{
enum class What { clicks, level, normalise, silences, find, fitMusic, versions, deliver, check };

enum class Who { unsaid, selected, voices, music, effects, totales, everything, track };

struct Order
{
    What what = What::check;
    Who who = Who::unsaid;
    juce::String track;                         // Who::track
    std::optional<float> value;                 // dB o LUFS
    std::optional<Normalize::Mode> unit;        // dicho: «LUFS», «de pico», «RMS»
    double seconds = 0.0;                       // ajustar una musica
    bool mouth = false;                         // clics de boca
    juce::String text;                          // lo que se busca
};

struct Example { What what; juce::String phrase, does; };
/** Las frases que entiende, por orden. La primera de cada clase es la que se ofrece. */
const std::vector<Example>& examples();

struct Reading
{
    std::optional<Order> order;                 // claro
    std::vector<Example> similar;               // si no: las dos o tres mas parecidas, para elegir
    juce::String missing;                       // clara, pero le falta un dato: que preguntar
};

/** tracks: los nombres de las pistas de la sesion, para poder decirlos. */
Reading read (const juce::String& phrase, const juce::StringArray& tracks = {});

/** Sin tildes, mayusculas ni signos. */
juce::StringArray wordsOf (const juce::String&);
/** Iguales, o con una falta corriente (una letra de mas, de menos, cambiada o dos al reves; dos en las largas). */
bool alike (const juce::String& written, const juce::String& known);

//==============================================================================
/** Los clips a los que se refiere. */
juce::Array<te::AudioClipBase*> clipsFor (te::Edit&, const Order&, const juce::Array<te::Clip*>& selected);

struct Place { juce::String name; te::EditItemID item; double time = 0.0; bool marker = false; };
/** Pistas y marcadores que se llaman asi, el mas parecido delante. */
std::vector<Place> find (te::Edit&, const juce::String& text);

/** Lo que se va a hacer. Nada cambia hasta apply(). */
class Proposal
{
public:
    Proposal (te::Edit&, Order, const juce::Array<te::AudioClipBase*>&, const juce::File& audioFolder);
    ~Proposal();

    /** Escucha por detras. ready() desde el hilo principal. */
    void start();
    bool ready() const                          { return state->done; }
    float progress() const                      { return state->progress; }

    juce::String title, touches, settings, why, byHand;     // con ready(): que toca, con que ajustes, por que y como se hace a mano
    juce::String problem;                                   // no hay nada que hacer, y por que
    void explain();                                         // los rellena; una vez, con ready()

    /** Lo que tarda va por detras; el cambio, de una vez y en un solo paso de deshacer. then: lo que ha hecho, o el error. */
    void apply (std::function<void (bool ok, juce::String said)> then);
    void cancel()                               { state->stop = true; }
    bool isApplying() const                     { return applying; }

private:
    struct Item { te::Clip::Ptr clip; juce::File file; double a = 0.0, b = 0.0, start = 0.0, length = 0.0; float gain = 0.0f; juce::String track; };
    struct State
    {
        std::atomic<bool> stop { false }, done { false };
        std::atomic<float> progress { 0.0f };
        std::vector<std::optional<std::vector<ClipRepair::Mark>>> marks;    // por archivo
        std::vector<std::optional<VoiceLevel::Audio>> audio;                // por clip
        std::vector<std::optional<Normalize::Measure>> measures;            // por clip
        std::vector<juce::File> repaired;                                   // por archivo
        juce::String error;
    };
    bool unchanged() const;                     // nadie ha tocado los clips desde que se escucharon

    te::Edit& edit;
    te::Engine& engine;
    const Order order;
    const juce::File folder;
    std::vector<Item> items;
    std::vector<juce::File> files;              // sin repetir
    std::map<juce::String, VoiceLevel::Result> levels;                      // por pista
    VoiceLevel::Settings levelling;
    ClickRepair::Settings repair;
    Normalize::Settings target;
    std::shared_ptr<State> state { std::make_shared<State>() };
    std::shared_ptr<bool> alive { std::make_shared<bool> (true) };
    bool applying = false;
    juce::ThreadPool pool { juce::ThreadPoolOptions().withNumberOfThreads (1) };
};

//==============================================================================
/** Lo que no se ha entendido, en un archivo de texto de este equipo. No se envia a ningun sitio. */
juce::File notUnderstoodFile();
void remember (const juce::String& phrase);
} // namespace txs::Orders
