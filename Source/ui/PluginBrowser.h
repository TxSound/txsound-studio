#pragma once

#include "PluginCatalog.h"

namespace txs
{

/**
    Navegador de plugins (0.53): efectos e instrumentos con la imagen de cada uno, que se saca sola la primera vez que se abre su
    ventana. Se filtran por clase, fabricante y tipo, o escribiendo. Doble clic (o Intro): a la pista elegida. Arrastrar: a la
    pista en la que se suelte, en Edicion o en Mezcla.
*/
class PluginBrowser : public juce::Component,
                      public juce::DragAndDropContainer,
                      private juce::ChangeListener,
                      private juce::Timer
{
public:
    enum class Group { all, effects, instruments, txsound, basics };

    PluginBrowser (AppContext&, std::function<te::AudioTrack*()> selectedTrack, std::function<void()> scan);
    ~PluginBrowser() override;

    void resized() override;
    void paint (juce::Graphics&) override;

    void refresh();                                     // vuelve a leer la lista
    void setGroup (Group);
    void setFilter (const juce::String& text, const juce::String& maker = {}, const juce::String& type = {});
    juce::StringArray shown() const;
    void choose (int index);                            // de los que se ven
    void select (int index);
    int numPictures() const;                            // de los que se ven, cuantos tienen imagen

private:
    class Grid;
    void changeListenerCallback (juce::ChangeBroadcaster*) override;
    void timerCallback() override;
    void rebuild();
    void say (const juce::String&, bool warning = false);
    void menuFor (int index);
    bool keyPressed (const juce::KeyPress&) override;

    AppContext& ctx;
    std::function<te::AudioTrack*()> selected;
    std::vector<PluginCatalog::Entry> entries;
    std::vector<int> visibleOnes;
    std::map<juce::String, juce::Image> pictures;       // las ya leidas; vacia: no tiene
    Group group = Group::all;
    juce::String maker, type, listSignature, lastTarget;
    int current = -1;
    juce::uint32 messageUntil = 0;

    juce::OwnedArray<juce::TextButton> groups;
    juce::ComboBox makers, types;
    juce::TextEditor search;
    juce::TextButton scanButton;
    juce::Label message;
    juce::Viewport view;
    std::unique_ptr<Grid> grid;
};

} // namespace txs
