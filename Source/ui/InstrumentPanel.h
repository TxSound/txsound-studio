#pragma once

#include "AppContext.h"
#include "engine/MidiIn.h"

namespace txs
{

/** Un teclado pequeno en la pista de instrumento: se ilumina cuando llegan notas y avisa en ambar si falta algo para que suene.
    Al pulsarlo, los pasos: instrumento, entrada MIDI, escuchar, y el teclado en pantalla. */
class MidiButton : public juce::Button,
                   private juce::Timer,
                   private te::MidiInputDevice::MidiKeyChangeDispatcher::Listener
{
public:
    MidiButton (AppContext&, te::AudioTrack&, std::function<void()> scanPlugins = {});
    ~MidiButton() override;

    juce::PopupMenu buildMenu();

private:
    void paintButton (juce::Graphics&, bool over, bool down) override;
    void clicked() override;
    void timerCallback() override;
    void midiKeyStateChanged (te::AudioTrack*, const juce::Array<int>& on, const juce::Array<int>&, const juce::Array<int>& off) override;

    AppContext& ctx;
    te::AudioTrack::Ptr track;
    std::function<void()> scan;
    MidiIn::Missing missing = MidiIn::Missing::nothing;
    juce::uint32 lastNote = 0;
    bool lit = false;
    juce::SharedResourcePointer<te::MidiInputDevice::MidiKeyChangeDispatcher> dispatcher;
};

/** Lo que falta para que suene una pista de instrumento, en corto (cabecera) o explicado (teclado en pantalla). */
juce::String shortStatus (MidiIn::Missing);
juce::String longStatus (MidiIn::Missing);

/** Teclado en pantalla: toca la pista de instrumento elegida como si fuera su teclado MIDI, y lo que se toca se graba igual. */
class KeyboardPanel : public juce::Component,
                      private juce::MidiKeyboardState::Listener,
                      private juce::Timer
{
public:
    KeyboardPanel (AppContext&, std::function<te::AudioTrack*()> trackToPlay);
    ~KeyboardPanel() override;

    void resized() override;
    void paint (juce::Graphics&) override;

    /** Suelta las teclas (al cerrar la ventana). */
    void allOff()                           { state.allNotesOff (0); }
    void focusKeys()                        { keys.grabKeyboardFocus(); }
    juce::String getStatus() const          { return status.getText(); }

private:
    void handleNoteOn (juce::MidiKeyboardState*, int channel, int note, float velocity) override;
    void handleNoteOff (juce::MidiKeyboardState*, int channel, int note, float velocity) override;
    void timerCallback() override;

    AppContext& ctx;
    std::function<te::AudioTrack*()> getTrack;
    juce::MidiKeyboardState state;
    juce::MidiKeyboardComponent keys { state, juce::MidiKeyboardComponent::horizontalKeyboard };
    juce::Label name, status;
    juce::TextButton fix, down { T ("Octava −") }, up { T ("Octava +") };
    MidiIn::Missing missing = MidiIn::Missing::nothing;
    te::EditItemID playing;
    int octave = 5;
};

} // namespace txs
