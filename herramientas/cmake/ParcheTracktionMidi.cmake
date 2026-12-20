# Parche minimo de Tracktion Engine (S8): enganche opcional para registrar el MIDI de las
# controladoras (Ajustes > Controladoras > Registrar MIDI). Se aplica al configurar, solo una vez
# (si el enganche ya esta, no hace nada). Sin el parche Studio compila igual, sin registro.
function(txs_parche_tracktion_midi TRACKTION_MODULES_DIR)
    set(cs "${TRACKTION_MODULES_DIR}/tracktion_engine/control_surfaces")
    set(h   "${cs}/tracktion_ControlSurface.h")
    set(cpp "${cs}/tracktion_ControlSurface.cpp")
    set(ec  "${cs}/tracktion_ExternalController.cpp")

    if(NOT EXISTS "${h}" OR NOT EXISTS "${cpp}" OR NOT EXISTS "${ec}")
        message(WARNING "TxSound: no encuentro control_surfaces de Tracktion; sin registro MIDI")
        return()
    endif()

    file(READ "${h}" th)
    if(th MATCHES "txsControlSurfaceMidiLog")
        set(TXS_TRACKTION_MIDI_LOG 1 PARENT_SCOPE)
        return()
    endif()

    file(READ "${cpp}" tcpp)
    file(READ "${ec}" tec)

    set(a_h "/**\n    Base class for types of control surface.\n*/\nclass ControlSurface")
    set(b_h "/** TxSound: registro opcional del MIDI de las controladoras (in = entrada; port = nombre del puerto). */\ninline std::function<void (bool in, const juce::String& port, const juce::MidiMessage&)> txsControlSurfaceMidiLog;\n\n${a_h}")

    set(a_cpp "            if (auto dev = owner->outputDevices[(size_t) idx])\n                dev->fireMessage (m);")
    set(b_cpp "            if (auto dev = owner->outputDevices[(size_t) idx])\n            {\n                if (txsControlSurfaceMidiLog)\n                    txsControlSurfaceMidiLog (false, dev->getName(), m);\n\n                dev->fireMessage (m);\n            }")

    set(a_ec "    CRASH_TRACER\n    const juce::ScopedLock sl (incomingMidiLock);\n\n    int idx = 0;")
    set(b_ec "    CRASH_TRACER\n    if (txsControlSurfaceMidiLog)\n        txsControlSurfaceMidiLog (true, d.getName(), m);\n\n    const juce::ScopedLock sl (incomingMidiLock);\n\n    int idx = 0;")

    # Los fuentes de Tracktion pueden venir con CRLF
    foreach(v th tcpp tec)
        string(REPLACE "\r\n" "\n" ${v} "${${v}}")
    endforeach()

    string(FIND "${th}" "${a_h}" p1)
    string(FIND "${tcpp}" "${a_cpp}" p2)
    string(FIND "${tec}" "${a_ec}" p3)
    if(p1 EQUAL -1 OR p2 EQUAL -1 OR p3 EQUAL -1)
        message(WARNING "TxSound: esta version de Tracktion no coincide con el parche; sin registro MIDI")
        return()
    endif()

    string(REPLACE "${a_h}" "${b_h}" th "${th}")
    string(REPLACE "${a_cpp}" "${b_cpp}" tcpp "${tcpp}")
    string(REPLACE "${a_ec}" "${b_ec}" tec "${tec}")
    file(WRITE "${h}" "${th}")
    file(WRITE "${cpp}" "${tcpp}")
    file(WRITE "${ec}" "${tec}")
    message(STATUS "TxSound: parche de registro MIDI aplicado a Tracktion")
    set(TXS_TRACKTION_MIDI_LOG 1 PARENT_SCOPE)
endfunction()
