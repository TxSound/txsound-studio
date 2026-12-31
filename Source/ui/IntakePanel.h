#pragma once

#include "AppContext.h"
#include "engine/Intake.h"
#include "engine/SessionFormat.h"
#include "engine/ScriptPlan.h"

namespace txs
{
/** Proyecto desde una carpeta o un zip (0.48): que trae, con que nombre, con que plantilla y como se reparte. */
class IntakePanel : public juce::Component
{
public:
    struct Options { juce::String name, templateId, profile; int versions = 1; SessionFormat::Format format; };       // versions: si no lo dice un guion

    IntakePanel (AppContext&, const Intake::Contents&);

    void resized() override;
    Options getOptions() const;
    std::function<juce::Result (Options)> onCreate;      // si falla, la ventana sigue abierta para corregirlo
    std::function<void (Options)> onCreated;

private:
    AppContext& ctx;
    const Intake::Contents contents;
    juce::Label title, found, nameLabel, templateLabel, sortLabel, versionsLabel, note;
    juce::TextEditor name;
    juce::ToggleButton dateFirst { T ("Con fecha") };
    juce::ComboBox templates, sorting, versions, rate;
    juce::Label rateLabel;
    int bits = 24;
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

        /** Ensena el guion entendido y sigue con el corregido, o sin guion. Sin ella, se usa tal como se ha leido. */
        std::function<void (const juce::String& file, const juce::String& profile, ScriptPlan::Plan, std::function<void (std::optional<ScriptPlan::Plan>)>)> checkScript;
    };

    /** Pregunta si carpeta o zip, y lo abre. */
    void choose (AppContext&, juce::Component& nextTo, Hooks);
    void show (AppContext&, const juce::File&, Hooks);

    /** Con la sesion ya creada: saca el zip, y pone el AAF (o los audios sueltos) y el video. */
    void bring (AppContext&, const Intake::Contents&, const juce::String& profile, Hooks, int versions = 1);
}
} // namespace txs
