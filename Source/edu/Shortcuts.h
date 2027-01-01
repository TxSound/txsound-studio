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
        monitorDim, monitorMono, monitorMute,

        // 0.21
        videoWindow, videoTimecode, importVideo,

        // 0.27
        waveTaller, waveShorter, waveReset,

        // 0.30
        levelVoice,

        // 0.31
        declick, demouth, unrepair,

        // 0.33
        importAaf,

        // 0.34
        talkback, videoToConnect,

        // 0.35
        videoTrack,

        // 0.36
        copy, cut, paste, trimStart, trimEnd, clipStart, clipEnd,

        // 0.37
        trackList, hideTracks, showAllTracks, importToNewTracks,
        closePluginWindows,

        guide,
        channelEditor,
        duplicate, duplicateTimes, saveSessionAs, removePlugins, midiKeyboard,
        inputMonitor,
        connect,
        newFromFolder, saveTemplate,
        offlineProcess,
        pluginBrowser,
        mediaBrowser,
        textTrack,
        textWindow,
        addReferenceTrack,
        togglePreRoll, togglePostRoll,
        identifyAudio, mountVersions,
        duplicateTrack, duplicateTrackEmpty, convertTrack,
        detectSilence, copyPiece, pastePiece, duplicatePiece,
        muteClips, linkTracks, toggleGroups, toggleComments, soloFollowsClip,       // 0.67
        syncTakes,          // 0.68
        fetchTotales,       // 0.69
        fitMusic,           // 0.71
        splitVoice,         // 0.72
        deliverAll, waveRectified,      // 0.73

        trackUp, trackDown, selectAll,  // 0.75

        lastCommand = selectAll                       // la ultima; los perfiles propios la guardan. Las nuevas, siempre al final
    };
}

/**
    Perfiles de atajos: el alumno trabaja con las teclas del DAW profesional que va a usar.
    "protools", "cubase" (Cubase / Nuendo), "reaper", "flstudio", "logic" (Comando = Ctrl, Opcion = Alt), "studioone" y "ableton".
    Ademas, los propios: copias que se cambian tecla a tecla y se guardan en los ajustes del equipo.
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

    //==========================================================================
    // Perfiles propios. Los de fabrica no se cambian: se copian.
    bool isOwn (const juce::String& id);
    juce::String createOwn (const juce::String& name, const juce::String& baseId);      // devuelve su id
    void renameOwn (const juce::String& id, const juce::String& name);
    void removeOwn (const juce::String& id);

    /** Nombre de la tecla para mostrarlo: «Ctrl + Mayús + Intro». */
    juce::String keyText (const juce::KeyPress&);

    /** Las teclas de los menus, en espanol y con su letra (JUCE las pone en ingles, y la ñ como #f1). */
    void nameKeys (const juce::PopupMenu&, juce::ApplicationCommandManager&);

    juce::Array<juce::KeyPress> keysOf (const juce::String& id, juce::CommandID);
    juce::CommandID commandFor (const juce::String& id, const juce::KeyPress&);         // 0: libre
    void addKey (const juce::String& id, juce::CommandID, const juce::KeyPress&);       // se la quita a quien la tenga
    void removeKeys (const juce::String& id, juce::CommandID);
    void restoreKeys (const juce::String& id, juce::CommandID);                         // las del perfil del que se copio

    void loadOwn (juce::PropertiesFile&);
    void saveOwn (juce::PropertiesFile&);

    /** Para llevarlo a otro equipo. importOwn devuelve el id, o vacio si el archivo no es un perfil. */
    bool exportOwn (const juce::String& id, const juce::File&);
    juce::String importOwn (const juce::File&);
}

} // namespace txs
