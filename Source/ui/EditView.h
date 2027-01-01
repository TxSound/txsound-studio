#pragma once

#include "AppContext.h"
#include "engine/Repeats.h"
#include "engine/ClipRepair.h"
#include "EditToolbar.h"
#include "AutoLanes.h"
#include "InfoBar.h"
#include "VideoLane.h"
#include "TextLane.h"
#include "engine/ClipFormat.h"
#include "MarkerHeader.h"
#include "engine/MediaIndex.h"
#include "engine/TrackGroups.h"
#include "engine/Recorder.h"

namespace txs
{

/**
    Ventana de edicion: regla, cabeceras de pista y linea de tiempo con los clips.

    Raton (herramienta "inteligente", como la Smart Tool de Pro Tools):
      - clic en zona vacia: coloca el cursor y selecciona la pista;  arrastrando, selecciona un tramo de tiempo en las
        pistas por las que pasa (sobre un clip, con Alt)
      - arrastrar un clip: moverlo (tambien a otra pista; si es de otro formato, se
        convierte, y dos mono solapados sobre una estereo se unen como L y R)
      - bordes izquierdo/derecho del clip: recortar
      - esquinas superiores del clip: fundido de entrada/salida
      - clic derecho: menu del clip
      - con la linea de ganancia: la barra del nombre mueve el clip y el cuerpo sube o baja la silaba o la palabra
        senalada (Mayus: el otro nivel; Alt + arrastrar: marcar un tramo a mano; doble clic: volver a 0 dB)
      - arrastrar una cabecera: reordenar pistas o meterlas en una carpeta
      - Ctrl + clic en una cabecera: anadirla o quitarla de la seleccion;  Mayus + clic: todas hasta esa. Con varias
        elegidas, moverlas, su altura, su color, R, S, M y borrar van a todas (Alt + clic en un boton: solo esa)
    Rueda: desplazamiento vertical; Mayus+rueda: horizontal; Ctrl+rueda: zoom; Ctrl+Alt+rueda: alto de la onda.
*/
class EditView : public juce::Component,
                 public juce::FileDragAndDropTarget,
                 public juce::DragAndDropTarget,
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

    /** Un trozo del navegador de medios: copia el archivo a la sesion y pone el clip con su recorte y sus fundidos. Sin tiempo,
        en el cursor; sin pista, en una nueva. Devuelve por que no se puede, o nada. */
    juce::String placeMedia (const MediaPiece&, te::AudioTrack*, std::optional<double> time);

    // Un plugin o un trozo de audio que llegan de sus navegadores: a la pista en la que se sueltan
    bool isInterestedInDragSource (const SourceDetails&) override;
    void itemDragMove (const SourceDetails&) override;
    void itemDragExit (const SourceDetails&) override;
    void itemDropped (const SourceDetails&) override;

    //==============================================================================
    // Comandos
    void splitAtCursor();
    void deleteSelection();

    /** Copiar, cortar y pegar los clips elegidos (tambien los de video) o el tramo. Pegar: en el cursor, que pasa al final de lo
        pegado. false y aviso si no hay nada elegido. */
    bool copySelection();
    void cutSelection();
    void paste();

    /** Copias de lo elegido, una detras de otra, en sus mismas pistas. Con un tramo, cada copia ocupa el tramo entero. Queda elegida
        la ultima. No usa el portapapeles. */
    void duplicateSelection (int times, Repeats::Spacing = {});
    void askDuplicate();                        // pregunta cuantas

    /** Quita lo que hay del inicio del clip al cursor (start) o del cursor al final. Los elegidos o el de debajo del cursor. */
    void trimToCursor (bool start);

