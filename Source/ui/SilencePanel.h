#pragma once

#include "AppContext.h"
#include "engine/SessionGuard.h"
#include "engine/SilenceCut.h"

namespace txs
{
/** Ventana Detectar silencio (0.64). Mientras esta abierta, los silencios se ven sombreados en los clips; nada cambia hasta
    Separar o Borrar, que son un solo deshacer. */
class SilencePanel : public juce::Component,
                     private juce::Timer
{
public:
    static void show (AppContext&, const juce::Array<te::AudioClipBase*>&, double from, double to, std::function<void()> onChange);
    static SilencePanel* active();
    ~SilencePanel() override;

    std::vector<SilenceCut::Segment> silencesOf (const te::Clip&) const;       // segundos del archivo
    bool isReady() const                            { return ready; }
    void setSettings (const SilenceCut::Settings&);
    void finish (bool apply, bool erase = false);

    void resized() override;
    void paint (juce::Graphics& g) override         { g.fillAll (juce::Colour (0xff1b1e23)); }

private:
    struct Target { te::AudioClipBase::Ptr clip; double a = 0.0, b = 0.0; std::vector<float> envelope; std::vector<SilenceCut::Segment> gaps; };
    struct Job { std::atomic<bool> cancel { false }, done { false }; std::vector<std::vector<float>> found; };

    SilencePanel (AppContext&, const juce::Array<te::AudioClipBase*>&, double from, double to, std::function<void()> onChange);
    void timerCallback() override;
    void changed();
    void close();

    AppContext& ctx;
    std::function<void()> onChange;
    te::Edit* edit = nullptr;
    std::vector<Target> targets;
    SessionGuard guard { [this] { targets.clear(); close(); } };
    SilenceCut::Settings settings;
    std::shared_ptr<Job> job = std::make_shared<Job>();
    juce::ThreadPool pool { 1 };
    bool ready = false, finished = false;
    juce::String left;                              // lo que no se analiza

    juce::Label labels[4], status, hint;
    juce::Slider sliders[4];
    juce::TextButton split, erase, cancel;
};
} // namespace txs
