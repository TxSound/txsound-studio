# Enganches de Studio en Tracktion Engine (S8/S2c). Se aplica al configurar, solo una vez.
#   - txsControlSurfaceMidiTap: todo lo que Studio envia a una controladora, haya puerto MIDI o no
#     (el emulador de las pruebas lo usa como cable virtual).
#   - txsTrackAudibility: el solo encadenado por el enrutamiento (SoloLogic): que pistas suenan y cuales
#     se procesan en silencio porque alimentan por envio a una FX en solo.
# La version de Tracktion esta fijada: si algo no coincide, se para la configuracion.
function(_txs_cambiar FILE_PATH OLD NEW)
    file(READ "${FILE_PATH}" t)
    string(REPLACE "\r\n" "\n" t "${t}")
    string(FIND "${t}" "${OLD}" p)
    if(p EQUAL -1)
        message(FATAL_ERROR "TxSound: esta version de Tracktion no coincide con el parche de Studio (${FILE_PATH})")
    endif()
    string(REPLACE "${OLD}" "${NEW}" t "${t}")
    file(WRITE "${FILE_PATH}" "${t}")
endfunction()

# txsMidiPortWanted: Studio abre solo los puertos MIDI de la controladora elegida. Tracktion los abre todos,
# y en Windows eso deja sin ellos a Pro Tools, Nuendo...
function(txs_parche_tracktion_puertos TE_DIR)
    set(marca "${TE_DIR}/txs_parche_puertos_1.txt")
    if(EXISTS "${marca}")
        return()
    endif()

    set(d "${TE_DIR}/playback/devices")
    set(c "\n    if (txsMidiPortWanted && ! txsMidiPortWanted (engine, getName()))\n        enabled = false;\n")
    _txs_cambiar("${d}/tracktion_MidiInputDevice.h" "class MidiInputDevice "
                 "/** TxSound: si un puerto MIDI hace falta; los demas no se abren. */\ninline std::function<bool (Engine&, const juce::String& portName)> txsMidiPortWanted;\n\nclass MidiInputDevice ")
    set(a "    controllerParser = std::make_unique<MidiControllerParser> (e);\n    loadProps();\n")
    _txs_cambiar("${d}/tracktion_PhysicalMidiInputDevice.cpp" "${a}" "${a}${c}")
    set(a "    loadProps();\n    shouldSendAllControllersOffMessages = getControllerOffMessagesSent (engine);\n")
    _txs_cambiar("${d}/tracktion_MidiOutputDevice.cpp" "${a}" "${a}${c}")
    file(WRITE "${marca}" "Parche de TxSound Studio aplicado (ver herramientas/cmake/ParcheTracktionStudio.cmake)\n")
endfunction()

function(txs_parche_tracktion_studio TRACKTION_MODULES_DIR)
    set(te "${TRACKTION_MODULES_DIR}/tracktion_engine")
    txs_parche_tracktion_puertos("${te}")
    set(marca "${te}/txs_parche_studio_1.txt")
    if(EXISTS "${marca}")
        return()
    endif()

    set(a "/**\n    Base class for types of control surface.\n*/\nclass ControlSurface")
    set(b "class ControlSurface;\n\n/** TxSound: copia de lo que se envia a cada controladora (aunque no haya puerto MIDI). */\ninline std::function<void (const ControlSurface&, int deviceIndex, const juce::MidiMessage&)> txsControlSurfaceMidiTap;\n\n${a}")
    file(READ "${te}/control_surfaces/tracktion_ControlSurface.h" h)
    string(REPLACE "\r\n" "\n" h "${h}")
    string(FIND "${h}" "${a}" p)
    if(p EQUAL -1)
        message(FATAL_ERROR "TxSound: esta version de Tracktion no coincide con el parche de Studio")
    endif()

    _txs_cambiar("${te}/control_surfaces/tracktion_ControlSurface.h" "${a}" "${b}")
    set(a "    if (owner != nullptr)\n        if (idx >= 0 && idx < (int) owner->outputDevices.size())")
    _txs_cambiar("${te}/control_surfaces/tracktion_ControlSurface.cpp" "${a}"
                 "    if (txsControlSurfaceMidiTap)\n        txsControlSurfaceMidiTap (*this, idx, m);\n\n${a}")

    _txs_cambiar("${te}/model/tracks/tracktion_Track.h" "/**\n    Base class for tracks which contain clips and plugins"
                 "class Track;\n\n/** TxSound: decide si una pista suena y si, sin sonar, se procesa para alimentar sus envios. */\ninline std::function<void (Track&, bool anySolo, bool& audible, bool& processSilently)> txsTrackAudibility;\n\n/**\n    Base class for tracks which contain clips and plugins")
    _txs_cambiar("${te}/model/tracks/tracktion_Track.h" "    bool shouldBePlayed() const noexcept                                { return isAudible; }"
                 "    bool shouldBePlayed() const noexcept                                { return isAudible; }\n\n    /** TxSound: la pista no suena, pero sus envios si (alimenta a una FX en solo). */\n    std::atomic<bool> txsProcessSilently { false };")
    _txs_cambiar("${te}/model/tracks/tracktion_Track.cpp" "    isAudible = isTrackAudible (areAnyTracksSolo);"
                 "    bool audible = isTrackAudible (areAnyTracksSolo), silently = false;\n\n    if (txsTrackAudibility)\n        txsTrackAudibility (*this, areAnyTracksSolo, audible, silently);\n\n    txsProcessSilently = silently;\n    isAudible = audible;")
    _txs_cambiar("${te}/playback/graph/tracktion_TrackMutingNode.cpp" "    return callInputWhileMuted || wasBeingPlayedFlag;"
                 "    return callInputWhileMuted || wasBeingPlayedFlag || (track != nullptr && track->txsProcessSilently);")
    file(WRITE "${marca}" "Parche de TxSound Studio aplicado (ver herramientas/cmake/ParcheTracktionStudio.cmake)\n")
    message(STATUS "TxSound: enganches de Studio aplicados a Tracktion")
endfunction()
