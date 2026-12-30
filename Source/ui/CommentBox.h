#pragma once

#include "AppContext.h"

namespace txs
{

/** Comentario de una pista (0.67): se guarda en ella, asi que va con la sesion, con las plantillas y con la pista duplicada. */
namespace TrackComment
{
    inline const juce::Identifier id { "txComment" };
    inline juce::String get (const te::AudioTrack& t)       { return t.state[id].toString(); }
    inline void set (te::AudioTrack& t, const juce::String& text)
    {
        if (text == get (t)) return;
        auto& um = t.edit.getUndoManager();
        um.beginNewTransaction (T ("Comentario de la pista"));
        if (text.isEmpty()) t.state.removeProperty (id, &um);
        else                t.state.setProperty (id, text, &um);
    }
}

/** Campo para verlo y escribirlo. Un clic para escribir, Intro para terminar, Esc para dejarlo como estaba. */
class CommentBox : public juce::Label
{
public:
    explicit CommentBox (te::AudioTrack& t) : track (&t)
    {
        setEditable (true, true, false);
        setFont (juce::FontOptions (11.0f));
        setJustificationType (juce::Justification::topLeft);
        setBorderSize ({ 1, 3, 1, 3 });
        setMinimumHorizontalScale (1.0f);
        setColour (backgroundColourId, juce::Colour (0xff14171b));
        setColour (outlineColourId, txui::border);
        HelpCatalog::tag (*this, "track.comment");
        onTextChange = [this] { if (track != nullptr && ! hinting()) TrackComment::set (*track, getText().trim()); update(); };
        update();
    }

    /** Lo que dice la pista ahora (deshacer, otra vista). */
    void update()
    {
        if (isBeingEdited() || track == nullptr) return;
        const auto now = TrackComment::get (*track);
        setText (now.isEmpty() ? hint() : now, juce::dontSendNotification);
        setColour (textColourId, now.isEmpty() ? txui::dim.withAlpha (0.55f) : txui::text);
        setTooltip (now);
    }

    juce::TextEditor* createEditorComponent() override
    {
        auto* ed = juce::Label::createEditorComponent();
        ed->setMultiLine (true, true);
        ed->setReturnKeyStartsNewLine (false);
        return ed;
    }

    void editorShown (juce::TextEditor* ed) override
    {
        if (TrackComment::get (*track).isEmpty()) ed->setText ({}, false);
        juce::Label::editorShown (ed);
    }

private:
    static juce::String hint()      { return T ("Comentario…"); }
    bool hinting() const            { return getText() == hint(); }
    te::AudioTrack::Ptr track;
};

} // namespace txs
