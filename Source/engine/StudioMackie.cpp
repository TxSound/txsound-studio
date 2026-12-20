#include "StudioMackie.h"

namespace txs
{

namespace
{
    std::atomic<float> surfaceZero { StudioMackie::defaultSurfaceZeroDb };
    std::atomic<float> lastRawFader1 { -1.0f };

    float studioZero() { return te::decibelsToVolumeFaderPosition (0.0f); }   // 0,7408 en Tracktion
}

void StudioMackie::setSurfaceZeroDb (float f)   { surfaceZero = juce::jlimit (0.3f, 0.97f, f); }
float StudioMackie::getSurfaceZeroDb()          { return surfaceZero; }
float StudioMackie::getLastRawFader1()          { return lastRawFader1; }

float StudioMackie::toSurface (float p)
{
    p = juce::jlimit (0.0f, 1.0f, p);
    const float p0 = studioZero(), q0 = surfaceZero;
    return p <= p0 ? p * q0 / p0 : q0 + (p - p0) * (1.0f - q0) / (1.0f - p0);
}

float StudioMackie::toStudio (float q)
{
    q = juce::jlimit (0.0f, 1.0f, q);
    const float p0 = studioZero(), q0 = surfaceZero;
    return q <= q0 ? q * p0 / q0 : p0 + (q - q0) * (1.0f - p0) / (1.0f - q0);
}

juce::String StudioMackie::panText (float pan)
{
    const int v = juce::roundToInt (std::abs (pan) * 100.0f);

    if (v == 0)
        return "<C>";

    return (pan < 0 ? "L" : "R") + juce::String (v);
}

StudioMackie::StudioMackie (te::ExternalControllerManager& ecm)
    : te::MackieMCU (ecm), editSync (ecm.engine)
{
    editSync.startTimer (500);
}

StudioMackie::~StudioMackie()
{
    editSync.stopTimer();
}

bool StudioMackie::syncEdit (te::Engine& engine)
{
    auto& ui = engine.getUIBehaviour();
    auto* edit = ui.getCurrentlyFocusedEdit();
    auto* sm = ui.getCurrentlyFocusedSelectionManager();
    bool changed = false;

    for (auto c : engine.getExternalControllerManager().getControllers())
    {
        if (c->isEnabled() && c->getEdit() != edit)
        {
            c->currentEditChanged (edit);
            c->currentSelectionManagerChanged (sm);

            if (edit != nullptr)
                c->updateDeviceState();

            changed = true;
        }
    }

    return changed;
}

void StudioMackie::initialiseDevice (bool connect)
{
    te::MackieMCU::initialiseDevice (connect);
    lightUpButton (deviceIdx, 0x2a, assignmentMode == PanMode);
}

void StudioMackie::setAssignmentMode (AssignmentMode m)
{
    te::MackieMCU::setAssignmentMode (m);

    // En Mackie estandar 0x28 es Track y 0x2A es Pan: con los V-Pots en panoramico, luz de Pan
    lightUpButton (deviceIdx, 0x2a, assignmentMode == PanMode);
}

void StudioMackie::acceptMidiMessageInt (int devIdx, const juce::MidiMessage& m)
{
    const auto* d = m.getRawData();
    const int size = m.getRawDataSize();

    // Fader con nuestra escala (solo sin flip y en modo panoramico/pistas)
    if (size >= 3 && d[0] >= 0xe0 && d[0] <= 0xe7 && ! flipped && assignmentMode == PanMode)
    {
        const int raw = (((int) d[2]) << 7) | d[1];
        const float q = raw / 16383.0f;

        if (devIdx == deviceIdx && d[0] == 0xe0)
            lastRawFader1 = q;

        sendMidiCommandToController (devIdx, d, 3);   // eco: la superficie espera su posicion de vuelta
        userMovedFader ((d[0] & 0x0f) + 8 * devIdx, toStudio (q));
        return;
    }

    // Boton Pan estandar (nota 2A): V-Pots en panoramico (Tracktion lo trataria como plugins)
    if (size >= 3 && d[0] == 0x90 && d[1] == 0x2a)
    {
        if (d[2] != 0)
            setAssignmentMode (PanMode);

        return;
    }

    te::MackieMCU::acceptMidiMessageInt (devIdx, m);

    // La superficie (o su extensor) se presenta: se le envia todo el estado
    if (size >= 6 && d[0] == 0xf0 && d[1] == 0 && d[2] == 0 && d[3] == 0x66 && d[5] == 0x01)
    {
        indicesChanged();     // olvida lo enviado: faders, pantallas y anillos se reenvian enteros
        lastStartChan = -1;   // y tambien el numero de banco
        syncEdit (externalControllerManager.engine);
        externalControllerManager.updateDeviceState();
    }
}

void StudioMackie::moveFader (int channelNum, float pos)
{
    te::MackieMCU::moveFader (channelNum, flipped ? pos : toSurface (pos));
}

void StudioMackie::moveMasterLevelFader (float pos)
{
    te::MackieMCU::moveMasterLevelFader (toSurface (pos));
}

void StudioMackie::movePanPot (int channelNum, float pan)
{
    te::MackieMCU::movePanPot (channelNum, pan);
    showPan (channelNum);
}

void StudioMackie::showPan (int channelNum)
{
    const int dev = channelNum / 8, chan = channelNum % 8;

    if (assignmentMode == PanMode && ! flipped && dev <= extenders.size() && channelNum < maxNumChannels)
        centreDisplaySegment (dev, chan, 1, panText (panPos[channelNum]));
}

void StudioMackie::faderBankChanged (int start, const juce::StringArray& names)
{
    te::MackieMCU::faderBankChanged (start, names);

    if (assignmentMode == PanMode)
        for (int i = 0; i < (extenders.size() + 1) * 8; ++i)
            showPan (i);
}

} // namespace txs
