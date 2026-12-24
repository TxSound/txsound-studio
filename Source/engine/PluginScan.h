#pragma once

#include "PluginShelf.h"

/**
    Busqueda de plugins (0.50). Cada uno se abre en otro proceso (el de Tracktion): si se cierra de golpe o no contesta en un minuto, pasa
    a los desactivados y se sigue con el siguiente. Al acabar, finished dice cuales.
*/
namespace txs
{
class PluginScan : private juce::Thread, private juce::Timer
{
public:
    explicit PluginScan (te::Engine&);
    ~PluginScan() override;

    struct Result
    {
        juce::StringArray found;                        // los nuevos, por su nombre
        std::vector<PluginShelf::Entry> failed;         // desactivados en esta busqueda
        bool cancelled = false;
    };

    /** everything: tambien los que ya conoce. Los desactivados no se tocan. Con files, solo esos. */
    void start (bool everything, juce::StringArray files = {});
    void skip();                                        // el de ahora, a los desactivados
    void cancel();
    bool isRunning() const                              { return isThreadRunning(); }

    juce::String current() const;                       // nombre del que se esta mirando
    double progress() const                             { return total > 0 ? (double) done / total : 0.0; }
    int secondsOnThis() const                           { return (int) ((juce::Time::getMillisecondCounter() - since) / 1000); }

    std::function<void()> onProgress;                   // hilo de la interfaz, varias veces por segundo
    std::function<void (const Result&)> onFinished;     // hilo de la interfaz

    /** Donde se buscan: lo que haya elegido el usuario o, si no, las carpetas de siempre. */
    static juce::FileSearchPath folders (te::Engine&);
    static void setFolders (te::Engine&, const juce::FileSearchPath&);

    /** Los que trae la busqueda de JUCE como «fallidos» de versiones anteriores, a los desactivados. */
    static void adoptOldFailures (te::Engine&);

    static inline int limitSeconds = 60;                // las pruebas lo bajan

    /** Lo que mira un archivo: true si ha contestado. Las pruebas ponen el suyo. */
    std::function<bool (const juce::String& file, juce::OwnedArray<juce::PluginDescription>&)> look;

private:
    enum class Stop { no, hung, skipped, cancelled };

    void run() override;
    void timerCallback() override;
    void abort (Stop);

    te::Engine& engine;
    juce::StringArray files;
    juce::CriticalSection lock;
    juce::String now;
    Result result;
    std::vector<std::pair<juce::String, PluginShelf::Why>> bad;     // los pasa a la lista el hilo de la interfaz
    std::atomic<int> total { 0 }, done { 0 };
    std::atomic<juce::uint32> since { 0 };
    std::atomic<Stop> stop { Stop::no };
    bool all = false;
};
} // namespace txs
