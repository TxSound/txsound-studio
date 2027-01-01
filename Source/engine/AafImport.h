#pragma once

#include "ClipGain.h"
#include "Timecode.h"
#include <map>

/**
    Importar AAF (S4): lo que exportan Premiere, Media Composer, Resolve o Pro Tools. Lo lee LibAAF (third_party/libaaf);
    solo AafImport.cpp sabe de esa biblioteca.

    Va en tres pasos: read (el AAF, rapido), prepare (saca o copia el audio; largo) y apply (lo coloca en la sesion, en un
    solo paso de deshacer). El AAF no se modifica nunca.
*/
namespace txs::Aaf
{
/** Un archivo de audio de los que usa el AAF. */
struct Source
{
    juce::String name;                      // como se llama en el AAF
    juce::String original;                  // ruta que lleva escrita (suele ser la del otro equipo)
    bool embedded = false;                  // va dentro del AAF
    int channels = 0;                       // 0: no se sabe
    double sampleRate = 0.0;
    juce::File file;                        // donde esta; nulo si va dentro o no se ha encontrado
    void* essence = nullptr;                // de LibAAF

    bool missing() const                    { return ! embedded && file == juce::File(); }
};

enum class Curve { linear, power, log };

struct Clip
{
    struct Channel { int source = 0, channel = 0; };    // channel: 1, 2... o 0: todos los del archivo

    juce::String name;
    double start = 0.0;                     // segundos desde el principio de la secuencia
    double length = 0.0, offset = 0.0;      // offset: segundos dentro del archivo
    float gainDb = 0.0f;
    std::vector<ClipGain::Point> automation;    // segundos desde el principio del clip y dB; entre puntos, recta en amplitud
    bool muted = false;
    double fadeIn = 0.0, fadeOut = 0.0;     // tambien los de un fundido cruzado
    Curve curveIn = Curve::linear, curveOut = Curve::linear;
    std::vector<Channel> audio;

    // Del reparto automatico (AafSort)
    float pan = 0.0f;
    bool centred = false;                   // junta los dos lados de un estereo: el panorama de su pista ya no cuenta
    juce::String sortedAs;                  // el nombre con el que se decidio su pista
    juce::String sortedFrom;                // el AAF, el numero y el nombre de su pista y su archivo, con tabuladores
};

struct Track
{
    juce::String name;
    int number = 0;
    float gainDb = 0.0f, pan = 0.0f;        // pan: -1 izquierda, 1 derecha
    std::vector<ClipGain::Point> automation;    // segundos desde el principio de la secuencia y dB
    bool muted = false, solo = false, panAutomation = false;
    std::vector<Clip> clips;
    juce::Colour colour;                    // transparente: el siguiente de la paleta
    juce::String sortedTo;                  // reparto automatico: la pista del perfil
};

struct Marker { double start = 0.0, length = 0.0; juce::String name, comment; juce::Colour colour; };

struct VideoClip { juce::String name, original; juce::File file; double start = 0.0; bool embedded = false, several = false; };

struct Document
{
    juce::File file;
    juce::String name, product;
    tc::Rate rate = tc::defaultRate();      // la de la secuencia, si Studio la tiene; si no, la mas parecida
    double fps = 25.0;                      // la que dice el AAF
    bool rateSupported = true;
    juce::String startTc;                   // TC del principio de la secuencia
    std::vector<Source> sources;
    std::vector<Track> tracks;
    std::vector<Marker> markers;
    std::optional<VideoClip> video;
    bool loose = false;                     // no viene de un AAF: son archivos sueltos, uno por pista, con el nombre de su carpeta
    juce::StringArray log;                  // avisos de LibAAF, para el informe
    std::shared_ptr<void> handle;           // el AAF abierto: hace falta para sacar el audio que lleva dentro

    int numClips() const;
    int numMissing() const;                 // archivos de audio sin encontrar
    double end() const;                     // segundos

