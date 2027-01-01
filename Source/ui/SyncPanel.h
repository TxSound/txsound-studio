#pragma once

#include "AppContext.h"
#include "engine/ClipSync.h"
#include "engine/MediaPreview.h"
#include "engine/SessionGuard.h"
#include "engine/SessionFormat.h"
#include "engine/ClipGain.h"

namespace txs
{
/** Ventana Sincronizar tomas (0.68): cual manda, cuanto hay que mover las demas y con que seguridad. Nada cambia hasta Aplicar,
    que es un solo deshacer. Se calcula en segundo plano. */
class SyncPanel : public juce::Component,
                  private juce::TableListBoxModel,
                  private juce::Timer
{
public:
    static void show (AppContext&, const juce::Array<te::AudioClipBase*>&);
    static SyncPanel* active();
    ~SyncPanel() override;

    struct Row
    {
        ClipSync::Source source;
        SyncFinder::Result result;
        bool done = false, use = false;
        double start = 0.0, by = 0.0;           // donde empezaria y cuanto se mueve
    };

    const std::vector<Row>& getRows() const     { return rows; }
    int getMaster() const                       { return master; }
    bool isBusy() const                         { return job != nullptr; }
    juce::String getStatus() const              { return status.getText(); }

    void setMaster (int row);
    void setUse (int row, bool);
    void listen (bool sides);                   // otra vez: para
    void apply();
    void close();

    juce::ComboBox where, point;
    juce::ToggleButton company, fixDrift, fixPolarity;
    juce::TextButton both, sides, accept, cancel;

    void resized() override;
    void paint (juce::Graphics&) override;

private:
    enum Column { rules = 1, name, tc, ms, samples, polarity, trust, drift, use };
    enum class Work { analyse, fix, preview };

    /** Lo que se hace en segundo plano. La ventana solo mira los atomicos hasta que done. */
    struct Job
    {
        Work work = Work::analyse;
        std::atomic<bool> cancel { false }, done { false };
        std::atomic<double> progress { 0.0 };
        std::atomic<int> current { -1 };
        std::vector<SyncFinder::Result> results;
        std::map<int, juce::File> fixed;
        juce::Result outcome { juce::Result::ok() };
        juce::File file;
    };

    SyncPanel (AppContext&, const juce::Array<te::AudioClipBase*>&);
    void analyse();
    void start (std::shared_ptr<Job>, std::function<void (Job&)>);
    void stopWork();
    void place();                               // donde va cada uno, con la sesion como esta ahora
    void finish (const std::map<int, juce::File>& fixed);
    void refresh();
    bool fixes (int row) const;                 // se le va a corregir la deriva
    juce::String explain (int row) const;
    te::AudioClipBase* clipOf (int row) const;

    void timerCallback() override;
    int getNumRows() override                   { return (int) rows.size(); }
    void paintRowBackground (juce::Graphics&, int, int, int, bool) override;
    void paintCell (juce::Graphics&, int, int, int, int, bool) override;
    void cellClicked (int, int, const juce::MouseEvent&) override;
    void selectedRowsChanged (int) override     { refresh(); }
    juce::String getCellTooltip (int, int) override;

    AppContext& ctx;
    te::Edit* edit;
    std::vector<Row> rows;
    int master = 0;
    juce::String left;                          // los clips que no se han podido usar
    std::shared_ptr<Job> job;
    MediaPreview preview;
    juce::File heard;
    SessionGuard guard { [this] { close(); edit = nullptr; } };      // la ventana se borra un momento despues
    bool closed = false;

    juce::Label title, whereLabel, pointLabel, detail, status;
    juce::TableListBox table;
    double shown = 0.0;
    juce::ProgressBar bar { shown };
    juce::ThreadPool pool { 1 };                // el ultimo: se destruye el primero y espera a que acabe
};
} // namespace txs
