#include "InfoBar.h"
#include "Notice.h"
#include "EditView.h"

namespace txs
{

InfoBar::InfoBar (AppContext& c, EditView& v) : ctx (c), view (v)
{
    for (auto [l, text] : { std::pair (&startName, T ("Inicio")), { &endName, T ("Final") }, { &lengthName, T ("Duración") },
                            { &levelName, T ("Nivel") }, { &gainName, T ("Ganancia") } })
    {
        l->setText (text, juce::dontSendNotification);
        l->setFont (juce::FontOptions (12.0f));
        l->setColour (juce::Label::textColourId, txui::dim);
        l->setJustificationType (juce::Justification::centredRight);
        addAndMakeVisible (l);
    }

    for (auto l : { &start, &end, &length, &level, &gain })
    {
        l->setFont (juce::FontOptions (13.0f, juce::Font::bold));
        l->setColour (juce::Label::textColourId, txui::text);
        l->setJustificationType (l == &level ? juce::Justification::centredLeft : juce::Justification::centred);
        addAndMakeVisible (l);
    }

    for (auto l : { &start, &end, &gain })
    {
        l->setEditable (true, true, false);
        l->setColour (juce::Label::backgroundColourId, juce::Colour (0xff0f1114));
        l->onEditorShow = [l]
        {
            if (auto ed = l->getCurrentTextEditor())
            {
                ed->setJustification (juce::Justification::centred);
                ed->selectAll();
            }
        };
    }

    start.onTextChange = [this] { typed (true); };
    end.onTextChange = [this] { typed (false); };
    gain.onTextChange = [this] { typedGain(); };
    polarity.setWantsKeyboardFocus (false);
    polarity.setColour (juce::TextButton::buttonOnColourId, txui::hot);
    polarity.onClick = [this] { ctx.commands.invokeDirectly (Cmd::invertPolarity, true); };
    addAndMakeVisible (polarity);

    HelpCatalog::tag (start, "info.range");
    HelpCatalog::tag (end, "info.range");
    HelpCatalog::tag (length, "info.range");
    HelpCatalog::tag (level, "info.level");
    HelpCatalog::tag (gain, "info.gain");
    HelpCatalog::tag (polarity, "info.polarity");
    startTimerHz (10);
}

InfoBar::~InfoBar()
{
    if (result != nullptr)
        result->cancel = true;

    pool.removeAllJobs (true, 10000);
}

void InfoBar::paint (juce::Graphics& g)
{
    g.fillAll (juce::Colour (0xff171a1f));
    g.setColour (txui::border);
    g.drawHorizontalLine (getHeight() - 1, 0.0f, (float) getWidth());
}

void InfoBar::resized()
{
    auto r = getLocalBounds().reduced (6, 3);
    auto put = [&r] (juce::Component& c, int w) { c.setBounds (r.removeFromLeft (w).reduced (1, 0)); };
    put (startName, 46);  put (start, 104);
    put (endName, 46);    put (end, 104);
    put (lengthName, 68); put (length, 104);
    r.removeFromLeft (14);
    put (levelName, 44);  put (level, juce::jlimit (90, 250, r.getWidth() - 180));
    put (gainName, 66);   put (gain, 70);
    r.removeFromLeft (8);
    put (polarity, 34);
}

void InfoBar::timerCallback()
{
    auto e = ctx.edit();
    setEnabled (e != nullptr);

    if (e == nullptr)
    {
        pieces.clear();
        return;
    }

    const auto r = view.selectionBounds();
    const auto clips = view.clipsInSelection();
    auto show = [] (juce::Label& l, const juce::String& t) { if (! l.isBeingEdited()) l.setText (t, juce::dontSendNotification); };

    show (start, SessionTc::format (*e, r.start));
    show (end, SessionTc::format (*e, r.end));
    const auto frames = SessionTc::frameAt (*e, r.end) - SessionTc::frameAt (*e, r.start);
    show (length, juce::String (tc::toString (frames, SessionTc::rate (*e))));

    bool same = true, allInverted = ! clips.isEmpty();

    for (auto c : clips)
    {
        same = same && std::abs (c->getGainDB() - clips.getFirst()->getGainDB()) < 0.05f;
        allInverted = allInverted && ClipGain::isInverted (*c);
    }

    show (gain, clips.isEmpty() ? juce::String() : same ? Fmt::db (clips.getFirst()->getGainDB()) + " dB" : T ("varias"));
    gain.setEnabled (! clips.isEmpty());
    polarity.setEnabled (! clips.isEmpty());
    polarity.setToggleState (allInverted, juce::dontSendNotification);
    updateLevel (clips, r.start, r.end);
}

void InfoBar::updateLevel (const juce::Array<te::AudioClipBase*>& clips, double a, double b)
{
    std::vector<ClipLevel::Piece> now;

    for (auto c : clips)
        now.push_back (ClipLevel::pieceOf (*c, a, b));

    if (now != pieces)
    {
        pieces = std::move (now);
        changedAt = juce::Time::getMillisecondCounter();

        if (result != nullptr)
            result->cancel = true;

        result = nullptr;
    }

    if (pieces.empty())
        return level.setText ({}, juce::dontSendNotification);

    // Se mide en segundo plano, cuando la seleccion lleva un momento quieta
    if (result == nullptr)
    {
        if (juce::Time::getMillisecondCounter() - changedAt < 250)
            return level.setText (T ("…"), juce::dontSendNotification);

        result = std::make_shared<Result>();
        pool.addJob ([list = pieces, res = result]
        {
            for (auto& p : list)
                if (auto m = ClipLevel::measure (p, [&res] { return res->cancel.load(); }))
                {
                    res->ok = true;
                    res->peakDb = juce::jmax (res->peakDb, m->peakDb);
                    res->lufs = m->lufs;
                }

            res->single = list.size() == 1;
            res->ready = true;
        });
    }

    juce::String text = T ("midiendo…");

    if (result->ready)
    {
        text = result->ok ? "pico " + Fmt::db (result->peakDb) + " dBFS" : T ("—");

        if (result->ok && result->single && result->lufs > -69.0f)
            text << "   " << juce::String (result->lufs, 1) << " LUFS";
        else if (result->ok && ! result->single)
            text << "   (" << (int) pieces.size() << " clips)";
    }

    level.setText (text, juce::dontSendNotification);
    level.setTooltip (text);         // con la ventana estrecha no cabe entero
}

void InfoBar::typed (bool isStart)
{
    auto e = ctx.edit();

    if (e == nullptr)
        return;

    juce::String error;
    const auto t = SessionTc::parse (*e, (isStart ? start : end).getText(), error);

    if (! t)
    {
        txs::notice (juce::MessageBoxIconType::WarningIcon, T ("Seleccionar por TC"), error);
        return refresh();
    }

    const auto r = view.selectionBounds();
    view.setTimeSelection (isStart ? *t : juce::jmin (r.start, *t), isStart ? juce::jmax (r.end, *t) : *t);

    if (isStart)
        e->getTransport().setPosition (te::TimePosition::fromSeconds (*t));

    view.revealCursor();
    refresh();
}

void InfoBar::typedGain()
{
    const auto text = gain.getText().replaceCharacter (',', '.').trim();

    if (text.isNotEmpty() && text.containsAnyOf ("0123456789"))
        view.setSelectionGain (juce::jlimit (-60.0f, 24.0f, text.getFloatValue()));

    refresh();
}

} // namespace txs
