#pragma once

#include <tracktion_engine/tracktion_engine.h>

namespace te = tracktion;

/**
    Asistente guiado (S7): rutas paso a paso segun lo que se quiera hacer (spot, cuna, podcast, cancion, mezcla).
    Pregunta, elige los pasos que tocan y sabe cuales estan hechos mirando la sesion. Todo sin internet.

    Las rutas y sus textos estan en Resources/help/rutas.json y se editan sin tocar el codigo.
    La ventana que lo ensena es ui/GuidePanel.
*/
namespace txs::Guide
{
struct Option
{
    juce::String id, text, note, templateId;        // templateId: si cambia la de la ruta
    juce::var loudness;                             // [LUFS, dBTP, norma]; vacio: la de la ruta
};

struct Question
{
    juce::String id, text;
    std::vector<Option> options;
};

struct Step
{
    juce::String id, title, text, why;
    juce::String done;                              // lo que se mira para darlo por hecho; vacio: lo dice el alumno
    juce::String alreadyDone;                       // lo que se dice si ya lo estaba al llegar
    juce::String view;                              // «edicion» o «mezcla»; vacio: la que haya
    juce::String target;                            // que senalar: el id de su ayuda (HelpCatalog)
    juce::String track;                             // en que pista
    juce::String command;                           // orden de menu (el nombre en Cmd)
    juce::var when;                                 // respuestas con las que toca
};

struct Route
{
    juce::String id, name, summary, templateId, voice, music;
    juce::var loudness;
    std::vector<Question> questions;
    std::vector<Step> steps;
};

const std::vector<Route>& routes();
const Route* find (const juce::String& id);

/** Por donde va el alumno. Se guarda en la sesion: al volver a abrirla, sigue donde estaba. */
struct Progress
{
    juce::String route;
    juce::StringPairArray answers;
    int step = 0;

    bool isValid() const                            { return find (route) != nullptr; }
    bool isAnswered() const;                        // todas las preguntas contestadas
    const Question* nextQuestion() const;           // la primera sin contestar

    /** Los pasos que tocan con esas respuestas, con sus textos ya completos. */
    std::vector<Step> steps() const;
    juce::String templateId() const;
    juce::var loudness() const;                     // [LUFS, dBTP, norma]
};

void save (te::Edit&, const Progress&);             // sin paso de deshacer
Progress load (te::Edit&);
void forget (te::Edit&);

/** Lo que habia al llegar a un paso, para saber si se ha grabado algo nuevo. */
struct Snapshot { int clips = 0; juce::String lastExport; };
Snapshot look (te::Edit*);

/** Si ese paso esta hecho. nullopt: no se puede saber mirando la sesion. */
std::optional<bool> isDone (te::Edit*, const Step&, const Snapshot& before);

/** Lo avisa la exportacion al terminar bien un archivo. */
void exported (te::Edit&);

/** Pista con ese nombre (nullptr si se ha cambiado o no esta). */
te::AudioTrack* track (te::Edit&, const juce::String& name);
} // namespace txs::Guide
