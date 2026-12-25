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
        juce::String profile;                   // reparto automatico con este perfil; vacio: pista a pista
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
    /** Las pistas del AAF y a donde va cada una. */
    struct Row { size_t track = 0; std::unique_ptr<juce::Label> name; std::unique_ptr<juce::ComboBox> to; };
    std::vector<Row> rows;
    std::vector<te::EditItemID> existing;       // las de la sesion que pueden llevar clips, por orden
    juce::Component rowHolder;
    juce::Viewport rowView;
    juce::TextButton byName;
    juce::Label rowNote;
    void buildRows();
    void rowChanged();
    void layoutRows();

    void refresh();
    void chooseFolder();
    void updateStart();                         // donde empezara, o por que no vale lo escrito

    AppContext& ctx;
    std::shared_ptr<Aaf::Document> doc;
    std::optional<double> startTime;            // instante de la linea de tiempo
    juce::String rateNote;                      // si los fps no son los de la sesion
    juce::Label name, details, missing, positionLabel, startLabel, startNote, warning;
    juce::TextEditor list, start;
    juce::TextButton search, import, cancel, fromAaf;
    juce::ToggleButton copy, video, markers;
    juce::ComboBox position, sorting;
    juce::Label sortLabel, sortNote;
};

namespace AafImport
{
    /** Elige el archivo y lo importa. onVideo: si ha traido un video (para ensenar su ventana). */
    void choose (AppContext&, std::function<void()> onVideo);
    void show (AppContext&, const juce::File&, std::function<void()> onVideo);

    /** Como ha ido. sorted: que hay en cada pista, con reparto automatico. */
    struct Outcome
    {
        bool ok = false, cancelled = false;
        juce::String error, sorted;
        juce::StringArray warnings;
        juce::File report;
    };

    /** Sin preguntar nada ni ensenar avisos: los da onDone, que se llama siempre, menos si se ha cambiado de sesion. */
    void start (AppContext&, std::shared_ptr<Aaf::Document>, AafImportPanel::Options, std::function<void (const Outcome&)> onDone);
}

} // namespace txs
