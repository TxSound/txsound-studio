#include "InstrumentPanel.h"
#include "MixerView.h"
#include "engine/TrackHelpers.h"

namespace txs
{

static const juce::Colour lacking { 0xffe8a23a }, noteColour { 0xff4caf6a };

juce::String shortStatus (MidiIn::Missing m)
{
    switch (m)
    {
        case MidiIn::Missing::instrument:   return T ("FALTA EL INSTRUMENTO");
        case MidiIn::Missing::input:        return T ("FALTA LA ENTRADA MIDI");
        case MidiIn::Missing::keyboard:     return T ("TECLADO SIN CONECTAR");
        case MidiIn::Missing::arm:          return T ("PULSA R PARA TOCAR");
        case MidiIn::Missing::nothing:      break;
    }

    return T ("INSTRUMENTO · LISTO");
}

juce::String longStatus (MidiIn::Missing m)
{
    switch (m)
    {
        case MidiIn::Missing::instrument:   return T ("La pista todavía no tiene instrumento. Elige uno y ya podrás tocar.");
        case MidiIn::Missing::input:        return T ("La pista no tiene entrada MIDI: no le llega ningún teclado.");
        case MidiIn::Missing::keyboard:     return T ("El teclado elegido no está conectado, o lo está usando otro programa.");
        case MidiIn::Missing::arm:          return T ("La pista no está armada (R): no suena lo que tocas, solo lo que ya tiene grabado.");
        case MidiIn::Missing::nothing:      break;
    }

    return T ("Lista: toca con el ratón, con las letras A, S, D… del ordenador o con tu teclado MIDI. Grabar lo graba.");
}

//==============================================================================
MidiButton::MidiButton (AppContext& c, te::AudioTrack& t, std::function<void()> s)
    : juce::Button (T ("Entrada MIDI")), ctx (c), track (&t), scan (std::move (s))
{
    HelpCatalog::tag (*this, "track.midi");
    setWantsKeyboardFocus (false);
    dispatcher->listeners.add (this);
    startTimerHz (10);
    timerCallback();
}

MidiButton::~MidiButton()       { dispatcher->listeners.remove (this); }

void MidiButton::midiKeyStateChanged (te::AudioTrack* t, const juce::Array<int>& on, const juce::Array<int>&, const juce::Array<int>&)
{
    if (t == track.get() && ! on.isEmpty())
        lastNote = juce::Time::getMillisecondCounter();
}

void MidiButton::timerCallback()
{
    const auto now = MidiIn::missing (*track);
    const bool on = lastNote != 0 && juce::Time::getMillisecondCounter() - lastNote < 250;

    if (std::exchange (missing, now) != now || std::exchange (lit, on) != on)
        repaint();
}

void MidiButton::paintButton (juce::Graphics& g, bool over, bool isDown)
{
    auto r = getLocalBounds().toFloat().reduced (0.5f);
    g.setColour (juce::Colour (0xff262a30).brighter (isDown ? 0.2f : over ? 0.1f : 0.0f));
    g.fillRoundedRectangle (r, 3.0f);
    g.setColour (lit ? noteColour : missing != MidiIn::Missing::nothing ? lacking : txui::border);
    g.drawRoundedRectangle (r, 3.0f, lit || missing != MidiIn::Missing::nothing ? 1.5f : 1.0f);

    // Cuatro teclas
    auto k = r.withSizeKeepingCentre (juce::jmin (16.0f, r.getWidth() - 6.0f), juce::jmin (11.0f, r.getHeight() - 6.0f));
    g.setColour (lit ? noteColour.brighter (0.4f) : missing == MidiIn::Missing::nothing ? txui::text : lacking);
    g.fillRect (k);
    g.setColour (juce::Colour (0xff15181c));
    const float w = k.getWidth() / 4.0f;

    for (int i = 1; i < 4; ++i)
    {
        g.fillRect (juce::Rectangle<float> (k.getX() + i * w - 0.5f, k.getY(), 1.0f, k.getHeight()));
        g.fillRect (juce::Rectangle<float> (k.getX() + i * w - w * 0.3f, k.getY(), w * 0.6f, k.getHeight() * 0.58f));
    }
}

juce::PopupMenu MidiButton::buildMenu()
{
    juce::PopupMenu m;
    const te::AudioTrack::Ptr t = track;
    te::Plugin::Ptr instrument = TrackHelpers::getInstrument (*track);
    m.addSectionHeader (missing == MidiIn::Missing::nothing ? T ("Lista: toca el teclado") : T ("Para que suene"));

    if (instrument == nullptr)
        m.addItem (T ("1. Elegir instrumento…"), [safe = juce::Component::SafePointer<MidiButton> (this)]
        {
            if (safe != nullptr)
                MixerView::showPluginMenu (safe->ctx, *safe, safe->track->pluginList, 0, false, safe->scan, safe->track.get());
        });
    else
        m.addItem (T ("1. Instrumento: ") + instrument->getName(), true, true, [instrument] { instrument->showWindowExplicitly(); });

    juce::PopupMenu in;
    const auto now = MidiIn::chosen (*track);
    auto choose = [t] (const juce::String& choice)
    {
        t->edit.getUndoManager().beginNewTransaction (T ("Entrada MIDI"));
        MidiIn::choose (*t, choice);
    };
    auto ports = MidiIn::ports (track->edit.engine);
    in.addItem (MidiIn::describe (MidiIn::all), true, now == MidiIn::all, [choose] { choose (MidiIn::all); });

    if (ports.isEmpty())
        in.addItem (T ("(no hay teclados MIDI conectados)"), false, false, [] {});

    for (auto& p : ports)
        in.addItem (p, true, now == p, [choose, p] { choose (p); });

    if (now.isNotEmpty() && now != MidiIn::all && ! ports.contains (now))
        in.addItem (now + T ("   (sin conectar)"), true, true, [] {});

    in.addSeparator();
    in.addItem (MidiIn::describe ({}), true, now.isEmpty(), [choose] { choose ({}); });
    m.addSubMenu (T ("2. Entrada MIDI: ") + MidiIn::describe (now), in, true, nullptr, now.isNotEmpty() && missing != MidiIn::Missing::keyboard);

    m.addItem (T ("3. Escuchar y grabar (R)"), now.isNotEmpty(), TrackHelpers::isArmed (*track), [t] { TrackHelpers::setArmed (*t, ! TrackHelpers::isArmed (*t)); });
    m.addSeparator();
    m.addItem (T ("Teclado en pantalla…"), [safe = juce::Component::SafePointer<MidiButton> (this)]
    {
        if (safe != nullptr)
            safe->ctx.commands.invokeDirectly (Cmd::midiKeyboard, true);
    });
    return m;
}

void MidiButton::clicked()
{
    timerCallback();
    buildMenu().showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this));
}

