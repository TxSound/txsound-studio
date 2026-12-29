#pragma once

#include "AppContext.h"

/** Lo que se hace con pistas enteras desde Edicion y desde Mezcla (0.63), cada cosa en un solo paso de deshacer. */
namespace txs::TrackActions
{
using Tracks = juce::Array<te::AudioTrack*>;

void duplicate (AppContext&, const Tracks&, bool withClips);
void convert (AppContext&, const Tracks&, bool stereo);

/** Duplicar, duplicar sin clips y convertir. */
void addToMenu (juce::PopupMenu&, AppContext&, const Tracks&);
} // namespace txs::TrackActions
