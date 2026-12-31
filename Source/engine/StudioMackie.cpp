#include "StudioMackie.h"
#include "Talkback.h"
#include "Recorder.h"

namespace txs
{

namespace
{
    std::atomic<float> lastRawFader1 { -1.0f };
    juce::SpinLock curveLock;
    std::vector<StudioMackie::CurvePoint> curve = StudioMackie::factoryCurve();   // ordenada de abajo arriba
    bool calibrated = false;
    std::atomic<bool> calibrating { false };

    float dbToPos (float db)   { return db <= StudioMackie::bottomDb ? 0.0f : te::decibelsToVolumeFaderPosition (juce::jmin (6.0f, db)); }
}

const std::vector<StudioMackie::CurvePoint>& StudioMackie::factoryCurve()
{
    static const std::vector<CurvePoint> c { { bottomDb, 0.0f },   { -60.0f, 0.0625f }, { -50.0f, 0.125f }, { -40.0f, 0.1875f },
                                             { -30.0f, 0.25f },    { -20.0f, 0.375f },  { -10.0f, 0.5f },   { -5.0f, 0.625f },
                                             { 0.0f, 0.75f },      { 5.0f, 0.875f },    { 10.0f, 1.0f } };
    return c;
}

float StudioMackie::getLastRawFader1()          { return lastRawFader1; }

float StudioMackie::toSurface (float p)
{
    p = juce::jlimit (0.0f, 1.0f, p);
    const juce::SpinLock::ScopedLockType sl (curveLock);

    // Por tramos, en dB (en el tramo de abajo del todo, en posicion de Studio)
    const float db = p > 0.0f ? te::volumeFaderPositionToDB (p) : bottomDb;

    if (db <= curve.front().db)
        return curve.front().q;

    for (size_t i = 0; i + 1 < curve.size(); ++i)
    {
        const auto& a = curve[i];
        const auto& b = curve[i + 1];

        if (db <= b.db)
        {
            if (a.db <= bottomDb)
            {
                const float pb = dbToPos (b.db);
                return pb > 0.0f ? a.q + (b.q - a.q) * juce::jlimit (0.0f, 1.0f, p / pb) : b.q;
            }

            return a.q + (b.q - a.q) * (db - a.db) / (b.db - a.db);
        }
    }

    return curve.back().q;
}

float StudioMackie::toStudio (float q)
{
    q = juce::jlimit (0.0f, 1.0f, q);
    const juce::SpinLock::ScopedLockType sl (curveLock);

    if (q <= curve.front().q)
        return dbToPos (curve.front().db);

    for (size_t i = 0; i + 1 < curve.size(); ++i)
    {
        const auto& a = curve[i];
        const auto& b = curve[i + 1];

        if (q <= b.q)
        {
            const float t = (q - a.q) / (b.q - a.q);

            if (a.db <= bottomDb)
                return dbToPos (b.db) * t;

            return dbToPos (a.db + (b.db - a.db) * t);
        }
    }

    return dbToPos (curve.back().db);
}

std::vector<StudioMackie::CurvePoint> StudioMackie::completeCurve (std::vector<CurvePoint> c, float maxPos)
{
    std::sort (c.begin(), c.end(), [] (auto& a, auto& b) { return a.db < b.db; });

    // Por abajo: sin marca de -inf, el final del recorrido
    if (! c.empty() && c.front().db > bottomDb)
    {
        if (c.front().q > 0.0f)
            c.insert (c.begin(), { bottomDb, 0.0f });
        else
            c.front().db = bottomDb;
    }

    if (c.size() < 3 || ! isValidCurve (c))     // dos marcas en dB y la de abajo
        return {};

    // Por arriba: el maximo real del fader, con la pendiente de las dos marcas mas altas
    const auto hi = c.back(), lo = c[c.size() - 2];
    constexpr float maxDb = 12.0f, tolerance = 0.002f;

    if (maxPos > hi.q + tolerance && hi.db < maxDb)
    {
        const float slope = (hi.db - lo.db) / (hi.q - lo.q);
        const float db = hi.db + (maxPos - hi.q) * slope;
        c.push_back (db <= maxDb ? CurvePoint { db, maxPos } : CurvePoint { maxDb, hi.q + (maxDb - hi.db) / slope });
    }

    return c;
}

void StudioMackie::setCalibrating (bool b)  { calibrating = b; }

bool StudioMackie::isValidCurve (const std::vector<CurvePoint>& c)
{
    if (c.size() < 2)
        return false;

    for (size_t i = 0; i + 1 < c.size(); ++i)
        if (! (c[i].db < c[i + 1].db && c[i].q < c[i + 1].q))
            return false;

    return true;
}

void StudioMackie::setCurve (std::vector<CurvePoint> c)
{
    std::sort (c.begin(), c.end(), [] (auto& a, auto& b) { return a.db < b.db; });

    if (! c.empty() && ! isValidCurve (c))
        c.clear();

    const juce::SpinLock::ScopedLockType sl (curveLock);
    calibrated = ! c.empty();
    curve = calibrated ? std::move (c) : factoryCurve();
}

std::vector<StudioMackie::CurvePoint> StudioMackie::getCurve()
{
    const juce::SpinLock::ScopedLockType sl (curveLock);
    return calibrated ? curve : std::vector<CurvePoint>();
}

juce::String StudioMackie::curveToString (const std::vector<CurvePoint>& c)
{
    juce::StringArray s;

    for (auto& p : c)
        s.add ((p.db <= bottomDb ? juce::String ("-inf") : juce::String (p.db, 1)) + ":" + juce::String (p.q, 5));

    return s.joinIntoString (";");
}

std::vector<StudioMackie::CurvePoint> StudioMackie::curveFromString (const juce::String& text)
{
    std::vector<CurvePoint> c;

    for (auto& item : juce::StringArray::fromTokens (text, ";", {}))
    {
        auto db = item.upToFirstOccurrenceOf (":", false, false).trim();
        auto q = item.fromFirstOccurrenceOf (":", false, false).trim();

        if (db.isNotEmpty() && q.isNotEmpty())
            c.push_back ({ db == "-inf" ? bottomDb : db.getFloatValue(), q.getFloatValue() });
    }

    std::sort (c.begin(), c.end(), [] (auto& a, auto& b) { return a.db < b.db; });
    return isValidCurve (c) ? c : std::vector<CurvePoint>();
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
    lights.startTimer (100);
}

StudioMackie::~StudioMackie()
{
    editSync.stopTimer();
    lights.stopTimer();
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

    if (connect)
        refreshAutomationLights (true);
}

void StudioMackie::updateSoloAndMute (int channelNum, te::Track::MuteAndSoloLightState state, bool isBright)
{
    if (automation.isAutoMuted (channelNum))
        state = (te::Track::MuteAndSoloLightState) (state | te::Track::muteLit);

    te::MackieMCU::updateSoloAndMute (channelNum, state, isBright);
}

void StudioMackie::refreshAutomationLights (bool all)
{
    using Mode = Automation::Mode;
    const auto mode = automation.mode();
    const int now = mode ? (int) *mode : (int) Mode::off;

    if (all || now != shownMode)
    {
        shownMode = now;
        lightUpButton (deviceIdx, 0x4a, now == (int) Mode::read);
        lightUpButton (deviceIdx, 0x4b, now == (int) Mode::write);
        lightUpButton (deviceIdx, 0x4c, false);
        lightUpButton (deviceIdx, 0x4d, now == (int) Mode::touch);
        lightUpButton (deviceIdx, 0x4e, now == (int) Mode::latch);
        lightUpButton (deviceIdx, 0x4f, false);
        lightUpButton (deviceIdx, 0x50, false);
        lightUpButton (deviceIdx, 0x51, false);
    }

    int note = 0, unused = 0;

    if (const int talk = Talkback::lightFor (Talkback::Button::mackie, note, unused); all || talk != shownTalk)
    {
        shownTalk = talk;

        if (talk >= 0)
            lightUpButton (deviceIdx, note, talk > 0);
    }

    for (int i = 0; i < juce::jmin (32, (extenders.size() + 1) * 8); ++i)
    {
        const auto bit = (juce::uint32) 1 << i;

        if (const bool m = automation.isAutoMuted (i); all || m != ((autoMuted & bit) != 0))
        {
            autoMuted = m ? autoMuted | bit : autoMuted & ~bit;

            if (auto t = automation.track (i))
                updateSoloAndMute (i, t->getMuteAndSoloLightState(), true);
        }
    }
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

    if (size >= 3 && d[0] == 0xe0 && devIdx == deviceIdx)
    {
        lastRawFader1 = ((((int) d[2]) << 7) | d[1]) / 16383.0f;

        if (calibrating)
        {
            sendMidiCommandToController (devIdx, d, 3);   // eco: el fader se queda donde se puso
            return;
        }
    }

    // Fader con nuestra escala (solo sin flip y en modo panoramico/pistas)
    if (size >= 3 && d[0] >= 0xe0 && d[0] <= 0xe7 && ! flipped && assignmentMode == PanMode)
    {
        const int raw = (((int) d[2]) << 7) | d[1];
        const float q = raw / 16383.0f;

        sendMidiCommandToController (devIdx, d, 3);   // eco: la superficie espera su posicion de vuelta
        userMovedFader ((d[0] & 0x0f) + 8 * devIdx, toStudio (q));
        return;
    }

    // Fader master, con la misma escala
    if (size >= 3 && d[0] == 0xe8)
    {
        sendMidiCommandToController (devIdx, d, 3);
        userMovedMasterLevelFader (toStudio (((((int) d[2]) << 7) | d[1]) / 16383.0f));
        return;
    }

    // Boton Pan estandar (nota 2A): V-Pots en panoramico (Tracktion lo trataria como plugins)
    if (size >= 3 && d[0] == 0x90 && d[1] == 0x2a)
    {
        if (d[2] != 0)
            setAssignmentMode (PanMode);

        return;
    }

    if (size >= 3 && d[0] == 0x90)
    {
        const int note = d[1];
        const bool down = d[2] != 0;

        // Toque de los faders: la automatizacion sabe cuando se cogen y cuando se sueltan
        if (note >= 0x68 && note <= 0x70)
        {
            if (calibrating || flipped)
                return;

            if (note < 0x70)
                userTouchedFader (note - 0x68 + 8 * devIdx, down);
            else if (devIdx == deviceIdx)
                userTouchedMasterLevelFader (down);

            return;
        }

        if (devIdx == deviceIdx && Talkback::surfaceButton ({ Talkback::Button::mackie, note, 0 }, down))
            return refreshAutomationLights();

        if (note >= 0x10 && note <= 0x17)
        {
            if (down)
                automation.pressMute (note - 0x10 + 8 * devIdx);

            return;
        }

        if (note >= 0x4a && note <= 0x51)
        {
            if (down)
            {
                switch (note)
                {
                    case 0x4a:  automation.pressMode (Automation::Mode::read);  break;
                    case 0x4b:  automation.pressMode (Automation::Mode::write); break;
                    case 0x4d:  automation.pressMode (Automation::Mode::touch); break;
                    case 0x4e:  automation.pressMode (Automation::Mode::latch); break;
                    case 0x50:  userPressedSave(); break;
                    case 0x51:  userPressedUndo(); break;
                    default:    break;      // Trim y Group: Studio no los tiene
                }

                refreshAutomationLights();
            }

            return;
        }

        // Select (notas 18-1F): la pista (Tracktion elegiria su primer plugin)
        if (note >= 0x18 && note <= 0x1f)
        {
            if (down)
                userSelectedOneTrack (note - 0x18 + 8 * devIdx);

            return;
        }
    }

    // Grabar (nota 5F): entra y sale del pinchazo sin parar la reproduccion
    if (size >= 3 && d[0] == 0x90 && d[1] == 0x5f && d[2] != 0 && Recorder::pressFor (getEdit()))
        return;

    // Reproducir (nota 5E): con el pre-roll y el post-roll, como la barra espaciadora
    if (size >= 3 && d[0] == 0x90 && d[1] == 0x5e && d[2] != 0 && Recorder::togglePlayFor (getEdit()))
        return;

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
    automation.bank = start;
    te::MackieMCU::faderBankChanged (start, names);

    if (assignmentMode == PanMode)
        for (int i = 0; i < (extenders.size() + 1) * 8; ++i)
            showPan (i);
}

} // namespace txs
