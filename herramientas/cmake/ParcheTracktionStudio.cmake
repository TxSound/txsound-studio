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
function(txs_parche_tracktion_buscador TE_DIR)
    # El proceso que mira los plugins: al pararlo, fuera de verdad. Con exit() un plugin colgado lo dejaba vivo
    set(marca "${TE_DIR}/txs_parche_buscador_1.txt")
    if(EXISTS "${marca}")
        return()
    endif()

    _txs_cambiar("${TE_DIR}/plugins/tracktion_PluginScanHelpers.h" "        std::exit (0);" "        juce::Process::terminate();")
    file(WRITE "${marca}" "Parche de TxSound Studio aplicado (ver herramientas/cmake/ParcheTracktionStudio.cmake)\n")
endfunction()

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

# Automatizacion (S2d). El grabador de Tracktion no se usa: Studio tiene el suyo (Source/engine/Automation.cpp).
#   - txsParameterEvent: cada cambio hecho a mano o por un plugin (no por la curva), y cada toque.
#   - txsSetWriting: mientras se escribe o se sujeta un control, la curva no lo mueve.
#   - txsSetExplicitValue: valor que queda si la curva desaparece (deshacer la primera pasada).
#   - Mover un control nunca cambia la curva por su cuenta (Tracktion movia el punto si solo habia uno).
#   - Deshacer un cambio de fader mueve el fader (Tracktion solo cambiaba el valor guardado en la sesion).
function(txs_parche_tracktion_automatizacion TE_DIR)
    set(marca "${TE_DIR}/txs_parche_automatizacion_1.txt")
    if(EXISTS "${marca}")
        return()
    endif()

    set(h "${TE_DIR}/model/automation/tracktion_AutomatableParameter.h")
    set(c "${TE_DIR}/model/automation/tracktion_AutomatableParameter.cpp")
    _txs_cambiar("${h}" "class AutomatableParameter   : public"
                 "class AutomatableParameter;\n\n/** TxSound: que ha pasado con un parametro. */\nenum class TxsParameterEvent { changed, gestureBegin, gestureEnd };\ninline std::function<void (AutomatableParameter&, TxsParameterEvent, float oldValue)> txsParameterEvent;\n\nclass AutomatableParameter   : public")
    _txs_cambiar("${h}" "    /** this is called before and after playback or recording. */"
                 "    /** TxSound: mientras se escribe, la curva no mueve el parametro. */\n    void txsSetWriting (bool b)                                     { isRecording = b; }\n    void txsSetExplicitValue (float v)                              { currentParameterValue = v; }\n    float txsPreviousExplicitValue = 0.0f;                          // antes del ultimo setParameter\n\n    /** this is called before and after playback or recording. */")
    _txs_cambiar("${c}" "            curveHasChanged();\n\n            if (auto epc = ed.getTransport().getCurrentPlaybackContext())"
                 "            if (txsParameterEvent)\n                txsParameterEvent (*this, TxsParameterEvent::changed, oldValue);\n\n            if (auto epc = ed.getTransport().getCurrentPlaybackContext())")
    _txs_cambiar("${c}" "    currentParameterValue = value;\n    setParameterValue (value, false);"
                 "    txsPreviousExplicitValue = currentParameterValue;\n    currentParameterValue = value;\n    setParameterValue (value, false);")
    _txs_cambiar("${c}" "                        if (numPoints == 1)\n                            curve.movePoint (0, curve.getPointTime (0), value, false);"
                 "                        juce::ignoreUnused (numPoints);")
    _txs_cambiar("${c}" "                attachedValue->cancelPendingUpdate();\n                attachedValue->setValue (value);"
                 "                if (isRecording)\n                {\n                    attachedValue->triggerAsyncUpdate();\n                }\n                else\n                {\n                    attachedValue->cancelPendingUpdate();\n                    attachedValue->setValue (value);\n                }")
    _txs_cambiar("${c}" "    listeners.call (&Listener::parameterChangeGestureBegin, *this);\n"
                 "    listeners.call (&Listener::parameterChangeGestureBegin, *this);\n\n    if (txsParameterEvent)\n        txsParameterEvent (*this, TxsParameterEvent::gestureBegin, currentBaseValue);\n")
    _txs_cambiar("${c}" "    listeners.call (&Listener::parameterChangeGestureEnd, *this);\n"
                 "    listeners.call (&Listener::parameterChangeGestureEnd, *this);\n\n    if (txsParameterEvent)\n        txsParameterEvent (*this, TxsParameterEvent::gestureEnd, currentBaseValue);\n")
    _txs_cambiar("${c}" "    jassert(gestureCount == 0);\n    gestureCount++;" "    gestureCount++;")
    _txs_cambiar("${c}" "    gestureCount--;\n    jassert(gestureCount == 0);" "    gestureCount--;")
    _txs_cambiar("${c}" "        listeners.call (&Listener::currentValueChanged, *this);\n    }\n}\n\nvoid AutomatableParameter::valueTreeChildAdded"
                 "        if (getEdit().getUndoManager().isPerformingUndoRedo())\n            attachedValue->updateParameterFromValue();\n\n        listeners.call (&Listener::currentValueChanged, *this);\n    }\n}\n\nvoid AutomatableParameter::valueTreeChildAdded")
    file(WRITE "${marca}" "Parche de TxSound Studio aplicado (ver herramientas/cmake/ParcheTracktionStudio.cmake)\n")
    message(STATUS "TxSound: enganches de automatizacion aplicados a Tracktion")
endfunction()

# Grabacion retrospectiva (0.8): Tracktion solo la hace en sesiones con «proyecto» (Studio no usa proyectos).
#   - El clip se crea con el archivo, sin proyecto. Con el transporte parado, cae en el cursor.
#   - Dos pistas con la misma entrada: la segunda no crea un archivo vacio.
function(txs_parche_tracktion_retrospectiva TE_DIR)
    set(marca "${TE_DIR}/txs_parche_retrospectiva_1.txt")
    if(EXISTS "${marca}")
        return()
    endif()

    set(f "${TE_DIR}/playback/devices/tracktion_WaveInputDevice.cpp")
    _txs_cambiar("${f}" [=[            if (recordBuffer == nullptr)
                return nullptr;]=] [=[            if (recordBuffer == nullptr || recordBuffer->fifo.getNumReady() == 0)
                continue;]=])
    _txs_cambiar("${f}" [=[            auto proj = getProjectForEdit (edit);

            if (proj == nullptr)
            {
                jassertfalse; // TODO
                return nullptr;
            }

            auto projectItem = proj->createNewItem (recordedFile, ProjectItem::waveItemType(),
                                                    recordedFile.getFileNameWithoutExtension(),
                                                    {}, ProjectItem::Category::recorded, true);

            if (projectItem == nullptr)
                continue;

            jassert (projectItem->getID().isValid());

]=] "")
    _txs_cambiar("${f}" "insertWaveClip (clipName, projectItem->getID(), clipPos, false)" "insertWaveClip (clipName, recordedFile, clipPos, false)")
    _txs_cambiar("${f}" [=[                if (position >= 5s)
                    start = position - recordedLength;
                else
                    start = std::max<TimePosition> (0.0s, position);]=] [=[                start = std::max<TimePosition> (0.0s, position);]=])
    file(WRITE "${marca}" "Parche de TxSound Studio aplicado (ver herramientas/cmake/ParcheTracktionStudio.cmake)\n")
endfunction()

