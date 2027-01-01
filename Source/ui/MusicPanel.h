#pragma once

#include "AppContext.h"
#include "engine/MediaPreview.h"
#include "engine/MusicPlace.h"
#include "engine/Transcriber.h"

namespace txs
{
/** Ajustar música a una duración (0.71): tres propuestas, oír cada unión, moverla un compás y ponerlo como clips. Nada cambia en la
    sesion hasta «Poner en la sesión», que es un solo deshacer. */
class MusicPanel : public juce::Component, private juce::Timer
{
public:
    /** Con un clip elegido, ese; si no, pide un archivo. */
    static void choose (AppContext&, te::AudioClipBase*, double target = 0.0);     // 0: la duracion de siempre
    static void show (AppContext&, te::AudioClipBase*, const juce::File&, double target = 0.0);

    MusicPanel (AppContext&, te::AudioClipBase*, const juce::File&);
    ~MusicPanel() override;

    void setTarget (double seconds);
    void select (int plan);
    void moveJoin (int join, int bars);
    void setStretch (bool);
    void listen (int join);                     // -1: entera. Otra vez: para
    void apply();
    void setSung (std::vector<MusicFit::Sung>);
    bool isBusy() const                         { return worker != nullptr; }
    const std::vector<MusicFit::Plan>& getPlans() const     { return advice.plans; }
    int getSelected() const                     { return selected; }
    juce::String getStatus() const              { return status.getText(); }

    void resized() override;
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    bool keyPressed (const juce::KeyPress&) override;

private:
    struct Worker;
    void run (bool whole);
    void timerCallback() override;
    void hearWords();
    void update();
    void close();
    juce::Rectangle<int> card (int) const;
    juce::Rectangle<int> strip() const;
    MusicFit::Plan* plan()                      { return juce::isPositiveAndBelow (selected, (int) advice.plans.size()) ? &advice.plans[(size_t) selected] : nullptr; }

    AppContext& ctx;
    const juce::File session;
    te::EditItemID clip;
    ClipSync::Source source;
    std::shared_ptr<const MusicFit::Audio> audio;
    std::shared_ptr<const MusicFit::Map> map;
    std::vector<MusicFit::Sung> sung;
    MusicFit::Advice advice;
    std::vector<float> peaks;
    double target = 20.0;
    int selected = -1, listening = -2;
    bool wordsAsked = false, touched = false;      // touched: ya ha elegido, movido u oido algo de estas propuestas
    std::unique_ptr<Worker> worker;
    Transcriber transcriber;
    MediaPreview preview;
    juce::File heard;

    juce::Label status, info;
    juce::ComboBox length;
    juce::TextEditor other;
    struct JoinRow : juce::Component
    {
        juce::Label text;
        juce::TextButton before, after, hear;
        void resized() override
        {
            auto r = getLocalBounds();
            hear.setBounds (r.removeFromRight (120).reduced (2));
            after.setBounds (r.removeFromRight (92).reduced (2));
            before.setBounds (r.removeFromRight (92).reduced (2));
            text.setBounds (r);
        }
    };
    juce::OwnedArray<JoinRow> joins;
    juce::ToggleButton stretch;
    juce::TextButton whole, accept, cancel;
};
} // namespace txs
