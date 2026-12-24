#pragma once

#include "AppContext.h"
#include "engine/Video.h"
#include "engine/Texts.h"

namespace txs
{

/** El TC sobreimpreso en la imagen: como se quiere, igual para todas las sesiones del equipo. */
namespace VideoTc
{
    enum class Kind { session, clip, file };        // el de la sesion; desde cero en cada clip; el de origen del archivo

    struct Style { bool on = false, top = false; Kind kind = Kind::session; int size = 1; };    // size: 0 a 2

    Style load (juce::PropertiesFile&);
    void save (juce::PropertiesFile&, const Style&);

    juce::String text (const te::Edit&, double time, const Video::Clip&, Kind);
    void addToMenu (juce::PopupMenu&, juce::PropertiesFile&, std::function<void()> onChange);
}

/** La imagen del video, sobre negro y sin deformar, con el TC sobreimpreso si se pide. Se actualiza con el refresco del
    monitor donde esta. */
class VideoView : public juce::Component
{
public:
    VideoView (AppContext&, Video::Deck&);

    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;

    bool isTimecodeShown() const                { return tcStyle.on; }
    void setTimecodeShown (bool);
    void reloadTimecodeStyle();                 // se ha cambiado desde otro sitio (la pista de video)

    /** El clip que se esta viendo; no valido: ninguno. */
    const Video::Clip& currentClip() const      { return clip; }

    void reloadTextStyle();                     // como se ven los textos se ha cambiado

    /** Lo que se esta viendo, cada vez que cambia: con los textos, sin el TC, y su timecode. Es la salida pensada para que
        TxSound Connect envie esta misma imagen. En el hilo de la interfaz. */
    std::function<void (const juce::Image&, const juce::String& timecode)> onFrame;

    std::function<void()> onDoubleClick;
    std::function<void (juce::PopupMenu&)> onMenu;

    void update();                              // lo llama el refresco del monitor

private:
    AppContext& ctx;
    juce::PropertiesFile& props;
    Video::Deck& deck;
    Video::Clip clip;
    juce::String shownClip;                     // de que clip es la imagen
    Video::Player::Frame shown;
    juce::String burned, message, shownTexts;
    Texts::Style textStyle;
    double textsAt = 0.0;
    VideoTc::Style tcStyle;
    bool wasInside = false, empty = true;
    juce::VBlankAttachment vblank { this, [this] { update(); } };
};

/** Ventana de video: en cualquier monitor, normal o a pantalla completa. Recuerda (en el equipo) sitio, tamano, si estaba a
    pantalla completa y en que monitor. El titulo no cambia: Connect la encuentra por el. */
class VideoWindow : public juce::DocumentWindow
{
public:
    VideoWindow (AppContext&, Video::Deck&);
    ~VideoWindow() override;

    VideoView& getView()                        { return view; }

    bool isFullOnDisplay() const                { return full; }
    void setFullOnDisplay (int displayIndex);   // -1: el monitor donde esta la ventana
    void exitFull();

    std::function<void()> onClose;
    std::function<void (juce::PopupMenu&)> onMenu;     // ordenes de la sesion: colocar, quitar...

    void closeButtonPressed() override          { if (onClose) onClose(); }
    bool keyPressed (const juce::KeyPress&) override;
    void moved() override                       { DocumentWindow::moved();   saveState(); }
    void resized() override                     { DocumentWindow::resized(); saveState(); }

    static juce::String displayName (int index);

private:
    void saveState();
    void setChrome (bool);
    static int displayFor (juce::Point<int> physicalTopLeft);

    AppContext& ctx;
    juce::PropertiesFile& props;
    VideoView view;
    juce::Rectangle<int> normalBounds;
    bool full = false, restoring = true;
};

} // namespace txs
