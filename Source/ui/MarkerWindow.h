#pragma once

#include "AppContext.h"
#include "engine/SessionGuard.h"
#include "engine/Markers.h"

namespace txs
{
/** Ficha de un marcador: nombre, TC (inicio y, si es de ciclo, final) y anotacion. */
void editMarker (AppContext&, te::MarkerClip&, std::function<void()> onDone = {});

/** Lista de marcadores (como Memory Locations de Pro Tools y la ventana de marcadores de Nuendo). No es modal: se
    puede seguir editando con ella abierta. Lee la sesion en cada refresco, asi que sobrevive a cerrarla. */
class MarkerList : public juce::Component, private juce::TableListBoxModel, private juce::Timer
{
public:
    explicit MarkerList (AppContext&);

    void resized() override;
    void paint (juce::Graphics& g) override     { g.fillAll (juce::Colour (0xff1b1e23)); }

private:
    enum Column { number = 1, start, end, name, note, colour };

    int getNumRows() override                   { return markers.size(); }
    void paintRowBackground (juce::Graphics&, int row, int w, int h, bool selected) override;
    void paintCell (juce::Graphics&, int row, int column, int w, int h, bool selected) override;
    void cellDoubleClicked (int row, int column, const juce::MouseEvent&) override;
    void cellClicked (int row, int column, const juce::MouseEvent&) override;
    juce::String getCellTooltip (int row, int column) override;
    void selectedRowsChanged (int) override     { updateButtons(); }
    void timerCallback() override;

    te::MarkerClip* at (int row) const          { return juce::isPositiveAndBelow (row, markers.size()) ? markers[row].get() : nullptr; }
    te::MarkerClip* selected() const            { return table.getNumSelectedRows() == 1 ? at (table.getSelectedRow()) : nullptr; }
    juce::Array<te::MarkerClip*> allSelected() const;
    void updateButtons();

    AppContext& ctx;
    juce::ComboBox filter, format;
    juce::Label formatLabel { {}, T ("Tiempo en") };
    juce::TableListBox table;
    juce::ReferenceCountedArray<te::MarkerClip> markers;
    juce::String signature = "-";
    SessionGuard guard { [this] { timerCallback(); } };
    juce::TextButton addButton { T ("Nuevo") }, addCycleButton { T ("Nuevo de ciclo") }, gotoButton { T ("Ir") }, editButton { T ("Editar…") },
                     deleteButton { T ("Eliminar") }, exportButton { T ("Exportar…") };
};
} // namespace txs
