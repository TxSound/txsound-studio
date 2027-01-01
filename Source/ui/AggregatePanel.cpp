#include "AggregatePanel.h"
#include "MainKey.h"
#include "UiScale.h"
#include "WindowPlace.h"
#include "engine/TrackHelpers.h"

namespace txs
{

namespace
{
    const juce::Colour warningColour (0xffe0a040);

    void style (juce::Label& l, juce::Colour c, float size = 14.0f, bool bold = false)
    {
        l.setFont (juce::FontOptions (size, bold ? juce::Font::bold : juce::Font::plain));
        l.setColour (juce::Label::textColourId, c);
        l.setJustificationType (juce::Justification::topLeft);
        l.setBorderSize ({ 1, 0, 1, 0 });
    }

    void launch (AppContext& ctx, juce::Component* content, const juce::String& title, juce::Component* owner)
    {
        juce::DialogWindow::LaunchOptions o;
        o.content.setOwned (UiScale::fitted (std::unique_ptr<juce::Component> (content), UiScale::screenFor (juce::TopLevelWindow::getActiveTopLevelWindow())).release());
        o.dialogTitle = title;
        o.dialogBackgroundColour = juce::Colour (0xff1c2026);
        o.componentToCentreAround = owner;
        o.escapeKeyTriggersCloseButton = true;
        o.useNativeTitleBar = true;
        o.resizable = false;

        if (auto* w = o.launchAsync())
        {
            w->setLookAndFeel (&ctx.lnf);
            WindowPlace::keep (*w, "Aggregate" + title);
        }
    }

    void closeWindow (juce::Component& c)
    {
        if (auto* w = c.findParentComponentOfClass<juce::DialogWindow>())
            w->exitModalState (0);
    }

