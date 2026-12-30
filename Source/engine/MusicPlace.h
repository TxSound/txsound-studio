#pragma once

#include "ClipSync.h"
#include "MusicFit.h"

/** Lleva a la sesion lo que propone MusicFit (0.71): clips normales, con su fundido cruzado y con asas para retocarlos. */
namespace txs::MusicPlace
{
/** El trozo que se oye, con sus canales. Vacio: no se puede leer o pasa de mostMinutes. */
constexpr double mostMinutes = 12.0;
std::optional<MusicFit::Audio> open (te::Engine&, const ClipSync::Source&, const MusicFit::Stop& = {});

struct Placed { juce::Array<te::Clip*> clips; te::AudioTrack* track = nullptr; juce::StringArray notes; };

/** En el sitio del clip, que se quita (su archivo no se toca). Sin clip, en «at». Si no cabe en su pista, en otra de su familia que
    sale por el mismo stem. Abre su paso de deshacer. */
juce::Result put (te::Edit&, te::AudioClipBase* instead, double at, const juce::String& name, const MusicFit::Audio&, const MusicFit::Plan&, Placed&);
} // namespace txs::MusicPlace
