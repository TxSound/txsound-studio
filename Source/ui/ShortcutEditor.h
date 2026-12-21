#pragma once

#include "AppContext.h"

namespace txs
{

/**
    Ajustes > Atajos: elegir perfil y, en los propios, cambiar cualquier tecla. Tocar un atajo de un perfil de fabrica
    crea antes una copia propia y trabaja sobre ella.
*/
class ShortcutEditor : public juce::Component,
                       private juce::TableListBoxModel
{
public:
    ShortcutEditor (AppContext&, std::function<void()> onChanged);
    ~ShortcutEditor() override;

    void resized() override;

    /** Asigna una tecla a la orden (lo que hace la captura al pulsar). */
    void assign (juce::CommandID, const juce::KeyPress&);
    juce::String profileId() const                      { return current; }

private:
    class Capture;
    struct Row { juce::CommandID cmd; juce::String category, name, keys; };

    int getNumRows() override                           { return (int) rows.size(); }
    void paintRowBackground (juce::Graphics&, int, int, int, bool) override;
    void paintCell (juce::Graphics&, int row, int column, int w, int h, bool) override;
    void cellDoubleClicked (int row, int, const juce::MouseEvent&) override;
    void selectedRowsChanged (int) override             { updateButtons(); }

    void fillProfiles();
    void choose (const juce::String& id);
    bool ensureOwn();
    void changed();
    void refresh();
    void updateButtons();
    void askName (const juce::String& title, const juce::String& initial, std::function<void (const juce::String&)>);
    void capture();
    juce::CommandID selected() const;

    AppContext& ctx;
    std::function<void()> onChanged;
    juce::String current;
    std::vector<Row> rows;

    juce::Label label { {}, T ("Perfil") }, hint;
    juce::ComboBox profile;
    juce::TextButton copyButton { T ("Nuevo perfil…") }, renameButton { T ("Cambiar nombre…") }, removeButton { T ("Eliminar") },
                     importButton { T ("Importar…") }, exportButton { T ("Exportar…") },
                     assignButton { T ("Asignar tecla…") }, clearButton { T ("Quitar sus teclas") }, restoreButton { T ("Las del original") };
    juce::TextEditor search;
    juce::TableListBox table;
    std::unique_ptr<Capture> capturing;
    std::unique_ptr<juce::FileChooser> chooser;
};

} // namespace txs
