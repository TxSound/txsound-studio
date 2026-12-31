#pragma once

#include "AppContext.h"
#include "engine/Delivery.h"
#include "engine/SessionGuard.h"

namespace txs
{
/** Entrega completa (0.73): la plantilla, lo que va a salir con sus avisos y un boton que lo hace todo. Al acabar, el zip y un borrador
    de correo. Studio no envia ni sube nada. */
class DeliveryPanel : public juce::Component, private juce::ListBoxModel
{
public:
    explicit DeliveryPanel (AppContext&);
    ~DeliveryPanel() override;

    void setTemplate (int index);                               // la de la lista
    const Delivery::Template& getTemplate() const               { return current; }
    const Delivery::Plan& getPlan() const                       { return plan; }
    juce::String getReport() const                              { return report.getText(); }
    void setFolder (const juce::File&);
    void deliver();
    static bool isOpen()                                        { return open > 0; }
    juce::URL mail() const;                                     // lo que abriria «Preparar el correo»

    void resized() override;
    void paint (juce::Graphics& g) override                     { g.fillAll (juce::Colour (0xff1b1e23)); }

    juce::ListBox list;
    juce::TextEditor promo, link;

private:
    /** Como se llama cada pista al entregarla. */
    struct Names : public juce::Component
    {
        struct Line { juce::Label track; juce::TextEditor name; };
        void resized() override;
        std::vector<std::unique_ptr<Line>> lines;
        static constexpr int rowHeight = 28;
    };
    struct Shown { juce::String title; int row = -1; };         // una carpeta o una fila del plan

    int getNumRows() override                                   { return (int) shown.size(); }
    void paintListBoxItem (int, juce::Graphics&, int w, int h, bool selected) override;
    juce::String getTooltipForRow (int) override;
    void fillTemplates (const juce::String& label);
    void fillNames();
    void refresh();
    void remember();
    void saveTemplate();
    void chooseFolder();
    juce::File sessionFile() const                              { return ctx.studio.getSessionFile(); }

    AppContext& ctx;
    static inline int open = 0;
    std::vector<Delivery::Template> all;
    Delivery::Template current;
    Delivery::Plan plan;
    Delivery::Result last;
    std::vector<Shown> shown;
    juce::File destination;
    bool closed = false, busy = false;

    juce::Label templateLabel, promoLabel, folderLabel, folder, listLabel, namesLabel, linkLabel, summary;
    juce::ComboBox choice;
    juce::TextButton save { T ("Guardar como…") }, change { T ("Cambiar…") }, go { "Entregar" }, reveal { "Mostrar en carpeta" }, write { "Preparar el correo" };
    juce::ToggleButton replace { T ("Sustituir la entrega anterior") }, onlyLongest { T ("Pista de versiones, solo en la duración más larga") };
    Names names;
    juce::Viewport namesView;
    juce::TextEditor report;
    std::unique_ptr<juce::FileChooser> chooser;
    SessionGuard guard { [this] { closed = true; shown.clear(); list.updateContent(); setEnabled (false); } };
};
} // namespace txs
