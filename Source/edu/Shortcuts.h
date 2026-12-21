#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

namespace txs
{

/** Comandos de la aplicacion (menus y atajos de teclado). */
namespace Cmd
{
    enum : juce::CommandID
    {
        newSession = 0x1000, openSession, saveSession, closeSession, exportMix, importAudio, settings,
        undo, redo,
        playStop, record, returnToStart, toggleLoop, toggleClick,
        addMonoTrack, addStereoTrack, addInstrumentTrack, deleteTrack,
        split, deleteSelection, normalize, fadeIn, fadeOut,
        toggleMixer, zoomIn, zoomOut, zoomToFit,
        helpShortcuts, about,
        gotoTimecode, spotClip, sessionTimecode, displayTimecode, displayBars, displayMinSec,
        addMarker, prevMarker, nextMarker, showMarkers, loopToSelection,
        addFxTrack, addGroupTrack,
        scrollPage, scrollContinuous, scrollNone, cycleScroll,
        mixerWindow,
        // S2c
        addFolderTrack, toggleGrid, nudgeLeft, nudgeRight, cursorLeft, cursorRight,
        clipToCursor, clipToStart, clipToEnd, togglePunch, toggleGainLine, clearSolos,
        // S2d
        toggleAutoLanes, suspendAutomation, automationFollowsClips,
        // 0.7
        invertPolarity, selectByTimecode,
        // 0.8
        nextEdge, prevEdge, clipEndToCursor, addTracks, recoverLast, tracksTaller, tracksShorter,
        // 0.9
        addCycleMarker,
        // 0.11 (los tres seguidos y en este orden: MonitorButtons)
        monitorDim, monitorMono, monitorMute
    };
}

/**
    Perfiles de atajos: el alumno trabaja con las teclas del DAW profesional que va a usar.
    "protools", "cubase" (Cubase / Nuendo), "reaper", "flstudio", "logic" (Comando = Ctrl, Opcion = Alt) y "studioone".
*/
namespace Shortcuts
{
    juce::StringArray getProfileIds();
    juce::String getProfileName (const juce::String& id);

    /** Aplica un perfil al gestor de comandos (borra las teclas anteriores). */
    void applyProfile (juce::ApplicationCommandManager&, const juce::String& id);

    /** Si el perfil da alguna tecla a esa orden. */
    bool hasKey (const juce::String& id, juce::CommandID);

    /** Teclas repetidas en un perfil (para las pruebas): debe salir vacio. */
    juce::StringArray findClashes (const juce::String& id);

    /** Tabla legible de los atajos del perfil (para la ayuda). */
    juce::String describeProfile (juce::ApplicationCommandManager&, const juce::String& id);
}

} // namespace txs