    /** Lleva el cursor al final (o al inicio) de lo elegido; sin nada elegido, del clip de debajo del cursor. */
    void goToClip (bool end);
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
    /** En la pista elegida (convertido si es de otro formato) o en pistas nuevas. */
    void importAudio (bool toNewTracks = false);
    void importFrom (const juce::StringArray&, bool toNewTracks);      // en el cursor; varios archivos en una pista: pregunta
    std::function<void (const juce::File&, std::optional<double> time)> onVideoDropped;    // time: soltado en la pista de video
    VideoLane& getVideoLane()                   { return *video; }
    TextLane& getTextLane()                     { return *texts; }
    std::function<void (const juce::File&)> onAafDropped;
    /** dropped: soltados sobre una pista; el primero va a esa y los demas a pistas nuevas. onTrack: todos en esa, uno detras de
        otro. En cualquier caso, convertidos si la pista es de otro formato. */
    enum class Import { dropped, onTrack, newTracks };
    void importFiles (const juce::StringArray&, te::AudioTrack* target, double time, Import);

    /** Varios archivos a la vez: en la elegida, cada uno en una nueva o cada uno en la suya, por el nombre. */
    void askWhere (const juce::StringArray&, te::AudioTrack* target, double time, bool dropped);
    void importByName (const juce::StringArray&, double time);

    // Ver y ocultar pistas (suenan igual)
    void showTrackList();
    void toggleInputMonitor();                  // las elegidas: escuchar siempre la entrada, o Auto
    bool isMonitoringInput() const;
    void hideSelectedTracks();
    void showOnlySelectedTracks();              // las elegidas y las carpetas en las que estan
    void showAllTracks();
    void setTrackHidden (te::AudioTrack&, bool);
    void visibilityChanged();
    void scrollToTrack (te::AudioTrack&);
    void revealTrack (te::AudioTrack&, bool add);       // la muestra si esta oculta o en una carpeta plegada, la elige y va a ella
    void removePlugins();                       // todos los inserts de las pistas elegidas
    void deleteSelectedTrack();                 // pregunta antes si alguna tiene clips

    /** Mover los clips seleccionados, en bloque (S2c). */
    enum class Place { cursor, start, end, endAtCursor };       // endAtCursor: su final, en el cursor
    void moveClipsTo (Place);
    void moveClipsTo (double time);
    void nudgeClips (int steps);
    void rebuildIfNeeded();

    /** Lleva el cursor al siguiente (o anterior) inicio o final de clip de la pista elegida. */
    void jumpToEdge (bool forward);

    bool isGainLineOn() const                   { return gainTool.on; }
    void toggleGainLine();
    void detectSilence();
    void syncTakes();
    void fitMusic();
    void splitVoice();
    void copyPiece (te::MarkerClip* = nullptr);         // sin marcador: el de ciclo en el que esta el cursor
    void pastePiece();                                  // en el cursor
    void duplicatePiece (te::MarkerClip* = nullptr);    // en el primer sitio libre que haya detras

    /** Colocar los clips seleccionados en un TC (inicio o final), como el modo Spot de Pro Tools. */
    void spotSelection();
    /** Colocar cada clip seleccionado en su TC de origen (WAV con marca de tiempo BWF). */
    void spotSelectionToOrigin();

    /** Zona de ciclo exactamente del inicio del primer clip seleccionado al final del ultimo, y ciclo activado. */
    void loopToSelection();

    // Marcadores
    void addMarkerAtCursor();
    void showMarkerMenu (te::MarkerClip&);
    void editMarker (te::MarkerClip&);
    void addCycleMarker();              // del tramo o los clips seleccionados; si no, de la zona de ciclo

    te::AudioTrack* getSelectedTrack() const;
    void selectTrack (te::AudioTrack*);

    /** Las elegidas, en el orden de pantalla. La principal (getSelectedTrack) es la ultima en la que se hizo clic. */
    juce::Array<te::AudioTrack*> getSelectedTracks() const;
    bool isTrackSelected (const te::AudioTrack& t) const    { return selectedTracks.contains (t.itemID); }
    void toggleTrackSelection (te::AudioTrack&);
    void selectTracksTo (te::AudioTrack&);          // desde la principal hasta esa
    void selectAllTracks();
    void selectAllClips();              // los de toda la sesion
    void stepTrack (int by);            // la de arriba o la de abajo, con la vista detras

