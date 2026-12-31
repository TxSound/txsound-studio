#include "TalkbackPanel.h"
#include "UiScale.h"
#include "WindowPlace.h"
#include "Dialogs.h"

namespace txs
{

//==============================================================================
void TalkButton::Hold::mouseDown (const juce::MouseEvent& m)
{
    if (m.mods.isLeftButtonDown() && isEnabled() && onHold)
        onHold (true);
}

void TalkButton::Hold::mouseUp (const juce::MouseEvent&)
{
    if (onHold)
        onHold (false);
}

void TalkButton::Hold::paintButton (juce::Graphics& g, bool over, bool down)
{
    TextButton::paintButton (g, over, down);

    if (level > 0.0f)
    {
        auto r = getLocalBounds().reduced (6, 3).removeFromBottom (3).toFloat();
        g.setColour (juce::Colours::white.withAlpha (0.85f));
        g.fillRect (r.withWidth (r.getWidth() * juce::jmin (1.0f, level)));
    }
}

TalkButton::TalkButton (AppContext& c) : ctx (c)
{
    talk.setButtonText ("Hablar");
    options.setButtonText (juce::String::charToString (0x25be));
    options.setTooltip (T ("Ajustes del talkback: micro, modo y atenuación"));

    for (auto* b : { (juce::TextButton*) &talk, &options })
    {
        addAndMakeVisible (b);
        b->setWantsKeyboardFocus (false);
    }

    talk.setColour (juce::TextButton::buttonOnColourId, txui::hot);
    talk.onHold = [this] (bool down)
    {
        if (down)
            TalkbackPanel::press (ctx, Talkback::mouse);
        else if (auto t = Talkback::current())
            t->release (Talkback::mouse);
    };
    options.onClick = [this] { TalkbackPanel::show (ctx); };
    HelpCatalog::tag (talk, "talkback");
    HelpCatalog::tag (options, "talkback");

    if (auto t = Talkback::current())
        t->addChangeListener (this);
}

TalkButton::~TalkButton()
{
    if (auto t = Talkback::current())
        t->removeChangeListener (this);
}

bool TalkButton::refresh()
{
    auto t = Talkback::current();

    if (t == nullptr)
        return false;

    // Recorrer los plugins de la sesion 25 veces por segundo no hace falta
    if (const auto now = juce::Time::getMillisecondCounter(); now - lastSearch > 400)
    {
        lastSearch = now;
        state = Connect::state (ctx.edit());
        const int who = Connect::listeners (ctx.edit());
        const auto why = t->whyNot();
        talk.setTooltip (why.isNotEmpty() ? why
                                          : who == 0 ? T ("No hay nadie conectado todavía.") : T ("Te oyen: ") + Connect::listenersText (who));
        talk.setAlpha (why.isNotEmpty() || who == 0 ? 0.6f : 1.0f);
    }

    const float level = t->isOn() ? juce::jmap (juce::jlimit (-50.0f, 0.0f, t->getAndResetPeakDb()), -50.0f, 0.0f, 0.0f, 1.0f) : 0.0f;
    talk.setToggleState (t->isOn(), juce::dontSendNotification);

    // Abierto por el automatico: en verde y con otra palabra, para no confundirlo con estar pulsando
    if (const bool open = t->isOpenByItself(); talk.getButtonText() != (open ? T ("Te oyen") : T ("Hablar")))
    {
        talk.setButtonText (open ? T ("Te oyen") : T ("Hablar"));
        talk.setColour (juce::TextButton::buttonOnColourId, open ? juce::Colour (0xff4caf6a) : txui::hot);
    }

    if (std::abs (level - talk.level) > 0.01f)
    {
        talk.level = level;
        talk.repaint();
    }

    return state != Connect::State::absent;
}

void TalkButton::resized()
{
    auto r = getLocalBounds();
    options.setBounds (r.removeFromRight (26));
    talk.setBounds (r.withTrimmedRight (2));
}

//==============================================================================
void TalkbackPanel::press (AppContext& ctx, Talkback::Source source)
{
    if (auto t = Talkback::current())
        if (const auto why = t->press (source); why.isNotEmpty())
            show (ctx, why);
}

void TalkbackPanel::show (AppContext& ctx, const juce::String& why)
{
    static juce::Component::SafePointer<juce::DialogWindow> window;     // con la tecla mantenida llegarian muchas

    if (window != nullptr)
        return window->toFront (true);

    auto* panel = new TalkbackPanel (ctx);

    if (why.isNotEmpty())
        panel->status.setText (why, juce::dontSendNotification);

    juce::DialogWindow::LaunchOptions o;
    o.dialogTitle = "Talkback";
    o.content.setOwned (UiScale::fitted (std::unique_ptr<juce::Component> (panel), UiScale::screenFor (juce::TopLevelWindow::getActiveTopLevelWindow())).release());
    o.dialogBackgroundColour = juce::Colour (0xff1a1d21);
    o.escapeKeyTriggersCloseButton = true;
    o.useNativeTitleBar = true;
    o.resizable = false;
    window = o.launchAsync();
    if (window != nullptr) WindowPlace::keep (*window, "Talkback");
}

TalkbackPanel::TalkbackPanel (AppContext& c) : ctx (c)
{
    auto row = [this] (juce::Label& l, const juce::String& text)
    {
        l.setText (text, juce::dontSendNotification);
        l.setColour (juce::Label::textColourId, txui::text);
        addAndMakeVisible (l);
    };

    row (inputLabel, T ("Mi micro está en"));
    row (gainLabel, T ("Ganancia del micro"));
    row (modeLabel, T ("Al pulsar «Hablar»"));
    row (dimLabel, T ("Bajar lo demás al hablar"));
    row (buttonLabel, T ("Botón de la controladora"));
    row (keyLabel, T ("Tecla"));

    mode.addItem (T ("Hablo mientras lo mantengo pulsado"), 1);
    mode.addItem (T ("Se queda abierto hasta pulsar otra vez"), 2);

    for (auto* s : { &gain, &dim })
    {
        s->setSliderStyle (juce::Slider::LinearHorizontal);
        s->setTextBoxStyle (juce::Slider::TextBoxRight, false, 80, 24);
        s->onValueChange = [this] { store(); };
        addAndMakeVisible (s);
    }

    gain.setRange (Talkback::minGain, Talkback::maxGain, 0.5);
    gain.setDoubleClickReturnValue (true, 0.0);
    gain.textFromValueFunction = [] (double v) { return Fmt::db ((float) v) + " dB"; };
    dim.setRange (Talkback::minDim, 0.0, 1.0);
    dim.setDoubleClickReturnValue (true, -12.0);
    dim.textFromValueFunction = [] (double v) { return v >= 0.0 ? juce::String ("Nada") : juce::String ((int) v) + " dB"; };
    dim.setTooltip (T ("Mientras hablas baja el programa que oyen la locución y la dirección, y también tus monitores."));

    for (auto* b : { &input, &mode })
    {
        b->onChange = [this] { store(); };
        addAndMakeVisible (b);
    }

    automatic.setButtonText (T ("Talkback automático: abierto en parada y reproduciendo, cerrado al grabar"));
    automaticDim.setButtonText (T ("Bajar lo demás también mientras está abierto solo"));
    automatic.setTooltip (T ("Con los altavoces del estudio abiertos, tu micro los recogería y les llegaría eco: usa cascos o baja la escucha."));

    for (auto* b : { &automatic, &automaticDim })
    {
        b->onClick = [this] { store(); };
        addAndMakeVisible (b);
        HelpCatalog::tag (*b, "talkback.auto");
    }

    learn.onClick = [] { if (auto t = Talkback::current()) { if (t->isLearning()) t->cancelLearning(); else t->learnButton(); } };
    clear.setButtonText ("Quitar");
    clear.onClick = [] { if (auto t = Talkback::current()) t->setButton ({}); };
    addAndMakeVisible (learn);
    addAndMakeVisible (clear);
    keyValue.setColour (juce::Label::textColourId, txui::dim);
    addAndMakeVisible (keyValue);
    status.setColour (juce::Label::textColourId, txui::warm);
    status.setJustificationType (juce::Justification::topLeft);
    addAndMakeVisible (status);

    if (auto t = Talkback::current())
        t->addChangeListener (this);

    load();
    startTimerHz (20);
    setSize (580, 410);
}

TalkbackPanel::~TalkbackPanel()
{
    if (auto t = Talkback::current())
    {
        t->removeChangeListener (this);

        if (t->isLearning())
            t->cancelLearning();
    }
}

juce::String TalkbackPanel::keyText() const
{
    juce::StringArray s;

    for (auto& k : ctx.commands.getKeyMappings()->getKeyPressesAssignedToCommand (Cmd::talkback))
        s.add (Shortcuts::keyText (k));

    return s.isEmpty() ? T ("Sin tecla. Se elige en Ayuda > Atajos de teclado.") : s.joinIntoString (" o ") + T ("   (se cambia en Ayuda > Atajos de teclado)");
}

void TalkbackPanel::load()
{
    auto t = Talkback::current();

    if (t == nullptr)
        return;

    const juce::ScopedValueSetter<bool> guard (loading, true);
    const auto& s = t->getSettings();
    auto names = t->getInputs();
    input.clear (juce::dontSendNotification);

    if (s.input.isNotEmpty() && ! names.contains (s.input))
    {
        input.addItem (s.input + T (" (no está)"), 1000);
        input.setSelectedId (1000, juce::dontSendNotification);
    }

    for (int i = 0; i < names.size(); ++i)
        input.addItem (names[i], i + 1);

    if (const int i = names.indexOf (s.input); i >= 0)
        input.setSelectedId (i + 1, juce::dontSendNotification);

    input.setTextWhenNothingSelected (names.isEmpty() ? T ("La tarjeta no tiene entradas") : T ("Elige la entrada…"));
    mode.setSelectedId (s.latched ? 2 : 1, juce::dontSendNotification);

    if (! gain.isMouseButtonDown()) gain.setValue (s.gainDb, juce::dontSendNotification);
    if (! dim.isMouseButtonDown())  dim.setValue (s.dimDb, juce::dontSendNotification);

    automatic.setToggleState (s.automatic, juce::dontSendNotification);
    automaticDim.setToggleState (s.automaticDim, juce::dontSendNotification);
    automaticDim.setEnabled (s.automatic);

    const auto b = t->getButton();
    learn.setButtonText (t->isLearning() ? T ("Pulsa el botón en la controladora…") : b.kind == Talkback::Button::none ? T ("Asignar…") : b.name());
    clear.setEnabled (b.kind != Talkback::Button::none);
    keyValue.setText (keyText(), juce::dontSendNotification);
}

void TalkbackPanel::store()
{
    auto t = Talkback::current();

    if (loading || t == nullptr)
        return;

    auto s = t->getSettings();

    if (const int id = input.getSelectedId(); id > 0 && id < 1000)
        s.input = t->getInputs()[id - 1];

    s.gainDb = (float) gain.getValue();
    s.dimDb = (float) dim.getValue();
    s.latched = mode.getSelectedId() == 2;
    s.automatic = automatic.getToggleState();
    s.automaticDim = automaticDim.getToggleState();
    t->setSettings (s);
}

void TalkbackPanel::timerCallback()
{
    auto t = Talkback::current();

    if (t == nullptr)
        return;

    level = juce::jmax (t->getAndResetPeakDb(), level - 1.5f);
    repaint (meter);

    const auto why = t->whyNot();
    const int who = Connect::listeners (ctx.edit());
    status.setColour (juce::Label::textColourId, why.isNotEmpty() ? txui::warm : txui::dim);
    status.setText (why.isNotEmpty() ? why
                    : who == 0 ? T ("Todo listo. No hay nadie conectado todavía.")
                               : T ("Te oyen: ") + Connect::listenersText (who) + T (". El micro no suena en tus monitores, no se graba y no se exporta."),
                    juce::dontSendNotification);
}

void TalkbackPanel::paint (juce::Graphics& g)
{
    auto r = meter.toFloat();
    g.setColour (txui::border);
    g.fillRect (r);
    const float x = juce::jmap (juce::jlimit (-60.0f, 0.0f, level), -60.0f, 0.0f, 0.0f, 1.0f);
    g.setColour (level > -3.0f ? txui::hot : level > -12.0f ? txui::warm : txui::accent);
    g.fillRect (r.withWidth (r.getWidth() * x));
}

void TalkbackPanel::resized()
{
    auto r = getLocalBounds().reduced (16);

    auto line = [&r] (juce::Label& l, std::initializer_list<std::pair<juce::Component*, int>> items)
    {
        auto a = r.removeFromTop (28);
        r.removeFromTop (8);
        l.setBounds (a.removeFromLeft (190));

        for (auto& [c, w] : items)
        {
            c->setBounds (a.removeFromLeft (w));
            a.removeFromLeft (8);
        }
    };

    line (inputLabel, { { &input, 350 } });
    line (gainLabel, { { &gain, 350 } });
    meter = r.removeFromTop (8).withTrimmedLeft (190).withWidth (350);
    r.removeFromTop (12);
    line (modeLabel, { { &mode, 350 } });
    line (dimLabel, { { &dim, 350 } });
    automatic.setBounds (r.removeFromTop (28));
    r.removeFromTop (4);
    automaticDim.setBounds (r.removeFromTop (28).withTrimmedLeft (24));
    r.removeFromTop (10);
    line (buttonLabel, { { &learn, 262 }, { &clear, 80 } });
    line (keyLabel, { { &keyValue, 358 } });
    status.setBounds (r);
}

} // namespace txs
