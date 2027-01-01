#pragma once

#include "AppContext.h"
#include "ConnectPanel.h"

namespace txs
{

/** Pantalla de inicio: nueva sesion desde plantilla o abrir una reciente. */
class StartScreen : public juce::Component,
                    public juce::FileDragAndDropTarget,
                    private juce::ListBoxModel
{
public:
    explicit StartScreen (AppContext&);
    ~StartScreen() override;

    void paint (juce::Graphics&) override;
    void resized() override;
    void refresh();

    /** rateId = tc::Rate::id; startTc = lo escrito en «Inicio (TC)». */
    std::function<void (const juce::String& name, const juce::String& templateId,
                        const juce::String& rateId, const juce::String& startTc, const StudioEngine::Sound&)> onCreate;
    std::function<void (const juce::File&)> onOpen;
    std::function<void()> onGuide;
    std::function<void (const juce::File&)> onFolder;           // proyecto desde carpeta o zip; sin archivo, se elige

    bool isInterestedInFileDrag (const juce::StringArray&) override;
    void filesDropped (const juce::StringArray&, int, int) override;
    juce::TextButton& getFolderButton()                         { return folderButton; }

    /** Lee el material en otro hilo y propone el formato. */
    void propose (const juce::Array<juce::File>&);
    bool isProposing() const                                    { return proposing; }
    StudioEngine::Sound getSound() const;

    juce::String getSessionName() const;                        // con la fecha delante, si se ha pedido
    void chooseTemplate (const juce::String& templateId);       // desde el Asistente guiado

private:
    int getNumRows() override;
    void paintListBoxItem (int row, juce::Graphics&, int w, int h, bool selected) override;
    void listBoxItemDoubleClicked (int row, const juce::MouseEvent&) override;

    void readMaterial();                                        // elige archivos o una carpeta y propone el formato
    struct Material;
    void showProposal (const Material&);
    void updateTemplateInfo();
    void fillTemplates();
    juce::StringArray templateIds;                              // las propias, despues de las de Studio
    int headHeight() const          { return getHeight() < 640 ? 58 : 90; }      // ventana pequena: el logo cede sitio
    juce::Rectangle<int> leftPanel() const;
    juce::Rectangle<int> rightPanel() const;

    AppContext& ctx;
    juce::Image logo;
    juce::Label newTitle, nameLabel, templateLabel, templateInfo, recentTitle, locationLabel, locationPath, rateLabel, startLabel;
    juce::ComboBox rateBox, soundRate, soundBits, panLaw;
    juce::Label panHelp;                                        // que hace la ley elegida
    juce::Label soundLabel, bitsLabel, panLabel;
    juce::TextButton materialButton { T ("Según el material…") };
    juce::ComboBox startUnit;                                   // el inicio, en timecode o en compases (0.73)
    juce::ToggleButton dateFirst { T ("Fecha delante") };
    juce::TextEditor startEditor;
    juce::TextEditor nameEditor;
    juce::ComboBox templateBox;
    juce::TextButton locationButton { T ("Cambiar…") };
    std::shared_ptr<juce::FileChooser> locationChooser;
    juce::TextButton guideButton { T ("Guíame paso a paso") };
    ConnectButton connectButton { ctx };                                    // entre un proyecto y otro, la conexion sigue
    juce::TextButton folderButton { T ("Desde carpeta o zip…") };
    juce::TextButton createButton { T ("Crear sesión") }, openButton { T ("Abrir otra sesión…") },
                     openRecentButton { T ("Abrir") };
    juce::ListBox recentList;
    juce::StringArray recent;

    bool proposing = false;
    std::atomic<bool> stopReading { false };
    juce::ThreadPool reader { 1 };                              // lo ultimo: se para antes de soltar lo demas
};

namespace Dialogs
{
    enum class SettingsTab { audio = 0, plugins, shortcuts, controllers, meters, look };

    void showSettings (AppContext&, SettingsTab, std::function<void()> onShortcutProfileChanged);

    /** Exportar. Si hay algo seleccionado se puede elegir; con isRange (un tramo marcado) se propone. */
    void showExport (AppContext&, double selectionStart, double selectionEnd, bool isRange);
    void showDelivery (AppContext&);                            // 0.73
    void showExportCycle (AppContext&, te::MarkerClip&);
    void showAbout (AppContext&);
    void showShortcuts (AppContext&, const juce::String& profileId);

    /** Frecuencia (fps) e inicio de TC de la sesion abierta. */
    void showSessionTimecode (AppContext&);

    /** Lista de marcadores de la sesion (ir, editar, anotar, exportar, eliminar). */
    void showMarkers (AppContext&);
    bool isShowingMarkers();
    extern std::function<void()> onMarkersClosed;

    /** Crear varias pistas de cualquier tipo a la vez. */
    void showNewTracks (AppContext&, std::function<void (te::AudioTrack*)> onCreated);

    /** Perfil de atajos guardado. */
    juce::String getShortcutProfile (te::Engine&);
    void setShortcutProfile (te::Engine&, const juce::String&);
}

} // namespace txs
