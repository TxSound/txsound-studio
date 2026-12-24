#pragma once

#include <juce_audio_formats/juce_audio_formats.h>
#include <juce_events/juce_events.h>

namespace txs
{

/**
    Indice de las carpetas de medios (0.54): efectos, samples y musicas que el usuario elige. Se recorren en un hilo propio, de
    fondo, y lo leido se guarda: la siguiente vez solo se miran los archivos nuevos o cambiados. No modifica ningun archivo.
*/
class MediaIndex : private juce::Thread,
                   public juce::ChangeBroadcaster
{
public:
    struct Item
    {
        juce::String path, name, folder;        // folder: desde la carpeta elegida, incluida («Efectos/Puertas»)
        juce::String words;                     // lo que se busca, sin tildes
        double seconds = 0.0, rate = 0.0;
        int channels = 0;
        juce::int64 size = 0, modified = 0;
        bool operator== (const Item& o) const   { return path == o.path; }
    };

    /** store: donde se guarda el indice y la lista de carpetas. */
    explicit MediaIndex (juce::File store);
    ~MediaIndex() override;

    juce::StringArray getFolders() const        { return folders; }
    void addFolder (const juce::File&);
    void removeFolder (const juce::String& path);
    void refresh();                             // vuelve a mirarlas

    /** Los que tienen todas las palabras en el nombre o en la carpeta; primero, los que las llevan en el nombre. */
    std::vector<Item> find (const juce::String& text, const juce::String& folder = {}, int limit = 5000) const;
    int size() const                            { return (int) std::atomic_load (&items)->size(); }
    bool isScanning() const                     { return isThreadRunning(); }
    int numSeen() const                         { return seen; }

    static bool isAudio (const juce::File&);
    static juce::String plain (const juce::String&);

private:
    using List = std::vector<Item>;
    void run() override;
    void load();
    void save (const List&) const;
    void start();

    juce::File store;
    juce::StringArray folders;                  // hilo de mensajes
    juce::StringArray toScan;                   // la copia del hilo: se pone con el parado
    std::shared_ptr<const List> items { std::make_shared<List>() };
    std::atomic<int> seen { 0 };
};

/** Lo que se lleva a la linea de tiempo: un trozo de un archivo, con sus fundidos (segundos). */
struct MediaPiece
{
    juce::File file;
    double in = 0.0, out = 0.0, fadeIn = 0.0, fadeOut = 0.0;

    double length() const                       { return juce::jmax (0.0, out - in); }
    juce::var toDrag() const;
    static bool isDrag (const juce::var&);
    static std::optional<MediaPiece> from (const juce::var&);
};

} // namespace txs
