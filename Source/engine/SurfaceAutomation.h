#pragma once

#include "Automation.h"

namespace txs
{

/** Automatizacion desde una controladora, igual en HUI y en Mackie Control: el boton Mute que tambien escribe,
    y los botones de modo, que van a la pista seleccionada. */
class SurfaceAutomation
{
public:
    explicit SurfaceAutomation (te::ControlSurface& s) : surface (s) {}

    int bank = 0;                                       // primer canal del banco: lo pone faderBankChanged
    te::AudioTrack* track (int channel) const;          // canal de la superficie, contando el banco
    te::AudioTrack* selected() const;

    void pressMute (int channel);
    bool isAutoMuted (int channel) const;               // callada por la automatizacion

    /** Pone ese modo en la pista seleccionada; si ya estaba en el, vuelve a lectura (y lectura, a apagada). */
    void pressMode (Automation::Mode);
    std::optional<Automation::Mode> mode() const;

private:
    te::ControlSurface& surface;
};

} // namespace txs
