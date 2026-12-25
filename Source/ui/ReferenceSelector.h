#pragma once

#include "AppContext.h"
#include "Notice.h"
#include "engine/Reference.h"

namespace txs
{

/** Mezcla / A / B / C en el Control Room, y «Igualar». */
class ReferenceSelector : public juce::Component,
                          private juce::Timer
{
public:
    static constexpr int height = 46;

    explicit ReferenceSelector (AppContext& c) : ctx (c)
    {
        for (int i = -1; i < Reference::slots; ++i)
        {
            auto b = buttons.add (new Choice (i < 0 ? T ("Mezcla") : Reference::letter (i)));
            b->setWantsKeyboardFocus (false);
            b->setColour (juce::TextButton::buttonOnColourId, i < 0 ? txui::accent : txui::warm);
            b->setColour (juce::TextButton::textColourOnId, juce::Colour (0xff101215));
            b->onClick = [this, i] { choose (i); };
            b->onMenu = [this, i] { showMenu (i); };
            HelpCatalog::tag (*b, i < 0 ? "monitor.mix" : "monitor.reference");
            addAndMakeVisible (b);
        }

        match.setButtonText (T ("Igualar"));
        match.setWantsKeyboardFocus (false);
        match.setColour (juce::TextButton::buttonOnColourId, txui::accent);
        match.setColour (juce::TextButton::textColourOnId, juce::Colour (0xff101215));
        match.onClick = [this]
        {
            if (auto e = ctx.edit())
            {
                Reference::setMatched (*e, ! Reference::isMatched (*e));
                if (Reference::listening() >= 0) choose (Reference::listening(), true);
            }
        };
        HelpCatalog::tag (match, "monitor.match");
        HelpCatalog::tag (info, "monitor.match");
        addAndMakeVisible (match);
        info.setFont (juce::FontOptions (11.0f));
        info.setMinimumHorizontalScale (0.7f);
        info.setJustificationType (juce::Justification::centred);
        addAndMakeVisible (info);
        startTimerHz (8);
        refresh();
    }

    /** -1: la mezcla. Pulsar la que ya suena vuelve a la mezcla. */
    void choose (int slot, bool stay = false)
    {
        auto e = ctx.edit();
        if (e == nullptr) return;

        if (slot >= 0 && Reference::find (*e, slot) == nullptr)
        {
            if (ctx.chooseReference) ctx.chooseReference (slot);
            return;
        }

        if (slot >= 0 && slot == Reference::listening() && ! stay) slot = -1;
        if (slot >= 0 && Reference::isMatched (*e) && Reference::needsMeasure (*e, slot)) measure (slot, false);
        Reference::listen (*e, slot);
        refresh();
    }

    void measure (int slot, bool mixToo)
    {
        auto e = ctx.edit();
        auto& tr = e->getTransport();
        if (tr.isRecording()) return;           // se oye sin igualar; se mide la proxima vez

        const bool was = tr.isPlaying();
        const auto at = tr.getPosition();
        Reference::measure (*e, slot, mixToo);

        if (was)
        {
            tr.setPosition (at);
            tr.play (false);
        }
    }

    void resized() override
    {
        auto r = getLocalBounds();
        auto top = r.removeFromTop (22);
        r.removeFromTop (2);
        const int letterW = juce::jmin (32, top.getWidth() / 5);
        for (int i = buttons.size(); --i > 0;) buttons[i]->setBounds (top.removeFromRight (letterW).withTrimmedLeft (2));
        buttons[0]->setBounds (top);
        match.setBounds (r.removeFromLeft (r.getWidth() / 2));
        info.setBounds (r.withTrimmedLeft (2));
    }

    juce::TextButton& button (int slot)         { return *buttons[slot + 1]; }
    juce::TextButton& matchButton()             { return match; }
    juce::String getInfo() const                { return info.getText(); }

private:
    struct Choice : juce::TextButton
    {
        using TextButton::TextButton;
        void mouseDown (const juce::MouseEvent& e) override     { if (e.mods.isPopupMenu()) { if (onMenu) onMenu(); } else TextButton::mouseDown (e); }
        void mouseUp (const juce::MouseEvent& e) override       { if (! e.mods.isPopupMenu()) TextButton::mouseUp (e); }
        std::function<void()> onMenu;
    };

    void timerCallback() override   { refresh(); }

    void refresh()
    {
        auto e = ctx.edit();
        if (e == nullptr) return;

        const int now = Reference::listening();
        juce::String text;
        auto colour = txui::dim;

        for (int i = -1; i < Reference::slots; ++i)
        {
            auto& b = button (i);
            b.setToggleState (i == now, juce::dontSendNotification);
            b.setAlpha (i < 0 || Reference::find (*e, i) != nullptr ? 1.0f : 0.45f);        // sin pista: a media luz
        }

        match.setToggleState (Reference::isMatched (*e), juce::dontSendNotification);

        if (now >= 0 && Reference::isMatched (*e))
        {
            const auto m = Reference::match (*e, now);
            if (! m.measured)       { text = T ("sin medir"); colour = txui::warm; }
            else if (m.silent)      text = T ("en silencio");
            else
            {
                text = Fmt::db (m.gain).replaceCharacter ('.', ',') + " dB";
                if (m.limited) { text << T (" (tope)"); colour = txui::warm; }
            }
        }

        info.setColour (juce::Label::textColourId, colour);
        info.setText (text, juce::dontSendNotification);
    }

    void showMenu (int slot)
    {
        auto e = ctx.edit();
        auto t = e != nullptr ? Reference::find (*e, slot) : nullptr;
        juce::PopupMenu m;
        juce::Component::SafePointer<ReferenceSelector> sp (this);

        if (t == nullptr)
        {
            if (slot < 0) return;
            m.addItem (T ("Elegir un archivo para ") + Reference::letter (slot) + T ("…"), [sp, slot] { if (sp != nullptr) sp->choose (slot); });
        }
        else
        {
            const auto k = Reference::match (*e, slot);
            m.addSectionHeader (Reference::letter (slot) + T (": ") + t->getName());
            if (k.measured && ! k.silent)
                m.addItem (T ("Mezcla ") + juce::String (k.mix, 1).replaceCharacter ('.', ',') + T (" LUFS · Referencia ") + juce::String (k.reference, 1).replaceCharacter ('.', ',') + " LUFS", false, false, nullptr);
            m.addItem (T ("Medir otra vez la mezcla y la referencia"), ! t->getClips().isEmpty(), false,
                       [sp, e, slot] { if (sp != nullptr && sp->ctx.edit() == e) { sp->measure (slot, true); sp->refresh(); } });
            m.addSeparator();
            m.addItem (T ("Quitar la referencia"), [sp, e, slot]
            {
                if (sp == nullptr || sp->ctx.edit() != e) return;
                e->getUndoManager().beginNewTransaction ("Quitar la referencia");
                if (auto old = Reference::find (*e, slot)) e->deleteTrack (old);
                Reference::refresh (*e);
                sp->refresh();
            });
        }

        m.showMenuAsync (juce::PopupMenu::Options().withDeletionCheck (*this));
    }

    AppContext& ctx;
    juce::OwnedArray<Choice> buttons;
    juce::TextButton match;
    juce::Label info;
};

} // namespace txs
