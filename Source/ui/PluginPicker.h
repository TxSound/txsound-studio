#pragma once

#include "AppContext.h"
#include "engine/SessionGuard.h"
#include <optional>

namespace txs
{

/**
    Lista de plugins. Arriba, las categorias (Todos, TxSound, VST3, Basicos), y el orden: por fabricante, por tipo de
    efecto o por nombre. El buscador mira el nombre, el fabricante y el tipo. Flechas e Intro, o clic. La categoria y el
    orden se recuerdan.
*/
class PluginPicker : public juce::Component,
                     private juce::ListBoxModel,
                     private juce::TextEditor::Listener
{
public:
    enum class Kind { txsound, basic, vst3, instrument };       // instrument: solo al elegir el de una pista de instrumento
    enum class Order { maker, type, name };

    struct Item
    {
        juce::String name, maker, type;
        Kind kind = Kind::vst3;
        std::function<void()> choose;
        juce::String tip;
    };

    PluginPicker (juce::String title, std::vector<Item>, std::function<void()> scan, bool nothingScanned, juce::PropertiesFile* settings = nullptr);

    static void show (AppContext&, juce::Component& target, juce::String title, std::vector<Item>, std::function<void()> scan, bool nothingScanned);

    void resized() override;
    void paint (juce::Graphics&) override;
    void visibilityChanged() override;
    void setFilter (const juce::String&);
    void setKind (std::optional<Kind>);             // nada: todos
    void setOrder (Order);
    juce::StringArray shown() const;                // nombres a la vista (sin los titulos)
    void setBrowse (std::function<void()>);         // abrir el navegador con imagenes
    juce::StringArray groups() const;               // y los titulos
    void chooseSelected();

private:
    struct Row { int item = -1; juce::String title; };     // item -1: titulo de grupo
    int getNumRows() override                       { return (int) rows.size(); }
    void paintListBoxItem (int, juce::Graphics&, int, int, bool) override;
    void listBoxItemClicked (int, const juce::MouseEvent&) override;
    juce::String getTooltipForRow (int) override;
    void textEditorTextChanged (juce::TextEditor&) override     { rebuild(); }
    void textEditorReturnKeyPressed (juce::TextEditor&) override { chooseSelected(); }
    void textEditorEscapeKeyPressed (juce::TextEditor&) override { close ({}); }
    bool keyPressed (const juce::KeyPress&) override;
    void rebuild();
    juce::String groupOf (const Item&) const;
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
    SessionGuard guard { [this] { items.clear(); rebuild(); close ({}); } };      // cada uno guarda la pista
    std::vector<Row> rows;
    std::function<void()> scan;
    juce::PropertiesFile* settings;
    std::optional<Kind> kind;
    Order order = Order::maker;
    bool forInstrument = false;
    juce::Rectangle<int> orderRow;
    Search search;
    juce::ListBox list;
    juce::TextButton scanButton, browseButton;
    juce::OwnedArray<juce::TextButton> kindButtons, orderButtons;
    std::vector<std::optional<Kind>> kinds;
};

} // namespace txs
