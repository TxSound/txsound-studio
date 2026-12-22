#pragma once

#include "AppContext.h"
#include "engine/Routing.h"
#include "engine/Sidechain.h"

namespace txs
{
/** Nuevo bus de llave para un plugin: nombre, que pistas le mandan su senal (envio a 0 dB) y si antes o despues del fader. */
inline void showNewKeyBus (te::Plugin& plugin)
{
    struct Sources : public juce::Component
    {
        explicit Sources (const juce::Array<te::AudioTrack*>& tracks)
        {
            for (auto t : tracks)
            {
                auto b = buttons.add (new juce::ToggleButton (t->getName()));
                b->setWantsKeyboardFocus (false);
                addAndMakeVisible (b);
                this->tracks.add (t);
            }

            setSize (360, juce::jmax (1, buttons.size()) * rowH);
        }

        void resized() override
        {
            for (int i = 0; i < buttons.size(); ++i)
                buttons[i]->setBounds (0, i * rowH, getWidth(), rowH);
        }

        const int rowH = 24;
        juce::OwnedArray<juce::ToggleButton> buttons;
        juce::Array<te::AudioTrack::Ptr> tracks;
    };

    /** La ventana es duena de la lista: se borran juntas. */
    struct Window : public juce::AlertWindow
    {
        Window (const juce::String& title, const juce::String& text, const juce::Array<te::AudioTrack*>& tracks)
            : juce::AlertWindow (title, text, juce::MessageBoxIconType::NoIcon), sources (tracks)
        {
            view.setViewedComponent (&sources, false);
            view.setScrollBarsShown (true, false);
            view.setSize (380, juce::jmin (sources.getHeight(), 10 * sources.rowH) + 4);
        }

        Sources sources;
        juce::Viewport view;
    };

    const auto candidates = Sidechain::keyBusCandidates (plugin);

    auto* w = new Window (T ("Nuevo bus de llave"),
        T ("Las pistas que se marquen mandan su señal al bus (un envío a 0 dB) y el bus hace de llave de ")
        + plugin.getName() + T (". El bus no suena: solo se oye puesto en solo."), candidates);
    auto* sources = &w->sources;

    int n = 1;
    for (auto t : te::getAudioTracks (plugin.edit))
        if (Routing::isKeyOnly (*t))
            ++n;

    w->addTextEditor ("name", n == 1 ? juce::String ("Llave") : "Llave " + juce::String (n), T ("Nombre"));
    w->addComboBox ("pre", { T ("Después del fader (post)"), T ("Antes del fader (pre)") }, T ("Envíos"));
    w->addTextBlock (candidates.isEmpty() ? T ("No hay pistas que puedan mandarle señal sin formar un bucle.")
                                          : T ("Pistas que mandan al bus:"));
    if (! candidates.isEmpty())
        w->addCustomComponent (&w->view);

    w->addButton (T ("Crear"), 1, juce::KeyPress (juce::KeyPress::returnKey));
    w->addButton (T ("Cancelar"), 0, juce::KeyPress (juce::KeyPress::escapeKey));

    te::Plugin::Ptr p (&plugin);

    w->enterModalState (true, juce::ModalCallbackFunction::create ([w, p, sources] (int result)
    {
        if (result != 1 || p->state.getParent() == juce::ValueTree())
            return;

        juce::Array<te::AudioTrack*> chosen;

        for (int i = 0; i < sources->buttons.size(); ++i)
            if (sources->buttons[i]->getToggleState() && sources->tracks[i] != nullptr)
                chosen.add (sources->tracks[i].get());

        const bool pre = w->getComboBoxComponent ("pre")->getSelectedItemIndex() == 1;
        juce::StringArray skipped;

        p->edit.getUndoManager().beginNewTransaction (T ("Nuevo bus de llave"));

        if (Sidechain::newKeyBus (*p, w->getTextEditorContents ("name").trim(), chosen, pre, &skipped) == nullptr)
            juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, T ("Nuevo bus de llave"),
                                                    T ("No se ha podido crear el bus (no quedan buses de efectos libres)."));
        else if (! skipped.isEmpty())
            juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, T ("Nuevo bus de llave"),
                                                    T ("Creado. Sin envío desde: ") + skipped.joinIntoString (", ")
                                                    + T (" (ya tienen todos sus envíos ocupados)."));
    }), true);
}

/** Elegir la llave (sidechain) de un plugin: una pista o un bus (FX, grupo o bus de llave). Las que formarian
    un bucle se ven, sin poder elegirse. */
inline juce::PopupMenu keyMenu (te::Plugin& plugin)
{
    juce::PopupMenu m;
    te::Plugin::Ptr p (&plugin);
    auto now = Sidechain::source (plugin);

    auto choose = [p] (te::AudioTrack::Ptr t)
    {
        p->edit.getUndoManager().beginNewTransaction (T ("Elegir llave"));
        Sidechain::setSource (*p, t.get());
    };

    m.addItem ("Ninguna", true, now == nullptr, [choose] { choose (nullptr); });

    auto addSection = [&] (const juce::String& title, auto&& wanted)
    {
        bool first = true;

        for (auto t : te::getAudioTracks (plugin.edit))
        {
            if (t == plugin.getOwnerTrack() || ! wanted (*t))
                continue;

            if (std::exchange (first, false))
                m.addSectionHeader (title);

            const bool loop = Sidechain::createsLoop (plugin, *t);
            m.addItem (t->getName() + (loop ? " (bucle)" : ""), ! loop || t == now, t == now, [choose, t = te::AudioTrack::Ptr (t)] { choose (t); });
        }
    };

    addSection (T ("Buses de llave"), [] (te::AudioTrack& t) { return Routing::isKeyOnly (t); });
    addSection (T ("Pistas"), [] (te::AudioTrack& t) { return Routing::isSourceTrack (t); });
    addSection (T ("Grupos y FX"), [] (te::AudioTrack& t) { return ! Routing::isSourceTrack (t) && ! Routing::isKeyOnly (t); });

    m.addSeparator();
    m.addItem (T ("Nuevo bus de llave…"), Sidechain::canReceive (plugin), false, [p] { showNewKeyBus (*p); });
    return m;
}
} // namespace txs
