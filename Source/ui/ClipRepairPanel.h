#pragma once

#include "AppContext.h"
#include "engine/SessionGuard.h"
#include "engine/ClipGain.h"
#include "engine/ClipRepair.h"

namespace txs
{

/**
    Ventana Reparar: De-click y De-mouth click, en dos pestanas. Arriba, la onda de lo elegido con los clics encontrados; debajo,
    el que se mira, de cerca, antes y despues. Con preajustes (de fabrica y propios) y modo automatico, que escucha la grabacion
    y elige la sensibilidad.

    Encuentra los clics y los pinta tambien en el clip: un clic del raton en uno lo quita o lo devuelve, y Alt + arrastrar marca otro. Mientras esta abierta, el clip suena ya reparado (o como estaba, o solo lo que se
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
    void setKind (ClipRepair::Kind);
    ClipRepair::Kind getKind() const                { return settings.kind; }
    const ClickRepair::Settings& getSettings() const { return settings; }      // en automatico, con la sensibilidad que ha elegido
    void choosePreset (const juce::String& name);
    juce::String presetName() const                 { return preset.getText(); }
    void savePreset (const juce::String& name);
    void deletePreset (const juce::String& name);
    void goTo (int index);                          // el clic que se mira
    int selected() const                            { return at; }
    void playAround();                              // suena desde medio segundo antes hasta medio despues
    void step (int direction);                      // lleva el cursor justo antes del clic anterior o siguiente
    void finish (bool apply);

    void resized() override;
    void paint (juce::Graphics&) override;

private:
    struct Overview;
    struct Detail;
    struct Range { double start = 0.0, end = 0.0; };
    struct Item { double time = 0.0; size_t target = 0; Mark mark; };       // time: en la linea de tiempo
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
    std::vector<Item> items() const;                // todos los clics, por orden
    void fillPresets();
    void showPresetMenu();
    void toggleSelected();
    void loadDetail();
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

    std::vector<std::vector<float>> peaks;          // por clip: el pico de cada columna de la onda de arriba
    std::unique_ptr<Overview> overview;
    std::unique_ptr<Detail> detail;
    double playUntil = -1.0;

    juce::Label presetLabel, strengthLabel, sensitivityLabel, lengthLabel, listenLabel, status, hint, note;
    juce::Slider strength, sensitivity, length;
    juce::ComboBox preset;
    juce::ToggleButton automatic;
    juce::TextButton clickTab, mouthTab, presetMenu, previous, next, play, skip, apply, cancel;
    juce::TextButton listens[3];
};

} // namespace txs
