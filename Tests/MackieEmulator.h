#pragma once
#include "engine/StudioMackie.h"
#include <map>

/** Mackie Control de mentira: 8 faders motorizados y el master, con su propia escala impresa y su propio tope,
    pantalla de 2 x 56 letras y luces. Va unida a la StudioMackie por un «cable» en el mismo proceso (Windows no
    crea puertos MIDI virtuales sin un controlador de terceros): lo que Studio envia llega por
    te::txsControlSurfaceMidiTap y lo que toca el usuario entra por acceptMidiMessage. */
class MackieEmulator
{
public:
    using Point = txs::StudioMackie::CurvePoint;

    /** escala: marcas impresas (dB) y su altura (0-1); tope: altura a la que el fader hace tope. */
    MackieEmulator (txs::StudioMackie& s, std::vector<Point> escala, float tope)
        : studio (s), scale (std::move (escala)), top (tope)
    {
        std::sort (scale.begin(), scale.end(), [] (auto& a, auto& b) { return a.db < b.db; });
        te::txsControlSurfaceMidiTap = [this] (const te::ControlSurface& cs, int, const juce::MidiMessage& m) { if (&cs == &studio) receive (m); };
    }

    ~MackieEmulator()   { te::txsControlSurfaceMidiTap = nullptr; }

    // --- El usuario
    void moveFader (int fader, float q)
    {
        const int v = juce::jlimit (0, 0x3fff, juce::roundToInt (juce::jmin (q, top) * 16383.0f));
        const juce::uint8 d[] = { (juce::uint8) (0xe0 + fader), (juce::uint8) (v & 0x7f), (juce::uint8) (v >> 7) };
        studio.acceptMidiMessage (0, juce::MidiMessage (d, 3));
    }

    void moveFaderToMark (int fader, float db)   { moveFader (fader, heightOf (db)); }

    void press (int button)
    {
        studio.acceptMidiMessage (0, juce::MidiMessage::noteOn (1, button, (juce::uint8) 0x7f));
        studio.acceptMidiMessage (0, juce::MidiMessage::noteOn (1, button, (juce::uint8) 0));
    }

    // --- Lo que se ve en la superficie
    float faderPos (int fader) const     { return faders[fader]; }
    float faderDb (int fader) const      { return dbAt (faders[fader]); }     // leido en la escala impresa
    bool light (int button) const        { auto i = lights.find (button); return i != lights.end() && i->second; }
    juce::String text (int row, int channel) const   { return juce::String (display + row * 56 + channel * 7, 7).trim(); }

    float heightOf (float db) const
    {
        for (size_t i = 0; i + 1 < scale.size(); ++i)
            if (db <= scale[i + 1].db)
                return scale[i].db <= txs::StudioMackie::bottomDb ? scale[i + (db > scale[i].db ? 1 : 0)].q
                                                                  : scale[i].q + (scale[i + 1].q - scale[i].q) * (db - scale[i].db) / (scale[i + 1].db - scale[i].db);
        return scale.back().q;
    }

    float dbAt (float q) const
    {
        for (size_t i = 0; i + 1 < scale.size(); ++i)
            if (q <= scale[i + 1].q)
                return scale[i].db <= txs::StudioMackie::bottomDb ? (q >= scale[i + 1].q ? scale[i + 1].db : txs::StudioMackie::bottomDb)
                                                                  : scale[i].db + (scale[i + 1].db - scale[i].db) * (q - scale[i].q) / (scale[i + 1].q - scale[i].q);
        return scale.back().db;
    }

private:
    void receive (const juce::MidiMessage& m)
    {
        const auto* d = m.getRawData();
        const int n = m.getRawDataSize();

        if (n == 3 && d[0] >= 0xe0 && d[0] <= 0xe8)
            faders[d[0] & 0x0f] = juce::jmin (top, ((d[2] << 7) | d[1]) / 16383.0f);     // el motor tampoco pasa del tope
        else if (n == 3 && d[0] == 0x90)
            lights[d[1]] = d[2] == 0x7f;
        else if (n > 8 && d[0] == 0xf0 && d[5] == 0x12)
            for (int i = 7; i < n - 1; ++i)
                if (d[6] + i - 7 < 112)
                    display[d[6] + i - 7] = (char) d[i];
    }

    txs::StudioMackie& studio;
    std::vector<Point> scale;
    float top;
    float faders[9] {};
    std::map<int, bool> lights;
    char display[112] {};
};