    /** Lo que afecta a un boton de la cabecera: las elegidas a mano y las enlazadas con ellas para eso. Con Alt, solo esa. */
    juce::Array<te::AudioTrack*> peersFor (te::AudioTrack&, TrackGroups::Link) const;

    /** Grupos enlazados: suma a los clips elegidos los que estan en el mismo sitio en las pistas de su grupo. */
    void addLinkedClips();
    ClipOps::Clips linkedWith (te::Clip&) const;

    /** «El solo sigue al clip» (0.67). Del equipo; apagado de entrada. */
    bool isSoloFollowing() const                { return soloFollows; }
    void setSoloFollowing (bool);
    void toggleGroups();

    /** A que pistas afecta lo que se hace en una: a todas las elegidas si es una de ellas; si no, solo a esa. */
    juce::Array<te::AudioTrack*> tracksFor (te::AudioTrack&) const;
    juce::Array<te::AudioClipBase*> getSelectedClips() const;

    //==============================================================================
    // Tramo de tiempo seleccionado (arrastrando en vacio o escribiendo su TC). Con un tramo, borrar, mover, dividir,
    // la polaridad y la ganancia actuan sobre lo que hay dentro
    struct Bounds { double start = 0.0, end = 0.0; };

    bool hasTimeSelection() const               { return range.end > range.start + 1.0e-6; }

    /** El tramo, tambien (o solo) en la pista de video. y: hasta donde se arrastra, en coordenadas de la linea de tiempo; por debajo
        de 0 no entra ninguna pista de audio. */
    void selectOverVideo (double from, double to, int y);
    bool isVideoInRange() const                 { return rangeVideo && hasTimeSelection(); }
    juce::Array<Video::Clip> videoInSelection() const;

    /** El ultimo clic ha sido en la pista de video: sin nada elegido, los comandos actuan sobre su clip de debajo del cursor. */
    void setVideoActive (bool b)                { videoActive = b; }

    /** En las pistas de lo que ya este seleccionado; si no hay nada, en la pista elegida. */
    void setTimeSelection (double start, double end);
    void clearTimeSelection()                   { range = {}; rangeTracks.clear(); rangeVideo = false; }

    /** Lo elegido, para el pre-roll y el post-roll (0.71.1): un marcador de ciclo pulsado, el tramo o los clips. */
    std::optional<Recorder::Span> chosenSpan();
    void pickCycle (te::MarkerClip*);
    bool isCyclePicked (const te::MarkerClip& m) const      { return pickedCycle == m.itemID; }

    /** Limites del tramo; si no hay, los de los clips seleccionados; si tampoco, el cursor. */
    Bounds selectionBounds() const;
    juce::Array<te::AudioClipBase*> clipsInSelection() const;
    ClipOps::Clips allInSelection() const;                      // lo mismo, contando los MIDI
    juce::Array<te::AudioTrack*> tracksInRange() const;

    void editSelectionTc()                      { info.editStart(); }
    void invertPolarity();
    void muteSelection();                       // clips o tramo seleccionados: callados, o vuelven a sonar si ya lo estaban todos
    void repairClicks (ClipRepair::Kind);       // clips o tramo seleccionados
    void unrepair();                            // vuelven al archivo de antes de reparar
    void levelVoice();                          // clips o tramo seleccionados
    void offlineProcess();                      // F7. Con un tramo, separa ese trozo
    void setMonoChannel (ClipFormat::Mono);     // de los clips estereo seleccionados que esten en pistas mono
    void setSelectionGain (float db);

    //==============================================================================
    // Coordenadas (compartidas por la regla y la linea de tiempo)
    float timeToX (double seconds) const        { return (float) ((seconds - viewStart) * pixelsPerSecond); }
    double xToTime (float x) const              { return viewStart + x / pixelsPerSecond; }

    /** Desde cada mouseDrag: si el raton llega al borde de la linea de tiempo, o sale de ella, la vista sigue en esa direccion,
        mas deprisa cuanto mas lejos, tambien con el raton quieto. at y from (donde se pulso), en coordenadas de la linea de
        tiempo. true si se ha movido. */
    bool scrollForDrag (juce::Point<int> at, juce::Point<int> from, bool sideways, bool upDown);
    juce::Point<int> toLanes (const juce::Component& from, juce::Point<int>) const;
    int lanesHeight() const;

