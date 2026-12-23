#pragma once

#include "engine/InputMonitor.h"
#include "engine/TrackHelpers.h"
#include "engine/Routing.h"
#include "AppContext.h"

namespace txs
{

/** Altavoz de una pista de audio: que se oye, la entrada o lo grabado. Clic: Auto o Entrada; clic derecho: los tres modos.
    Relleno en ambar: Entrada. Con ondas verdes: Auto, y ahora mismo se oye la entrada. Tachado: sin escucha. */
class InputMonitorButton : public juce::Button
{
public:
    explicit InputMonitorButton (te::AudioTrack& t) : juce::Button (T ("Escuchar la entrada")), track (&t)
    {
        setWantsKeyboardFocus (false);
        HelpCatalog::tag (*this, "track.monitor");
        update();
    }

    std::function<juce::Array<te::AudioTrack*>()> peers;        // las pistas a las que afecta (varias elegidas)

    void update()
    {
        const auto m = InputMonitor::mode (*track);
        const bool h = InputMonitor::isHeard (*track);

        if (std::exchange (mode, m) != m || std::exchange (heard, h) != h)
            repaint();
    }

    void choose (InputMonitor::Mode m)
    {
        for (auto t : peers ? peers() : juce::Array<te::AudioTrack*> { track.get() })
            if (canMonitor (*t))
                InputMonitor::setMode (*t, m);

        update();
    }

    static bool canMonitor (te::AudioTrack& t)
    {
        return ! TrackHelpers::isInstrumentTrack (t) && Routing::isSourceTrack (t);
    }

    juce::PopupMenu buildMenu()
    {
        using M = InputMonitor::Mode;
        juce::PopupMenu m;
        m.addSectionHeader (T ("Qué se oye en la pista"));
        auto add = [&] (const juce::String& text, M v)
        {
            m.addItem (text, true, mode == v, [safe = juce::Component::SafePointer<InputMonitorButton> (this), v] { if (safe != nullptr) safe->choose (v); });
        };
        add (T ("Auto: armada, la entrada en parada y al grabar; lo grabado al reproducir"), M::automatic);
        add (T ("Entrada: siempre la entrada, aunque no esté armada"), M::input);
        add (T ("Sin escucha: ya se oye por la tarjeta"), M::off);
        return m;
    }

private:
    using juce::Button::clicked;
    void clicked (const juce::ModifierKeys&) override
    {
        choose (mode == InputMonitor::Mode::input ? InputMonitor::Mode::automatic : InputMonitor::Mode::input);
    }

    void mouseDown (const juce::MouseEvent& e) override
    {
        if (e.mods.isPopupMenu()) buildMenu().showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this));
        else                      juce::Button::mouseDown (e);
    }

    void paintButton (juce::Graphics& g, bool over, bool down) override
    {
        const bool in = mode == InputMonitor::Mode::input;
        const juce::Colour amber (0xffe8a23a), green (0xff4caf6a);
        auto r = getLocalBounds().toFloat().reduced (0.5f);
        const auto fill = in ? amber : juce::Colour (0xff2c3037);
        g.setColour (fill.brighter (down ? 0.25f : over ? 0.12f : 0.0f));
        g.fillRoundedRectangle (r, 6.0f);
        g.setColour (in ? amber.brighter (0.3f) : heard ? green : juce::Colour (0xff0b0d10));
        g.drawRoundedRectangle (r, 6.0f, heard && ! in ? 1.5f : 1.0f);

        // El altavoz, en una caja de 16 x 12
        auto b = r.withSizeKeepingCentre (16.0f, 12.0f);
        auto at = [&b] (float x, float y) { return juce::Point<float> (b.getX() + x, b.getY() + y); };
        g.setColour (in ? juce::Colour (0xff1a1206) : heard ? green : mode == InputMonitor::Mode::off ? txui::dim.withAlpha (0.6f) : txui::text);
        juce::Path p;
        p.startNewSubPath (at (0, 4));
        p.lineTo (at (3, 4)); p.lineTo (at (7, 0.5f)); p.lineTo (at (7, 11.5f)); p.lineTo (at (3, 8)); p.lineTo (at (0, 8));
        p.closeSubPath();
        g.fillPath (p);

        if (mode == InputMonitor::Mode::off)
        {
            g.drawLine ({ at (9.5f, 3.5f), at (14.5f, 8.5f) }, 1.4f);
            g.drawLine ({ at (14.5f, 3.5f), at (9.5f, 8.5f) }, 1.4f);
            return;
        }

        const auto centre = at (6.5f, 6.0f);

        for (int i = 0; i < (heard ? 2 : 1); ++i)
        {
            const float q = 4.0f + 3.2f * (float) i;
            juce::Path arc;
            arc.addCentredArc (centre.x, centre.y, q, q, 0.0f, juce::MathConstants<float>::pi * 0.25f, juce::MathConstants<float>::pi * 0.75f, true);
            g.strokePath (arc, juce::PathStrokeType (1.4f));
        }
    }

    te::AudioTrack::Ptr track;
    InputMonitor::Mode mode = InputMonitor::Mode::automatic;
    bool heard = false;
};

} // namespace txs
