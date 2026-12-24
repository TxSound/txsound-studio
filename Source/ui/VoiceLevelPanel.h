#pragma once

#include "AppContext.h"
#include "engine/SessionGuard.h"
#include "engine/VoiceLevel.h"

namespace txs
{

/**
    Ventana de «Nivelar voz». Mientras esta abierta, el resultado ya esta en los clips (se ve y se oye), y la Edicion pinta
    las respiraciones: un clic en una la quita o la devuelve, y Alt + arrastrar marca otra. Aplicar lo deja en un solo
    deshacer; Cancelar lo devuelve todo a como estaba.
*/
class VoiceLevelPanel : public juce::Component,
                        private juce::Timer
{
public:
    /** Clips y tramo de la linea de tiempo que se trabajan (los clips enteros si el tramo los cubre). */
    static void show (AppContext&, const juce::Array<te::AudioClipBase*>&, double from, double to, std::function<void()> onChange);
    static VoiceLevelPanel* active();

    ~VoiceLevelPanel() override;

    // Para la Edicion (segundos del archivo)
    bool owns (const te::Clip&) const;
    std::vector<VoiceLevel::Breath> breathsOf (const te::Clip&) const;
    bool toggleBreath (const te::Clip&, double at);
    void addBreath (const te::Clip&, double start, double end);

    bool isReady() const                            { return ready; }
    const VoiceLevel::Result& result() const        { return last; }
    void setSettings (const VoiceLevel::Settings&);
    const VoiceLevel::Settings& getSettings() const { return settings; }        // en automatico, con lo que ha elegido
    void choosePreset (const juce::String& name);
    juce::String presetName() const                 { return treatment.getText(); }
    void savePreset (const juce::String& name);
    void deletePreset (const juce::String& name);
    void finish (bool apply);

    void resized() override;
    void paint (juce::Graphics&) override;

private:
    struct Job;
    struct Target { te::AudioClipBase::Ptr clip; VoiceLevel::Item item; };

    VoiceLevelPanel (AppContext&, const juce::Array<te::AudioClipBase*>&, double from, double to, std::function<void()> onChange);

    void timerCallback() override;
    void changed();                                 // lee los controles y recalcula
    void refresh();                                 // controles segun los ajustes
    void preview (bool on);
    void write (bool on);                           // el resultado (o lo que habia) en los clips, en el paso de deshacer de la ventana
    void rewind();                                  // deshace todos los pasos seguidos de la ventana
    bool isOriginal() const;                        // los clips estan como al abrir
    void close();
    void fillPresets();
    void showPresetMenu();
    const Target* find (const te::Clip&) const;

    AppContext& ctx;
    std::function<void()> onChange;
    std::vector<Target> targets;
    SessionGuard guard { [this] { targets.clear(); timerCallback(); } };
    VoiceLevel::Settings settings;
    VoiceLevel::Result last;
    std::shared_ptr<Job> job;
    juce::ThreadPool pool { 1 };
    bool ready = false, shown = false, finished = false, loading = false;
    te::Edit* edit = nullptr;
    int waitTicks = 0, steps = 0;                   // steps: pasos de deshacer seguidos que ha dejado la vista previa

    juce::Label treatmentLabel, note, presetLabel, targetLabel, uniformLabel, upLabel, downLabel, thresholdLabel, rampLabel, breathLabel, breathDbLabel, status, hint;
    juce::ComboBox treatment, preset, breaths;
    juce::Slider target, uniform, up, down, threshold, ramp, breathDb;
    juce::ToggleButton automatic, protect, asInMix, listen;
    juce::TextButton presetMenu, apply, cancel;
};

} // namespace txs
