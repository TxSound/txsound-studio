#pragma once

#include "AppContext.h"
#include "engine/ScriptPlan.h"
#include "engine/VersionName.h"

namespace txs
{
/** El guion entendido (0.62): lo que se ha sacado de el, antes de usarlo. Se corrigen varias lineas a la vez: se eligen y se pulsa
    el tipo (o T, L y N). */
class ScriptPlanPanel : public juce::Component, private juce::ListBoxModel
{
public:
    ScriptPlanPanel (AppContext&, const juce::String& source, ScriptPlan::Plan, VersionName::Rules = VersionName::factory());

    std::function<void (std::optional<ScriptPlan::Plan>)> onClose;      // nada: sin guion. Se llama una vez, tambien al cerrar la ventana
    ~ScriptPlanPanel() override;

    void resized() override;
    bool keyPressed (const juce::KeyPress&) override;

    ScriptPlan::Plan plan() const;
    void setUse (ScriptPlan::Use);          // a las elegidas
    void setSeconds (int);
    void setVersion (int);                  // si es una mas que las que hay, la anade
    void setName (int version, const juce::String&);
    void showAll (bool);                    // de entrada, solo las lineas dudosas
    const std::vector<int>& getShown() const    { return shown; }
    juce::ListBox list;
    juce::TextEditor title, durations;
    juce::ComboBox versions;

private:
    int getNumRows() override               { return (int) shown.size(); }
    void paintListBoxItem (int, juce::Graphics&, int w, int h, bool selected) override;
    void selectedRowsChanged (int) override;
    void change (const std::function<void (ScriptPlan::Line&)>&);
    void refresh();
    void rebuildNames();
    void close (std::optional<ScriptPlan::Plan>);

    AppContext& ctx;
    ScriptPlan::Plan now;
    const VersionName::Rules rules;
    std::vector<int> shown;                 // de cada fila, su linea
    bool all = false;

    /** Una fila por version: su frase y su nombre, que se puede corregir. */
    struct NameRow : public juce::Component
    {
        juce::Label number, phrase;
        juce::TextEditor name;
        bool typed = false;
        NameRow()                           { for (juce::Component* c : { (juce::Component*) &number, (juce::Component*) &phrase, (juce::Component*) &name }) addAndMakeVisible (c); }
        void resized() override             { auto r = getLocalBounds().reduced (0, 2); number.setBounds (r.removeFromLeft (34)); name.setBounds (r.removeFromRight (230)); phrase.setBounds (r); }
    };
    juce::OwnedArray<NameRow> names;
    juce::Component namesHolder;
    juce::Viewport namesView;
    juce::Label namesLabel, clear;
    juce::Label titleLabel, durationsLabel, versionsLabel, info, warnings;
    juce::TextButton totales { "Totales (T)" }, narration { T ("Locución (L)") }, silent { "No hablado (N)" }, seconds { T ("Duración…") }, version { T ("Versión…") },
                     every { T ("Ver todas las líneas") }, apply { "Usar este guion" }, skip { "Seguir sin guion" };
};

namespace ScriptPlanUi
{
    /** Lee el guion con los formatos aprendidos del perfil. */
    juce::Result read (const juce::File&, const juce::String& profile, ScriptPlan::Plan&);

    /** Lo ensena; al aceptar, aprende de lo corregido en ese perfil. */
    void show (AppContext&, const juce::String& source, const juce::String& profile, ScriptPlan::Plan, std::function<void (std::optional<ScriptPlan::Plan>)>);

    /** Guarda lo que se ha corregido. false si no habia nada nuevo. */
    bool learn (const juce::String& profile, const ScriptPlan::Plan& asRead, const ScriptPlan::Plan& corrected);

    /** Los nombres de las versiones, con las reglas del perfil. Los que ya hay no se tocan. */
    void nameVersions (ScriptPlan::Plan&, const juce::String& profile);

    /** Con la sesion, sin deshacer: el plan y las lineas para la pista de textos. */
    void store (te::Edit&, const ScriptPlan::Plan&);
    std::optional<ScriptPlan::Plan> stored (const te::Edit&);
}
} // namespace txs
