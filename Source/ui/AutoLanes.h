#pragma once

#include "AppContext.h"
#include "engine/Automation.h"

namespace txs
{

class EditView;

namespace AutoUi
{
    juce::Colour colourOf (Automation::Mode);
    juce::Colour colourOf (const Automation::Item&);        // cada tipo de curva, su color

    /** Los modos de una pista (nullptr = master), con su explicacion. */
    void addModes (juce::PopupMenu&, te::Edit&, te::AudioTrack*);

    /** Elegir que se ve en un carril: volumen, panorama, mute, envios y parametros de los plugins. */
    juce::PopupMenu chooser (te::AudioTrack&, const juce::String& current, std::function<void (juce::String key)>);
}

/** Boton del modo de automatizacion de una pista o del master, igual en Edicion y en Mezcla. Verde: lectura;
    amarillo: toque o enganche; rojo: escritura. Clic: cambiar de modo. */
class AutoModeButton : public juce::Button
{
public:
    AutoModeButton (std::function<te::Edit*()> edit, te::AudioTrack*);

    void update();
    void clicked() override;
    void paintButton (juce::Graphics&, bool over, bool down) override;

private:
    std::function<te::Edit*()> getEdit;
    te::AudioTrack::Ptr track;
    Automation::Mode shown = Automation::Mode::read;
    bool writing = false, any = false;
};

/** Cabecera de un carril de automatizacion: que curva se ve, su valor ahora y botones para anadir y cerrar. */
class AutoLaneHeader : public juce::Component
{
public:
    AutoLaneHeader (te::AudioTrack&, int index);

    void resized() override;
    void paint (juce::Graphics&) override;
    void update();

private:
    te::AudioTrack::Ptr track;
    int index;
    Automation::Item item;
    juce::String key;
    juce::TextButton name, add { "+" }, close { "x" };
    juce::Label value;
};

/** Dibuja y edita los carriles de automatizacion de la linea de tiempo:
      - clic en vacio: punto nuevo (y se puede arrastrar);  clic en la linea: punto en la linea
      - arrastrar un punto o una linea;  Alt + clic o doble clic en un punto: quitarlo
      - Alt + arrastrar: marcar un tramo; luego arrastrarlo arriba o abajo, o Supr
      - mute: arrastrar marca un tramo callado (o lo quita); los bordes se arrastran */
class AutoLaneEditor
{
public:
    explicit AutoLaneEditor (EditView& v) : view (v) {}

    void paint (juce::Graphics&, int width, int height);

    // Devuelven true si el raton es suyo
    bool mouseMove (const juce::MouseEvent&, juce::MouseCursor&);
    bool mouseDown (const juce::MouseEvent&);
    bool mouseDrag (const juce::MouseEvent&);
    bool mouseUp (const juce::MouseEvent&);
    bool mouseDoubleClick (const juce::MouseEvent&);

    /** Supr: borra los puntos del tramo marcado. false si no hay tramo. */
    bool deleteRange();
    void clear();                       // olvida lo que tenga de la sesion

private:
    enum class Drag { none, point, line, mark, range, muteEdge, mutePaint };

    struct Hit
    {
        int lane = -1;
        int point = -1;                 // punto bajo el raton
        int edge = -1;                  // mute: primer punto del salto
        bool onLine = false;
    };

    Hit hit (juce::Point<float>) const;
    juce::Rectangle<float> area (int lane) const;
    te::AutomatableParameter* param (int lane) const;
    float yOf (int lane, float value) const;
    float valueAt (int lane, float y, bool magnet) const;
    float lineAt (int lane, double t) const;        // valor de la curva, o el del control si no hay curva
    double timeAt (const juce::MouseEvent&) const;
    bool inRange (int lane, float x) const;
    void begin();                                    // paso de deshacer
    void changed (int lane);
    void showMenu (int lane, int point);
    void askValue (te::AutomatableParameter::Ptr, Automation::Item, double time);

    EditView& view;
    Drag drag = Drag::none;
    int lane = -1, index = -1;
    bool moved = false;
    double from = 0.0, to = 0.0;
    float startValue = 0.0f, otherValue = 0.0f, startY = 0.0f;
    std::vector<float> values;                       // al mover un tramo: los valores de partida
    Hit over;

    struct Range { juce::String key; double start = 0.0, end = 0.0; } marked;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (AutoLaneEditor)
};

} // namespace txs