//==============================================================================
KeyboardPanel::KeyboardPanel (AppContext& c, std::function<te::AudioTrack*()> f) : ctx (c), getTrack (std::move (f))
{
    HelpCatalog::tag (*this, "keyboard.panel");
    HelpCatalog::tag (keys, "keyboard.panel");
    HelpCatalog::tag (fix, "keyboard.fix");
    HelpCatalog::tag (down, "keyboard.octave");
    HelpCatalog::tag (up, "keyboard.octave");
    name.setFont (juce::FontOptions (15.0f, juce::Font::bold));
    name.setInterceptsMouseClicks (false, false);
    status.setColour (juce::Label::textColourId, txui::dim);
    status.setInterceptsMouseClicks (false, false);
    status.setMinimumHorizontalScale (0.8f);

    // Las letras del ordenador, como en Nuendo: la fila de en medio son las blancas (hasta la L: la siguiente cambia con el idioma)
    keys.clearKeyMappings();
    const juce::String letters ("awsedftgyhujkol");
    for (int i = 0; i < letters.length(); ++i)
        keys.setKeyPressForNote (juce::KeyPress (letters[i], 0, 0), i);

    keys.setKeyPressBaseOctave (octave);
    keys.setLowestVisibleKey (36);
    keys.setVelocity (0.8f, true);
    keys.setMidiChannel (1);
    keys.setWantsKeyboardFocus (true);

    for (auto b : { &down, &up })
    {
        b->setWantsKeyboardFocus (false);
        b->onClick = [this, step = b == &up ? 1 : -1]
        {
            state.allNotesOff (0);
            octave = juce::jlimit (1, 8, octave + step);
            keys.setKeyPressBaseOctave (octave);
            keys.setLowestVisibleKey (juce::jmax (0, octave * 12 - 24));
        };
    }

    // Lo que falta, resuelto con un boton
    fix.setWantsKeyboardFocus (false);
    fix.onClick = [this]
    {
        auto t = getTrack();

        if (t == nullptr)
            ctx.commands.invokeDirectly (Cmd::addInstrumentTrack, true);
        else if (missing == MidiIn::Missing::instrument)
            MixerView::showPluginMenu (ctx, fix, t->pluginList, 0, false, {}, t);
        else if (missing == MidiIn::Missing::arm)
            TrackHelpers::setArmed (*t, true);
        else
        {
            t->edit.getUndoManager().beginNewTransaction (T ("Entrada MIDI"));
            MidiIn::choose (*t, MidiIn::all);
        }

        timerCallback();
        keys.grabKeyboardFocus();
    };

    for (auto x : std::initializer_list<juce::Component*> { &name, &status, &fix, &down, &up, &keys })
        addAndMakeVisible (x);

    state.addListener (this);
    startTimerHz (8);
    timerCallback();
    setSize (820, 190);
}

