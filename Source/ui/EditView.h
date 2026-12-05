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
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;

    bool isInterestedInFileDrag (const juce::StringArray&) override;
    void filesDropped (const juce::StringArray&, int x, int y) override;

    //==============================================================================
    // Comandos
    void splitAtCursor();
    void deleteSelection();
    void normaliseSelection();
    void fadeToCursor (bool fadeIn);
    void zoom (double factor);
    void zoomToFit();
    void importAudio();
    void importFiles (const juce::StringArray&, te::AudioTrack* target, double time);
    void deleteSelectedTrack();

    te::AudioTrack* getSelectedTrack() const;
    void selectTrack (te::AudioTrack*);
    juce::Array<te::AudioClipBase*> getSelectedClips() const;

    //==============================================================================
    // Coordenadas (compartidas por la regla y la linea de tiempo)
    float timeToX (double seconds) const        { return (float) ((seconds - viewStart) * pixelsPerSecond); }
    double xToTime (float x) const              { return viewStart + x / pixelsPerSecond; }

    static constexpr int headerWidth = 210, rulerHeight = 30, trackHeight = 86, scrollSize = 14;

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

    friend class Lanes;
    friend class Ruler;
    friend class TrackHeader;
};

} // namespace txs
