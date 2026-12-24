#pragma once

#include "AppContext.h"
#include "engine/ClipOps.h"
#include "engine/Automation.h"
#include "engine/Video.h"
#include <deque>

namespace txs
{

class EditView;

/** Miniaturas de la pista de video, sacadas en segundo plano. Hilo de la interfaz, salvo run. */
class VideoThumbs : private juce::Thread
{
public:
    VideoThumbs() : Thread ("TxSound miniaturas") {}
    ~VideoThumbs() override                     { stopThread (10000); }

    /** Nula si aun no esta (la deja pedida) o si no se puede leer. */
    juce::Image get (const juce::File&, std::int64_t frame);
    int ready() const                           { return count.load(); }        // cambia cuando llega alguna

    /** Automatico: no saca ninguna mientras se graba, y deja de sacarlas si las de este video cuestan demasiado. */
    enum class Use { automatic, always, never };
    static Use load (juce::PropertiesFile& p)                   { return (Use) juce::jlimit (0, 2, p.getIntValue ("txVideoThumbs")); }
    static void save (juce::PropertiesFile& p, Use u)           { p.setValue ("txVideoThumbs", (int) u); }
    bool isTooSlow() const                                      { return average.load() > slowest; }        // ms por imagen
    static constexpr float slowest = 300.0f;
    void setAverageForTests (float ms)                          { average = ms; }
    void clear();                               // suelta tambien el archivo

private:
    void run() override;
    static juce::String keyOf (const juce::File& f, std::int64_t frame)         { return f.getFullPathName() + "#" + juce::String (frame); }

    struct Request { juce::File file; std::int64_t frame; };
    juce::CriticalSection lock;
    std::vector<Request> queue;                 // la ultima pedida, la primera
    std::map<juce::String, juce::Image> images;
    std::deque<juce::String> order;
    std::atomic<int> count { 0 };
    std::atomic<float> average { 0.0f };
    static constexpr size_t maxImages = 500, maxQueue = 80;
};

/**
    La pista de video, fija encima de las de audio: cabecera (ventana de video y timecode sobreimpreso) y los clips en la
    linea de tiempo. Se mueven, se recortan y se dividen como los de audio, siempre a cuadros de la sesion. Con clips de
    audio y de video elegidos a la vez (Ctrl + clic), se mueven juntos.
*/
class VideoLane : public juce::Component
{
public:
    VideoLane (EditView&, AppContext&);
    ~VideoLane() override;

    void sessionChanged();
    void refresh();                             // lo llama el reloj de la edicion
    void resized() override;
    void paint (juce::Graphics&) override;

    int wantedHeight() const;                   // 0: no se ve
    static constexpr int defaultHeight = 66, minHeight = 46, maxHeight = 260;
    void setLaneHeight (int);

    // Seleccion
    juce::Array<Video::Clip> selected() const;
    bool hasSelection() const                   { return ! selected().isEmpty(); }
    void deselect();
    void select (const Video::Clip&, bool add);
    double selectionStart() const;
    double selectionEnd() const;

    // Lo que hace la edicion con los elegidos. El paso de deshacer lo abre quien llama
    void beginCarry();                          // apunta donde estan...
    void carryBy (double seconds);              // ...y los deja a esa distancia de alli
    void removeSelected();

    std::function<void()> onTimecodeChange;     // el sobreimpreso se ha cambiado desde aqui

private:
    class Strip;
    class Header;
    friend class Strip;
    friend class Header;

    EditView& owner;
    AppContext& ctx;
    juce::StringArray chosen;                   // id de los elegidos
    std::vector<std::pair<Video::Clip, double>> carried;
    VideoThumbs thumbs;
    std::unique_ptr<Strip> strip;
    std::unique_ptr<Header> header;
    juce::String lastLook;
    float lastCursor = -1.0f;
    int tick = 0;
};

} // namespace txs