    /** Ancho de las cabeceras de pista: arrastrando su borde (0.67). Del equipo, no de la sesion. */
    static inline int headerWidth = 228;
    static constexpr int minHeaderWidth = 210, usualHeaderWidth = 228, maxHeaderWidth = 520;
    void setHeaderWidth (int);
    void fitHeaderWidth();                      // al nombre mas largo

    static constexpr int infoHeight = 28, toolbarHeight = 30, rulerHeight = 70, defaultTrackHeight = 86, minTrackHeight = 54, maxTrackHeight = 360, takeHeight = 38, autoHeight = 58, scrollSize = 14;

    /** Altura de la pista (sin sus carriles); se guarda con la sesion. */
    static int trackH (const te::AudioTrack&);
    static void setTrackH (te::AudioTrack&, int);
    void setAllTrackHeights (int);
    /** Aumento vertical de la onda en todos los clips. Solo se ve: el nivel no cambia. Se guarda con la sesion. */
    static constexpr float waveZooms[] { 0.5f, 1.0f, 1.5f, 2.0f, 3.0f, 4.0f, 6.0f, 8.0f, 12.0f, 16.0f, 24.0f, 32.0f };
    static bool isWaveRectified (const te::Edit&);          // las dos mitades hacia arriba, como en Pro Tools (0.73)
    void toggleWaveRectified();
    static float waveZoom (const te::Edit&);
    static void setWaveZoom (te::Edit&, float);
    static juce::String waveZoomText (float);
    void stepWaveZoom (int);                    // 1 mas, -1 menos, 0 a su tamano

    void stepTrackHeights (bool taller);        // todas, al tamano siguiente

    // Filas de pista: la altura crece con los carriles de tomas (coordenadas del contenido, sin desplazamiento)
    int rowTop (int i) const                    { return juce::isPositiveAndBelow (i, rowTops.size()) ? rowTops[i] : 0; }
    int rowHeight (int i) const                 { return rowTop (i + 1) - rowTop (i); }
    int rowAt (int contentY) const;             // -1 si no hay pista
    int contentHeight() const                   { return rowTops.isEmpty() ? 0 : rowTops.getLast(); }

    // Carriles de automatizacion a la vista (debajo de los de tomas de su pista)
    struct AutoLane
    {
        Automation::Item item;              // param nullptr: ya no existe (un plugin quitado)
        juce::String key;
        te::AudioTrack::Ptr track;
        int top = 0;                        // coordenadas del contenido, sin desplazamiento
    };

    const std::vector<AutoLane>& getAutoLanes() const       { return autoLanes; }
    int getScrollY() const                                  { return scrollY; }

    static bool areTakesShown (const te::AudioTrack&);
    static void showTakes (te::AudioTrack&, bool);

    /** Lineas de la rejilla entre dos instantes, segun el formato de la sesion (compases, TC o min:seg). */
    struct GridLine { double time; bool major; juce::String label; };
    std::vector<GridLine> gridLines (te::Edit&, double tStart, double tEnd, float minMajorPx) const;

    /** Ajuste a la rejilla de la sesion (si esta activa y no se pulsa Ctrl). */
    double snap (te::Edit&, double t, const juce::ModifierKeys& = {}) const;

private:
    class Ruler;
    class HeaderGrip;
    class Lanes;
    class TrackHeader;

    void timerCallback() override;
    void scrollBarMoved (juce::ScrollBar*, double) override;
    void updateAutoLanes();
    int takesHeight (int row) const             { return juce::isPositiveAndBelow (row, rowTakes.size()) ? rowTakes[row] * takeHeight : 0; }
    void updateScrollBars();
    /** Que hay elegido ahora y donde estaba el cursor al elegirlo. */
    void watchChoice();
    te::EditItemID pickedCycle;
    juce::String choiceNow;
    double pickedAt = 0.0;

public:
    void showNotice (const juce::String&);
    void moveBlockTo (te::Edit&, const ClipOps::Clips&, double time);       // con los clips de video elegidos; time: el inicio del conjunto
    void zoomTo (double pxPerSecond, double anchorTime, float x);     // anchorTime queda en x

