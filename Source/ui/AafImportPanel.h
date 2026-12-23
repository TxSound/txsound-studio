#pragma once

#include "AppContext.h"
#include "engine/AafImport.h"

namespace txs
{

/** Importar un AAF (S4): que trae, que audio falta y donde colocarlo. */
class AafImportPanel : public juce::Component
{
public:
    struct Options
    {
        Aaf::Placement where;
        bool copy = true;                       // el audio de fuera, a la carpeta de la sesion
    };

    AafImportPanel (AppContext&, std::shared_ptr<Aaf::Document>);

    void resized() override;

    Options getOptions() const;
    std::function<void (Options)> onImport;

    /** Busca lo que falta en esa carpeta y pone al dia la lista. */
    void searchIn (const juce::File& folder);

    /** «3 pistas · 12 clips · 0:42 · 25 fps · TC 10:00:00:00 · Adobe Premiere Pro». */
    static juce::String describe (const Aaf::Document&);

private:
    void refresh();
    void chooseFolder();

    AppContext& ctx;
    std::shared_ptr<Aaf::Document> doc;
    double origin = 0.0;
    juce::Label name, details, missing, positionLabel, warning;
    juce::TextEditor list;
    juce::TextButton search, import, cancel;
    juce::ToggleButton copy, video, markers;
    juce::ComboBox position;
};

namespace AafImport
{
    /** Elige el archivo y lo importa. onVideo: si ha traido un video (para ensenar su ventana). */
    void choose (AppContext&, std::function<void()> onVideo);
    void show (AppContext&, const juce::File&, std::function<void()> onVideo);
}

} // namespace txs