    /** Instante de la linea de tiempo del principio de la secuencia, por su TC. Puede ser negativo. */
    double timelineStart (const te::Edit&) const;
};

/** Lee el AAF y busca su audio: donde dice, y luego en la carpeta del AAF y en la que se le de. Cualquier hilo.
    proToolsOptions: 1 quita los trozos de menos de un cuadro y 2 cambia los fundidos ya hechos por fundidos rectos. Con 0
    suena igual que en Pro Tools: es lo que se usa; las otras, para comparar con los resultados de LibAAF. */
juce::Result read (const juce::File& aaf, const juce::File& mediaFolder, Document&, int proToolsOptions = 0);

/** Busca otra vez lo que falta, en esa carpeta y las que tenga dentro. */
void locate (Document&, const juce::File& folder);

//==============================================================================
struct Prepared
{
    struct Item { const Clip* clip = nullptr; juce::File file; bool missing = false; };
    struct Lane { juce::String name; bool stereo = false; const Track* track = nullptr; std::vector<Item> items; };

    std::vector<Lane> lanes;                // las pistas que se van a crear
    juce::File folder;                      // carpeta nueva con el audio de este AAF
    juce::StringArray warnings;             // lo que no se ha podido traer tal cual
};

/** Deja el audio listo en sessionFolder/Audio/<nombre del AAF>: saca el que va dentro, copia el de fuera (si copy) y separa
    o une canales cuando hace falta. progress recibe de 0 a 1 y devuelve false para cancelar. Cualquier hilo. */
juce::Result prepare (te::Engine&, const Document&, const juce::File& sessionFolder, bool copy, Prepared&,
                      const std::function<bool (double, const juce::String&)>& progress);

struct Placement
{
    double start = 0.0;                     // instante de la linea de tiempo del principio de la secuencia
    bool sessionAtStart = false;            // la sesion pasa a empezar en el TC de la secuencia (o en startTc), y a sus fps
    bool markers = true, video = true;
    juce::String startTc;                   // con sessionAtStart: otro TC de inicio, a los fps de la secuencia

    /** A donde va cada pista del AAF, por su orden en Document::tracks. Sin decir nada, a una pista nueva. En una que ya existe se
        quita lo que haya entre el primer clip que llega y el ultimo; lo de antes y lo de despues se queda. Su fader, su pan y sus
        plugins no se tocan: el nivel que traiga la pista del AAF pasa a los clips, y suena igual. */
    struct Destination { te::EditItemID track; bool skip = false; bool keep = false; };     // keep: hay sitio, no se quita nada
    std::vector<Destination> destinations;
    juce::String profile;                   // reparto automatico: con que perfil
    bool followTemplate = false;            // sesion recien creada para este material (0.73.2): si su plantilla no es de promo, a las pistas de la plantilla
};

/** Pasa al clip el nivel, la automatizacion y el mute de su pista. */
void addTrackLevel (Clip&, const Track&);

/** En los clips y las pistas del reparto automatico: con que nombre y a que pista del perfil. */
extern const juce::Identifier sortedAsId, sortedToId, sortedFromId, madeId;

/** Lo coloca en la sesion, en un solo paso de deshacer. */
void apply (te::Edit&, const Document&, const Prepared&, const Placement&);

/** Resumen legible: pistas, clips con su TC, archivos y avisos. */
juce::String report (const Document&, const Prepared* = nullptr);

//==============================================================================
// Puro: se prueba aparte
juce::String pathOf (const juce::String& uri);          // «file://localhost/C%3a/x.wav» -> «C:/x.wav»

/** Una curva hecha de rectas (en amplitud), como tramos de la linea de ganancia: menos de 1 dB de diferencia. */
std::vector<ClipGain::Range> toRanges (const std::vector<ClipGain::Point>&, double length);
float curveAt (const std::vector<ClipGain::Point>&, double time);     // dB
} // namespace txs::Aaf
