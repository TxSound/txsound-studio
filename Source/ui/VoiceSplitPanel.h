#pragma once

#include "AppContext.h"
#include "engine/MediaPreview.h"
#include "engine/SessionGuard.h"
#include "engine/Transcriber.h"
#include "engine/VoiceSplit.h"

namespace txs
{
/** Repartir la locucion grabada (0.72): un archivo largo con todas las frases y los cierres. Se separa por los silencios, se escucha en
    este equipo, se compara con el guion y se ensena donde iria cada trozo. Nada cambia hasta «Colocar», que es un solo deshacer. */
class VoiceSplitPanel : public juce::Component, private juce::ListBoxModel, private juce::Timer
{
public:
    /** Avisa si no se puede: hace falta un clip de voz, el guion y la transcripcion. */
    static void show (AppContext&, te::AudioClipBase*);

    VoiceSplitPanel (AppContext&, te::AudioClipBase&, ScriptPlan::Plan, std::vector<VoiceSplit::Place>);
    ~VoiceSplitPanel() override;

    void start();
    void propose (const std::vector<Speech::Segment>&, const std::vector<ScriptText::Word>&);       // con lo que se ha oido: ensena la propuesta
    void setTo (VoiceSplit::To, int seconds);                   // las filas elegidas
    VoiceSplit::Applied place();
    const std::vector<VoiceSplit::Row>& getRows() const         { return rows; }
    const std::vector<VoiceSplit::Part>& getParts() const       { return parts; }
    const std::vector<VoiceSplit::Place>& getPlaces() const     { return places; }
    const std::vector<ScriptText::Word>& getWords() const       { return words; }
    juce::String getStatus() const                              { return status.getText(); }
    juce::ListBox list;

    void resized() override;
    bool keyPressed (const juce::KeyPress&) override;

private:
    struct Job : public juce::Thread
    {
        Job() : Thread ("Silencios de la locucion") {}
        ~Job() override                                         { stopThread (10000); }
        void run() override;
        juce::File file;
        double offset = 0.0, length = 0.0;
        std::vector<std::vector<VoiceSplit::Source>> references;
        std::vector<Speech::Segment> sounding;
        std::vector<std::vector<Speech::Segment>> spoken;
        std::atomic<bool> done { false };
    };

    int getNumRows() override                                   { return (int) rows.size(); }
    void paintListBoxItem (int, juce::Graphics&, int w, int h, bool selected) override;
    void listBoxItemClicked (int, const juce::MouseEvent&) override;
    void listBoxItemDoubleClicked (int row, const juce::MouseEvent&) override   { listen (row); }
    void timerCallback() override;
    void ask (int row);
    void listen (int row);
    void combine();
    void say (const juce::String&);
    void shut (int result);
    te::AudioClipBase* clip() const;

    AppContext& ctx;
    const te::EditItemID original;
    const ScriptPlan::Plan plan;
    std::vector<VoiceSplit::Place> places;
    std::vector<VoiceSplit::Part> parts;
    std::vector<VoiceSplit::Row> rows;
    std::vector<ScriptText::Word> words;
    bool heard = false, ready = false, closed = false;
    MediaPreview preview;
    int playing = -1;
    Transcriber listener;
    Job job;
    juce::Label status;
    juce::TextButton apply { "Colocar" }, cancel { "Cancelar" };
    SessionGuard guard { [this] { closed = true; preview.stop(); listener.cancel(); } };
};
} // namespace txs
