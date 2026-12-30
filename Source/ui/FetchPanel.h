#pragma once

#include "AppContext.h"
#include "engine/Fetch.h"

namespace txs
{
/** Traer Totales de otro trabajo (0.69): se eligen los stems de una carpeta o de otra sesion y Studio busca en ellos las frases del guion. */
class FetchPanel : public juce::Component, private juce::ListBoxModel, private juce::Timer
{
public:
    FetchPanel (AppContext&, const juce::File& folder, const juce::Array<juce::File>&, const juce::StringArray& lines);
    ~FetchPanel() override;
    void resized() override;
    void setChosen (int row, bool);
    void start();
    juce::String getStatus() const              { return status.getText(); }
    bool isRunning() const                      { return search.isRunning(); }

private:
    int getNumRows() override                   { return files.size(); }
    void paintListBoxItem (int, juce::Graphics&, int w, int h, bool selected) override;
    void listBoxItemClicked (int, const juce::MouseEvent&) override;
    void timerCallback() override;

    AppContext& ctx;
    const juce::File session, folder;
    const juce::Array<juce::File> files;
    const juce::StringArray lines;
    std::set<int> chosen;
    Fetch::Search search;
    juce::ListBox list;
    juce::Label status;
    juce::TextButton go { "Buscar y traer" }, close { "Cerrar" };
};

namespace FetchUi
{
    /** Pide la carpeta o la sesion y abre la ventana. Avisa si no hay guion. */
    void choose (AppContext&);
}
} // namespace txs
