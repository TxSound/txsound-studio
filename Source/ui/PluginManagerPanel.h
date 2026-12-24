#pragma once

#include "AppContext.h"
#include "engine/PluginScan.h"

namespace txs
{
/** Ajustes > Plugins (0.50): los que hay, cuales estan activos y buscar los nuevos. */
class PluginManagerPanel : public juce::Component, private juce::TableListBoxModel, private juce::ChangeListener
{
public:
    explicit PluginManagerPanel (AppContext&);
    ~PluginManagerPanel() override;

    void resized() override;
    void paint (juce::Graphics&) override;

    struct Row { juce::String id, name, maker, type, state, file; bool on = true, failed = false; };
    const std::vector<Row>& shown() const           { return rows; }
    void setEnabled (int row, bool on);
    void setFilter (const juce::String&, int which);     // 0 todos, 1 activos, 2 desactivados
    PluginScan& getScan()                           { return scan; }
    juce::String statusText() const                 { return status.getText(); }

    /** «No han pasado la búsqueda y quedan desactivados: ...» */
    static juce::String describe (const PluginScan::Result&);

private:
    enum Column { active = 1, name, maker, type, state };
    int getNumRows() override                       { return (int) rows.size(); }
    void paintRowBackground (juce::Graphics&, int row, int w, int h, bool selected) override;
    void paintCell (juce::Graphics&, int row, int column, int w, int h, bool selected) override;
    void cellClicked (int row, int column, const juce::MouseEvent&) override;
    void cellDoubleClicked (int row, int, const juce::MouseEvent&) override;
    void sortOrderChanged (int column, bool forwards) override;
    juce::String getCellTooltip (int row, int column) override;
    void changeListenerCallback (juce::ChangeBroadcaster*) override     { rebuild(); }
    void rebuild();
    void begin (bool everything, juce::StringArray files = {});
    void progress();
    void finished (const PluginScan::Result&);
    void chooseFolders();

    AppContext& ctx;
    te::Engine& engine;
    PluginScan scan;
    std::vector<Row> rows;
    int sortColumn = name;
    bool forwards = true;
    double done = 0.0;
    juce::TextEditor search;
    juce::ComboBox which;
    juce::TableListBox table;
    juce::TextButton find { T ("Buscar plugins nuevos") }, again { T ("Volver a mirarlos todos") }, folders { T ("Carpetas…") }, skip { T ("Saltar este") }, cancel { T ("Cancelar") };
    juce::ProgressBar bar { done };
    juce::Label status;
};
} // namespace txs