    juce::String problemText (const juce::String& p)
    {
        // Los motivos los da el controlador, casi siempre en ingles
        return p.contains ("Couldn't open") ? T ("otro programa la está usando o no lo admite") : p;
    }
}

//==============================================================================
AggregatePanel::AggregatePanel (AppContext& c) : ctx (c), config (c.studio.getAggregateType()->getConfig())
{
    style (intro, txui::dim, 13.0f);
    intro.setText (T ("Varias tarjetas a la vez, también de marcas distintas: dos de 2 entradas y 2 salidas suman 4 y 4. "
                      "La primera manda: su reloj marca el ritmo y las demás la siguen. Se abren en modo exclusivo de Windows, "
                      "así que ningún otro programa podrá usarlas mientras tanto."), juce::dontSendNotification);
    style (outputTitle, txui::accent, 13.0f, true);
    style (inputTitle, txui::accent, 13.0f, true);
    outputTitle.setText (T ("Salida"), juce::dontSendNotification);
    inputTitle.setText (T ("Entrada"), juce::dontSendNotification);
    style (message, warningColour, 13.0f);

    add.setButtonText (T ("Añadir tarjeta"));
    add.onClick = [this] { readRows(); addCard(); rebuild(); };
    use.setButtonText (T ("Usar estas tarjetas"));
    MainKey::accept (use);
    use.onClick = [this] { apply(); };
    measure.setButtonText (T ("Medir retardo…"));
    measure.setTooltip (T ("Con un cable de una salida a una entrada, mide cuánto tarda cada tarjeta y las deja alineadas."));
    measure.onClick = [this] { launch (ctx, new DelayWizardPanel (ctx), T ("Medir el retardo de las tarjetas"), this); };
    close.setButtonText (T ("Cerrar"));
    close.onClick = [this] { closeWindow (*this); };

    for (auto* x : std::initializer_list<juce::Component*> { &intro, &outputTitle, &inputTitle, &message, &add, &use, &measure, &close })
        addAndMakeVisible (x);

    HelpCatalog::tag (*this, "settings.aggregate");
    ctx.studio.getAggregateType()->scanForDevices();

    if (config.cards.empty())
    {
        addCard();
        addCard();

        if (config.cards.size() == 2 && (config.cards[1].input.isEmpty() || config.cards[1].output.isEmpty()))
            config.cards.pop_back();                            // el audio de un monitor, por ejemplo
    }

    rebuild();
    startTimerHz (4);
    setSize (760, 470);
}

void AggregatePanel::show (AppContext& ctx, juce::Component* owner)
{
    launch (ctx, new AggregatePanel (ctx), T ("Tarjetas agregadas"), owner);
}

/** La siguiente tarjeta detectada que aun no esta en la lista. */
void AggregatePanel::addCard()
{
    if ((int) config.cards.size() >= maxCards) return;

    for (auto& s : ctx.studio.getAggregateType()->getSuggestedCards())
    {
        const bool used = std::any_of (config.cards.begin(), config.cards.end(), [&] (const AggregateCard& c)
        {
            return (s.output.isNotEmpty() && c.output == s.output) || (s.input.isNotEmpty() && c.input == s.input);
        });

        if (! used)
        {
            config.cards.push_back (s);
            return;
        }
    }

    message.setText (T ("No hay más tarjetas conectadas."), juce::dontSendNotification);
}

void AggregatePanel::rebuild()
{
    rows.clear();
    auto* type = ctx.studio.getAggregateType();

    for (size_t i = 0; i < config.cards.size(); ++i)
    {
        auto* r = rows.add (new Row());
        const auto& card = config.cards[i];
        style (r->title, txui::text, 14.0f, true);
        r->title.setText (i == 0 ? T ("Principal") : T ("Tarjeta ") + juce::String ((int) i + 1), juce::dontSendNotification);
        style (r->status, txui::dim, 12.0f);

        auto fill = [&] (juce::ComboBox& b, bool inputs, const juce::String& chosen)
        {
            b.addItem (T ("(ninguna)"), 1);
            auto names = type->getSystemDevices (inputs);
            if (chosen.isNotEmpty() && ! names.contains (chosen))
                names.add (chosen);                             // desconectada: se conserva
            for (int k = 0; k < names.size(); ++k) b.addItem (names[k], k + 2);
            b.setSelectedItemIndex (chosen.isEmpty() ? 0 : 1 + names.indexOf (chosen), juce::dontSendNotification);
        };
        fill (r->output, false, card.output);
        fill (r->input, true, card.input);
        r->remove.setButtonText (T ("Quitar"));
        r->remove.onClick = [this, i]
        {
            juce::MessageManager::callAsync ([safe = juce::Component::SafePointer<AggregatePanel> (this), i]
            {
                if (safe == nullptr) return;
                safe->readRows();
                if (i < safe->config.cards.size()) safe->config.cards.erase (safe->config.cards.begin() + (std::ptrdiff_t) i);
                safe->rebuild();
            });
        };

        for (auto* x : std::initializer_list<juce::Component*> { &r->title, &r->status, &r->output, &r->input, &r->remove })
            addAndMakeVisible (x);
    }

    add.setEnabled ((int) config.cards.size() < maxCards);
    resized();
    timerCallback();
}

void AggregatePanel::readRows()
{
    message.setText ({}, juce::dontSendNotification);

    for (int i = 0; i < rows.size(); ++i)
    {
        auto& c = config.cards[(size_t) i];
        auto chosen = [] (const juce::ComboBox& b) { return b.getSelectedItemIndex() > 0 ? b.getText() : juce::String(); };
        const auto o = chosen (rows[i]->output), in = chosen (rows[i]->input);

        if (o != c.output || in != c.input)
        {
            c = {};                                             // otra tarjeta: lo medido ya no vale
            c.output = o;
            c.input = in;
        }
    }
}

void AggregatePanel::apply()
{
    readRows();
    std::erase_if (config.cards, [] (const AggregateCard& c) { return c.output.isEmpty() && c.input.isEmpty(); });

    juce::StringArray outs, ins;
    for (auto& c : config.cards)
    {
        if ((c.output.isNotEmpty() && outs.contains (c.output)) || (c.input.isNotEmpty() && ins.contains (c.input)))
        {
            message.setText (T ("La misma tarjeta está dos veces."), juce::dontSendNotification);
            return;
        }
        outs.add (c.output);
        ins.add (c.input);
    }

    if (config.cards.empty())
    {
        message.setText (T ("Elige al menos una tarjeta."), juce::dontSendNotification);
        return;
    }

    if (auto* e = ctx.edit(); e != nullptr && e->getTransport().isPlaying())
    {
        message.setText (T ("Para la sesión antes de cambiar de tarjetas."), juce::dontSendNotification);
        return;
    }

    const auto error = ctx.studio.useAggregate (config);

    if (error.isNotEmpty())
        message.setText (T ("No se han podido abrir: ") + problemText (error), juce::dontSendNotification);
    else if (auto* e = ctx.edit())
        TrackHelpers::restoreInputs (*e);

    rebuild();
}

juce::String AggregatePanel::describe (const AggregateDevice::Status& s, double rate)
{
    using S = AggregateDevice::State;
    juce::String t;
    t << s.inputs << T (" entradas, ") << s.outputs << T (" salidas");

    if (s.state == S::closed) return t;

    if (s.state == S::failed)
        return T ("NO FUNCIONA") + (s.problem.isNotEmpty() ? ": " + problemText (s.problem) : juce::String()) + T (". Sus canales están en silencio.");

    t << T (" · ") << (s.state == S::exclusive ? T ("modo exclusivo") : T ("MODO COMPARTIDO: más retardo y Windows puede tocar el sonido"));
    if (s.state == S::shared && s.problem.isNotEmpty())
        t << " (" << problemText (s.problem) << ")";

    if (! s.main)
        t << T (" · ") << (s.locked ? T ("reloj ") + (s.driftPpm >= 0 ? "+" : "") + juce::String (juce::roundToInt (s.driftPpm)) + " ppm" : T ("enganchando…"))
          << (s.dropouts > 0 ? T (" · ") + juce::String (s.dropouts) + (s.dropouts == 1 ? T (" corte") : T (" cortes")) : juce::String());

    t << T (" · ") << (s.measured ? T ("retardo medido") : T ("retardo sin medir a ") + juce::String (rate / 1000.0, 1).replaceCharacter ('.', ',') + " kHz " + T ("con este búfer"));
    return t;
}

void AggregatePanel::timerCallback()
{
    auto* d = ctx.studio.getAggregateDevice();
    const bool inUse = d != nullptr && d->isOpen();
    const auto st = inUse ? d->getStatus() : std::vector<AggregateDevice::Status>();
    const auto used = inUse ? d->getConfig().cards : std::vector<AggregateCard>();

    for (int i = 0; i < rows.size(); ++i)
    {
        juce::String t = T ("Sin usar todavía: pulsa «Usar estas tarjetas».");
        auto colour = txui::dim;

        for (size_t k = 0; k < used.size(); ++k)
            if (used[k].output == config.cards[(size_t) i].output && used[k].input == config.cards[(size_t) i].input)
            {
                t = describe (st[k], d->getCurrentSampleRate());
                if (st[k].state == AggregateDevice::State::failed || st[k].state == AggregateDevice::State::shared) colour = warningColour;
            }

        rows[i]->status.setColour (juce::Label::textColourId, colour);
        rows[i]->status.setText (t, juce::dontSendNotification);
    }

    measure.setEnabled (inUse && ! st.empty() && st[0].inputs > 0 && st[0].outputs > 0);
}

void AggregatePanel::paint (juce::Graphics& g)
{
    g.setColour (juce::Colour (0xff2a2f36));

    for (auto* r : rows)
        g.fillRoundedRectangle (r->title.getBounds().getUnion (r->remove.getBounds()).getUnion (r->status.getBounds()).expanded (6, 4).toFloat(), 4.0f);
}

void AggregatePanel::resized()
{
    auto r = getLocalBounds().reduced (16, 12);
    auto buttons = r.removeFromBottom (30);
    close.setBounds (buttons.removeFromRight (90));
    buttons.removeFromRight (8);
    measure.setBounds (buttons.removeFromRight (140));
    buttons.removeFromRight (8);
    use.setBounds (buttons.removeFromRight (170));
    add.setBounds (buttons.removeFromLeft (130));
    message.setBounds (r.removeFromBottom (26));
    intro.setBounds (r.removeFromTop (56));

    auto columns = [] (juce::Rectangle<int> a)
    {
        std::array<juce::Rectangle<int>, 4> c;
        c[0] = a.removeFromLeft (90);
        c[3] = a.removeFromRight (70);
        a.removeFromRight (8);
        c[1] = a.removeFromLeft (a.getWidth() / 2 - 4);
        a.removeFromLeft (8);
        c[2] = a;
        return c;
    };

    const auto head = columns (r.removeFromTop (20));
    outputTitle.setBounds (head[1]);
    inputTitle.setBounds (head[2]);
    r.removeFromTop (6);

    for (auto* row : rows)
    {
        auto a = r.removeFromTop (54);
        r.removeFromTop (12);
        const auto c = columns (a.removeFromTop (26));
        row->title.setBounds (c[0].withTrimmedTop (4));
        row->output.setBounds (c[1]);
        row->input.setBounds (c[2]);
        row->remove.setBounds (c[3]);
        a.removeFromTop (4);
        row->status.setBounds (a);
    }

    repaint();
}

//==============================================================================
DelayWizardPanel::DelayWizardPanel (AppContext& c)
    : ctx (c),
      cards (c.studio.getAggregateDevice() != nullptr ? c.studio.getAggregateDevice()->getStatus() : std::vector<AggregateDevice::Status>()),
      wizard (cards)
{
    style (progress, txui::dim);
    style (instruction, txui::text, 16.0f, true);
    style (warning, warningColour, 13.0f);
    style (result, txui::text);
    warning.setText (T ("Suena un barrido corto. Baja los monitores y quita los auriculares. En la entrada: nivel de línea, sin 48 V, "
                        "sin AIR ni graves cortados, y la escucha directa (Direct Monitor) apagada."), juce::dontSendNotification);
    MainKey::accept (measureButton);
    measureButton.onClick = [this] { finished ? finish() : next(); };
    skipButton.setButtonText (T ("Saltar"));
    skipButton.setTooltip (T ("Se queda con lo que declara el controlador."));
    skipButton.onClick = [this] { ++step; result.setText ({}, juce::dontSendNotification); update(); };
    cancelButton.setButtonText (T ("Cancelar"));
    cancelButton.onClick = [this] { closeWindow (*this); };

    for (auto* x : std::initializer_list<juce::Component*> { &progress, &instruction, &warning, &result, &measureButton, &skipButton, &cancelButton })
        addAndMakeVisible (x);

    update();
    setSize (600, 290);
}

DelayWizardPanel::~DelayWizardPanel()
{
    if (auto* d = ctx.studio.getAggregateDevice())
        d->cancelProbe();
}

void DelayWizardPanel::resized()
{
    auto r = getLocalBounds().reduced (16);
    progress.setBounds (r.removeFromTop (22));
    instruction.setBounds (r.removeFromTop (72));
    auto buttons = r.removeFromBottom (30);
    cancelButton.setBounds (buttons.removeFromLeft (110));
    measureButton.setBounds (buttons.removeFromRight (130));
    buttons.removeFromRight (8);
    skipButton.setBounds (buttons.removeFromRight (100));
    r.removeFromBottom (8);
    warning.setBounds (r.removeFromBottom (56));
    result.setBounds (r);
}

void DelayWizardPanel::update()
{
    const auto& steps = wizard.getSteps();
    finished = step >= steps.size();

    if (finished)
    {
        progress.setText ({}, juce::dontSendNotification);
        instruction.setText (steps.empty() ? T ("La tarjeta principal necesita al menos una entrada y una salida para medir.")
                                           : T ("Medida terminada. Al guardar, el sonido se corta un momento."), juce::dontSendNotification);
        measureButton.setButtonText (steps.empty() ? T ("Cerrar") : T ("Guardar"));
        skipButton.setVisible (false);
        return;
    }

    const auto& s = steps[step];
    const auto& from = cards[(size_t) (s.toCard ? 0 : s.card)];
    const auto& to = cards[(size_t) (s.toCard ? s.card : 0)];
    progress.setText (T ("Paso ") + juce::String ((int) step + 1) + T (" de ") + juce::String ((int) steps.size()), juce::dontSendNotification);
    instruction.setText (T ("Conecta con un cable la salida 1 de «") + from.name + T ("» a la entrada 1 de «") + to.name + T ("» y pulsa «Medir»."),
                         juce::dontSendNotification);
    measureButton.setButtonText (T ("Medir"));
    skipButton.setVisible (step > 0);                           // sin el primero no hay con que comparar
}

void DelayWizardPanel::next()
{
    auto* d = ctx.studio.getAggregateDevice();

    if (d == nullptr || measuring) return;

    if (auto* e = ctx.edit(); e != nullptr && e->getTransport().isPlaying())
        e->getTransport().stop (false, false);

    // Recien abiertas, los relojes todavia se estan asentando
    for (auto& s : d->getStatus())
        if (! s.locked && s.state != AggregateDevice::State::failed)
        {
            result.setText (T ("Las tarjetas aún se están enganchando. Espera unos segundos y pulsa otra vez."), juce::dontSendNotification);
            return;
        }

    const auto& s = wizard.getSteps()[step];

    if (d->startProbe (s.output, s.input))
    {
        measuring = true;
        measureButton.setEnabled (false);
        result.setText (T ("Midiendo…"), juce::dontSendNotification);
        startTimerHz (10);
    }
}

void DelayWizardPanel::timerCallback()
{
    auto* d = ctx.studio.getAggregateDevice();

    if (d != nullptr && d->isProbeRunning()) return;

    stopTimer();
    measuring = false;
    measureButton.setEnabled (true);
    const auto r = d != nullptr ? d->getProbeResult() : DelayProbe::Result();

    if (! r.found)
    {
        result.setText (T ("No ha llegado la señal. Comprueba el cable y sube la ganancia de la entrada."), juce::dontSendNotification);
        return;
    }

    wizard.setResult ((int) step, r.samples);
    const double ms = r.samples * 1000.0 / d->getCurrentSampleRate();
    result.setText (T ("Llega: ") + juce::String (r.samples, 1).replaceCharacter ('.', ',') + T (" muestras (")
                      + juce::String (ms, 2).replaceCharacter ('.', ',') + " ms)", juce::dontSendNotification);
    ++step;
    update();
}

void DelayWizardPanel::finish()
{
    if (auto* d = ctx.studio.getAggregateDevice(); d != nullptr && ! wizard.getSteps().empty())
    {
        const auto config = wizard.apply (d->getConfig(), d->getCurrentSampleRate(), d->getCurrentBufferSizeSamples(),
                                          d->getInputLatencyInSamples() + d->getOutputLatencyInSamples());

        if (ctx.studio.useAggregate (config).isEmpty())
            if (auto* e = ctx.edit())
                TrackHelpers::restoreInputs (*e);
    }

    closeWindow (*this);
}

} // namespace txs
