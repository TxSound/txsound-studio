#pragma once

#include "AppContext.h"
#include "engine/UserTemplates.h"
#include <map>

namespace txs
{
/** Lista en la que cada fila se marca o desmarca con un clic. */
class CheckList : public juce::Component, private juce::ListBoxModel
{
public:
    struct Item { te::EditItemID id; juce::String name, detail; bool on = false; };

    CheckList();
    void setItems (std::vector<Item>);
    void setChecked (std::function<bool (const Item&)>);
    juce::Array<te::EditItemID> checked() const;
    std::function<void()> onChange;

    void resized() override                                 { list.setBounds (getLocalBounds()); }
    void enablementChanged() override;      // atenuada se pinta mas floja, nunca transparente: la lista es opaca y se veia lo de debajo

private:
    int getNumRows() override                               { return (int) items.size(); }
    void paintListBoxItem (int row, juce::Graphics&, int w, int h, bool) override;
    void listBoxItemClicked (int row, const juce::MouseEvent&) override;

    juce::ListBox list;
    std::vector<Item> items;
};

/** Exportar: que piezas, que sale de cada una, con que nombre y formato, y la cola de trabajos. */
class ExportComponent : public juce::Component, private juce::ListBoxModel
{
public:
    struct Selection
    {
        double start = 0.0, end = 0.0;          // tramo o clips seleccionados
        bool isRange = false;                   // hay un tramo marcado: se propone
        te::EditItemID cycle;                   // o un marcador de ciclo concreto
    };

    ExportComponent (AppContext&, Selection);

    void resized() override;
    void paint (juce::Graphics& g) override     { g.fillAll (juce::Colour (0xff1b1e23)); }

    Exporter::Job job() const;                  // lo que hay ahora en la ventana
    void addToQueue();
    void clean();                               // la ventana como nueva: ni cola, ni piezas, ni pistas, ni tramo (0.73). No borra archivos
    juce::String getWarnings() const            { return warn.getText(); }

private:
    int getNumRows() override                   { return (int) queue.size(); }
    void paintListBoxItem (int row, juce::Graphics&, int w, int h, bool selected) override;
    void listBoxItemDoubleClicked (int row, const juce::MouseEvent&) override;
    void selectedRowsChanged (int) override     {}
    void deleteKeyPressed (int) override        { removeSelected(); }

    void show (const std::optional<Exporter::Job>&);
    void update();
    void applyPreset();
    void chooseFolder();
    void remember (const Exporter::Job&);
    void refreshQueue();
    void clearQueue (bool onlyDone);
    bool isDone (const Exporter::Job&) const;
    void removeSelected();
    void templatesMenu();
    void load (const UserTemplates::Entry&);
    void saveTemplate (bool wholeQueue);
    void exportNow();
    void exportQueue();
    bool runJob (const Exporter::Job&);
    static juce::String reportOf (const Exporter::Job&, const Exporter::Result&);

    AppContext& ctx;
    Selection selection;
    juce::File destination, reveal;
    std::vector<Exporter::Job> queue;
    std::map<juce::String, juce::String> status;
    std::unique_ptr<juce::FileChooser> chooser;

    juce::Label whatLabel, channelLabel, folderLabel, folder, patternLabel, formatLabel, rateLabel, levelLabel, presetLabel, targetLabel, tpLabel, queueLabel, names, warn;
    juce::ComboBox what, format, rate, level, preset;
    CheckList cycles, channels;
    juce::TextEditor pattern, target, tp, report;
    juce::ToggleButton mono { T ("Mono (suma de los dos canales)") }, replace { T ("Sustituir los archivos que ya existan") }, tail { T ("Incluir la cola") };
    juce::ComboBox tailMost;
    juce::TextButton mixOnly { "Solo mezcla" }, allStems { "Stems" }, allTracks { "Pistas" }, chooseButton { T ("Cambiar…") }, tokens { T ("Insertar…") },
                     addButton { T ("Añadir a la cola") }, removeButton { "Quitar de la cola" }, clearDoneButton { "Quitar lo exportado" }, clearButton { "Vaciar cola" }, exportButton { "Exportar ahora" },
                     queueButton { "Exportar la cola" }, templatesButton { T ("Plantillas…") }, cleanButton { "Limpiar" }, revealButton { T ("Mostrar en carpeta") };
    juce::ListBox queueList;
};
} // namespace txs
