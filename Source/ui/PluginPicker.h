#pragma once

#include "AppContext.h"

namespace txs
{

/**
    Lista de plugins con buscador: se escribe parte del nombre o del fabricante y queda lo que coincide. Primero los
    TxSound, luego los basicos de Studio y despues los demas por fabricante. Flechas e Intro, o clic.
*/
class PluginPicker : public juce::Component,
                     private juce::ListBoxModel,
                     private juce::TextEditor::Listener
{
public:
    struct Item
    {
        juce::String name, group;
        std::function<void()> choose;
        juce::String tip;
    };

    PluginPicker (juce::String title, std::vector<Item>, std::function<void()> scan, bool nothingScanned);

    static void show (AppContext&, juce::Component& target, juce::String title, std::vector<Item>, std::function<void()> scan, bool nothingScanned);

    void resized() override;
    void paint (juce::Graphics&) override;
    void visibilityChanged() override;
    void setFilter (const juce::String&);
    juce::StringArray shown() const;                // nombres a la vista (sin los titulos)
    void chooseSelected();

private:
    struct Row { int item = -1; juce::String title; };     // item -1: titulo de grupo
    int getNumRows() override                       { return (int) rows.size(); }
    void paintListBoxItem (int, juce::Graphics&, int, int, bool) override;
    void listBoxItemClicked (int, const juce::MouseEvent&) override;
    juce::String getTooltipForRow (int) override;
    void textEditorTextChanged (juce::TextEditor&) override     { setFilter (search.getText()); }
    void textEditorReturnKeyPressed (juce::TextEditor&) override { chooseSelected(); }
    void textEditorEscapeKeyPressed (juce::TextEditor&) override { close ({}); }
    bool keyPressed (const juce::KeyPress&) override;
    void move (int by);
    void close (std::function<void()> then);

    struct Search : juce::TextEditor
    {
        bool keyPressed (const juce::KeyPress& k) override
        {
            if (k == juce::KeyPress::upKey || k == juce::KeyPress::downKey || k == juce::KeyPress::pageUpKey || k == juce::KeyPress::pageDownKey)
                return false;       // para la lista

            return juce::TextEditor::keyPressed (k);
        }
    };

    juce::String title;
    std::vector<Item> items;
    std::vector<Row> rows;
    std::function<void()> scan;
    Search search;
    juce::ListBox list;
    juce::TextButton scanButton;
};

} // namespace txs
