#include "SilencePanel.h"
#include "MainKey.h"
#include "WindowPlace.h"
#include "UiScale.h"
#include "engine/ClipGain.h"

namespace txs
{
static SilencePanel* current = nullptr;

namespace
{
    struct Window : juce::DialogWindow
    {
        Window (juce::LookAndFeel& l) : DialogWindow (T ("Detectar silencio"), juce::Colour (0xff1b1e23), true)
        {
            setLookAndFeel (&l);
            setUsingNativeTitleBar (true);
        }
        ~Window() override                  { setLookAndFeel (nullptr); }
        void closeButtonPressed() override  { if (auto* p = SilencePanel::active()) p->finish (false); }
    };
}

SilencePanel* SilencePanel::active()        { return current; }

void SilencePanel::show (AppContext& c, const juce::Array<te::AudioClipBase*>& clips, double from, double to, std::function<void()> f)
{
    if (current != nullptr) current->finish (false);
    if (clips.isEmpty() || c.edit() == nullptr) return;

    auto* w = new Window (c.lnf);
    auto* p = new SilencePanel (c, clips, from, to, std::move (f));
    w->setContentOwned (UiScale::fitted (std::unique_ptr<juce::Component> (p), UiScale::screenFor (juce::TopLevelWindow::getActiveTopLevelWindow())).release(), true);
    w->centreWithSize (w->getWidth(), w->getHeight());
    w->setVisible (true);
    WindowPlace::keep (*w, "SilencePanel");
}

SilencePanel::SilencePanel (AppContext& c, const juce::Array<te::AudioClipBase*>& clips, double from, double to, std::function<void()> f)
    : ctx (c), onChange (std::move (f)), edit (c.edit())
{
    current = this;
    settings = SilenceCut::load (ctx.studio.getEngine().getPropertyStorage().getPropertiesFile());

    std::vector<juce::File> files;
    for (auto* clip : clips)
    {
        if (! SilenceCut::canCut (*clip)) { left = T ("\nLos clips en bucle o al revés no se tocan."); continue; }
        const auto p = clip->getPosition();
        const double a = juce::jmax (from, p.getStart().inSeconds()), b = juce::jmin (to, p.getEnd().inSeconds());
        if (b - a < 0.02) continue;
        targets.push_back ({ clip, ClipGain::toSource (*clip, a), ClipGain::toSource (*clip, b), {}, {} });
        files.push_back (clip->getOriginalFile());
    }

    pool.addJob ([j = job, files]
    {
        juce::AudioFormatManager fm;
        fm.registerBasicFormats();
        std::map<juce::String, std::vector<float>> done;        // muchos clips suelen ser del mismo archivo
        for (auto& file : files)
        {
            auto [it, fresh] = done.try_emplace (file.getFullPathName());
            if (fresh)
                if (std::unique_ptr<juce::AudioFormatReader> r (fm.createReaderFor (file)); r != nullptr)
                    it->second = Speech::envelope (*r, [&j] { return j->cancel.load(); });
            j->found.push_back (it->second);
        }
        j->done = true;
    });

    const char* names[] { "Umbral", "Duración mínima del silencio", "Margen antes del sonido", "Margen después del sonido" };
    for (int i = 0; i < 4; ++i)
    {
        labels[i].setText (T (names[i]), juce::dontSendNotification);
        addAndMakeVisible (labels[i]);
        auto& s = sliders[i];
        s.setSliderStyle (juce::Slider::LinearHorizontal);
        s.setTextBoxStyle (juce::Slider::TextBoxRight, false, 78, 24);
        s.setRange (i == 0 ? -90.0 : i == 1 ? 20.0 : 0.0, i == 0 ? 0.0 : i == 1 ? 5000.0 : 1000.0, i == 0 ? 0.5 : 5.0);
        if (i == 1) s.setSkewFactorFromMidPoint (500.0);
        s.setTextValueSuffix (i == 0 ? " dB" : " ms");
        addAndMakeVisible (s);
    }
    setSettings (settings);
    for (auto& s : sliders) s.onValueChange = [this]
    {
        settings = { (float) sliders[0].getValue(), sliders[1].getValue() * 0.001, sliders[2].getValue() * 0.001, sliders[3].getValue() * 0.001 };
        changed();
    };

    status.setText (T ("Analizando…"), juce::dontSendNotification);
    hint.setText (T ("Los silencios se ven sombreados en los clips. Separar divide los clips; Borrar quita los silencios y deja el resto en su sitio."), juce::dontSendNotification);
    hint.setColour (juce::Label::textColourId, txui::dim);
    hint.setFont (juce::FontOptions (12.0f));
    for (auto* l : { &status, &hint }) { l->setJustificationType (juce::Justification::topLeft); addAndMakeVisible (l); }

    split.setButtonText (T ("Separar"));
    erase.setButtonText (T ("Borrar silencios"));
    cancel.setButtonText (T ("Cancelar"));
    MainKey::accept (split);
    split.onClick = [this] { finish (true, false); };
    erase.onClick = [this] { finish (true, true); };
    MainKey::cancel (cancel);
    cancel.onClick = [this] { finish (false); };
    for (auto* b : { &split, &erase, &cancel }) addAndMakeVisible (b);
    split.setEnabled (false);
    erase.setEnabled (false);

    HelpCatalog::tag (*this, "edit.silence");
    setSize (540, 286);
    startTimerHz (20);
}

SilencePanel::~SilencePanel()
{
    job->cancel = true;
    pool.removeAllJobs (true, 10000);
    if (current == this) current = nullptr;
}

void SilencePanel::setSettings (const SilenceCut::Settings& s)
{
    settings = s;
    const double v[] { s.threshold, s.minimum * 1000.0, s.before * 1000.0, s.after * 1000.0 };
    for (int i = 0; i < 4; ++i) sliders[i].setValue (v[i], juce::dontSendNotification);
    changed();
}

std::vector<SilenceCut::Segment> SilencePanel::silencesOf (const te::Clip& c) const
{
    if (ready && ! finished)
        for (auto& t : targets) if (t.clip.get() == &c) return t.gaps;
    return {};
}

void SilencePanel::changed()
{
    if (! ready) return;
    int sounds = 0, gaps = 0, whole = 0;
    double seconds = 0.0;
    for (auto& t : targets)
    {
        t.gaps.clear();
        if (t.envelope.empty()) continue;           // no se ha podido leer: no se toca
        const auto on = SilenceCut::sounding (t.envelope, t.a, t.b, t.clip->getGainDB(), settings);
        t.gaps = SilenceCut::silences (on, t.a, t.b);
        if (on.empty()) ++whole;
        sounds += (int) on.size();
        gaps += (int) t.gaps.size();
        for (auto& g : t.gaps) seconds += ClipGain::toEdit (*t.clip, g.end) - ClipGain::toEdit (*t.clip, g.start);
    }
    auto text = T ("Tramos con sonido: ") + juce::String (sounds) + T (" · Silencios: ") + juce::String (gaps) + " (" + juce::String (seconds, 1).replaceCharacter ('.', ',') + " s)";
    if (whole > 0) text << T ("\nPor debajo del umbral de principio a fin: ") << whole << T (". Borrar los quitaría enteros.");
    status.setText (text + left, juce::dontSendNotification);
    split.setEnabled (gaps > 0 && sounds > 0);
    erase.setEnabled (gaps > 0);
    if (onChange) onChange();
}

void SilencePanel::timerCallback()
{
    if (finished) return;
    if (ctx.edit() != edit) { targets.clear(); return close(); }
    if (! ready && job->done)
    {
        for (size_t i = 0; i < targets.size(); ++i)
        {
            targets[i].envelope = std::move (job->found[i]);
            if (targets[i].envelope.empty()) left = T ("\nHay clips que no se han podido leer: no se tocan.");
        }
        ready = true;
        changed();
    }
}

void SilencePanel::finish (bool apply, bool quit)
{
    if (finished) return;
    if (apply && ready && ctx.edit() == edit)
    {
        edit->getUndoManager().beginNewTransaction (T (quit ? "Borrar silencios" : "Separar por silencios"));
        ctx.selection().deselectAll();
        ClipOps::Clips kept;
        for (auto& t : targets)
            if (t.clip->getTrack() != nullptr && ! t.gaps.empty()) kept.addArray (SilenceCut::apply (*t.clip, t.gaps, quit));
        for (auto* c : kept) ctx.selection().addToSelection (c);
        SilenceCut::save (ctx.studio.getEngine().getPropertyStorage().getPropertiesFile(), settings);
    }
    close();
    if (onChange) onChange();
}

void SilencePanel::close()
{
    if (std::exchange (finished, true)) return;
    stopTimer();
    if (current == this) current = nullptr;
    juce::MessageManager::callAsync ([w = juce::Component::SafePointer<juce::Component> (findParentComponentOfClass<juce::DialogWindow>())] { delete w.getComponent(); });
}

void SilencePanel::resized()
{
    auto r = getLocalBounds().reduced (16, 12);
    for (int i = 0; i < 4; ++i)
    {
        auto row = r.removeFromTop (28);
        labels[i].setBounds (row.removeFromLeft (210));
        sliders[i].setBounds (row.reduced (0, 1));
        r.removeFromTop (4);
    }
    auto buttons = r.removeFromBottom (32);
    cancel.setBounds (buttons.removeFromRight (100).reduced (2));
    erase.setBounds (buttons.removeFromRight (150).reduced (2));
    split.setBounds (buttons.removeFromRight (110).reduced (2));
    hint.setBounds (r.removeFromBottom (36));
    status.setBounds (r);
}
} // namespace txs