# Lo que sono antes de grabar (0.39): el bufer retrospectivo sigue llenandose mientras se graba. Aqui se apunta en que
# muestra de lo que ha entrado empieza el archivo grabado, y se guarda lo anterior antes de que se pise.
#   - txsKeepBefore: lo llama Studio nada mas empezar a grabar, desde el hilo de mensajes. true: aun no ha empezado.
#   - txsBeforeRecorded: al terminar, justo antes de crear el clip. No en ciclo (el archivo se parte en tomas).
function(txs_parche_tracktion_antes TE_DIR)
    set(marca "${TE_DIR}/txs_parche_antes_1.txt")
    if(EXISTS "${marca}")
        return()
    endif()

    set(d "${TE_DIR}/playback/devices")
    set(f "${d}/tracktion_WaveInputDevice.cpp")
    _txs_cambiar("${TE_DIR}/audio_files/tracktion_AudioFifo.h" "    bool write (const juce::AudioBuffer<float>& src)\n"
                 "    /** TxSound: copia muestras ya escritas, sin gastarlas (posicion dentro del bufer circular). */\n    void txsPeek (juce::AudioBuffer<float>& dest, int position, int numSamples) const\n    {\n        const int size = buffer.getNumSamples(), first = std::min (numSamples, size - position);\n\n        for (int i = std::min (buffer.getNumChannels(), dest.getNumChannels()); --i >= 0;)\n        {\n            dest.copyFrom (i, 0, buffer, i, position, first);\n\n            if (first < numSamples)\n                dest.copyFrom (i, first, buffer, i, 0, numSamples - first);\n        }\n    }\n\n    bool write (const juce::AudioBuffer<float>& src)\n")
    _txs_cambiar("${d}/tracktion_InputDevice.h" "    virtual juce::Array<Clip*> applyRetrospectiveRecord (bool armedOnly) = 0;"
                 "    virtual juce::Array<Clip*> applyRetrospectiveRecord (bool armedOnly) = 0;\n\n    /** TxSound: guarda lo que entro antes de lo que se esta grabando. true: aun no ha empezado a escribirse. */\n    virtual bool txsKeepBefore (double /*maxSeconds*/)      { return false; }")
    _txs_cambiar("${d}/tracktion_InputDevice.h" "class InputDeviceInstance "
                 "/** TxSound: lo que entro antes de una grabacion recien terminada. overlap: muestras del final que ya son del archivo. */\ninline std::function<void (Edit&, const juce::File& recorded, const juce::AudioBuffer<float>&, int overlap, double sampleRate)> txsBeforeRecorded;\ninline double txsBeforeMaxSeconds = 0.0;\n\nclass InputDeviceInstance ")

    # El bufer: cuantas muestras han entrado, y desde cual son seguidas
    _txs_cambiar("${f}" [=[    void updateSizeIfNeeded (int newNumChannels, double newSampleRate)
    {
        int newNumSamples]=] [=[    // TxSound: muestras que han entrado en total, desde cual hay seguidas y donde empezo a contar el bufer circular
    std::atomic<juce::int64> txsWritten { 0 }, txsFrom { 0 };
    juce::int64 txsOrigin = 0;
    juce::SpinLock txsLock;                     // contra cambiar el tamano mientras se copia

    /** Copia [.., end) del bufer; vacio si ya se ha pisado. Desde el hilo de mensajes. */
    juce::AudioBuffer<float> txsCopyBefore (juce::int64 end, double maxSeconds)
    {
        const juce::SpinLock::ScopedLockType sl (txsLock);
        const auto margin = (juce::int64) (2.0 * sampleRate);       // lo que puede entrar mientras se copia
        const auto start = std::max ({ txsFrom.load(), txsWritten.load() - fifo.txsSize() + margin, end - (juce::int64) (maxSeconds * sampleRate) });

        if (start >= end || end > txsWritten.load())
            return {};

        juce::AudioBuffer<float> result (numChannels, (int) (end - start));
        fifo.txsPeek (result, (int) ((start - txsOrigin) % fifo.txsSize()), result.getNumSamples());
        return result;
    }

    void updateSizeIfNeeded (int newNumChannels, double newSampleRate)
    {
        const juce::SpinLock::ScopedTryLockType sl (txsLock);

        if (! sl.isLocked())
            return;

        int newNumSamples]=])
    _txs_cambiar("${f}" "            fifo.reset();\n        }\n    }\n\n    void processBuffer (double streamTime, const juce::AudioBuffer<float>& inputBuffer, int numSamplesIn)\n    {\n        if (numSamplesIn < numSamples)"
                 "            fifo.reset();\n            txsOrigin = txsWritten.load();\n            txsFrom = txsOrigin;\n        }\n    }\n\n    void processBuffer (double streamTime, const juce::AudioBuffer<float>& inputBuffer, int numSamplesIn)\n    {\n        if (numSamplesIn < numSamples && inputBuffer.getNumChannels() == numChannels)")
    _txs_cambiar("${f}" "            fifo.write (inputBuffer);\n        }" "            fifo.write (inputBuffer);\n            txsWritten += numSamplesIn;\n        }")
    _txs_cambiar("${TE_DIR}/audio_files/tracktion_AudioFifo.h" "    void reset() noexcept                   { fifo.reset(); }"
                 "    void reset() noexcept                   { fifo.reset(); }\n    int txsSize() const noexcept            { return buffer.getNumSamples(); }")

    # Tras recuperar lo ultimo, lo de antes ya esta en su clip (y entre medias se han perdido bloques)
    _txs_cambiar("${f}" "            auto clipName = getNameForNewClip (*dstTrack);\n            TimePosition start;"
                 "            recordBuffer->txsFrom = recordBuffer->txsWritten.load();\n\n            auto clipName = getNameForNewClip (*dstTrack);\n            TimePosition start;")

    # La grabacion: donde empieza su archivo dentro de lo que ha entrado
    _txs_cambiar("${f}" "        DiskSpaceCheckTask diskSpaceChecker { engine, file };"
                 [=[        // TxSound: lo que entro antes de la primera muestra del archivo
        std::atomic<bool> txsStarted { false };
        juce::int64 txsEnd = 0;                 // hasta donde llega, contando txsOverlap
        int txsOverlap = 0;                     // muestras de silencio del principio del archivo, que si entraron
        bool txsKept = false;
        juce::AudioBuffer<float> txsBefore;

        DiskSpaceCheckTask diskSpaceChecker { engine, file };]=])
    _txs_cambiar("${f}" "                        recordingContext->adjustSamples -= (int) tracktion::toSamples (timeDiff, recordingContext->sampleRate);\n"
                 [=[                        recordingContext->adjustSamples -= (int) tracktion::toSamples (timeDiff, recordingContext->sampleRate);

                        if (retrospectiveBuffer != nullptr && retrospectiveBuffer->sampleRate == recordingContext->sampleRate)
                        {
                            const int adjust = recordingContext->adjustSamples;
                            recordingContext->txsOverlap = std::max (0, -adjust);
                            recordingContext->txsEnd = retrospectiveBuffer->txsWritten.load() - numSamples + std::max (0, adjust);
                            recordingContext->txsStarted.store (true, std::memory_order_release);
                        }
]=])
    # Al entrar un bloque tarde, Tracktion escribia el silencio que falta y tiraba el bloque: se perdian esas muestras y
    # todo lo grabado quedaba adelantado un bloque
    _txs_cambiar("${f}" "                        recordingContext->addBlockToRecord (silence.buffer, 0, silence.buffer.getNumSamples());\n                        recordingContext->adjustSamples = 0;"
                 "                        recordingContext->addBlockToRecord (silence.buffer, 0, silence.buffer.getNumSamples());\n                        recordingContext->addBlockToRecord (inputBuffer, 0, numSamples);       // TxSound: tambien lo que acaba de entrar\n                        recordingContext->adjustSamples = 0;")
    _txs_cambiar("${f}" "    juce::File getRecordingFile (EditItemID targetID) const override"
                 [=[    struct WaveRecordingContext;

    /** TxSound: true si aun no ha empezado a escribirse, o si falta por entrar algo de lo de antes. */
    bool txsKeep (WaveRecordingContext& rc, double maxSeconds)
    {
        auto buffer = getWaveInput().getRetrospectiveRecordBuffer();

        if (rc.txsKept || buffer == nullptr)
            return false;

        if (! rc.txsStarted.load (std::memory_order_acquire) || rc.txsEnd > buffer->txsWritten.load())
            return true;

        rc.txsBefore = buffer->txsCopyBefore (rc.txsEnd, maxSeconds);
        rc.txsKept = true;
        return false;
    }

    bool txsKeepBefore (double maxSeconds) override
    {
        TRACKTION_ASSERT_MESSAGE_THREAD
        std::vector<WaveRecordingContext*> all;         // solo este hilo los crea y los quita

        {
            const std::shared_lock sl (contextLock);

            for (auto& rc : recordingContexts)
                all.push_back (rc.get());
        }

        bool waiting = false;

        for (auto rc : all)
            waiting = txsKeep (*rc, maxSeconds) || waiting;

        return waiting;
    }

    juce::File getRecordingFile (EditItemID targetID) const override]=])
    _txs_cambiar("${f}" "        const bool wasLoopRecording = isClipSlot ? false : isLooping;\n"
                 [=[        const bool wasLoopRecording = isClipSlot ? false : isLooping;

        if (txsBeforeRecorded && ! wasLoopRecording && ! isClipSlot)
        {
            txsKeep (*rc, txsBeforeMaxSeconds);

            if (rc->txsBefore.getNumSamples() > rc->txsOverlap)
                txsBeforeRecorded (edit, rc->file, rc->txsBefore, rc->txsOverlap, rc->sampleRate);
        }
]=])
    file(WRITE "${marca}" "Parche de TxSound Studio aplicado (ver herramientas/cmake/ParcheTracktionStudio.cmake)\n")
    message(STATUS "TxSound: Tracktion guarda lo que sono antes de grabar")
endfunction()

# txsRenderTap: al exportar, Studio toma la senal de cada pista (tras su fader) en el mismo pase que la mezcla.
function(txs_parche_tracktion_tomas TE_DIR)
    set(marca "${TE_DIR}/txs_parche_tomas_1.txt")
    if(EXISTS "${marca}")
        return()
    endif()

    _txs_cambiar("${TE_DIR}/model/tracks/tracktion_AudioTrack.h" "/** */\nclass AudioTrack  : public ClipTrack,"
                 "class AudioTrack;\n\n/** TxSound: solo en los renders, puede envolver el nodo de cada pista de audio. */\ninline std::function<std::unique_ptr<tracktion::graph::Node> (AudioTrack&, std::unique_ptr<tracktion::graph::Node>)> txsRenderTap;\n\n/** */\nclass AudioTrack  : public ClipTrack,")
    _txs_cambiar("${TE_DIR}/model/tracks/tracktion_AudioTrack.h" "namespace tracktion { inline namespace engine\n{\n"
                 "namespace tracktion { inline namespace graph { class Node; } }\n\nnamespace tracktion { inline namespace engine\n{\n")
    set(a "            node = makeNode<SendNode> (std::move (node), getMidiInputDeviceBusID (at.itemID));\n    }\n")
    _txs_cambiar("${TE_DIR}/playback/graph/tracktion_EditNodeBuilder.cpp" "${a}\n    return node;"
                 "${a}    else if (txsRenderTap)\n    {\n        node = txsRenderTap (at, std::move (node));\n    }\n\n    return node;")
    file(WRITE "${marca}" "Parche de TxSound Studio aplicado (ver herramientas/cmake/ParcheTracktionStudio.cmake)\n")
endfunction()

# «Sin salida» (0.63): la pista no llega a la mezcla, pero exportada sola sale entera. Su toma va antes del silencio.
function(txs_parche_tracktion_sin_salida TE_DIR)
    set(marca "${TE_DIR}/txs_parche_sin_salida_1.txt")
    if(EXISTS "${marca}")
        return()
    endif()

    set(m "    node = makeNode<TrackMutingNode> (std::move (trackMuteState), std::move (node), false);\n\n    if (! params.forRendering)\n")
    _txs_cambiar("${TE_DIR}/playback/graph/tracktion_EditNodeBuilder.cpp" "${m}"
                 "    const bool txsTapFirst = params.forRendering && txsRenderTap && (bool) at.state.getProperty (\"txNoOutput\", false);\n\n    if (txsTapFirst)\n        node = txsRenderTap (at, std::move (node));\n\n${m}")
    _txs_cambiar("${TE_DIR}/playback/graph/tracktion_EditNodeBuilder.cpp" "    else if (txsRenderTap)\n" "    else if (txsRenderTap && ! txsTapFirst)\n")
    file(WRITE "${marca}" "Parche de TxSound Studio aplicado (ver herramientas/cmake/ParcheTracktionStudio.cmake)\n")
endfunction()

# Exactitud a la muestra (0.9), sobre todo para exportar:
#   - Render con plugins que retrasan: el primer bloque parcial se escribia desde su principio y no desde donde tocaba
#     (los primeros milisegundos de la mezcla salian corridos).
#   - Un clip a su velocidad y a la frecuencia de la sesion se lee tal cual. Pasaba por un remuestreador a razon 1, que lo
#     retrasaba 2 muestras: al volver a importar un stem ya no cuadraba con el original.
function(txs_parche_tracktion_muestra TE_DIR)
    set(marca "${TE_DIR}/txs_parche_muestra_1.txt")
    if(EXISTS "${marca}")
        return()
    endif()

    _txs_cambiar("${TE_DIR}/playback/graph/tracktion_NodeRenderContext.cpp" "buffer (block.data.channels, numOutputChans, blockSizeSamples);"
                 "buffer (block.data.channels, numOutputChans, (int) block.data.offset, blockSizeSamples);")

    set(f "${TE_DIR}/playback/graph/tracktion_WaveNode.cpp")
    _txs_cambiar("${f}" [=[    const auto fileStart       = editTimeToFileSample (sectionEditTime.getStart());
    const auto fileEnd         = editTimeToFileSample (sectionEditTime.getEnd());
    const auto numFileSamples  = (int) (fileEnd - fileStart);

    reader->setReadPosition (fileStart);

    auto destBuffer = pc.buffers.audio;
    auto numFrames = destBuffer.getNumFrames();]=] [=[    auto destBuffer = pc.buffers.audio;
    auto numFrames = destBuffer.getNumFrames();

    // TxSound: a su velocidad y a la frecuencia de la sesion, muestra por muestra y sin remuestrear
    const bool txsExact = originalSpeedRatio == 1.0 && audioFileSampleRate == outputSampleRate && timelineRange.getLength() == (int64_t) numFrames;
    const auto fileStart       = txsExact ? timelineRange.getStart() - tracktion::toSamples (editPosition.getStart() - offset, outputSampleRate)
                                          : editTimeToFileSample (sectionEditTime.getStart());
    const auto fileEnd         = txsExact ? fileStart + (int64_t) numFrames : editTimeToFileSample (sectionEditTime.getEnd());
    const auto numFileSamples  = (int) (fileEnd - fileStart);

    reader->setReadPosition (fileStart);
]=])
    _txs_cambiar("${f}" "            state.resampler.processAdding (ratio, src, dest, (int) numFrames, gains[channel & 1]);\n\n            if (lastSampleFadeLength"
                 "\n            if (txsExact)\n                juce::FloatVectorOperations::addWithMultiply (dest, src, gains[channel & 1], (int) numFrames);\n            else\n                state.resampler.processAdding (ratio, src, dest, (int) numFrames, gains[channel & 1]);\n\n            if (lastSampleFadeLength")
    file(WRITE "${marca}" "Parche de TxSound Studio aplicado (ver herramientas/cmake/ParcheTracktionStudio.cmake)\n")
endfunction()

# Ruta de escucha (0.11): una lista de plugins despues del master (y de la claqueta), solo en la reproduccion. Los renders
# construyen su grafo con la otra version de createNodeForEdit, que no se toca: nunca pasan por aqui.
function(txs_parche_tracktion_escucha TE_DIR)
    set(marca "${TE_DIR}/txs_parche_escucha_1.txt")
    if(EXISTS "${marca}")
        return()
    endif()

    _txs_cambiar("${TE_DIR}/plugins/tracktion_PluginList.h" "namespace tracktion { inline namespace engine\n{\n"
                 "namespace tracktion { inline namespace engine\n{\n\nclass PluginList;\n\n/** TxSound: plugins de la ruta de escucha de una sesion (o nullptr). Solo suenan al reproducir. */\ninline std::function<PluginList* (Edit&)> txsMonitorPlugins;\n")
    set(a "        if (auto outputDeviceNode = createNodeForDevice (epc, *device, playHeadState, std::move (node)))")
    _txs_cambiar("${TE_DIR}/playback/graph/tracktion_EditNodeBuilder.cpp" "${a}"
                 "        if (txsMonitorPlugins && node != nullptr && ! params.forRendering\n             && edit.engine.getDeviceManager().getDefaultWaveOutDeviceID() == device->getDeviceID())\n            if (auto monitorPlugins = txsMonitorPlugins (edit))\n                node = createPluginNodeForList (*monitorPlugins, nullptr, std::move (node), playHeadState, params);\n\n${a}")
    file(WRITE "${marca}" "Parche de TxSound Studio aplicado (ver herramientas/cmake/ParcheTracktionStudio.cmake)\n")
endfunction()

# Salida propia del Control Room (0.23): el master sale limpio por su par y, a la vez, la escucha (claqueta, inserts y nivel)
# por el suyo. Sin par propio, todo sigue como antes: la escucha en el par del master.
function(txs_parche_tracktion_control_room TE_DIR)
    set(marca "${TE_DIR}/txs_parche_control_room_1.txt")
    if(EXISTS "${marca}")
        return()
    endif()

    _txs_cambiar("${TE_DIR}/plugins/tracktion_PluginList.h" "inline std::function<PluginList* (Edit&)> txsMonitorPlugins;\n"
                 "inline std::function<PluginList* (Edit&)> txsMonitorPlugins;\n\n/** TxSound: salida propia de la escucha (nullptr: la del master). */\ninline std::function<OutputDevice* (Edit&)> txsMonitorDevice;\n")
    set(f "${TE_DIR}/playback/graph/tracktion_EditNodeBuilder.cpp")
    set(a "        if (edit.isClickTrackDevice (*device))\n        {\n            auto clickAndTracksNode")
    set(b "        // TxSound: el master, limpio por su par; la escucha, por el suyo\n")
    string(APPEND b "        if (txsMonitorDevice && node != nullptr && ! params.forRendering\n")
    string(APPEND b "             && edit.engine.getDeviceManager().getDefaultWaveOutDeviceID() == device->getDeviceID())\n        {\n")
    string(APPEND b "            if (auto room = txsMonitorDevice (edit); room != nullptr && room != device && room->isEnabled())\n            {\n")
    string(APPEND b "                constexpr int busID = 0x74787363;\n")
    string(APPEND b "                node = makeNode<SendNode> (std::move (node), busID);\n")
    string(APPEND b "                std::unique_ptr<Node> roomNode = makeNode<ReturnNode> (busID);\n\n")
    string(APPEND b "                if (edit.isClickTrackDevice (*device))\n")
    string(APPEND b "                    roomNode = makeSummingNode ({ roomNode.release(), makeNode<ClickNode> (edit, getNumChannelsFromDevice (*room), room->isMidi(), playHeadState.playHead).release() });\n\n")
    string(APPEND b "                if (auto monitorPlugins = txsMonitorPlugins ? txsMonitorPlugins (edit) : nullptr)\n")
    string(APPEND b "                    roomNode = createPluginNodeForList (*monitorPlugins, nullptr, std::move (roomNode), playHeadState, params);\n\n")
    string(APPEND b "                if (auto roomOut = createNodeForDevice (epc, *room, playHeadState, std::move (roomNode)))\n")
    string(APPEND b "                    outputNode->addInput (std::move (roomOut));\n\n")
    string(APPEND b "                if (auto masterOut = createNodeForDevice (epc, *device, playHeadState, std::move (node)))\n")
    string(APPEND b "                    outputNode->addInput (std::move (masterOut));\n\n                continue;\n            }\n        }\n\n")
    _txs_cambiar("${f}" "${a}" "${b}${a}")
    file(WRITE "${marca}" "Parche de TxSound Studio aplicado (ver herramientas/cmake/ParcheTracktionStudio.cmake)\n")
endfunction()

# Medidores (0.28): un cliente del medidor de nivel puede recibir la senal, para medir RMS, LUFS, VU o PPM.
function(txs_parche_tracktion_medidores TE_DIR)
    set(marca "${TE_DIR}/txs_parche_medidores_1.txt")
    if(EXISTS "${marca}")
        return()
    endif()

    _txs_cambiar("${TE_DIR}/playback/tracktion_LevelMeasurer.h" "        int getNumChannelsUsed() const noexcept;\n"
                 "        /** TxSound: la senal que se mide, en el hilo de audio. Se pone antes de addClient. */\n        std::function<void (const juce::AudioBuffer<float>&, int start, int num)> txsTap;\n\n        int getNumChannelsUsed() const noexcept;\n")
    _txs_cambiar("${TE_DIR}/playback/tracktion_LevelMeasurer.cpp" "    if (clients.isEmpty())\n        return;\n\n    auto numChans = std::min ((int) Client::maxNumChannels, buffer.getNumChannels());"
                 "    if (clients.isEmpty())\n        return;\n\n    for (auto c : clients)\n        if (c->txsTap)\n            c->txsTap (buffer, start, numSamples);\n\n    auto numChans = std::min ((int) Client::maxNumChannels, buffer.getNumChannels());")
    file(WRITE "${marca}" "Parche de TxSound Studio aplicado (ver herramientas/cmake/ParcheTracktionStudio.cmake)\n")
endfunction()

# txsTrackLevels (0.66): los niveles de una pista (dB) antes de mandarlos a la controladora.
function(txs_parche_tracktion_niveles TE_DIR)
    set(marca "${TE_DIR}/txs_parche_niveles_1.txt")
    if(EXISTS "${marca}")
        return()
    endif()

    set(f "${TE_DIR}/plugins/internal/tracktion_LevelMeter")
    _txs_cambiar("${f}.h" "class LevelMeterPlugin " "/** TxSound: los niveles de una pista (dB), antes de mandarlos a la controladora. */\ninline std::function<void (Track&, float& left, float& right)> txsTrackLevels;\n\nclass LevelMeterPlugin ")
    _txs_cambiar("${f}.cpp" "            auto l = measurer.getLevelCache();\n" "            auto l = measurer.getLevelCache();\n\n            if (auto t = getOwnerTrack(); t != nullptr && txsTrackLevels)\n                txsTrackLevels (*t, l.first, l.second);\n\n")
    file(WRITE "${marca}" "Parche de TxSound Studio aplicado (ver herramientas/cmake/ParcheTracktionStudio.cmake)\n")
endfunction()

# Un solo deshacer (0.30). Al mover un clip, Tracktion ordena la pista un momento despues, con deshacer. Si el temporizador
# que cierra los pasos saltaba entre medias (equipo cargado, operacion larga), el orden quedaba en un paso aparte y el
# primer Ctrl+Z parecia no hacer nada. Ahora, antes de cerrar un paso, se ordena lo que este pendiente.
function(txs_parche_tracktion_orden TE_DIR)
    set(marca "${TE_DIR}/txs_parche_orden_1.txt")
    if(EXISTS "${marca}")
        return()
    endif()

    set(f "${TE_DIR}/model/clips/tracktion_ClipOwner.cpp")
    set(b "// TxSound: listas de clips con el orden pendiente\nstatic juce::CriticalSection txsPendingLock;\n")
    string(APPEND b "static std::map<juce::AsyncUpdater*, Edit*> txsPendingSorts;\n\n")
    string(APPEND b "static void txsForgetSort (juce::AsyncUpdater* u)\n{\n    const juce::ScopedLock sl (txsPendingLock);\n    txsPendingSorts.erase (u);\n}\n\n")
    string(APPEND b "void txsSortPendingClips (Edit& e)\n{\n    std::vector<juce::AsyncUpdater*> now;\n\n    {\n        const juce::ScopedLock sl (txsPendingLock);\n\n")
    string(APPEND b "        for (auto& [u, edit] : txsPendingSorts)\n            if (edit == &e)\n                now.push_back (u);\n    }\n\n")
    string(APPEND b "    for (auto u : now)\n        u->handleUpdateNowIfNeeded();\n}\n\n")
    _txs_cambiar("${f}" "struct ClipOwner::ClipList : public" "${b}struct ClipOwner::ClipList : public")
    _txs_cambiar("${f}" "triggerAsyncUpdate();" "txsSortLater();")
    _txs_cambiar("${f}" "    ~ClipList() override\n    {\n" "    ~ClipList() override\n    {\n        txsForgetSort (this);\n\n")
    _txs_cambiar("${f}" "    void handleAsyncUpdate() override\n    {\n"
                 "    void txsSortLater()\n    {\n        {\n            const juce::ScopedLock sl (txsPendingLock);\n            txsPendingSorts[this] = &edit;\n        }\n\n        triggerAsyncUpdate();\n    }\n\n    void handleAsyncUpdate() override\n    {\n        txsForgetSort (this);\n")

    set(f "${TE_DIR}/model/edit/tracktion_Edit.cpp")
    _txs_cambiar("${f}" "struct Edit::UndoTransactionTimer   :" "void txsSortPendingClips (Edit&);      // TxSound: en tracktion_ClipOwner.cpp\n\nstruct Edit::UndoTransactionTimer   :")
    _txs_cambiar("${f}" "            stopTimer();\n            edit.getUndoManager().beginNewTransaction();" "            stopTimer();\n            txsSortPendingClips (edit);\n            edit.getUndoManager().beginNewTransaction();")
    file(WRITE "${marca}" "Parche de TxSound Studio aplicado (ver herramientas/cmake/ParcheTracktionStudio.cmake)\n")
endfunction()

# Tomas seguras (0.18.1).
#   - Al empezar a grabar, el temporizador del transporte podia ver el cabezal «ni pendiente ni en marcha» (entre las dos
#     instrucciones que lo arrancan) y parar la grabacion recien empezada.
#   - Si cambiaban los dispositivos a media toma (conectar un aparato MIDI, reiniciar la tarjeta), Tracktion borraba lo
#     grabado. Los cambios MIDI esperan ahora a que termine la toma; con los de audio, se para y se conserva.
function(txs_parche_tracktion_tomas_seguras TE_DIR)
    set(marca "${TE_DIR}/txs_parche_tomas_seguras_1.txt")
    if(EXISTS "${marca}")
        return()
    endif()

    _txs_cambiar("${TE_DIR}/playback/tracktion_EditPlaybackContext.cpp"
                 "        if (playPending.exchange (false, std::memory_order_acquire))\n            playHead.play();"
                 "        // TxSound: primero en marcha y despues «no pendiente»; al reves, el transporte podia creer que estaba parado\n        if (playPending.load (std::memory_order_acquire))\n        {\n            playHead.play();\n            playPending.store (false, std::memory_order_release);\n        }")
    set(d "${TE_DIR}/playback/tracktion_DeviceManager.cpp")
    _txs_cambiar("${d}" "void DeviceManager::applyNewMidiDeviceList()\n{\n    CRASH_TRACER\n    TRACKTION_ASSERT_MESSAGE_THREAD\n"
                 "/** TxSound: rehacer los dispositivos descarta la toma en curso; antes, se para y se conserva. */\nstatic void txsKeepTakes (Engine& e)\n{\n    for (auto tc : TransportControl::getAllActiveTransports (e))\n        tc->stopIfRecording();\n}\n\nvoid DeviceManager::applyNewMidiDeviceList()\n{\n    CRASH_TRACER\n    TRACKTION_ASSERT_MESSAGE_THREAD\n\n    // TxSound: grabando, se espera a que termine la toma\n    for (auto tc : TransportControl::getAllActiveTransports (engine))\n    {\n        if (tc->isRecording())\n        {\n            startTimer (500);\n            return;\n        }\n    }\n")
    _txs_cambiar("${d}" "void DeviceManager::prepareToStart()\n{\n" "void DeviceManager::prepareToStart()\n{\n    txsKeepTakes (engine);\n\n")
    _txs_cambiar("${d}" "void DeviceManager::clearAllContextDevices()\n{\n" "void DeviceManager::clearAllContextDevices()\n{\n    txsKeepTakes (engine);\n")
    _txs_cambiar("${d}" "void DeviceManager::reloadAllContextDevices()\n{\n" "void DeviceManager::reloadAllContextDevices()\n{\n    txsKeepTakes (engine);\n")
    file(WRITE "${marca}" "Parche de TxSound Studio aplicado (ver herramientas/cmake/ParcheTracktionStudio.cmake)\n")
endfunction()

# El hilo de audio miraba si una pista esta grabando con el cerrojo de las grabaciones ya cogido, y lo volvia a coger. Si
# justo entre las dos veces se pulsaba Parar, los dos hilos se esperaban para siempre: Studio congelado a media toma.
function(txs_parche_tracktion_cerrojo TE_DIR)
    set(marca "${TE_DIR}/txs_parche_cerrojo_1.txt")
    if(EXISTS "${marca}")
        return()
    endif()

    foreach(tipo Wave Midi)
        set(c "${TE_DIR}/playback/devices/tracktion_${tipo}InputDevice.cpp")
        _txs_cambiar("${c}" "if (auto rc = getContextForID (targetID))" "if (auto rc = txsContextLocked (targetID))")
        _txs_cambiar("${c}" "if (auto recContext = getContextForID (targetID))" "if (auto recContext = txsContextLocked (targetID))")
        _txs_cambiar("${c}" "getContextForID (EditItemID targetID) const\n    {\n        const std::shared_lock sl (contextLock);\n\n"
                     "getContextForID (EditItemID targetID) const\n    {\n        const std::shared_lock sl (contextLock);\n        return txsContextLocked (targetID);\n    }\n\n    /** TxSound: con contextLock ya cogido; cogerlo dos veces en el mismo hilo puede bloquear el programa. */\n    ${tipo}RecordingContext* txsContextLocked (EditItemID targetID) const\n    {\n")
    endforeach()

    _txs_cambiar("${TE_DIR}/playback/devices/tracktion_WaveInputDevice.cpp" "if (auto recContext = getContextForID (t.itemID))" "if (auto recContext = txsContextLocked (t.itemID))")
    file(WRITE "${marca}" "Parche de TxSound Studio aplicado (ver herramientas/cmake/ParcheTracktionStudio.cmake)\n")
endfunction()

# Desarmar corta la escucha (0.44). Tracktion recordaba en una variable si la entrada se estaba oyendo. Al rehacerse el contexto con la
# pista ya armada (al abrir la sesion, al cambiar de tarjeta) la variable empezaba en «no», y al desarmar no se enteraba: seguia sonando.
# Y es una por entrada: con dos pistas en la misma, tampoco. Ahora, si cambia el armado, se rehace el grafo siempre.
function(txs_parche_tracktion_desarmar TE_DIR)
    set(marca "${TE_DIR}/txs_parche_desarmar_1.txt")
    if(EXISTS "${marca}")
        return()
    endif()

    _txs_cambiar("${TE_DIR}/playback/devices/tracktion_InputDevice.cpp"
                 "if (destinationsChanged || (! wasRecording && wasLivePlayActive != isLivePlayActive))"
                 "if (destinationsChanged || ! wasRecording)")
    file(WRITE "${marca}" "Parche de TxSound Studio aplicado (ver herramientas/cmake/ParcheTracktionStudio.cmake)\n")
endfunction()

# Escuchar la entrada pista a pista (0.45): Tracktion lo decide por dispositivo. txsInputMonitor lo decide por pista, y txsLiveInputTap
# envuelve la entrada para cerrarla mientras se reproduce. txsRecordingNow: si en este bloque se graba en esa pista (con pinchazo, entre in y out).
function(txs_parche_tracktion_entrada TE_DIR)
    set(marca "${TE_DIR}/txs_parche_entrada_1.txt")
    if(EXISTS "${marca}")
        return()
    endif()

    set(h "${TE_DIR}/playback/devices/tracktion_InputDevice.h")
    _txs_cambiar("${h}" "namespace tracktion { inline namespace engine\n{\n"
                 "namespace tracktion { inline namespace graph { class Node; class PlayHead; } }\n\nnamespace tracktion { inline namespace engine\n{\n\nclass InputDeviceInstance;\n\n/** TxSound: que se oye de la entrada en una pista. 0: lo que diga el dispositivo; 1: armada; 2: siempre, sin sus clips; 3: nunca. */\ninline std::function<int (const Track&)> txsInputMonitor;\n\n/** TxSound: puede envolver el nodo de una entrada que suena en una pista. */\ninline std::function<std::unique_ptr<tracktion::graph::Node> (InputDeviceInstance&, AudioTrack&, tracktion::graph::PlayHead&, std::unique_ptr<tracktion::graph::Node>)> txsLiveInputTap;\n")
    _txs_cambiar("${h}" "    virtual bool shouldTrackContentsBeMuted (const Track&)   { return false; }"
                 "    virtual bool shouldTrackContentsBeMuted (const Track&)   { return false; }\n\n    /** TxSound: se esta grabando en esa pista en este bloque. */\n    virtual bool txsRecordingNow (const Track&)              { return false; }")
    _txs_cambiar("${TE_DIR}/playback/devices/tracktion_InputDevice.cpp" "        switch (owner.getMonitorMode())\n"
                 "        if (txsInputMonitor && owner.getMonitorMode() != InputDevice::MonitorMode::off)\n        {\n            if (const int txsMode = txsInputMonitor (t); txsMode != 0)\n                return txsMode == 2 || (txsMode == 1 && isRecordingEnabled (t.itemID));\n        }\n\n        switch (owner.getMonitorMode())\n")
    _txs_cambiar("${TE_DIR}/playback/devices/tracktion_WaveInputDevice.cpp" "    bool shouldTrackContentsBeMuted (const Track& t) override\n"
                 "    bool txsRecordingNow (const Track& t) override\n    {\n        const std::shared_lock sl (contextLock);\n        auto rc = txsContextLocked (t.itemID);\n        return rc != nullptr && (! rc->recordingWithPunch || rc->muteTargetNow);\n    }\n\n    bool shouldTrackContentsBeMuted (const Track& t) override\n")
    # Con pinchazo, lo grabado solo calla entre el in y el out: si no, el pre-roll de la propia pista no se oye
    _txs_cambiar("${TE_DIR}/playback/devices/tracktion_WaveInputDevice.cpp" "        if (muteTrackContentsWhilstRecording && isActivelyRecording)"
                 "        if (muteTrackContentsWhilstRecording && isActivelyRecording && ! isTrackRecordingWithPunch)")
    set(b "${TE_DIR}/playback/graph/tracktion_EditNodeBuilder.cpp")
    _txs_cambiar("${b}" "                    if (auto node = createLiveInputNodeForDevice (*in, playHeadState, params, track.itemID))\n                        nodes.push_back (std::move (node));"
                 "                    if (auto node = createLiveInputNodeForDevice (*in, playHeadState, params, track.itemID))\n                        nodes.push_back (txsLiveInputTap ? txsLiveInputTap (*in, track, playHeadState.playHead, std::move (node)) : std::move (node));")
    _txs_cambiar("${b}" "    std::unique_ptr<Node> node = createClipsNode (at, *clipsMuteState, params);"
                 "    const bool txsOnlyInput = ! params.forRendering && txsInputMonitor && txsInputMonitor (at) == 2;\n    std::unique_ptr<Node> node = txsOnlyInput ? std::unique_ptr<Node>() : createClipsNode (at, *clipsMuteState, params);")
    file(WRITE "${marca}" "Parche de TxSound Studio aplicado (ver herramientas/cmake/ParcheTracktionStudio.cmake)\n")
endfunction()

# Una entrada de audio que no es de la tarjeta (0.46): la voz de TxSound Connect. Se describe con txsExtraInputs, en el canal txsExtraChannel,
# y txsExtraAudio da cada bloque. Para lo demas es una entrada como las otras: se asigna, se arma y se graba igual.
function(txs_parche_tracktion_entrada_extra TE_DIR)
    set(marca "${TE_DIR}/txs_parche_entrada_extra_1.txt")
    if(EXISTS "${marca}")
        return()
    endif()

    _txs_cambiar("${TE_DIR}/playback/devices/tracktion_WaveDeviceDescription.h" "    std::vector<ChannelIndex> channels;\n    bool enabled = true;\n};\n"
                 "    std::vector<ChannelIndex> channels;\n    bool enabled = true;\n};\n\n/** TxSound: entradas que no son de la tarjeta, y su audio (hilo de audio). */\nconstexpr int txsExtraChannel = 250;\ninline std::function<void (std::vector<WaveDeviceDescription>&)> txsExtraInputs;\ninline std::function<const float* (int numSamples)> txsExtraAudio;\n")
    set(d "${TE_DIR}/playback/tracktion_DeviceManager.cpp")
    set(a "                describeStandardDevices (outputs, *device, false);\n            }\n")
    _txs_cambiar("${d}" "${a}" "${a}\n            if (txsExtraInputs)\n                txsExtraInputs (inputs);\n")
    set(b "                for (auto wi : waveInputs)\n                {\n")
    string(APPEND b "                    if (const auto& txsChannels = wi->getChannels(); ! txsChannels.empty() && txsChannels.front().indexInDevice == txsExtraChannel)\n                    {\n")
    string(APPEND b "                        const float* txsInputs[txsExtraChannel + 1] = {};\n                        txsInputs[txsExtraChannel] = txsExtraAudio ? txsExtraAudio (numSamples) : nullptr;\n\n")
    string(APPEND b "                        if (txsInputs[txsExtraChannel] != nullptr)\n                            wi->consumeNextAudioBlock (txsInputs, txsExtraChannel + 1, numSamples, streamTime);\n\n                        continue;\n                    }\n\n")
    string(APPEND b "                    wi->consumeNextAudioBlock (inputChannelData, numInputChannels, numSamples, streamTime);\n                }\n")
    _txs_cambiar("${d}" "                for (auto wi : waveInputs)\n                    wi->consumeNextAudioBlock (inputChannelData, numInputChannels, numSamples, streamTime);\n" "${b}")
    file(WRITE "${marca}" "Parche de TxSound Studio aplicado (ver herramientas/cmake/ParcheTracktionStudio.cmake)\n")
endfunction()

# Pre-roll al grabar sin pinchazo (0.61): la reproduccion empieza antes y se graba desde el cursor (o desde el principio
# del ciclo), por el mismo camino que la cuenta de entrada de Tracktion. Mientras tanto, la pista sigue sonando.
function(txs_parche_tracktion_preroll TE_DIR)
    set(marca "${TE_DIR}/txs_parche_preroll_1.txt")
    if(EXISTS "${marca}")
        return()
    endif()

    _txs_cambiar("${TE_DIR}/playback/tracktion_TransportControl.h" "namespace tracktion { inline namespace engine\n{\n"
                 "namespace tracktion { inline namespace engine\n{\n\n/** TxSound: segundos que suenan antes de grabar sin pinchazo (0: ninguno). */\ninline std::function<double (Edit&)> txsRecordPreRoll;\n\n/** TxSound: se esta preparando una grabacion que empieza mas tarde que la reproduccion. Solo hilo principal. */\ninline bool txsRollingIn = false;\n")
    set(f "${TE_DIR}/playback/tracktion_TransportControl.cpp")
    set(a "                if (edit.getAbletonLink().isConnected())\n                {\n                    double barLength = ts.getTimeSig (0)->numerator;\n                    double beatsUntilNextLinkCycle")
    _txs_cambiar("${f}" "${a}"
                 "                if (txsRecordPreRoll && numCountInBeats <= 0 && ! edit.recordingPunchInOut)\n                    if (const double txsPre = txsRecordPreRoll (edit); txsPre > 0.0)\n                        prerollStart = std::max (std::min (prerollStart, TimePosition()), prerollStart - TimeDuration::fromSeconds (txsPre));\n\n${a}")
    set(a "                    playbackContext->prepareForRecording (prerollStart, transportState->startTime.get());\n")
    _txs_cambiar("${f}" "${a}"
                 "                    {\n                        const juce::ScopedValueSetter<bool> txsRolling (txsRollingIn, prerollStart < transportState->startTime.get() && ! edit.recordingPunchInOut);\n                        playbackContext->prepareForRecording (prerollStart, transportState->startTime.get());\n                    }\n")
    _txs_cambiar("${TE_DIR}/playback/devices/tracktion_WaveInputDevice.cpp" "                rc->punchTimes = punchRange;\n"
                 "                else if (txsRollingIn)\n                {\n                    rc->recordingWithPunch = true;\n                    rc->muteTimes = punchRange;\n                }\n\n                rc->punchTimes = punchRange;\n")
    file(WRITE "${marca}" "Parche de TxSound Studio aplicado (ver herramientas/cmake/ParcheTracktionStudio.cmake)\n")
endfunction()

# Si la tarjeta elegida no se puede abrir (0.61), JUCE no pone otra por su cuenta: Studio avisa (ver engine/SoundCard).
function(txs_parche_tracktion_tarjeta TE_DIR)
    set(marca "${TE_DIR}/txs_parche_tarjeta_1.txt")
    if(EXISTS "${marca}")
        return()
    endif()

    _txs_cambiar("${TE_DIR}/playback/tracktion_DeviceManager.cpp" "                                                  audioXml.get(), true);" "                                                  audioXml.get(), false);")
    file(WRITE "${marca}" "Parche de TxSound Studio aplicado (ver herramientas/cmake/ParcheTracktionStudio.cmake)\n")
endfunction()

# Guardar (0.67.2). La sesion nueva sustituia a la anterior borrandola primero y poniendo la otra despues: si Studio o el equipo
# se paraban entre las dos cosas, no quedaba ninguna. Ahora Windows las cambia de una vez.
function(txs_parche_tracktion_guardar TE_DIR)
    set(marca "${TE_DIR}/txs_parche_guardar_1.txt")
    if(EXISTS "${marca}")
        return()
    endif()

    _txs_cambiar("${TE_DIR}/model/edit/tracktion_EditFileOperations.cpp" "        if (! tempFile.moveFileTo (editFile))"
                 "        if (! tempFile.replaceFileIn (editFile) && ! tempFile.moveFileTo (editFile))      // TxSound: de una vez")
    file(WRITE "${marca}" "Parche de TxSound Studio aplicado (ver herramientas/cmake/ParcheTracktionStudio.cmake)\n")
endfunction()

# Disco con problemas al grabar (0.67.2).
#   - Si el disco se llena o se desconecta a media toma, Tracktion paraba sin decir nada: ahora avisa.
#   - Si al parar no se pueden separar las vueltas de un ciclo, no ponia ningun clip: la grabacion se quedaba suelta en la carpeta.
#     Ahora el clip se pone con la grabacion entera.
function(txs_parche_tracktion_disco TE_DIR)
    set(marca "${TE_DIR}/txs_parche_disco_1.txt")
    if(EXISTS "${marca}")
        return()
    endif()

    set(c "${TE_DIR}/playback/devices/tracktion_WaveInputDevice.cpp")
    _txs_cambiar("${c}" "    stopTimer();\n    TransportControl::stopAllTransports (engine, false, false);\n"
                 "    stopTimer();\n    TransportControl::stopAllTransports (engine, false, false);\n    engine.getUIBehaviour().showWarningMessage (TRANS(\"Audio recording failed to write to disk!\"));      // TxSound\n")
    _txs_cambiar("${c}" "                return tl::unexpected (TRANS(\"Couldn't create audio files for multiple takes\"));\n"
                 "            {\n                // TxSound: la grabacion sigue entera en su archivo; se queda con ella, sin tomas\n                for (int i = filesCreated.size(); --i > 0;)\n                    filesCreated[i].deleteFile();\n\n                filesCreated.removeRange (1, filesCreated.size());\n                extraTakes.clear();\n                engine.getUIBehaviour().showWarningMessage (TRANS(\"Couldn't create audio files for multiple takes\"));\n            }\n")
    _txs_cambiar("${c}" "takeFile, takeRange) < 0)\n                return false;\n" "takeFile, takeRange) < 0)\n            {\n                takeFile.deleteFile();\n                return false;\n            }\n")
    _txs_cambiar("${c}" "            tempFile.moveFileTo (recordedFile.getFile());\n            filesCreated.add"
                 "            if (! tempFile.replaceFileIn (recordedFile.getFile()) && ! tempFile.moveFileTo (recordedFile.getFile()))\n                return false;\n\n            filesCreated.add")
    _txs_cambiar("${c}" "            return true;\n        }\n\n        return false;\n    }\n\n    juce::Array<Clip*> applyRetrospectiveRecord"
                 "            return true;\n        }\n\n        tempFile.deleteFile();\n        return false;\n    }\n\n    juce::Array<Clip*> applyRetrospectiveRecord")
    file(WRITE "${marca}" "Parche de TxSound Studio aplicado (ver herramientas/cmake/ParcheTracktionStudio.cmake)\n")
endfunction()

# Cruces automaticos (0.67.2). Tracktion solo los recalculaba al cambiar el inicio o la duracion de un clip: al pasarlo a otra pista sin
# moverlo en el tiempo, o al quitar el de al lado, sonaba con el cruce de antes (o sin cruce) hasta volver a abrir la sesion.
function(txs_parche_tracktion_cruces TE_DIR)
    set(marca "${TE_DIR}/txs_parche_cruces_1.txt")
    if(EXISTS "${marca}")
        return()
    endif()

    _txs_cambiar("${TE_DIR}/model/clips/tracktion_ClipOwner.cpp" "                clipOwner.clipAddedOrRemoved();\n\n"
                 "                clipOwner.clipAddedOrRemoved();\n\n            if (! edit.isLoading())      // TxSound: los cruces con los que ahora tiene al lado\n                for (auto o : objects)\n                    if (auto acb = dynamic_cast<AudioClipBase*> (o))\n                        acb->txsRefreshFades();\n\n")
    set(h "${TE_DIR}/model/clips/tracktion_AudioClipBase.h")
    set(c "${TE_DIR}/model/clips/tracktion_AudioClipBase.cpp")
    _txs_cambiar("${h}" "    void updateAutoCrossfadesAsync (bool updateOverlapped);\n"
                 "    void updateAutoCrossfadesAsync (bool updateOverlapped);\n    void txsRefreshFades();      // TxSound: lo mismo, sin tocar los fundidos guardados\n")
    _txs_cambiar("${h}" "updateCrossfadesOverlappedFlag = 1 };" "updateCrossfadesOverlappedFlag = 1, txsRefreshFlag = 2 };")
    _txs_cambiar("${h}" "    void updateAutoCrossfades (bool updateOverlapped);\n" "    void updateAutoCrossfades (bool updateOverlapped);\n    void txsWorkOutAutoFades();\n")
    _txs_cambiar("${c}" "[this] { updateAutoCrossfades (true); });\n" "[this] { updateAutoCrossfades (true); });\n    asyncFunctionCaller.addFunction (txsRefreshFlag, [this] { if (autoCrossfade) txsWorkOutAutoFades(); });\n")
    _txs_cambiar("${c}" "void AudioClipBase::updateAutoCrossfades (bool updateOverlapped)\n"
                 "void AudioClipBase::txsRefreshFades()\n{\n    if (autoCrossfade)\n        asyncFunctionCaller.updateAsync (txsRefreshFlag);\n}\n\nvoid AudioClipBase::txsWorkOutAutoFades()\n{\n    const auto prevClip = getOverlappingClip (ClipDirection::previous), nextClip = getOverlappingClip (ClipDirection::next);\n    const auto len = getPosition().getLength();\n    autoFadeIn  = prevClip != nullptr ? prevClip->getPosition().getEnd() - getPosition().getStart() : TimeDuration (fadeIn);\n    autoFadeOut = nextClip != nullptr ? getPosition().getEnd() - nextClip->getPosition().getStart() : TimeDuration (fadeOut);\n\n    if (autoFadeIn + autoFadeOut > len)\n    {\n        const double scale = len / (autoFadeIn + autoFadeOut);\n        autoFadeIn = autoFadeIn * scale;\n        autoFadeOut = autoFadeOut * scale;\n    }\n}\n\nvoid AudioClipBase::updateAutoCrossfades (bool updateOverlapped)\n")
    # Dos clips que acaban a la vez se cruzaban o no segun el ultimo decimal, que cambia al abrir la sesion. Ahora siempre como en el caso exacto
    _txs_cambiar("${c}" "                         && ! getPosition().time.contains (c->getPosition().getEnd()))\n" "                         && c->getPosition().getEnd() >= getPosition().getEnd() - TimeDuration::fromSeconds (1.0e-6))     // TxSound: sin depender del redondeo\n")
    _txs_cambiar("${c}" "                         && ! getPosition().time.contains (c->getPosition().getStart()))\n" "                         && c->getPosition().getStart() < getPosition().getStart() - TimeDuration::fromSeconds (1.0e-6))\n")
    # El margen: por un redondeo volvia a escribirlos, y eso, justo despues de deshacer, borraba lo que se podia rehacer
    _txs_cambiar("${c}" "    // check the fades don't overrun\n    if (fadeIn + fadeOut > len)\n    {\n        const double scale = len / (fadeIn + fadeOut);"
                 "    // check the fades don't overrun\n    if (fadeIn + fadeOut > len + TimeDuration::fromSeconds (1.0e-9))\n    {\n        const double scale = len / (fadeIn + fadeOut);")
    _txs_cambiar("${c}" "    if (tree == state)\n    {\n        if (id == IDs::fadeInType || id == IDs::fadeOutType\n"
                 "    if (tree == state)\n    {\n        if (id == IDs::fadeIn || id == IDs::fadeOut)\n            txsRefreshFades();\n\n        if (id == IDs::fadeInType || id == IDs::fadeOutType\n")
    file(WRITE "${marca}" "Parche de TxSound Studio aplicado (ver herramientas/cmake/ParcheTracktionStudio.cmake)\n")
endfunction()

# Donde cae lo que entra (0.67.2). Tracktion lo calculaba con un reloj que, ya en marcha, va un bloque por detras de lo que suena: al
# entrar al vuelo, con pinchazo o con pre-roll, lo grabado quedaba un bloque (el bufer de la tarjeta) antes que grabando desde
# parado, que cae bien. Ahora es siempre la posicion del bloque que va a sonar en esa misma llamada de la tarjeta.
function(txs_parche_tracktion_bloque TE_DIR)
    set(marca "${TE_DIR}/txs_parche_bloque_1.txt")
    if(EXISTS "${marca}")
        return()
    endif()

    _txs_cambiar("${TE_DIR}/playback/tracktion_EditPlaybackContext.h" "    TimePosition globalStreamTimeToEditTimeUnlooped (double) const;\n"
                 "    TimePosition globalStreamTimeToEditTimeUnlooped (double) const;\n\n    /** TxSound: donde empieza el bloque que se va a procesar en esta llamada de la tarjeta, sin contar las vueltas. Hilo de audio. */\n    TimePosition txsNextBlockStartUnlooped() const;\n")
    set(c "${TE_DIR}/playback/tracktion_EditPlaybackContext.cpp")
    _txs_cambiar("${c}" "    std::optional<TimePosition> getPendingPositionChange() const\n    {\n"
                 "    TimePosition txsNextBlockStart() const\n    {\n        // Recien arrancado o tras un salto, la posicion pendiente se aplica al procesar este mismo bloque\n        if (positionUpdatePending.load (std::memory_order_acquire) && ! pendingPositionJumpTimeValid.load (std::memory_order_acquire))\n            return TimePosition::fromSeconds (pendingPosition.load (std::memory_order_acquire));\n\n        return TimePosition::fromSamples (playHead.referenceSamplePositionToTimelinePositionUnlooped (playHead.getReferenceSampleRange().getEnd()), getSampleRate());\n    }\n\n    std::optional<TimePosition> getPendingPositionChange() const\n    {\n")
    _txs_cambiar("${c}" "TimePosition EditPlaybackContext::globalStreamTimeToEditTimeUnlooped (double globalStreamTime) const\n"
                 "TimePosition EditPlaybackContext::txsNextBlockStartUnlooped() const\n{\n    return nodePlaybackContext ? nodePlaybackContext->txsNextBlockStart() : TimePosition();\n}\n\nTimePosition EditPlaybackContext::globalStreamTimeToEditTimeUnlooped (double globalStreamTime) const\n")
    _txs_cambiar("${TE_DIR}/playback/devices/tracktion_WaveInputDevice.cpp" "            const auto blockStart = context.globalStreamTimeToEditTimeUnlooped (streamTime);\n"
                 "            const auto blockStart = context.txsNextBlockStartUnlooped();      // TxSound: no por streamTime\n")
    file(WRITE "${marca}" "Parche de TxSound Studio aplicado (ver herramientas/cmake/ParcheTracktionStudio.cmake)\n")
endfunction()

# Si una escritura falla, JUCE ya no escribe nada mas en ese archivo, tampoco la cabecera: el audio esta dentro, pero el WAV dice que
# dura lo que duraba la ultima vez que se actualizo (o nada), y esa toma se descartaba (0.67.2).
function(txs_parche_tracktion_cabecera TE_DIR)
    set(marca "${TE_DIR}/txs_parche_cabecera_1.txt")
    if(EXISTS "${marca}")
        return()
    endif()

    set(c "${TE_DIR}/playback/devices/tracktion_WaveInputDevice.cpp")
    _txs_cambiar("${c}" "class WaveInputDeviceInstance  : public InputDeviceInstance\n"
"/** TxSound: pone en la cabecera de un WAV lo que hay de verdad en el archivo. Solo si dice menos. No ocupa mas disco. */
static void txsRepairHeader (const juce::File& f)
{
    juce::int64 lengthAt = 0, start = 0, size = 0;
    int frame = 0, begin = 0;

    {
        juce::FileInputStream in (f);
        size = in.getTotalLength();

        if (in.failedToOpen() || size < 100 || size > 0xfffffff0ll)
            return;

        // Al fallar, JUCE deja a cero el principio, hasta el relleno que va delante de «fmt »
        const auto first = in.readInt();

        for (int at : { 48, 72 })
        {
            in.setPosition (at);

            if (first == 0 && in.readInt() == juce::ByteOrder::makeInt ('f', 'm', 't', ' '))
                begin = at;
        }

        if (begin == 0 && first != juce::ByteOrder::makeInt ('R', 'I', 'F', 'F'))
            return;

        in.setPosition (begin > 0 ? begin : 12);

        while (in.getPosition() + 8 <= size)
        {
            const auto type = in.readInt();
            const auto at = in.getPosition();
            const auto length = (juce::int64) (juce::uint32) in.readInt();

            if (type == juce::ByteOrder::makeInt ('f', 'm', 't', ' '))
            {
                in.setPosition (at + 4 + 12);
                frame = in.readShort();
            }

            if (type == juce::ByteOrder::makeInt ('d', 'a', 't', 'a'))
            {
                if (at + 4 + length + 1 < size)
                {
                    lengthAt = at;
                    start = at + 4;
                }

                break;
            }

            in.setPosition (at + 4 + length + (length & 1));
        }
    }

    if (lengthAt == 0 || frame <= 0)
        return;

    juce::FileOutputStream out (f);

    if (out.openedOk() && out.setPosition (lengthAt))
    {
        out.writeInt ((int) (juce::uint32) ((size - start) / frame * frame));
        out.setPosition (4);
        out.writeInt ((int) (juce::uint32) (size - 8));

        if (begin > 0)
        {
            out.setPosition (0);
            out.writeInt (juce::ByteOrder::makeInt ('R', 'I', 'F', 'F'));
            out.setPosition (8);
            out.writeInt (juce::ByteOrder::makeInt ('W', 'A', 'V', 'E'));
            out.writeInt (juce::ByteOrder::makeInt ('J', 'U', 'N', 'K'));
            out.writeInt (begin - 20);
        }
    }
}

class WaveInputDeviceInstance  : public InputDeviceInstance\n")
    _txs_cambiar("${c}" "        rc->closeFileWriter();\n" "        rc->closeFileWriter();\n        txsRepairHeader (rc->file);\n")
    file(WRITE "${marca}" "Parche de TxSound Studio aplicado (ver herramientas/cmake/ParcheTracktionStudio.cmake)\n")
endfunction()

# La salida de una pista (0.71.1). Tracktion la guarda por el numero de la pista de destino ("track 7"), y ese numero cambia al mover pistas:
# al deshacer se leia con el orden de ese momento y la pista acababa saliendo por otra. Ahora se guarda ademas cual es (txDest), que manda
# mientras el numero sea el que se escribio con ella (txDestName): asi una sesion guardada con una version anterior se lee como siempre.
function(txs_parche_tracktion_destino TE_DIR)
    set(marca "${TE_DIR}/txs_parche_destino_1.txt")
    if(EXISTS "${marca}")
        return()
    endif()

    set(f "${TE_DIR}/model/tracks/tracktion_TrackOutput.cpp")
    _txs_cambiar("${f}" "TrackOutput::TrackOutput (Track& t)\n"
"// TxSound: la pista de destino, ademas de su numero
static const juce::Identifier txsDest (\"txDest\"), txsDestName (\"txDestName\");

static void txsRememberDest (juce::ValueTree state, const juce::String& name, EditItemID id, juce::UndoManager* um)
{
    auto d = state.getChildWithName (IDs::DEVICE);
    d.setProperty (txsDestName, name, um);
    d.setProperty (txsDest, id.toVar(), um);
}

static AudioTrack* txsRememberedDest (Edit& edit, const juce::ValueTree& state, const juce::String& name)
{
    auto d = state.getChildWithName (IDs::DEVICE);
    return d.hasProperty (txsDest) && d[txsDestName].toString() == name ? findAudioTrackForID (edit, EditItemID::fromVar (d[txsDest])) : nullptr;
}

TrackOutput::TrackOutput (Track& t)\n")
    _txs_cambiar("${f}" "        for (auto at : getAudioTracks (owner.edit))
        {
            if (at->getAudioTrackNumber() == trackNum)
            {
                if (! at->getOutput().feedsInto (&owner))  // check for recursion
                    destTrackID = at->itemID;
"
"        auto remembered = txsRememberedDest (owner.edit, state, outputDevice.get());

        for (auto at : getAudioTracks (owner.edit))
        {
            if (remembered != nullptr ? at == remembered : at->getAudioTrackNumber() == trackNum)
            {
                if (! at->getOutput().feedsInto (&owner))  // check for recursion
                {
                    destTrackID = at->itemID;

                    if (remembered == nullptr && owner.edit.isLoading())
                        txsRememberDest (state, outputDevice.get(), at->itemID, nullptr);
                }
")
    _txs_cambiar("${f}" "void TrackOutput::setOutputToTrack (AudioTrack* track)\n{\n"
"void TrackOutput::setOutputToTrack (AudioTrack* track)
{
    if (track != nullptr)
        txsRememberDest (state, \"track \" + juce::String (track->getAudioTrackNumber()), track->itemID, &owner.edit.getUndoManager());

")
    _txs_cambiar("${f}" "    if (v.hasType (IDs::DEVICE) && ident == IDs::name)" "    if (v.hasType (IDs::DEVICE) && (ident == IDs::name || ident == txsDest || ident == txsDestName))")
    file(WRITE "${marca}" "Parche de TxSound Studio aplicado (ver herramientas/cmake/ParcheTracktionStudio.cmake)\n")
endfunction()

# La mezcla, limpia (0.71.1): un medidor justo detras del master y antes de repartirlo entre su par y la escucha. masterLevels
# mide la suma de todas las salidas, y con eso no se puede saber si por el par del master sale algo de mas.
function(txs_parche_tracktion_mezcla_limpia TE_DIR)
    set(marca "${TE_DIR}/txs_parche_mezcla_limpia_1.txt")
    if(EXISTS "${marca}")
        return()
    endif()

    _txs_cambiar("${TE_DIR}/plugins/tracktion_PluginList.h" "/** TxSound: salida propia de la escucha"
                 "/** TxSound: medidor de la mezcla limpia, al reproducir (nullptr: ninguno). */\nclass LevelMeasurer;\ninline LevelMeasurer* txsMasterClean = nullptr;\n\n/** TxSound: salida propia de la escucha")
    set(a "        // TxSound: el master, limpio por su par; la escucha, por el suyo\n")
    set(b "        if (txsMasterClean != nullptr && node != nullptr && ! params.forRendering\n")
    string(APPEND b "             && edit.engine.getDeviceManager().getDefaultWaveOutDeviceID() == device->getDeviceID())\n")
    string(APPEND b "            node = makeNode<LevelMeasuringNode> (std::move (node), *txsMasterClean);\n\n")
    _txs_cambiar("${TE_DIR}/playback/graph/tracktion_EditNodeBuilder.cpp" "${a}" "${b}${a}")
    file(WRITE "${marca}" "Parche de TxSound Studio aplicado (ver herramientas/cmake/ParcheTracktionStudio.cmake)\n")
endfunction()

# txsNotRendered: los inserts del Master marcados «Solo escucha» no entran en ningun render (0.75).
function(txs_parche_tracktion_solo_escucha TE_DIR)
    set(marca "${TE_DIR}/txs_parche_solo_escucha_1.txt")
    if(EXISTS "${marca}")
        return()
    endif()

    _txs_cambiar("${TE_DIR}/plugins/tracktion_PluginList.h" "/** TxSound: medidor de la mezcla limpia"
                 "/** TxSound: plugins que suenan al reproducir pero no entran en los renders. */\nclass Plugin;\ninline std::function<bool (Plugin&)> txsNotRendered;\n\n/** TxSound: medidor de la mezcla limpia")
    set(a "    if (! plugin.isEnabled() && ! params.includeBypassedPlugins)\n        return node;\n\n    int maxNumChannels = -1;\n")
    _txs_cambiar("${TE_DIR}/playback/graph/tracktion_EditNodeBuilder.cpp" "${a}" "    if (params.forRendering && txsNotRendered && txsNotRendered (plugin))\n        return node;\n\n${a}")
    file(WRITE "${marca}" "Parche de TxSound Studio aplicado (ver herramientas/cmake/ParcheTracktionStudio.cmake)\n")
endfunction()

function(txs_parche_tracktion_studio TRACKTION_MODULES_DIR)
    set(te "${TRACKTION_MODULES_DIR}/tracktion_engine")
    txs_parche_tracktion_escucha("${te}")
    txs_parche_tracktion_control_room("${te}")
    txs_parche_tracktion_medidores("${te}")
    txs_parche_tracktion_niveles("${te}")
    txs_parche_tracktion_tomas("${te}")
    txs_parche_tracktion_tomas_seguras("${te}")
    txs_parche_tracktion_sin_salida("${te}")
    txs_parche_tracktion_orden("${te}")
    txs_parche_tracktion_muestra("${te}")
    txs_parche_tracktion_archivos("${te}")
    txs_parche_tracktion_temporal("${te}")
    txs_parche_tracktion_conocidos("${te}")
    txs_parche_tracktion_retrospectiva("${te}")
    txs_parche_tracktion_antes("${te}")
    txs_parche_tracktion_puertos("${te}")
    txs_parche_tracktion_buscador("${te}")
    txs_parche_tracktion_automatizacion("${te}")
    txs_parche_tracktion_cerrojo("${te}")
    txs_parche_tracktion_desarmar("${te}")
    txs_parche_tracktion_entrada("${te}")
    txs_parche_tracktion_entrada_extra("${te}")
    txs_parche_tracktion_preroll("${te}")
    txs_parche_tracktion_tarjeta("${te}")
    txs_parche_tracktion_guardar("${te}")
    txs_parche_tracktion_disco("${te}")
    txs_parche_tracktion_cruces("${te}")
    txs_parche_tracktion_bloque("${te}")
    txs_parche_tracktion_cabecera("${te}")
    txs_parche_tracktion_destino("${te}")
    txs_parche_tracktion_mezcla_limpia("${te}")
    txs_parche_tracktion_solo_escucha("${te}")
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

# JUCE: la DLL de un VST3 no se descarga al quitar el plugin, sino al salir. Algunos (los de Native Instruments) esperan
# al descargarse a un hilo suyo que no acaba, y Studio se quedaba colgado al cambiar de instrumento o cerrar la sesion.
function(txs_parche_juce_vst3 JUCE_DIR)
    set(marca "${JUCE_DIR}/txs_parche_vst3_1.txt")
    if(EXISTS "${marca}")
        return()
    endif()

    set(f "${JUCE_DIR}/modules/juce_audio_processors/format_types/juce_VST3PluginFormat.cpp")
    _txs_cambiar("${f}" "    File getFile() const\n    {\n        return handle.getFile();\n    }\n\n    static Ptr getHandle"
                 "    File getFile() const\n    {\n        return handle.getFile();\n    }\n\n    /** TxSound: cargada hasta salir. */\n    void txsKeep()\n    {\n        if (! std::exchange (txsKept, true))\n            incReferenceCount();\n    }\n\n    bool txsKept = false;\n\n    static Ptr getHandle")
    _txs_cambiar("${f}" "    Steinberg::int32 getClassIndex() const\n"
                 "    void txsKeep() const        { if (handle != nullptr) handle->txsKeep(); }\n\n    Steinberg::int32 getClassIndex() const\n")
    _txs_cambiar("${f}" "    auto holder = std::make_unique<VST3ComponentHolder> (module);\n\n    if (! holder->initialise())\n        return nullptr;\n\n    auto instance"
                 "    module.txsKeep();\n    auto holder = std::make_unique<VST3ComponentHolder> (module);\n\n    if (! holder->initialise())\n        return nullptr;\n\n    auto instance")
    file(WRITE "${marca}" "Parche de TxSound Studio aplicado (ver herramientas/cmake/ParcheTracktionStudio.cmake)\n")
endfunction()

# Un archivo que falta o no se puede leer (0.73.1): al exportar, su clip no estaba «listo» nunca y el render esperaba para siempre.
#   - txsHopeless: Studio dice, antes de cada pase, que archivos no van a llegar. Su clip queda en silencio (y el exportador ya ha avisado).
function(txs_parche_tracktion_archivos TE_DIR)
    set(marca "${TE_DIR}/txs_parche_archivos_1.txt")
    if(EXISTS "${marca}")
        return()
    endif()

    _txs_cambiar("${TE_DIR}/audio_files/tracktion_AudioFileManager.h" "class AudioFileManager   : private juce::AsyncUpdater\n"
                 "inline std::function<bool (const AudioFile&)> txsHopeless;      // TxSound: no va a estar nunca; desde cualquier hilo\n\nclass AudioFileManager   : private juce::AsyncUpdater\n")
    set(f "${TE_DIR}/playback/graph/tracktion_WaveNode.cpp")
    _txs_cambiar("${f}" "        return true;\n\n    if (reader == nullptr)\n    {\n        reader = audioFile.engine"
                 "        return true;\n\n    if (txsHopeless && txsHopeless (audioFile))\n    {\n        reader = nullptr;\n        audioFileSampleRate = 0.0;\n        return true;\n    }\n\n    if (reader == nullptr)\n    {\n        reader = audioFile.engine")
    _txs_cambiar("${f}" "        return true;\n\n    return buildAudioReaderGraph();\n}"
                 "        return true;\n\n    if (txsHopeless && txsHopeless (audioFile))\n    {\n        editReader.reset();\n        return true;\n    }\n\n    return buildAudioReaderGraph();\n}")
    file(WRITE "${marca}" "Parche de TxSound Studio aplicado (ver herramientas/cmake/ParcheTracktionStudio.cmake)\n")
endfunction()

# Los archivos de audio que Tracktion ya conoce (0.73.1). Lo encontro la prueba de horas.
#   - Uno que faltaba al mirarlo se daba por malo para siempre: si volvia, o si otro ocupaba su ruta, su clip sonaba a nada hasta
#     exportar o reiniciar. Ahora se vuelve a mirar, como mucho una vez por segundo.
#   - Dos avisos de «mira este archivo» a la vez podian dejar uno de mas, que leia de una lista vacia y cerraba Studio.
function(txs_parche_tracktion_conocidos TE_DIR)
    set(marca "${TE_DIR}/txs_parche_conocidos_1.txt")
    if(EXISTS "${marca}")
        return()
    endif()

    set(f "${TE_DIR}/audio_files/tracktion_AudioFile.cpp")
    _txs_cambiar("${f}" "    AudioFile file;
    AudioFileInfo info;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (KnownFile)"
                 "    AudioFile file;
    AudioFileInfo info;
    juce::uint32 txsLooked = juce::Time::getMillisecondCounter();

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (KnownFile)")
    _txs_cambiar("${f}" "    const juce::ScopedLock sl (knownFilesLock);
    return findOrCreateKnown (file).info;"
                 "    bool back = false;
    AudioFileInfo result (engine);

    {
        const juce::ScopedLock sl (knownFilesLock);
        auto& known = findOrCreateKnown (file);

        if (! known.info.wasParsedOk && juce::Time::getMillisecondCounter() - known.txsLooked > 1000)
        {
            known.txsLooked = juce::Time::getMillisecondCounter();

            if (known.file.getFile().existsAsFile())
            {
                known.info = AudioFileInfo::parse (known.file);
                back = known.info.wasParsedOk;
            }
        }

        result = known.info;
    }

    if (back)
        cache.validateFile (file);

    return result;")
    _txs_cambiar("${f}" "        const juce::ScopedLock sl (knownFilesLock);
        fileToCheck = filesToCheck.getUnchecked"
                 "        const juce::ScopedLock sl (knownFilesLock);

        if (filesToCheck.isEmpty())
            return;

        fileToCheck = filesToCheck.getUnchecked")
    file(WRITE "${marca}" "Parche de TxSound Studio aplicado (ver herramientas/cmake/ParcheTracktionStudio.cmake)\n")
endfunction()

# El temporal de guardar (0.73.1). Llevaba el nombre de la sesion, y al escribirlo se repetia: con un nombre muy largo la ruta
# pasaba de lo que admite Windows y la sesion no se podia guardar. Ahora es corto y distinto para cada sesion.
function(txs_parche_tracktion_temporal TE_DIR)
    set(marca "${TE_DIR}/txs_parche_temporal_1.txt")
    if(EXISTS "${marca}")
        return()
    endif()

    _txs_cambiar("${TE_DIR}/model/edit/tracktion_EditFileOperations.cpp" "f.getSiblingFile (\".tmp_\" + f.getFileNameWithoutExtension())"
                 "f.getSiblingFile (\"~\" + juce::String::toHexString (f.getFileNameWithoutExtension().hashCode64()) + \".tmp\")")
    file(WRITE "${marca}" "Parche de TxSound Studio aplicado (ver herramientas/cmake/ParcheTracktionStudio.cmake)\n")
endfunction()
