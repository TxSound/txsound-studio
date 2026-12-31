#pragma once

#include "AppContext.h"
#include "engine/Identify.h"
#include "engine/MediaPreview.h"

namespace txs
{
/** Que es cada audio (0.62; por pistas desde la 0.69): lo escucha por detras, lo reparte y lo ensena. Una fila por pista, que se
    abre para ver sus clips; lo dudoso, arriba. Cambiar el tipo mueve los clips: con el menu, o con T, V, L, R, M y E a todas las
    filas elegidas a la vez. */
class IdentifyPanel : public juce::Component, private juce::ListBoxModel, private juce::Timer
{
public:
    IdentifyPanel (AppContext&, const juce::String& profile);
    ~IdentifyPanel() override;

    void start();                                               // con el guion guardado en la sesion
    bool isRunning() const                                      { return listener.isRunning(); }
    void show (std::vector<Identify::Entry>);                   // aplica lo decidido y lo ensena
    void setRole (int entry, Identify::Role);
    void setRoles (std::vector<int> entries, Identify::Role);   // de una vez, un solo deshacer
    void joinPair();                                            // los dos elegidos, en uno estereo
    void separatePair();                                        // el elegido, en dos mono
    int accept();                                               // lo corregido, al perfil. Cuantos nombres ha aprendido
    const std::vector<Identify::Entry>& getEntries() const      { return entries; }
    juce::String getStatus() const                              { return status.getText(); }

    // Filas: una por pista y, si esta abierta, una por clip
    struct Row { te::EditItemID track; int entry = -1; };       // entry -1: la pista
    const std::vector<Row>& getRows() const                     { return rows; }
    void toggle (int row);
    std::vector<int> chosen() const;                            // los clips de las filas elegidas
    juce::ListBox& getList()                                    { return list; }
    MediaPreview& getPreview()                                  { return preview; }

    void resized() override;
    bool keyPressed (const juce::KeyPress&) override;
    bool isFor (const juce::File& s) const                      { return s == session; }

private:
    int getNumRows() override                                   { return (int) rows.size(); }
    void paintListBoxItem (int, juce::Graphics&, int w, int h, bool selected) override;
    void listBoxItemClicked (int, const juce::MouseEvent&) override;
    void listBoxItemDoubleClicked (int, const juce::MouseEvent&) override;
    void selectedRowsChanged (int) override;
    juce::String getTooltipForRow (int) override;
    void timerCallback() override;
    void showWhenFree();
    void openScript();
    void mountVersions();
    void rebuild();
    void play (int row);
    void askRole (int row);
    void sayCount();
    bool ready() const;
    bool isDoubt (const Identify::Entry&) const;
    std::vector<int> under (const Row&) const;

    AppContext& ctx;
    const juce::String profile;
    const juce::File session;
    Identify::Listener listener;
    std::vector<Identify::Entry> entries;
    std::optional<std::vector<Identify::Entry>> waiting;        // ya escuchado, y a la espera de que se cierre la entrega o acabe de exportar
    std::set<int> touched;                                      // los que ha cambiado el usuario
    std::vector<Row> rows;
    std::set<juce::uint64> opened;
    MediaPreview preview;
    int playing = -1;                                           // de entries
    juce::ListBox list;
    juce::Label status;
    juce::TextButton go { T ("Identificar audios") }, script { T ("Guion…") }, mount { T ("Montar las demás versiones") }, join { "Unir L y R" }, split { "Separar" }, ok { "Aceptar" };
};

} // namespace txs
