#pragma once

#include "AppContext.h"
#include "engine/ScriptPlan.h"

namespace txs
{
/** El guion entendido (0.62): lo que se ha sacado de el, antes de usarlo. Se corrigen varias lineas a la vez: se eligen y se pulsa
    el tipo (o T, L y N). */
class ScriptPlanPanel : public juce::Component, private juce::ListBoxModel
{
public:
    ScriptPlanPanel (AppContext&, const juce::String& source, ScriptPlan::Plan);

    std::function<void (std::optional<ScriptPlan::Plan>)> onClose;      // nada: sin guion. Se llama una vez, tambien al cerrar la ventana
    ~ScriptPlanPanel() override;

    void resized() override;
    bool keyPressed (const juce::KeyPress&) override;

    ScriptPlan::Plan plan() const;
    void setUse (ScriptPlan::Use);          // a las elegidas
    void setSeconds (int);
    void setVersion (int);
    juce::ListBox list;
    juce::TextEditor title, durations;
    juce::ComboBox versions;

private:
    int getNumRows() override               { return (int) now.lines.size(); }
    void paintListBoxItem (int, juce::Graphics&, int w, int h, bool selected) override;
    void selectedRowsChanged (int) override;
    void change (const std::function<void (ScriptPlan::Line&)>&);
    void refresh();
    void close (std::optional<ScriptPlan::Plan>);

    AppContext& ctx;
    ScriptPlan::Plan now;
    juce::Label titleLabel, durationsLabel, versionsLabel, info, warnings;
    juce::TextButton totales { "Totales (T)" }, narration { T ("Locución (L)") }, silent { "No hablado (N)" }, seconds { T ("Duración…") }, version { T ("Versión…") },
                     apply { "Usar este guion" }, skip { "Seguir sin guion" };
};

namespace ScriptPlanUi
{
    /** Lee el guion con los formatos aprendidos del perfil. */
    juce::Result read (const juce::File&, const juce::String& profile, ScriptPlan::Plan&);

    /** Lo ensena; al aceptar, aprende de lo corregido en ese perfil. */
    void show (AppContext&, const juce::String& source, const juce::String& profile, ScriptPlan::Plan, std::function<void (std::optional<ScriptPlan::Plan>)>);

    /** Guarda lo que se ha corregido. false si no habia nada nuevo. */
    bool learn (const juce::String& profile, const ScriptPlan::Plan& asRead, const ScriptPlan::Plan& corrected);

    /** Con la sesion, sin deshacer: el plan y las lineas para la pista de textos. */
    void store (te::Edit&, const ScriptPlan::Plan&);
    std::optional<ScriptPlan::Plan> stored (const te::Edit&);
}
} // namespace txs
