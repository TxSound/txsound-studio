#include "HuiSurface.h"
#include "Recorder.h"
#include "Talkback.h"

namespace txs
{

HuiSurface::HuiSurface (te::ExternalControllerManager& m) : te::ControlSurface (m)
{
    deviceDescription = name;
    needsMidiChannel = true;
    needsMidiBackChannel = true;
    wantsClock = false;
    deletable = false;
    numberOfFaderChannels = 8;
    numCharactersForTrackNames = 4;
    numParameterControls = 0;
    numCharactersForParameterLabels = 0;
    numMarkers = 0;
    numCharactersForMarkerLabels = 0;
}

HuiSurface::~HuiSurface()
{
    stopTimer();
    notifyListenersOfDeletion();
}

void HuiSurface::initialiseDevice (bool connect)
{
    online = connect;

    if (! connect)
    {
        stopTimer();
        return;
    }

    // Luces de canal apagadas; el estado real llega despues desde Tracktion
    for (int z = 0; z < 8; ++z)
        for (int p : { (int) portSelect, (int) portMute, (int) portSolo, (int) portRec })
            led (z, p, false);

    lastPing = 0;
    refreshAutomationLights (true);
    timerCallback();
    startTimer (100);   // luces de automatizacion y, cada segundo, el ping: sin el, una HUI se desconecta a los ~2 s
}

void HuiSurface::shutDownDevice()
{
    stopTimer();

    if (online)
        for (int z = 0; z < 8; ++z)
            for (int p : { (int) portSelect, (int) portMute, (int) portSolo, (int) portRec })
                led (z, p, false);

    online = false;
}

void HuiSurface::timerCallback()
{
    const auto now = juce::Time::getMillisecondCounter();

    if (lastPing == 0 || now - lastPing >= 950)
    {
        lastPing = juce::jmax ((juce::uint32) 1, now);
        send (juce::MidiMessage (0x90, 0x00, 0x00));
    }

    refreshAutomationLights();
}

void HuiSurface::refreshAutomationLights (bool all)
{
    using Mode = Automation::Mode;
    const auto mode = automation.mode();
    const int now = mode ? (int) *mode : -1;

    if (all || now != shownMode)
    {
        shownMode = now;
        led (zoneAutoMode, autoTrim,  false);
        led (zoneAutoMode, autoLatch, now == (int) Mode::latch);
        led (zoneAutoMode, autoRead,  now == (int) Mode::read);
        led (zoneAutoMode, autoOff,   now == (int) Mode::off);
        led (zoneAutoMode, autoWrite, now == (int) Mode::write);
        led (zoneAutoMode, autoTouch, now == (int) Mode::touch);
    }

    int zone = 0, port = 0;

    if (const int talk = Talkback::lightFor (Talkback::Button::hui, zone, port); all || talk != shownTalk)
    {
        shownTalk = talk;

        if (talk >= 0)
            led (zone, port, talk > 0);
    }

    for (int i = 0; i < 8; ++i)
        if (const bool m = automation.isAutoMuted (i); all || m != ((autoMuted & (1 << i)) != 0))
        {
            autoMuted = m ? autoMuted | (1 << i) : autoMuted & ~(1 << i);

            if (auto t = automation.track (i))
                updateSoloAndMute (i, t->getMuteAndSoloLightState(), true);
        }
}

void HuiSurface::send (const juce::MidiMessage& m)
{
    if (onSend)
        onSend (m);

    sendMidiCommandToController (0, m);
}

void HuiSurface::led (int zone, int port, bool on)
{
    send (juce::MidiMessage (0xb0, 0x0c, zone));
    send (juce::MidiMessage (0xb0, 0x2c, (on ? 0x40 : 0x00) | (port & 7)));
}

//==============================================================================
void HuiSurface::acceptMidiMessage (int, const juce::MidiMessage& m)
{
    const auto* d = m.getRawData();

    if (m.getRawDataSize() < 3)
        return;

    const int status = d[0] & 0xf0, d1 = d[1], d2 = d[2];

    if (status != 0xb0)
        return;   // 90 00 7f es la respuesta al ping; no hace falta nada mas

    if (d1 == 0x0f)
    {
        currentZone = d2;
    }
    else if (d1 == 0x2f)
    {
        if (currentZone >= 0)
            button (currentZone, d2 & 7, (d2 & 0x40) != 0);
    }
    else if (d1 <= 0x07)
    {
        faderHi[d1] = d2;
    }
    else if (d1 >= 0x20 && d1 <= 0x27)
    {
        const int value = (faderHi[d1 - 0x20] << 7) | d2;
        userMovedFader (d1 - 0x20, (float) value / 16383.0f);
    }
    else if (d1 >= 0x40 && d1 <= 0x47)
    {
        const int delta = d2 > 0x40 ? d2 - 0x40 : -d2;
        userMovedPanPot (d1 - 0x40, (float) delta * 0.02f, true);
    }
}

void HuiSurface::button (int zone, int port, bool down)
{
    if (! (zone < 8 && port == portFader) && Talkback::surfaceButton ({ Talkback::Button::hui, zone, port }, down))
        return refreshAutomationLights();

    if (zone < 8)
    {
        switch (port)
        {
            case portFader:  userTouchedFader (zone, down); break;
            case portSelect: if (down) userSelectedOneTrack (zone); break;
            case portMute:   if (down) automation.pressMute (zone); break;
            case portSolo:   if (down) userPressedSolo (zone); break;
            case portVSel:   if (down) userMovedPanPot (zone, 0.0f); break;   // pulsar el V-Pot: centro
            case portRec:    if (down) userPressedRecEnable (zone, false); break;
            default: break;
        }
        return;
    }

    if (zone == zoneChannelNav && down)
    {
        switch (port)
        {
            case 0: userChangedFaderBanks (-1); break;   // canal a la izquierda
            case 1: userChangedFaderBanks (-8); break;   // banco a la izquierda
            case 2: userChangedFaderBanks (1);  break;   // canal a la derecha
            case 3: userChangedFaderBanks (8);  break;   // banco a la derecha
            default: break;
        }
        return;
    }

    if (zone == zoneTransport)
    {
        switch (port)
        {
            case 1: userChangedRewindButton (down); break;
            case 2: userChangedFastForwardButton (down); break;
            case 3: if (down) userPressedStop(); break;
            case 4: if (down && ! Recorder::togglePlayFor (getEdit())) userPressedPlay(); break;
            case 5: if (down && ! Recorder::pressFor (getEdit())) userPressedRecord(); break;
            default: break;
        }
        return;
    }

    if (zone == zoneAutoMode && down)
    {
        switch (port)
        {
            case autoRead:  automation.pressMode (Automation::Mode::read);  break;
            case autoTouch: automation.pressMode (Automation::Mode::touch); break;
            case autoLatch: automation.pressMode (Automation::Mode::latch); break;
            case autoWrite: automation.pressMode (Automation::Mode::write); break;
            case autoOff:
                if (automation.mode() != Automation::Mode::off)
                    automation.pressMode (Automation::Mode::off);
                break;
            default: break;     // Trim: Studio no lo tiene
        }

        refreshAutomationLights();
        return;
    }

    if (zone == zoneTransport2 && down)
    {
        switch (port)
        {
            case 0: userPressedHome(); break;           // |< RTZ
            case 1: userPressedEnd(); break;            // END >|
            case 3: userToggledLoopOnOff(); break;      // LOOP
            default: break;
        }
    }
}

//==============================================================================
void HuiSurface::moveFader (int channelNum, float newSliderPos)
{
    ControlSurface::moveFader (channelNum, newSliderPos);

    if (! juce::isPositiveAndBelow (channelNum, 8))
        return;

    const int v = juce::jlimit (0, 0x3fff, juce::roundToInt (newSliderPos * 0x3fff));
    send (juce::MidiMessage (0xb0, channelNum, v >> 7));
    send (juce::MidiMessage (0xb0, 0x20 + channelNum, v & 0x7f));
}

void HuiSurface::movePanPot (int channelNum, float newPan)
{
    if (! juce::isPositiveAndBelow (channelNum, 8))
        return;

    // Anillo en modo panorama: barra desde el centro (11 = todo a la izquierda, 16 = centro, 1b = derecha)
    const int v = 0x11 + juce::jlimit (0, 10, juce::roundToInt ((newPan + 1.0f) * 5.0f));
    send (juce::MidiMessage (0xb0, 0x10 + channelNum, v));
}

void HuiSurface::updateSoloAndMute (int channelNum, te::Track::MuteAndSoloLightState state, bool)
{
    if (! juce::isPositiveAndBelow (channelNum, 8))
        return;

    led (channelNum, portSolo, (state & te::Track::soloLit) != 0);
    led (channelNum, portMute, (state & te::Track::muteLit) != 0 || automation.isAutoMuted (channelNum));
}

void HuiSurface::trackSelectionChanged (int channel, bool isSelected)
{
    if (juce::isPositiveAndBelow (channel, 8))
        led (channel, portSelect, isSelected);
}

void HuiSurface::trackRecordEnabled (int channel, bool isEnabled)
{
    if (juce::isPositiveAndBelow (channel, 8))
        led (channel, portRec, isEnabled);
}

void HuiSurface::playStateChanged (bool isPlaying)
{
    led (zoneTransport, 4, isPlaying);
    led (zoneTransport, 3, ! isPlaying);
}

void HuiSurface::recordStateChanged (bool isRecording)
{
    led (zoneTransport, 5, isRecording);
}

void HuiSurface::loopOnOffChanged (bool isLoopOn)
{
    led (zoneTransport2, 3, isLoopOn);
}

void HuiSurface::faderBankChanged (int start, const juce::StringArray& trackNames)
{
    automation.bank = start;

    // Pantallas de 4 caracteres: <hdr> 10 canal c1 c2 c3 c4 f7
    for (int ch = 0; ch < 8; ++ch)
    {
        auto text = trackNames[ch].substring (0, 4).paddedRight (' ', 4);
        juce::uint8 data[] = { 0x00, 0x00, 0x66, 0x05, 0x00, 0x10, (juce::uint8) ch, 0, 0, 0, 0 };

        for (int i = 0; i < 4; ++i)
        {
            auto c = (int) text[i];
            data[7 + i] = (juce::uint8) (c >= 0x20 && c < 0x7f ? c : '?');
        }

        send (juce::MidiMessage::createSysExMessage (data, (int) sizeof (data)));
    }
}

void HuiSurface::channelLevelChanged (int channel, float l, float r)
{
    if (! juce::isPositiveAndBelow (channel, 8))
        return;

    // Medidor de 12 pasos por lado: a0 0y sv
    auto step = [] (float v) { return juce::jlimit (0, 12, juce::roundToInt (12.0f * v)); };
    send (juce::MidiMessage (0xa0, channel, 0x00 | step (l)));
    send (juce::MidiMessage (0xa0, channel, 0x10 | step (r)));
}

} // namespace txs
