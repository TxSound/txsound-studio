#include "MusicPanel.h"
#include "UiScale.h"
#include "WindowPlace.h"
#include "Notice.h"

namespace txs
{
using namespace MusicFit;

struct MusicPanel::Worker : juce::Thread
{
    Worker() : Thread ("Ajustar musica") {}
    ~Worker() override      { stopThread (20000); }
    void run() override     { work ([this] { return threadShouldExit(); }); done = true; }

    std::function<void (const Stop&)> work;
    std::atomic<bool> done { false };
    std::shared_ptr<Audio> audio;
    std::shared_ptr<Map> map;
    std::vector<float> peaks;
    Advice advice;
};

static juce::String clock (double t)
{
    return juce::String ((int) t / 60) + ":" + juce::String (std::fmod (t, 60.0), 1).paddedLeft ('0', 4).replaceCharacter ('.', ',');
}

static juce::String number (double v, int decimals)     { return juce::String (v, decimals).replaceCharacter ('.', ','); }

MusicPanel::MusicPanel (AppContext& c, te::AudioClipBase* a, const juce::File& f)
    : ctx (c), session (c.studio.getSessionFile()), preview (c.studio.getEngine())
{
    if (a != nullptr) { clip = a->itemID; source = ClipSync::sourceOf (*a); }
    else source = { {}, f.getFileNameWithoutExtension(), f, 0.0, te::AudioFile (c.studio.getEngine(), f).getLength() };

    for (int s : { 20, 30, 15 }) length.addItem (juce::String (s) + " segundos", s);
    length.addItem (T ("Otra duración"), 1000);
    length.setSelectedId (source.seconds() > 21.0 || source.seconds() < 16.0 ? 20 : 15, juce::dontSendNotification);
    target = length.getSelectedId();
    length.onChange = [this]
    {
        other.setVisible (length.getSelectedId() == 1000);
        if (length.getSelectedId() != 1000) setTarget (length.getSelectedId());
        else { other.setText (number (target, 2), false); other.grabKeyboardFocus(); }
    };
    other.setInputRestrictions (7, "0123456789.,");
    other.onReturnKey = other.onFocusLost = [this] { if (const double t = other.getText().replaceCharacter (',', '.').getDoubleValue(); t >= 3.0 && t <= 600.0 && std::abs (t - target) > 1.0e-6) setTarget (t); };
    addAndMakeVisible (length);
    addChildComponent (other);

    for (auto* l : { &status, &info }) { l->setColour (juce::Label::textColourId, txui::dim); l->setJustificationType (juce::Justification::topLeft); addAndMakeVisible (l); }
    info.setJustificationType (juce::Justification::centredLeft);
    stretch.onClick = [this] { setStretch (stretch.getToggleState()); };
    whole.onClick = [this] { listen (-1); };
    accept.setButtonText (T ("Poner en la sesión"));
    accept.onClick = [this] { apply(); };
    cancel.setButtonText ("Cancelar");
    cancel.onClick = [this] { close(); };
    for (juce::Component* k : std::initializer_list<juce::Component*> { &stretch, &whole, &accept, &cancel }) addAndMakeVisible (k);
    for (auto* b : { &whole, &accept, &cancel }) b->setWantsKeyboardFocus (false);
    HelpCatalog::tag (*this, "music.fit");
    HelpCatalog::tag (stretch, "music.stretch");
    HelpCatalog::tag (length, "music.fit");
    setWantsKeyboardFocus (true);
    setSize (760, 560);
    run (true);
}

MusicPanel::~MusicPanel()
{
    transcriber.onFinish = nullptr;
    preview.stop();
    worker = nullptr;
    if (heard != juce::File()) heard.deleteFile();
}

/** En segundo plano: leer y analizar (whole) y buscar las propuestas. */
void MusicPanel::run (bool everything)
{
    listen (-2);
    touched = false;
    worker = std::make_unique<Worker>();
    auto* w = worker.get();
    w->work = [w, everything, s = source, a = audio, m = map, words = sung, t = target, &engine = ctx.studio.getEngine()] (const Stop& stop)
    {
        std::shared_ptr<const Audio> used = a;
        std::shared_ptr<const Map> known = m;
        if (everything || a == nullptr)
        {
            auto read = MusicPlace::open (engine, s, stop);
            if (! read || stop()) return;
            w->audio = std::make_shared<Audio> (std::move (*read));
            used = w->audio;
            const int n = used->samples.getNumSamples();
            for (int i = 0; i < 700; ++i) w->peaks.push_back (used->samples.getMagnitude ((int) ((juce::int64) n * i / 700), juce::jmax (1, n / 700)));
            known = nullptr;
        }
        if (known == nullptr) { w->map = std::make_shared<Map> (analyse (*used, words, stop)); known = w->map; }
        else if (known->sung.size() != words.size()) { w->map = std::make_shared<Map> (*known); w->map->sung = words; known = w->map; }
        if (! stop()) w->advice = propose (*known, *used, t, stop);
    };
    status.setText (everything ? T ("Escuchando la música…") : T ("Buscando las uniones…"), juce::dontSendNotification);
    w->startThread();
    startTimerHz (15);
    update();
}

void MusicPanel::timerCallback()
{
    if (worker != nullptr && worker->done)
    {
        auto w = std::move (worker);
        w->stopThread (1000);
        if (w->audio != nullptr) { audio = w->audio; peaks = std::move (w->peaks); }
        if (w->map != nullptr) map = w->map;
        advice = std::move (w->advice);
        selected = advice.plans.empty() ? -1 : 0;
        if (audio == nullptr)
            status.setText (source.seconds() > MusicPlace::mostMinutes * 60.0 ? T ("Es demasiado larga: como mucho, 12 minutos.") : T ("No se puede leer ese audio."), juce::dontSendNotification);
        else
        {
            juce::StringArray s (advice.warnings);
            if (advice.hopeless) s.insert (0, T ("No hay forma de que quede en ") + number (target, 1) + T (" s. Prueba con otra duración."));
            else if (! advice.plans.empty() && advice.plans.front().trust == Trust::low) s.insert (0, T ("Esta música no se deja bien. Lo de abajo es lo menos malo: escúchalo antes."));
            status.setText (s.joinIntoString (" "), juce::dontSendNotification);
            hearWords();
        }
        update();
    }
    if (listening != -2 && ! preview.isPlaying()) { listening = -2; update(); }
    if (worker == nullptr && listening == -2 && ! transcriber.isRunning()) stopTimer();
    if (listening != -2) repaint (strip());
}

/** Si esta la transcripcion, mira si alguien canta: ahi no conviene cortar. */
void MusicPanel::hearWords()
{
    if (wordsAsked || ! clip.isValid()) return;
    wordsAsked = true;
    auto* e = ctx.edit();
    const auto tools = Transcriber::Tools::find (ctx.studio.getEngine());
    auto* c = e != nullptr ? te::findClipForID (*e, clip) : nullptr;
    if (c == nullptr || ! tools.isValid() || c->getTrack() == nullptr) return;
    transcriber.onFinish = [this] (juce::Result r, std::vector<Transcriber::Done> done)
    {
        if (r.failed() || done.empty()) return;
        double sum = 0.0;
        std::vector<Sung> words;
        for (auto& w : done[0].words) if (w.text.containsAnyOf ("abcdefghijklmnopqrstuvwxyz") && ! w.text.startsWithChar ('[') && ! w.text.startsWithChar ('(')) { words.push_back ({ w.start, w.end }); sum += w.end - w.start; }
        if (words.size() < 6 || sum < 2.0) return;       // una palabra suelta en una base es ruido de la transcripcion
        setSung (std::move (words));
    };
    transcriber.start (*e, tools, { { c->getTrack()->itemID, c->getName(), {}, clip } }, {}, {});
}

/** Se sabe despues que las propuestas. Si ya esta trabajando con ellas, no se le cambian: se le dice. */
void MusicPanel::setSung (std::vector<Sung> words)
{
    sung = std::move (words);
    if (worker != nullptr) return;
    if (! touched) return run (false);
    for (auto& p : advice.plans) p.trust = Trust::low;
    status.setText (T ("Se oye voz cantada: un corte puede partir una frase. Escucha las uniones. Si cambias la duración, se buscan otras que la eviten."), juce::dontSendNotification);
    update();
}

void MusicPanel::setTarget (double t)
{
    target = t;
    const int id = std::abs (t - std::round (t)) < 1.0e-6 && length.indexOfItemId ((int) std::round (t)) >= 0 ? (int) std::round (t) : 1000;
    length.setSelectedId (id, juce::dontSendNotification);
    other.setVisible (id == 1000);
    if (id == 1000) other.setText (number (t, 2), false);
    run (audio == nullptr);
}

void MusicPanel::select (int i)
{
    if (! juce::isPositiveAndBelow (i, (int) advice.plans.size())) return;
    listen (-2);
    touched = true;
    selected = i;
    update();
}

void MusicPanel::moveJoin (int join, int bars)
{
    auto* p = plan();
    if (p == nullptr || audio == nullptr || map == nullptr) return;
    const int was = listening;
    touched = true;
    if (! MusicFit::moveJoin (*map, *audio, *p, join, bars))
        status.setText (T ("Ahí no cabe: la unión se saldría de la música o pisaría otra."), juce::dontSendNotification);
    else { status.setText ({}, juce::dontSendNotification); listen (-2); if (was == join) listen (join); }
    update();
}

void MusicPanel::setStretch (bool on)
{
    auto* p = plan();
    if (p == nullptr || audio == nullptr || map == nullptr) return;
    listen (-2);
    touched = true;
    if (! on) withoutStretch (*map, *p);
    else fitStretch (*map, *p);
    update();
}

void MusicPanel::listen (int join)
{
    preview.stop();
    const bool same = join == listening;
    listening = -2;
    auto* p = plan();
    if (join < -1 || same || p == nullptr || audio == nullptr || join >= (int) p->joins.size()) return update();

    touched = true;
    const auto sound = mount (*audio, *p);
    if (heard != juce::File()) heard.deleteFile();
    heard = juce::File::getSpecialLocation (juce::File::tempDirectory).getNonexistentChildFile ("txs-musica", ".wav");
    if (auto out = heard.createOutputStream())
        if (std::unique_ptr<juce::AudioFormatWriter> w (juce::WavAudioFormat().createWriterFor (out.get(), audio->rate, (unsigned int) sound.getNumChannels(), 24, {}, 0)); w != nullptr)
        {
            out.release();
            w->writeFromAudioSampleBuffer (sound, 0, sound.getNumSamples());
        }
    double in = 0.0, end = target;
    if (join >= 0)
    {
        // Dos segundos antes y dos despues, en bucle
        const auto list = pieces (*audio, *p);
        const auto& x = list[(size_t) join + 1];
        in = juce::jmax (0.0, x.at + x.fadeIn * 0.5 - 2.0);
        end = juce::jmin (target, x.at + x.fadeIn * 0.5 + 2.0);
    }
    if (auto* e = ctx.edit()) e->getTransport().stop (false, false);
    preview.setPiece ({ heard, in, end, 0.0, 0.0 });
    preview.setLoop (join >= 0);
    preview.play (in);
    listening = join;
    startTimerHz (15);
    update();
}

void MusicPanel::apply()
{
    auto* e = ctx.edit();
    auto* p = plan();
    if (e == nullptr || p == nullptr || audio == nullptr || ctx.studio.getSessionFile() != session) return;
    listen (-2);
    auto* c = clip.isValid() ? dynamic_cast<te::AudioClipBase*> (te::findClipForID (*e, clip)) : nullptr;
    if (clip.isValid() && c == nullptr) return status.setText (T ("El clip ya no está en la sesión."), juce::dontSendNotification);
    MusicPlace::Placed placed;
    if (const auto r = MusicPlace::put (*e, c, e->getTransport().getPosition().inSeconds(), source.name, *audio, *p, placed); r.failed())
        return status.setText (r.getErrorMessage(), juce::dontSendNotification);
    if (! placed.notes.isEmpty()) txs::notice (juce::MessageBoxIconType::InfoIcon, T ("Ajustar música"), placed.notes.joinIntoString ("\n"));
    close();
}

void MusicPanel::close()        { listen (-2); if (auto* w = findParentComponentOfClass<juce::DialogWindow>()) w->exitModalState (0); }

void MusicPanel::update()
{
    auto* p = plan();
    juce::StringArray s;
    s.add (source.name);
    if (map != nullptr && audio != nullptr)
    {
        s.add (clock (map->seconds));
        if (map->pulse >= 0.22f) s.add (juce::String (juce::roundToInt (map->bpm)) + " bpm, " + juce::String (map->metre) + "/4");
        int key = -1;
        for (int k : map->keys) if (k >= 0) { key = k; break; }
        if (key >= 0) s.add (keyName (key));
    }
    info.setText (s.joinIntoString (juce::String::fromUTF8 ("  ·  ")), juce::dontSendNotification);

    joins.clear();
    if (p != nullptr && map != nullptr)
        for (int i = 0; i < (int) p->joins.size(); ++i)
        {
            auto& j = p->joins[(size_t) i];
            auto* row = joins.add (new JoinRow());
            row->text.setText (T ("Unión ") + juce::String (i + 1) + T (": del compás ") + juce::String (map->barOf (j.from) + 1) + " (" + clock (j.out) + T (") al ") + juce::String (map->barOf (j.to) + 1) + " (" + clock (j.in) + ")", juce::dontSendNotification);
            row->before.setButtonText (juce::String::fromUTF8 ("Compás −1"));
            row->after.setButtonText (juce::String::fromUTF8 ("Compás +1"));
            row->hear.setButtonText (listening == i ? T ("Parar") : T ("Oír la unión"));
            // Se rehacen las filas al pulsar: fuera del propio clic
            auto later = [this] (std::function<void (MusicPanel&)> f) { juce::MessageManager::callAsync ([safe = juce::Component::SafePointer<MusicPanel> (this), f] { if (safe != nullptr) f (*safe); }); };
            row->before.onClick = [later, i] { later ([i] (auto& x) { x.moveJoin (i, -1); }); };
            row->after.onClick = [later, i] { later ([i] (auto& x) { x.moveJoin (i, 1); }); };
            row->hear.onClick = [later, i] { later ([i] (auto& x) { x.listen (i); }); };
            for (juce::Component* k : std::initializer_list<juce::Component*> { &row->text, &row->before, &row->after, &row->hear }) row->addAndMakeVisible (k);
            for (auto* b : { &row->before, &row->after, &row->hear }) b->setWantsKeyboardFocus (false);
            HelpCatalog::tag (*row, "music.join");
            addAndMakeVisible (row);
        }

    const bool stretching = p != nullptr && p->stretch != 1.0;
    stretch.setToggleState (stretching, juce::dontSendNotification);
    stretch.setEnabled (p != nullptr);
    if (p != nullptr)
    {
        const double miss = target - p->sounding();
        stretch.setButtonText (stretching ? T ("Estirar un ") + (p->stretch > 1.0 ? juce::String ("+") : juce::String::fromUTF8 ("−")) + number (std::abs (p->stretch - 1.0) * 100.0, 2) + T (" % para que acabe justo (el tono no cambia)")
                                          : miss > 0.02 ? T ("Sin estirar: acaba ") + number (miss, 2) + T (" s antes, en silencio") : T ("Sin estirar"));
    }
    else stretch.setButtonText (T ("Estirar"));
    whole.setButtonText (listening == -1 ? T ("Parar") : T ("Oír entera"));
    whole.setEnabled (p != nullptr);
    accept.setEnabled (p != nullptr && worker == nullptr);
    resized();
    repaint();
}

//==============================================================================
juce::Rectangle<int> MusicPanel::strip() const          { return { 14, 84, getWidth() - 28, 70 }; }
juce::Rectangle<int> MusicPanel::card (int i) const     { return { 14, 164 + i * 52, getWidth() - 28, 46 }; }

void MusicPanel::resized()
{
    auto r = getLocalBounds().reduced (14, 10);
    auto top = r.removeFromTop (28);
    length.setBounds (top.removeFromLeft (150));
    top.removeFromLeft (8);
    if (other.isVisible()) { other.setBounds (top.removeFromLeft (70)); top.removeFromLeft (8); }
    info.setBounds (top);
    r.removeFromTop (4);
    status.setBounds (r.removeFromTop (38));
    auto b = r.removeFromBottom (32);
    cancel.setBounds (b.removeFromRight (100));
    b.removeFromRight (8);
    accept.setBounds (b.removeFromRight (170));
    whole.setBounds (b.removeFromLeft (120));
    r.removeFromBottom (6);
    stretch.setBounds (r.removeFromBottom (26));
    auto rows = r.withTop (card (3).getY());
    for (auto* j : joins) j->setBounds (rows.removeFromTop (32));
}

void MusicPanel::paint (juce::Graphics& g)
{
    g.fillAll (juce::Colour (0xff1b1e23));

    // La musica original: en color, lo que se queda
    const auto s = strip();
    g.setColour (juce::Colour (0xff15181c));
    g.fillRect (s);
    const auto* p = juce::isPositiveAndBelow (selected, (int) advice.plans.size()) ? &advice.plans[(size_t) selected] : nullptr;
    const double all = audio != nullptr ? audio->seconds() : 0.0;
    if (! peaks.empty() && all > 0.0)
    {
        auto keeps = [&] (double t)
        {
            if (p == nullptr) return 0;
            double from = 0.0;
            int n = 0;
            for (size_t i = 0; i <= p->joins.size(); ++i)
            {
                const double to = i < p->joins.size() ? p->joins[i].out : p->end;
                if (t >= from && t < to) ++n;
                if (i < p->joins.size()) from = p->joins[i].in;
            }
            return n;
        };
        for (int x = 0; x < s.getWidth(); ++x)
        {
            const double t = all * x / s.getWidth();
            const int n = keeps (t);
            const float h = juce::jlimit (1.0f, (float) s.getHeight(), peaks[(size_t) juce::jlimit (0, (int) peaks.size() - 1, (int) ((double) x / s.getWidth() * (double) peaks.size()))] * (float) s.getHeight());
            g.setColour (n == 0 ? txui::dim.withAlpha (0.35f) : n == 1 ? txui::accent : juce::Colour (0xffd6a13f));     // dos veces, en ambar
            g.fillRect ((float) (s.getX() + x), (float) s.getCentreY() - h * 0.5f, 1.0f, h);
        }
        if (p != nullptr)
            for (auto& j : p->joins)
                for (double t : { j.out, j.in }) { g.setColour (juce::Colours::white); g.fillRect ((float) s.getX() + (float) (t / all) * (float) s.getWidth(), (float) s.getY(), 1.5f, (float) s.getHeight()); }
    }

    for (int i = 0; i < (int) advice.plans.size(); ++i)
    {
        auto& q = advice.plans[(size_t) i];
        auto r = card (i);
        g.setColour (i == selected ? juce::Colour (0xff2a313a) : juce::Colour (0xff20242a));
        g.fillRoundedRectangle (r.toFloat(), 4.0f);
        if (i == selected) { g.setColour (txui::accent); g.drawRoundedRectangle (r.toFloat().reduced (0.5f), 4.0f, 1.4f); }
        r.reduce (12, 4);
        const auto colour = q.trust == Trust::high ? juce::Colour (0xff52c48a) : q.trust == Trust::medium ? juce::Colour (0xffd6a13f) : juce::Colour (0xffe5533d);
        auto line = r.removeFromTop (20);
        g.setColour (colour);
        g.setFont (juce::FontOptions (13.5f));
        g.drawText (q.trust == Trust::high ? T ("Seguridad alta") : q.trust == Trust::medium ? T ("Seguridad media") : T ("Dudosa"), line.removeFromRight (120), juce::Justification::centredRight);
        g.setColour (txui::text);
        g.setFont (juce::FontOptions (14.5f, juce::Font::bold));
        juce::String text = T ("Propuesta ") + juce::String (i + 1) + ": ";
        text << (q.joins.empty() ? T ("sin cortar nada") : q.joins.size() == 1 ? T ("un corte") : juce::String ((int) q.joins.size()) + T (" cortes"));
        if (q.stretch != 1.0) text << T (", estirada un ") << number (std::abs (q.stretch - 1.0) * 100.0, 1) << " %";
        g.drawText (text, line, juce::Justification::centredLeft);
        g.setColour (txui::dim);
        g.setFont (juce::FontOptions (12.5f));
        juce::StringArray where;
        for (auto& j : q.joins) where.add (clock (j.out) + juce::String::fromUTF8 (" → ") + clock (j.in));
        g.drawText (where.joinIntoString ("   ") + (q.why.isNotEmpty() ? (where.isEmpty() ? juce::String() : juce::String ("   ")) + "(" + q.why + ")" : juce::String()), r, juce::Justification::centredLeft, true);
    }
}

void MusicPanel::mouseDown (const juce::MouseEvent& m)
{
    for (int i = 0; i < (int) advice.plans.size(); ++i) if (card (i).contains (m.getPosition())) { select (i); grabKeyboardFocus(); }
}

bool MusicPanel::keyPressed (const juce::KeyPress& k)
{
    if (k == juce::KeyPress::spaceKey) { listen (listening != -2 ? listening : plan() != nullptr && ! plan()->joins.empty() ? 0 : -1); return true; }
    if (k == juce::KeyPress::upKey || k == juce::KeyPress::downKey) { select (selected + (k == juce::KeyPress::downKey ? 1 : -1)); return true; }
    return false;
}

//==============================================================================
void MusicPanel::show (AppContext& ctx, te::AudioClipBase* c, const juce::File& f, double target)
{
    juce::DialogWindow::LaunchOptions o;
    auto* panel = new MusicPanel (ctx, c, f);
    if (target > 0.0) panel->setTarget (target);
    o.content.setOwned (UiScale::fitted (std::unique_ptr<juce::Component> (panel), UiScale::screenFor (juce::TopLevelWindow::getActiveTopLevelWindow())).release());
    o.dialogTitle = T ("Ajustar música a una duración");
    o.dialogBackgroundColour = juce::Colour (0xff1c2026);
    o.escapeKeyTriggersCloseButton = true;
    o.useNativeTitleBar = true;
    o.resizable = true;
    if (auto* w = o.launchAsync()) { w->setLookAndFeel (&ctx.lnf); WindowPlace::keep (*w, "MusicPanel"); }
}

void MusicPanel::choose (AppContext& ctx, te::AudioClipBase* c, double target)
{
    if (ctx.edit() == nullptr) return;
    if (c != nullptr)
    {
        if (const auto why = ClipSync::whyNot (*c); why.isNotEmpty())
            return txs::notice (juce::MessageBoxIconType::InfoIcon, T ("Ajustar música"), T ("Ese clip no se puede usar: ") + why + ".");
        return show (ctx, c, {}, target);
    }
    // Sin clip: un archivo, por ejemplo el stem de música sin ducking de otra sesion
    auto chooser = std::make_shared<juce::FileChooser> (T ("Elige una música: por ejemplo, el stem de música sin ducking de otra sesión"), ctx.studio.getSessionFile().getParentDirectory().getParentDirectory(), "*.wav;*.aif;*.aiff;*.flac;*.mp3;*.ogg");
    chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles, [&ctx, chooser, target] (const juce::FileChooser& fc)
    {
        if (fc.getResult().existsAsFile() && ctx.edit() != nullptr) show (ctx, nullptr, fc.getResult(), target);
    });
}
} // namespace txs
