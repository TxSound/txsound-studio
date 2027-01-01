#pragma once

#include "Basics.h"

/**
    Pista de textos (0.55): frases colocadas a TC que se ven sobre el video, como los rotulos de doblaje. Van en la sesion y se
    deshacen como lo demas. Cada una es de un tipo, y el tipo le da el color. Como se ven (tamano, sitio y aviso de entrada) es cosa
    del equipo, igual en todas las sesiones.
*/
namespace txs::Texts
{
struct Kind
{
    juce::String id, name;
    juce::Colour colour;
    bool operator== (const Kind& o) const   { return id == o.id; }
};

class Item
{
public:
    Item() = default;
    explicit Item (const juce::ValueTree& s) : state (s) {}

    bool isValid() const                    { return state.isValid() && state.getParent().isValid(); }
    bool operator== (const Item& o) const   { return state == o.state; }

    juce::String id() const, text() const, kind() const;
    double start() const, length() const;
    double end() const                      { return start() + length(); }

    juce::ValueTree state;
};

// Tipos. Una sesion sin ninguno usa los de la ultima en que se tocaron (o los dos de fabrica: Totales y Locucion)
juce::Array<Kind> kinds (const te::Edit&);
Kind kindOf (const te::Edit&, const juce::String& id);          // si ya no existe, el primero
Kind addKind (te::Edit&, const juce::String& name, juce::Colour);
void setKind (te::Edit&, const Kind&);                          // cambia nombre y color
bool removeKind (te::Edit&, const juce::String& id);            // sus textos pasan al primero que quede; el ultimo no se quita

juce::Array<Item> items (const te::Edit&);                      // por orden de entrada
juce::Array<Item> itemsAt (const te::Edit&, double t);
Item find (const te::Edit&, const juce::String& id);

/** Todas se pueden deshacer; el paso lo abre quien las llama. Empiezan y acaban en un cuadro de la sesion. */
Item add (te::Edit&, double start, double length, const juce::String& text, const juce::String& kind);
void remove (te::Edit&, Item);
void setText (te::Edit&, Item, const juce::String&);
void setKind (te::Edit&, Item, const juce::String& kind);
void setRange (te::Edit&, Item, double start, double length);
Item split (te::Edit&, Item, double t);                         // reparte las palabras segun el tiempo
bool joinNext (te::Edit&, Item);                                // con el siguiente del mismo tipo

// El guion cargado, con la sesion (sin deshacer)
juce::StringArray script (const te::Edit&);
void setScript (te::Edit&, const juce::StringArray& lines);

double readingTime (const juce::String&);                       // lo que se tarda en leerlo en voz alta, a ojo

bool isTrackShown (const te::Edit&);                            // sin decir nada, se ve si hay textos
void showTrack (te::Edit&, bool);

//==============================================================================
struct Style
{
    enum class Cue { none, count, streamer, both };             // cuenta atras; barra que cruza la imagen
    bool on = true, top = false, box = true, next = false;      // next: tambien el siguiente, atenuado
    int size = 1;                                               // 0 a 3
    Cue cue = Cue::streamer;
    double cueSeconds = 2.0;
    enum class Show { all, narration, totales } show = Show::all;       // que textos salen en la imagen

    static Style load (juce::PropertiesFile&);
    void save (juce::PropertiesFile&) const;
};

/** Lo que cambia la imagen en ese instante: si es igual que antes, no hace falta volver a dibujar. Vacio: no hay nada. */
juce::String lookAt (const te::Edit&, double t, const Style&);
void draw (juce::Graphics&, juce::Rectangle<float> picture, const te::Edit&, double t, const Style&);

/** La imagen con los textos encima, para enviarla. Sin imagen, sobre negro. */
juce::Image burn (const juce::Image&, const te::Edit&, double t, const Style&);
} // namespace txs::Texts