KeyboardPanel::~KeyboardPanel()         { state.removeListener (this); }

void KeyboardPanel::handleNoteOn (juce::MidiKeyboardState*, int channel, int note, float velocity)
{
    if (auto t = getTrack())
    {
        playing = t->itemID;
        MidiIn::play (*t, juce::MidiMessage::noteOn (channel, note, velocity));
    }
}

void KeyboardPanel::handleNoteOff (juce::MidiKeyboardState*, int channel, int note, float velocity)
{
    // A la pista donde empezo la nota, aunque entretanto se haya elegido otra
    if (auto e = ctx.edit())
        if (auto t = dynamic_cast<te::AudioTrack*> (te::findTrackForID (*e, playing)))
            MidiIn::play (*t, juce::MidiMessage::noteOff (channel, note, velocity));
}

void KeyboardPanel::timerCallback()
{
    auto t = getTrack();
    missing = t != nullptr ? MidiIn::missing (*t) : MidiIn::Missing::instrument;
    name.setText (t != nullptr ? t->getName() : T ("No hay ninguna pista de instrumento"), juce::dontSendNotification);
    status.setText (t != nullptr ? longStatus (missing) : T ("Crea una y elígele un instrumento: ya sale lista para tocar."), juce::dontSendNotification);
    status.setColour (juce::Label::textColourId, t == nullptr || missing != MidiIn::Missing::nothing ? lacking : txui::dim);
    fix.setButtonText (t == nullptr ? T ("Crear la pista") : missing == MidiIn::Missing::instrument ? T ("Elegir instrumento…")
                                                           : missing == MidiIn::Missing::arm ? T ("Armarla (R)") : T ("Usar todos los teclados"));
    fix.setVisible (t == nullptr || missing != MidiIn::Missing::nothing);
}

void KeyboardPanel::paint (juce::Graphics& g)           { g.fillAll (juce::Colour (0xff1b1e23)); }

void KeyboardPanel::resized()
{
    auto r = getLocalBounds().reduced (10, 8);
    auto top = r.removeFromTop (26);
    up.setBounds (top.removeFromRight (84).reduced (2, 1));
    down.setBounds (top.removeFromRight (84).reduced (2, 1));
    fix.setBounds (top.removeFromRight (180).reduced (2, 1));
    name.setBounds (top);
    status.setBounds (r.removeFromTop (22));
    r.removeFromTop (6);
    keys.setBounds (r);
    keys.setKeyWidth (juce::jlimit (16.0f, 40.0f, r.getHeight() * 0.22f));
}

} // namespace txs
