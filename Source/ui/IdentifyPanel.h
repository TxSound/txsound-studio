#pragma once

#include "AppContext.h"
#include "engine/Identify.h"

namespace txs
{
/** Que es cada audio (0.62): lo escucha por detras, lo reparte y lo ensena. Cambiar el tipo de uno mueve su clip. */
class IdentifyPanel : public juce::Component, private juce::ListBoxModel, private juce::Timer
{
public:
    IdentifyPanel (AppContext&, const juce::String& profile);
    ~IdentifyPanel() override;

    void start();                                               // con el guion guardado en la sesion
    bool isRunning() const                                      { return listener.isRunning(); }
    void show (std::vector<Identify::Entry>);                   // aplica lo decidido y lo ensena
    void setRole (int row, Identify::Role);
    const std::vector<Identify::Entry>& getEntries() const      { return entries; }
    juce::String getStatus() const                              { return status.getText(); }

    void resized() override;
    bool isFor (const juce::File& s) const                      { return s == session; }

private:
    int getNumRows() override                                   { return (int) entries.size(); }
    void paintListBoxItem (int, juce::Graphics&, int w, int h, bool selected) override;
    void listBoxItemClicked (int, const juce::MouseEvent&) override;
    juce::String getTooltipForRow (int) override;
    void timerCallback() override;
    void openScript();
    void mountVersions();

    AppContext& ctx;
    const juce::String profile;
    const juce::File session;
    Identify::Listener listener;
    std::vector<Identify::Entry> entries;
    juce::ListBox list;
    juce::Label status;
    juce::TextButton go { T ("Identificar audios") }, script { T ("Guion…") }, mount { T ("Montar las demás versiones") };
};

} // namespace txs
