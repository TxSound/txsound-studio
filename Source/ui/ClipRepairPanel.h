#pragma once

#include "AppContext.h"
#include "engine/SessionGuard.h"
#include "engine/ClipGain.h"
#include "engine/ClipRepair.h"

namespace txs
{

/**
    Ventana de De-click y De-mouth click. Encuentra los clics y los pinta en el clip: un clic del raton en uno lo quita o lo
    devuelve, y Alt + arrastrar marca otro. Mientras esta abierta, el clip suena ya reparado (o como estaba, o solo lo que se
    quita). La escucha no pasa por el historial: Aplicar es un solo deshacer, y Cancelar no deja nada.
*/
class ClipRepairPanel : public juce::Component,
                        private juce::Timer
{
public:
    using Mark = ClipRepair::Mark;
    enum class Listen { repaired, original, removed };

    static void show (AppContext&, ClipRepair::Kind, const juce::Array<te::AudioClipBase*>&, double from, double to, std::function<void()> onChange);
    static ClipRepairPanel* active();

    ~ClipRepairPanel() override;

    // Para la Edicion (segundos del archivo)
    bool owns (const te::Clip&) const;
    std::vector<Mark> marksOf (const te::Clip&) const;
    bool toggle (const te::Clip&, double at, double tolerance);
    void add (const te::Clip&, double start, double end);

    bool isReady() const;                           // clics buscados y escucha preparada
    void setSettings (const ClickRepair::Settings&);
    void setListen (Listen);
    void step (int direction);                      // lleva el cursor justo antes del clic anterior o siguiente
    void finish (bool apply);

    void resized() override;
    void paint (juce::Graphics&) override;

private:
    struct Range { double start = 0.0, end = 0.0; };
    struct Source { juce::File file; std::vector<Range> ranges; std::vector<Mark> marks; juce::File repaired, removed; };
    struct Target { te::AudioClipBase::Ptr clip; size_t source = 0; Range range; };
    struct Job;

    ClipRepairPanel (AppContext&, ClipRepair::Kind, const juce::Array<te::AudioClipBase*>&, double from, double to, std::function<void()> onChange);

    void timerCallback() override;
    void changed();
    void refresh();
    void search();
    void render();
    void searched();
    void rendered();
    void listenTo (Listen);
    void swapBack();
    void discard (const juce::Array<juce::File>&);
    void report();
    void leave (bool apply);
    void close();
    int count (bool onlyOn) const;
    const Target* find (const te::Clip&) const;

    AppContext& ctx;
    std::function<void()> onChange;
    std::vector<Source> sources;
    std::vector<Target> targets;
    SessionGuard guard { [this] { targets.clear(); timerCallback(); } };
    ClickRepair::Settings settings;
    ClipFormat::Swaps swaps;                        // lo que hay puesto para escuchar, y lo que habia
    juce::Array<juce::File> made;                   // archivos de la escucha: se borran los que no se quedan
    std::shared_ptr<Job> job;
    juce::ThreadPool pool { 1 };
    te::Edit* edit = nullptr;
    juce::File folder;
    Listen listening = Listen::repaired;
    juce::String problem;
    bool heard = false;                             // la escucha ya ha estado en los clips: desde ahi, el historial podria nombrar sus archivos
    int searchTicks = 0, renderTicks = 0, unitsAtStart = 0, at = -1;
    bool finished = false, applyWhenReady = false, loading = false;

    juce::Label sensitivityLabel, lengthLabel, listenLabel, status, hint;
    juce::Slider sensitivity, length;
    juce::ComboBox listen;
    juce::TextButton previous, next, apply, cancel;
};

} // namespace txs
