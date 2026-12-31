#pragma once

#include <tracktion_engine/tracktion_engine.h>
#include <functional>
#include <map>
#include <optional>
#include <vector>

namespace te = tracktion;

/**
    Exportacion por trabajos con cola, como «Exportar mezcla de audio» de Nuendo: varias piezas de golpe
    (toda la sesion, un tramo o los marcadores de ciclo) y, de cada una, la mezcla, los stems o las pistas que
    se quieran, con su nombre, su formato y su carpeta.

    Cada pieza se renderiza una sola vez: mezcla y pistas salen del mismo pase, asi que duran exactamente lo mismo
    y cuadran a la muestra. Las pistas se toman tras sus inserts, fader y panorama, antes del master.
*/
namespace txs::Exporter
{
enum class Type { wav, aiff, flac, ogg, mp3 };

struct Format
{
    Type type = Type::wav;
    int bits = 24;                          // 16 (con dither), 24 o 32 (coma flotante, solo WAV)
    double rate = 48000.0;
    bool mono = false;                      // suma a mono (L+R)/2
    int kbps = 320;                         // MP3
};

/** Que se hace con el nivel de la mezcla. Siempre es ganancia lineal: nunca se limita ni se comprime nada. */
enum class Level
{
    none,                                   // sale como suena
    loudness,                               // hasta la sonoridad pedida, sin pasar del techo de pico real
    peak                                    // hasta el techo de pico real, sin mirar la sonoridad
};

juce::String extension (const Format&);
double renderRate (const Format&);          // el MP3 no pasa de 48 kHz

enum class What { session, range, cycles };

struct Piece;

/** Un archivo que sale de una pista o de la mezcla. withMix: con la ganancia que se le da a la mezcla, para que los stems la sumen. */
struct Out { juce::File file; Format format; bool withMix = false; };

struct Job
{
    juce::String id;                        // propio de la cola

    What what = What::session;
    double start = 0.0, end = 0.0;          // What::range
    juce::Array<te::EditItemID> cycles;     // What::cycles: siguen a su marcador si se mueve o cambia de nombre

    bool mix = true;
    juce::Array<te::EditItemID> tracks;

    // La cola (0.70): lo que sigue sonando al acabar el ultimo clip, hasta el silencio y como mucho tailSeconds. Apagada, el archivo
    // dura justo lo que la pieza
    bool tail = false;
    double tailSeconds = 10.0;

    bool done = false;                      // en la cola: ya exportado
    Format format;
    juce::File folder;
    juce::String pattern = "{sesion} - {pieza} - {canal}";
    bool replace = false;                   // si ya existe: sustituirlo; si no, se numera «(2)»

    // Solo la mezcla. Las pistas salen con su nivel, para que sumen lo mismo que en la sesion
    Level level = Level::none;
    float lufs = -16.0f, truePeak = -1.0f;

    // Para la entrega completa (0.73). No se guardan con la cola
    std::function<std::vector<Out> (te::AudioTrack*)> place;        // que archivos salen de cada pista (nullptr: la mezcla). Todos a format.rate
    juce::Array<te::EditItemID> leaveOut;                           // pistas que no suenan en este trabajo
    juce::Array<te::EditItemID> onlyClips;                          // solo esos clips
};

struct Piece { juce::String name; double start = 0.0, end = 0.0; te::EditItemID marker; };

/** Las piezas de un trabajo, tal como esta ahora la sesion (los marcadores borrados no salen). */
std::vector<Piece> pieces (te::Edit&, const Job&);

/** Nombre de archivo sin extension. Fichas: {sesion}, {pieza}, {canal} y {n}; desde la 0.73, {fecha}, {promo}, {duracion} y {version}.
    Los huecos vacios no dejan guiones ni dos espacios. */
struct Words { juce::String session, piece, channel, date, promo, length, version; int number = 1; };
juce::String fileName (const juce::String& pattern, const Words&);
juce::String fileName (const juce::String& pattern, const juce::String& session, const juce::String& piece,
                       const juce::String& channel, int number);

/** Lo que conviene mirar antes de exportar: piezas que no duran lo suyo o sin locucion, pistas en Solo o en Mute, stems que no van a sumar. */
juce::StringArray check (te::Edit&, const Job&);

/** Los archivos que saldrian, en orden (para verlos antes de exportar). */
juce::StringArray preview (te::Edit&, const Job&);

/** Las pistas que van directas al master o a una salida: sumadas, son la mezcla antes del master (los stems). */
juce::Array<te::AudioTrack*> stems (te::Edit&);

struct FileResult
{
    juce::File file;
    juce::String channel;                   // vacio: la mezcla
    float lufs = -100.0f, truePeak = -100.0f, gainDb = 0.0f;       // medidos en el archivo ya escrito (MP3: ya descodificado)
    float balance[2] { 1.0f, 1.0f };        // la ganancia del master, si es de los que la llevan
    float missingDb = 0.0f;                 // lo que falta para la sonoridad pedida, si lo impide el techo
    double seconds = 0.0;
    double tail = 0.0;                      // lo que se ha alargado
    bool limitedByPeak = false, silent = false, clipped = false, measured = false;
};

/** Lo que hay que avisar de un archivo, segun lo que se pidio. Vacio: esta bien. */
juce::StringArray notes (const Job&, const FileResult&);

struct Result
{
    bool ok = false, cancelled = false;
    juce::String error;                     // lo que ha impedido terminar
    std::vector<FileResult> files;          // solo los que estan completos
    juce::StringArray warnings;
};

/** Solo para pruebas: a partir de ese byte, escribir en el archivo final falla, como con el disco lleno. */
inline juce::int64 diskFullAtForTests = -1;

/** Escucha la sesion entera sin escribir archivos: le pasa a cada uno la senal de su pista (tras sus plugins y su fader) o,
    a «master», la mezcla. Va mas deprisa que el tiempo real y con barra de progreso. */
using Listener = std::function<void (const float* left, const float* right, int num)>;
enum class Heard { all, cancelled, failed };
Heard listen (te::Edit&, const juce::String& title, double rate, const std::map<te::EditItemID, Listener>& tracks, const Listener& master);

/** Mientras se exporta hay pistas calladas a proposito: no es momento de guardar una copia de la sesion. */
bool isRunning();
struct Busy { Busy(); ~Busy(); };

/** Exporta un trabajo. Si se cancela o falla a medias, no queda ningun archivo incompleto. */
Result run (te::Edit&, const Job&);

//==============================================================================
// La cola se guarda con la sesion
std::vector<Job> queue (te::Edit&);
void addToQueue (te::Edit&, const Job&);
void removeFromQueue (te::Edit&, const juce::String& id);
void setDone (te::Edit&, const juce::String& id);

/** Lo ultimo que se eligio en esta sesion, para no volver a empezar de cero. */
std::optional<Job> last (te::Edit&);
void setLast (te::Edit&, const Job&);

/** Una linea que lo explica: «3 ciclos · Mezcla y 4 pistas · WAV 24 bits, 48 kHz · carpeta». */
juce::String describe (te::Edit&, const Job&);
juce::String describe (const Format&);

/** Mide sonoridad integrada (LUFS) y pico real (dBTP) de un archivo. */
void measureFile (const juce::File&, float& lufs, float& truePeakDb, double& lengthSeconds);
} // namespace txs::Exporter
