#pragma once

#include "AppContext.h"
#include "engine/TrackMatch.h"

namespace txs
{

/** «Cada uno en su pista, por el nombre» (0.67): que archivo va a que pista, para revisarlo y corregirlo antes de importar. */
class TrackMatchPanel : public juce::Component,
                        private juce::TableListBoxModel
{
public:
    using Done = std::function<void (std::vector<TrackMatch::Row>)>;
    static void show (AppContext&, std::vector<TrackMatch::Row>, double time, Done);

    TrackMatchPanel (AppContext&, std::vector<TrackMatch::Row>, double time, Done);

    void resized() override;
    const std::vector<TrackMatch::Row>& getRows() const     { return rows; }

    /** Lo mismo que elegir en el desplegable: 1 pista nueva, 2 no importar, 3 L y R por separado, 10 en adelante las pistas. */
    void choose (int row, int id);
    juce::TextButton accept { T ("Importar") }, cancel { T ("Cancelar") };

private:
    enum Column { file = 1, kind, track };
    enum { fresh = 1, skip = 2, split = 3, firstTrack = 10 };

    int getNumRows() override                                                       { return (int) rows.size(); }
    void paintRowBackground (juce::Graphics&, int row, int w, int h, bool) override;
    void paintCell (juce::Graphics&, int row, int column, int w, int h, bool) override;
    juce::Component* refreshComponentForCell (int row, int column, bool, juce::Component*) override;
    juce::String getCellTooltip (int row, int column) override;
    void check();
    void close();

    AppContext& ctx;
    std::vector<TrackMatch::Row> rows;
    juce::Array<te::AudioTrack*> tracks;            // la ventana es modal: no cambian mientras esta abierta
    Done done;
    juce::Label title, status;
    juce::TableListBox table;
};

} // namespace txs
