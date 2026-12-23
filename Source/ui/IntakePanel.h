#pragma once

#include "AppContext.h"
#include "engine/Intake.h"

namespace txs
{
/** Proyecto desde una carpeta o un zip (0.48): que trae, con que nombre, con que plantilla y como se reparte. */
class IntakePanel : public juce::Component
{
public:
    struct Options { juce::String name, templateId, profile; };

    IntakePanel (AppContext&, const Intake::Contents&);

    void resized() override;
    Options getOptions() const;
    std::function<void (Options)> onCreate;

private:
    AppContext& ctx;
    const Intake::Contents contents;
    juce::Label title, found, nameLabel, templateLabel, sortLabel, note;
    juce::TextEditor name;
    juce::ComboBox templates, sorting;
    juce::StringArray ids;
    juce::TextButton create { T ("Crear") }, cancel { T ("Cancelar") };
};

namespace IntakeUi
{
    struct Hooks
    {
        std::function<juce::Result (const IntakePanel::Options&)> createSession;      // la deja abierta
        std::function<void()> onVideo;                                                // ensenar la ventana de video
        std::function<void (const juce::String&)> onDone;                             // resumen de lo que se ha hecho
    };

    /** Pregunta si carpeta o zip, y lo abre. */
    void choose (AppContext&, juce::Component& nextTo, Hooks);
    void show (AppContext&, const juce::File&, Hooks);

    /** Con la sesion ya creada: saca el zip, y pone el AAF (o los audios sueltos) y el video. */
    void bring (AppContext&, const Intake::Contents&, const juce::String& profile, Hooks);
}
} // namespace txs
