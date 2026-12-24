#pragma once

#include "AppContext.h"
#include "engine/Texts.h"
#include "engine/Transcriber.h"
#include "engine/SessionGuard.h"

namespace txs
{
/** La ventana de textos: la lista, los tipos con su color, el guion y la transcripcion. */
class TextPanel : public juce::Component, private juce::ListBoxModel, private juce::Timer
{
public:
    explicit TextPanel (AppContext&);
    ~TextPanel() override;

    void refresh();
    void selectItem (const juce::String& id);
    Texts::Item current() const;
    int numRows() const                             { return items.size(); }

    void openScript();                              // el guion: abrir, pegar o corregir
    juce::Result loadScript (const juce::File&);
    static int placeScript (te::Edit&, const juce::StringArray& lines, const juce::String& kind, double from);  // cuantas pone. Con su paso de deshacer

    void askTranscribe();
    void transcribe (const juce::Array<Transcriber::Source>&, const juce::String& language, bool useScript, bool replace);
    bool isTranscribing() const                     { return transcriber.isRunning(); }
    juce::String statusText() const                 { return status.getText(); }

    std::function<void()> onAdd, onStyleChange;
    std::function<void (const juce::String& id)> onSelect;

    void resized() override;
    void paint (juce::Graphics&) override;

private:
    struct KindChip;
    int getNumRows() override                       { return items.size(); }
    void paintListBoxItem (int, juce::Graphics&, int, int, bool) override;
    void selectedRowsChanged (int) override;
    void listBoxItemDoubleClicked (int, const juce::MouseEvent&) override;
    void deleteKeyPressed (int) override;
    void timerCallback() override;
    void showCurrent();
    void commitText();
    void commitTimes();
    void edit (const juce::String& step, std::function<void (te::Edit&, Texts::Item)>);
    void rebuildKinds();
    void kindMenu (const Texts::Kind&, juce::Component&);
    void askKind (const Texts::Kind&, bool isNew);
    void finished (juce::Result, std::vector<Transcriber::Done>);

    AppContext& ctx;
    juce::PropertiesFile& props;
    juce::Array<Texts::Item> items;
    juce::String lastLook, currentId, kindsLook;
    juce::TextButton addButton, scriptButton, transcribeButton, styleButton, newKind { "+" }, splitButton, joinButton, removeButton;
    juce::ListBox list;
    juce::TextEditor text, from, to;
    juce::ComboBox kindBox;
    juce::Label status, fromLabel, toLabel, empty;
    juce::OwnedArray<KindChip> chips;
    double progressValue = 0.0;
    juce::ProgressBar progress { progressValue };
    Transcriber transcriber;
    te::Edit* target = nullptr;                     // la sesion para la que se transcribe
    bool withScript = false, replacing = false, showing = false;
    std::shared_ptr<juce::FileChooser> chooser;
    SessionGuard guard { [this] { transcriber.cancel(); target = nullptr; items.clear(); lastLook = {}; list.updateContent(); showCurrent(); } };
};
} // namespace txs
