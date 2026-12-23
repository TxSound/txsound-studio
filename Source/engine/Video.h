#pragma once

#include <tracktion_engine/tracktion_engine.h>
#include <map>

namespace te = tracktion;

/**
    Video de la sesion: una pista con clips de video (versiones de la pieza, planos...) en la linea de tiempo, cuya
    imagen sigue al transporte.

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
/** Un clip de la pista de video: un trozo de un archivo en un sitio de la linea de tiempo. Apunta a la sesion: copiarlo
    no lo duplica. Los que se solapan se tapan: se ve el de mas arriba. */
class Clip
{
public:
    Clip() = default;
    explicit Clip (const juce::ValueTree& s) : state (s) {}

    bool isValid() const                    { return state.isValid() && state.getParent().isValid(); }
    bool operator== (const Clip& o) const   { return state == o.state; }

    juce::String id() const;
    juce::String name() const;
    double start() const;                   // instante de la linea de tiempo; puede ser negativo
    double offset() const;                  // por donde empieza del archivo
    double length() const;
    double end() const                      { return start() + length(); }
    double media() const;                   // lo que dura el archivo entero
    juce::String startTc() const;           // TC de origen del archivo; vacio si no lleva
    bool isOn() const;                      // apagado, no se ve (y deja ver el de debajo)
    bool covers (double t) const            { return t >= start() - 1.0e-7 && t < end() - 1.0e-7; }

    /** Cuadro del archivo que toca en ese instante de la linea de tiempo. */
    std::int64_t frameAt (double t) const;
    Info info() const;                      // medidas, duracion y TC, sin abrir el archivo (vale para originStart)

    juce::ValueTree state;
};

// La ruta es relativa a la carpeta de la sesion si el video esta dentro
juce::File fileOf (const te::Edit&, const Clip&);       // archivo nulo: sin video
void setFile (te::Edit&, Clip, const juce::File&, const Info&);     // el mismo video en otro archivo (convertido)

juce::Array<Clip> clips (const te::Edit&);              // de abajo arriba: el ultimo tapa a los demas
juce::Array<Clip> clipsAt (const te::Edit&, double t);  // los que hay en ese instante, el de arriba primero
Clip clipAt (const te::Edit&, double t);                // el que se ve; no valido: ninguno
Clip find (const te::Edit&, const juce::String& id);
double end (const te::Edit&);                           // final del ultimo; 0 sin clips

/** Todas se pueden deshacer; el paso lo abre quien las llama. */
Clip add (te::Edit&, const juce::File&, const Info&, double start);
void remove (te::Edit&, Clip);
void setStart (te::Edit&, Clip, double);
void trimStart (te::Edit&, Clip, double t);             // el contenido no se mueve de su sitio
void trimEnd (te::Edit&, Clip, double t);
Clip split (te::Edit&, Clip, double t);                 // el trozo de la derecha; no valido si no cae dentro
Clip insertCopy (te::Edit&, const juce::ValueTree& clip, double start);     // encima de todos; la ruta del archivo, completa
void cropCopy (juce::ValueTree& clip, double fromStart, double length);     // una copia suelta: se queda con ese trozo
void setOn (te::Edit&, Clip, bool);
void setName (te::Edit&, Clip, const juce::String&);
void bringToFront (te::Edit&, Clip);

/** El instante de cuadro de la sesion mas cercano: los clips de video empiezan y acaban siempre en uno. */
double toFrame (const te::Edit&, double t);

/** Las sesiones de antes llevaban un solo video, sin clips: lo pasa a la pista. probe: datos del archivo, o nada. */
void upgrade (te::Edit&, const std::function<std::optional<Info> (const juce::File&)>& probe);

/** Donde cae por su TC de origen. nullopt si no lleva TC o no es valido a la frecuencia de la sesion. */
std::optional<double> originStart (const te::Edit&, const Info&);

// De la vista: se guarda con la sesion, sin deshacer. Sin decir nada, la pista se ve si tiene clips
bool isTrackShown (const te::Edit&);
void showTrack (te::Edit&, bool);

/** Instante de la linea de tiempo que se esta oyendo ahora (o el cursor, en parada). */
double audibleTime (te::Edit&);

//==============================================================================
/** Decodifica en su hilo y tiene listos los cuadros siguientes: la interfaz nunca espera al disco. */
class Player : private juce::Thread
{
public:
    Player();
    ~Player() override;

    using Opener = std::function<std::unique_ptr<Source> (juce::String& error)>;

    void open (std::unique_ptr<Source>);                // nullptr: cerrar
    void openLater (Opener);                            // lo abre en su hilo: mientras tanto, get no da imagen
    bool isOpen() const;
    Info info() const;
    juce::String error() const;                         // por que no se ha podido abrir

    void rest();                                        // suelta la memoria hasta que se le vuelva a pedir un cuadro

    struct Frame { std::int64_t index = -1; juce::Image image; };

    /** Pide ese cuadro y devuelve el que haya: el mismo o, si aun no esta, el anterior mas cercano. Fuera del video,
        imagen nula. */
    Frame get (std::int64_t index, bool playing);

    static constexpr int ahead = 10, behind = 2;        // cuadros en memoria alrededor del actual

private:
    void run() override;
    std::int64_t nextToDecode() const;                  // con el cerrojo cogido; -1: nada pendiente

    juce::CriticalSection lock;                         // cache y peticion
    std::unique_ptr<Source> source;                     // lo cambia su hilo al abrirlo; si no, con el hilo parado
    Opener opener;
    juce::String problem;
    Info current;
    std::map<std::int64_t, juce::Image> cache;
    std::int64_t wanted = -1;
    bool rolling = false;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (Player)
};

//==============================================================================
/** Los reproductores de la pista: abre el clip que toca y, antes de llegar a el, el siguiente. Hilo de la interfaz. */
class Deck
{
public:
    using Opener = std::function<std::unique_ptr<Source> (const juce::File&, juce::String& error)>;
    explicit Deck (Opener o) : opener (std::move (o)) {}

    struct Picture
    {
        Clip clip;                      // no valido: no hay video en ese instante
        std::int64_t index = -1;        // cuadro que toca
        Player::Frame frame;            // el que hay (o nulo si aun no esta listo)
        juce::String message;           // por que no se ve
    };

    Picture at (te::Edit&, double t, bool playing);
    void close();

    static constexpr int maxOpen = 4;
    int numOpen() const                 { return (int) players.size(); }

private:
    struct Open { juce::String id; juce::File file; std::unique_ptr<Player> player; juce::uint32 used = 0; };
    Player& playerFor (const te::Edit&, const Clip&);

    Opener opener;
    std::vector<Open> players;
    juce::uint32 clock = 0;
};
} // namespace txs::Video