    // Arrastrar una cabecera de pista
    struct Drop { int row = -1; bool into = false, below = false; double start = -1.0, length = 0.0; };     // start: donde caera el clip
    Drop dropAt (int contentY, te::AudioTrack& dragged) const;
    void dropTrack (te::AudioTrack&, Drop);
    bool dropOne (te::AudioTrack&, Drop);

    AppContext& ctx;
    GainTool gainTool;
    EditToolbar toolbar { ctx, gainTool };
    Bounds range;
    juce::Array<te::EditItemID> rangeTracks;
    bool rangeVideo = false, videoActive = false;
    double lastDragScroll = 0.0;
    juce::Array<Video::Clip> videosAtCursor() const;            // los elegidos o, si se esta en la pista de video, el que se ve ahi
    ClipOps::Clips clipsToEdit();               // los del tramo (separandolos) o los seleccionados
    ClipOps::Clips clipsAtCursor() const;       // los elegidos o, sin ninguno, los de la pista elegida bajo el cursor
    void removeSelection (const juce::String& step);
    void removeTracks (const juce::Array<te::AudioTrack::Ptr>&);
    InfoBar info { ctx, *this };
    std::unique_ptr<Ruler> ruler;
    std::unique_ptr<MarkerHeader> markerHeader;
    std::unique_ptr<Lanes> lanes;
    std::unique_ptr<VideoLane> video;
    std::unique_ptr<TextLane> texts;
    juce::Component headerHolder;
    juce::OwnedArray<TrackHeader> headers;
    juce::ScrollBar hScroll { false }, vScroll { true };

    juce::Array<te::AudioTrack*> tracks;        // las visibles (las carpetas plegadas ocultan las suyas)
    juce::Array<int> rowTakes;                  // carriles de tomas de cada pista
    std::vector<AutoLane> autoLanes;
    juce::Array<int> rowTops;                   // una mas que pistas: la ultima es el alto total
    Drop drop;
    juce::String trackSignature;
    te::EditItemID selectedTrackID;             // la principal
    juce::Array<te::EditItemID> selectedTracks; // todas, tambien la principal
    juce::Array<te::EditItemID> carriedTracks;  // de ellas, las que ha elegido su grupo y no un clic
    void carryLinked (te::AudioTrack&);
    void addLinkedRange();                      // al tramo elegido, las pistas enlazadas
    juce::Array<te::AudioTrack*> withLinked (juce::Array<te::AudioTrack*>, TrackGroups::Link) const;
    juce::Array<juce::File> takeIn (const juce::StringArray&, juce::StringArray&);          // copia en la carpeta de la sesion; los que se pueden abrir
    std::unique_ptr<HeaderGrip> headerGrip;
    bool soloFollows = false;

    double viewStart = 0.0, pixelsPerSecond = 40.0;
    float waveWheel = 0.0f, gainWheel = 0.0f;
    juce::uint32 gainWheelTime = 0;                     // girar seguido es un solo deshacer
    juce::Array<te::EditItemID> gainWheelClips;
    te::EditItemID copiedPiece;
    juce::File copiedFrom;                              // la sesion de esa pieza
    te::MarkerClip* pieceAtCursor();
    te::AudioClipBase* clipUnder (juce::Point<int> inLanes) const;
    void putPiece (te::MarkerClip&, double to, const juce::String& undoName);
    void wheelGain (te::AudioClipBase&, float delta, bool fine);
    int scrollY = 0, crossfadeTick = 0, laneTick = 0;
    ScrollMode scrollMode = ScrollMode::page;
    double lastCursor = -1.0, lastCursorStamp = 0.0;

    juce::String notice;            // aviso breve (modo de desplazamiento)
    juce::uint32 noticeUntil = 0;

    friend class Lanes;
    friend class Ruler;
    friend class TrackHeader;
    friend class VideoLane;
};

} // namespace txs
