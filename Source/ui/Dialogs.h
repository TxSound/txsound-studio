#pragma once

#include "AppContext.h"

namespace txs
{

/** Pantalla de inicio: nueva sesion desde plantilla o abrir una reciente. */
class StartScreen : public juce::Component,
                    private juce::ListBoxModel
{
public:
    explicit StartScreen (AppContext&);

    void paint (juce::Graphics&) override;
    void resized() override;
    void refresh();

    std::function<void (const juce::String& name, const juce::String& templateId)> onCreate;
    std::function<void (const juce::File&)> onOpen;

private:
    int getNumRows() override;
    void paintListBoxItem (int row, juce::Graphics&, int w, int h, bool selected) override;
    void listBoxItemDoubleClicked (int row, const juce::MouseEvent&) override;

    void updateTemplateInfo();
    juce::Rectangle<int> leftPanel() const;
    juce::Rectangle<int> rightPanel() const;

    AppContext& ctx;
    juce::Image logo;
    juce::Label newTitle, nameLabel, templateLabel, templateInfo, recentTitle, locationLabel, locationPath;
    juce::TextEditor nameEditor;
    juce::ComboBox templateBox;
    juce::TextButton locationButton { T ("Cambiar…") };
    std::shared_ptr<juce::FileChooser> locationChooser;
    juce::TextButton createButton { T ("Crear sesión") }, openButton { T ("Abrir otra sesión…") },
                     openRecentButton { T ("Abrir") };
    juce::ListBox recentList;
    juce::StringArray recent;
};

namespace Dialogs
{
    enum class SettingsTab { audio = 0, plugins, shortcuts, licence };

    void showSettings (AppContext&, SettingsTab, std::function<void()> onShortcutProfileChanged);
    void showExport (AppContext&);
    void showAbout (AppContext&);
    void showShortcuts (AppContext&, const juce::String& profileId);
    void showLicence (juce::Component& around, AppContext&);

    /** Perfil de atajos guardado. */
    juce::String getShortcutProfile (te::Engine&);
    void setShortcutProfile (te::Engine&, const juce::String&);
}

} // namespace txs
