#pragma once

#include "AppContext.h"

namespace txs
{

/**
    Ventana de edicion: regla, cabeceras de pista y linea de tiempo con los clips.

    Raton (herramienta "inteligente", como la Smart Tool de Pro Tools):
      - clic en zona vacia: coloca el cursor y selecciona la pista
      - arrastrar un clip: moverlo (tambien a otra pista del mismo formato)
      - bordes izquierdo/derecho del clip: recortar
      - esquinas superiores del clip: fundido de entrada/salida
      - clic derecho: menu del clip
    Rueda: desplazamiento vertical; Mayus+rueda: horizontal; Ctrl+rueda: zoom.
*/
class EditView : public juce::Component,
                 public juce::FileDragAndDropTarget,
                 private juce::Timer,
                 private juce::ScrollBar::Listener
{
public:
    explicit EditView (AppContext&);
    ~EditView() override;

    void editChanged();     // al abrir/cerrar sesion

    void resized() override;
    void paint (juce::Graphics&) override;
    void paintOverChildren (juce::Graphics&) override;
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;

    bool isInterestedInFileDrag (const juce::StringArray&) override;
    void filesDropped (const juce::StringArray&, int x, int y) override;

    //==============================================================================
    // Comandos
    void splitAtCursor();
    void deleteSelection();
    /** Abre el dialogo de normalizar (pico, RMS o LUFS, con objetivo) y lo aplica a los clips seleccionados. */
    void normaliseSelection();

    /** Desplazamiento de la vista al reproducir: pasar pagina, cursor estacionario (centrado) o ninguno. */
    enum class ScrollMode { page, continuous, none };
    ScrollMode getScrollMode() const            { return scrollMode; }
    void setScrollMode (ScrollMode);
    void cycleScrollMode();

    /** Muestra el cursor si esta fuera de la vista (tras un salto). */
    void revealCursor();
    void fadeToCursor (bool fadeIn);
    void zoom (double factor);
    void zoomToFit();
    void importAudio();
    void importFiles (const juce::StringArray&, te::AudioTrack* target, double time);
    void deleteSelectedTrack();

    /** Colocar los clips seleccionados en un TC (inicio o final), como el modo Spot de Pro Tools. */
    void spotSelection();
    /** Colocar cada clip seleccionado en su TC de origen (WAV con marca de tiempo BWF). */
    void spotSelectionToOrigin();

    /** Zona de ciclo exactamente del inicio del primer clip seleccionado al final del ultimo, y ciclo activado. */
    void loopToSelection();

    // Marcadores
    void addMarkerAtCursor();
    void showMarkerMenu (te::MarkerClip&);
    void renameMarker (te::MarkerClip&);
    void spotMarker (te::MarkerClip&);

    te::AudioTrack* getSelectedTrack() const;
    void selectTrack (te::AudioTrack*);
    juce::Array<te::AudioClipBase*> getSelectedClips() const;

    //==============================================================================
    // Coordenadas (compartidas por la regla y la linea de tiempo)
    float timeToX (double seconds) const        { return (float) ((seconds - viewStart) * pixelsPerSecond); }
    double xToTime (float x) const              { return viewStart + x / pixelsPerSecond; }

    static constexpr int headerWidth = 210, rulerHeight = 48, trackHeight = 86, scrollSize = 14;

    /** Lineas de la rejilla entre dos instantes, segun el formato de la sesion (compases, TC o min:seg). */
    struct GridLine { double time; bool major; juce::String label; };
    std::vector<GridLine> gridLines (te::Edit&, double tStart, double tEnd, float minMajorPx) const;

    /** En modo TC, un instante ajustado al cuadro mas cercano (los clips caen en cuadros enteros). */
    double snapToFrame (te::Edit&, double t) const;

private:
    class Ruler;
    class Lanes;
    class TrackHeader;

    void timerCallback() override;
    void scrollBarMoved (juce::ScrollBar*, double) override;
    void rebuildIfNeeded();
    void updateScrollBars();

    AppContext& ctx;
    std::unique_ptr<Ruler> ruler;
    std::unique_ptr<Lanes> lanes;
    juce::Component headerHolder;
    juce::OwnedArray<TrackHeader> headers;
    juce::ScrollBar hScroll { false }, vScroll { true };

    juce::Array<te::AudioTrack*> tracks;
    juce::String trackSignature;
    te::EditItemID selectedTrackID;

    double viewStart = 0.0, pixelsPerSecond = 40.0;
    int scrollY = 0, crossfadeTick = 0;
    ScrollMode scrollMode = ScrollMode::page;
    double lastCursor = -1.0, lastCursorStamp = 0.0;
    bool wasRecording = false;
    juce::String notice;            // aviso breve (modo de desplazamiento)
    juce::uint32 noticeUntil = 0;

    friend class Lanes;
    friend class Ruler;
    friend class TrackHeader;
};

} // namespace txs
