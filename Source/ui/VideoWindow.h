#pragma once

#include "AppContext.h"
#include "engine/Video.h"

namespace txs
{

/** La imagen del video, sobre negro y sin deformar, con el TC sobreimpreso si se pide. Se actualiza con el refresco del
    monitor donde esta. */
class VideoView : public juce::Component
{
public:
    VideoView (AppContext&, Video::Player&);

    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;

    bool isTimecodeShown() const                { return showTc; }
    void setTimecodeShown (bool);

    /** Cuadro del video que toca ahora (puede quedar fuera del video). */
    std::int64_t currentIndex() const;

    /** Lo que se esta viendo, cada vez que cambia: imagen limpia (sin el TC) y su timecode. Es la salida pensada para que
        TxSound Connect envie esta misma imagen. En el hilo de la interfaz. */
    std::function<void (const juce::Image&, const juce::String& timecode)> onFrame;

    std::function<void()> onDoubleClick;
    std::function<void (juce::PopupMenu&)> onMenu;

    void update();                              // lo llama el refresco del monitor
    std::function<void()> onRefresh;            // antes de cada refresco: comprobar si la sesion ha cambiado de video
    void setMessage (const juce::String&);      // en lugar de la imagen: no se encuentra, no se puede abrir...

private:
    AppContext& ctx;
    Video::Player& player;
    Video::Player::Frame shown;
    juce::String timecode, message;
    bool showTc = false, wasInside = false;
    juce::VBlankAttachment vblank { this, [this] { update(); } };
};

/** Ventana de video: en cualquier monitor, normal o a pantalla completa. Recuerda (en el equipo) sitio, tamano, si estaba a
    pantalla completa y en que monitor. El titulo no cambia: Connect la encuentra por el. */
class VideoWindow : public juce::DocumentWindow
{
public:
    VideoWindow (AppContext&, Video::Player&);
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
