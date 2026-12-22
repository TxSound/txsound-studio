#pragma once

#include <tracktion_engine/tracktion_engine.h>
#include <map>

namespace te = tracktion;

/**
    Video de la sesion (S3): un archivo colocado en la linea de tiempo, cuya imagen sigue al transporte.

    Quien decodifica (FFmpeg) esta detras de Source: el resto no sabe de que biblioteca viene la imagen, y las pruebas
    usan un video sintetico.
*/
namespace txs::Video
{
struct Info
{
    int width = 0, height = 0;              // de la imagen que da Source, ya con pixeles cuadrados
    std::int64_t fpsNum = 25, fpsDen = 1;
    std::int64_t frames = 0;
    juce::String codec;
    bool intra = false;                     // todos los cuadros son completos: ir a cualquier punto es inmediato
    juce::String startTc;                   // TC de origen del archivo; vacio si no lleva
    int audioChannels = 0;

    double fps() const                      { return (double) fpsNum / (double) fpsDen; }
    double seconds() const                  { return (double) frames * (double) fpsDen / (double) fpsNum; }
};

/** Un video abierto. Lo usa un solo hilo (el de Player). */
class Source
{
public:
    virtual ~Source() = default;
    virtual const Info& info() const = 0;
    virtual juce::Image frame (std::int64_t index) = 0;     // imagen nula si no se ha podido leer
};

/** Cuadro que se ve en ese instante del video. Negativo o >= frames: fuera del video. */
std::int64_t frameAt (double secondsFromVideoStart, const Info&);

//==============================================================================
// En la sesion. La ruta es relativa a su carpeta si el video esta dentro.
juce::File file (const te::Edit&);                      // archivo nulo: sin video
double start (const te::Edit&);                         // instante de la linea de tiempo; puede ser negativo
void set (te::Edit&, const juce::File&, double start);
void setStart (te::Edit&, double start);
void remove (te::Edit&);

/** Donde cae por su TC de origen. nullopt si no lleva TC o no es valido a la frecuencia de la sesion. */
std::optional<double> originStart (const te::Edit&, const Info&);

/** Instante de la linea de tiempo que se esta oyendo ahora (o el cursor, en parada). */
double audibleTime (te::Edit&);

//==============================================================================
/** Decodifica en su hilo y tiene listos los cuadros siguientes: la interfaz nunca espera al disco. */
class Player : private juce::Thread
{
public:
    Player();
    ~Player() override;

    void open (std::unique_ptr<Source>);                // nullptr: cerrar
    bool isOpen() const;
    Info info() const;

    struct Frame { std::int64_t index = -1; juce::Image image; };

    /** Pide ese cuadro y devuelve el que haya: el mismo o, si aun no esta, el anterior mas cercano. Fuera del video,
        imagen nula. */
    Frame get (std::int64_t index, bool playing);

    static constexpr int ahead = 10, behind = 2;        // cuadros en memoria alrededor del actual

private:
    void run() override;
    std::int64_t nextToDecode() const;                  // con el cerrojo cogido; -1: nada pendiente

    juce::CriticalSection lock;                         // cache y peticion
    std::unique_ptr<Source> source;                     // solo se cambia con el hilo parado
    Info current;
    std::map<std::int64_t, juce::Image> cache;
    std::int64_t wanted = -1;
    bool rolling = false;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (Player)
};
} // namespace txs::Video
