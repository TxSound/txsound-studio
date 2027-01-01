cmake_minimum_required(VERSION 3.22)

# Runtime de Visual C++ estatico: la app no depende del "Visual C++ Redistributable"
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
cmake_policy(SET CMP0091 NEW)

project(TxSoundStudio VERSION 0.76.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

if(MSVC)
    add_compile_options(/utf-8 /bigobj)
endif()

# ---------------------------------------------------------------------------
# TxSound Studio es gratuito siempre (GPLv3): una sola edicion.

# ---------------------------------------------------------------------------
# Dependencias fijadas (ver docs/ESTADO.md antes de cambiarlas)
#   JUCE 8.0.6+ (el commit que fija Tracktion Engine v3.2.0)
#   Tracktion Engine v3.2.0
# Carpetas locales con -DJUCE_DIR=... -DTRACKTION_DIR=... o descarga automatica (CI)
# ---------------------------------------------------------------------------
set(TXSTUDIO_JUCE_COMMIT      19edd538429c93d277bf95b55aaa7e3eb545f951)
set(TXSTUDIO_TRACKTION_TAG    v3.2.0)

include(FetchContent)

if(DEFINED JUCE_DIR AND EXISTS "${JUCE_DIR}/CMakeLists.txt")
    add_subdirectory(${JUCE_DIR} juce)
else()
    FetchContent_Declare(JUCE
        GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
        GIT_TAG ${TXSTUDIO_JUCE_COMMIT})
    FetchContent_MakeAvailable(JUCE)
endif()

if(DEFINED TRACKTION_DIR AND EXISTS "${TRACKTION_DIR}/modules/CMakeLists.txt")
    add_subdirectory(${TRACKTION_DIR}/modules tracktion)
else()
    # Solo la carpeta "modules": sin ejemplos ni el submodulo JUCE propio de Tracktion
    FetchContent_Declare(tracktion_engine
        GIT_REPOSITORY https://github.com/Tracktion/tracktion_engine.git
        GIT_TAG ${TXSTUDIO_TRACKTION_TAG}
        GIT_SHALLOW TRUE
        GIT_SUBMODULES ""
        SOURCE_SUBDIR modules)
    FetchContent_MakeAvailable(tracktion_engine)
    # Enganche para el registro MIDI de las controladoras (solo en la copia descargada)
    include(herramientas/cmake/ParcheTracktionMidi.cmake)
    txs_parche_tracktion_midi("${tracktion_engine_SOURCE_DIR}/modules")
    # Emulador de controladora (pruebas) y solo encadenado por el enrutamiento
    include(herramientas/cmake/ParcheTracktionStudio.cmake)
    txs_parche_tracktion_studio("${tracktion_engine_SOURCE_DIR}/modules")
    if(juce_SOURCE_DIR)
        txs_parche_juce_vst3("${juce_SOURCE_DIR}")
    endif()
endif()

# LibAAF (GPLv2 o posterior): leer AAF. Ver third_party/libaaf/CAMBIOS-TXSOUND.txt
file(GLOB _aaf_fuentes CONFIGURE_DEPENDS
    third_party/libaaf/src/AAFCore/*.c third_party/libaaf/src/AAFIface/*.c
    third_party/libaaf/src/LibCFB/*.c third_party/libaaf/src/common/*.c)
add_library(txs_libaaf STATIC ${_aaf_fuentes})
target_include_directories(txs_libaaf PUBLIC third_party/libaaf/include)
# NDEBUG siempre: un AAF raro no debe cerrar el programa por un assert
target_compile_definitions(txs_libaaf PRIVATE NDEBUG _CRT_SECURE_NO_WARNINGS _CRT_NONSTDC_NO_WARNINGS)
if(MSVC)
    target_compile_options(txs_libaaf PRIVATE /W0 /utf-8)
else()
    target_compile_options(txs_libaaf PRIVATE -w)
endif()

# SDK de ASIO (Steinberg, GPLv3 o licencia propietaria gratuita). Solo Windows.
# Se pasa con -DASIO_SDK_DIR=... (el CI lo descarga). Sin el, la app usa WASAPI.
set(TXSTUDIO_ASIO 0)
if(WIN32 AND DEFINED ASIO_SDK_DIR AND EXISTS "${ASIO_SDK_DIR}/common/iasiodrv.h")
    set(TXSTUDIO_ASIO 1)
    message(STATUS "TxSound Studio: ASIO activado (${ASIO_SDK_DIR})")
else()
    message(STATUS "TxSound Studio: sin ASIO (WASAPI/DirectSound en Windows)")
endif()

include(herramientas/cmake/FFmpeg.cmake)

# Piezas comunes TxSound (submodulo txsound-common): aspecto, LUFS, licencias
add_subdirectory(common)

# ---------------------------------------------------------------------------
# Aplicacion
# ---------------------------------------------------------------------------
set(TXSTUDIO_PRODUCT_NAME "TxSound Studio")

# JUCE no rehace el recurso de Windows (version, nombre y empresa del .exe) al cambiar la version: solo mira el icono.
# Con esto depende tambien de Info.txt, donde JUCE escribe esos datos al configurar.
function(txs_recurso_al_dia target)
    if(CMAKE_SYSTEM_NAME STREQUAL "Windows")
        get_target_property(_dir ${target} JUCE_GENERATED_SOURCES_DIRECTORY)
        get_target_property(_info ${target} JUCE_INFO_FILE)
        add_custom_command(OUTPUT "${_dir}/${target}_resources.rc" APPEND DEPENDS "${_info}")
    endif()
endfunction()

juce_add_gui_app(TxStudio
    PRODUCT_NAME "${TXSTUDIO_PRODUCT_NAME}"
    COMPANY_NAME "TxSound"
    BUNDLE_ID com.txsound.studio
    ICON_BIG common/Resources/logo/icono-512.png
    MICROPHONE_PERMISSION_ENABLED TRUE
    MICROPHONE_PERMISSION_TEXT "Grabacion de audio"
    NEEDS_CURL FALSE
    NEEDS_WEB_BROWSER FALSE)
txs_recurso_al_dia(TxStudio)

juce_add_binary_data(TxStudioData
    SOURCES
        Resources/help/es.json
        Resources/help/rutas.json)

# Edicion y grabacion (S2c): sin interfaz, tambien en las pruebas del motor
set(TXSTUDIO_S2C_SOURCES
    Source/engine/Autosave.cpp
    Source/engine/SessionFormat.cpp
    Source/engine/SoundCard.cpp
    Source/engine/ScriptPlan.cpp
    Source/engine/Identify.cpp
    Source/engine/Texts.cpp
    Source/engine/ScriptText.cpp
    Source/engine/Transcriber.cpp
    Source/engine/PieceCopy.cpp
    Source/engine/VersionName.cpp
    Source/engine/Versions.cpp
    Source/engine/SessionName.cpp
    Source/engine/VoiceSplit.cpp
    Source/engine/Delivery.cpp
    Source/engine/TrackTools.cpp
    Source/engine/TrackGroups.cpp
    Source/engine/TrackMatch.cpp
    Source/engine/SyncFinder.cpp
    Source/engine/SameTake.cpp
    Source/engine/ClipSync.cpp
    Source/engine/MusicFit.cpp
    Source/engine/MusicPlace.cpp
    Source/engine/MeterDetector.cpp
    Source/engine/VoiceLevel.cpp
    Source/engine/ClickRepair.cpp
    Source/engine/ClipRepair.cpp
    Source/engine/Video.cpp
    Source/engine/VideoFile.cpp
    Source/engine/AafImport.cpp
    Source/engine/AafSort.cpp
    Source/engine/AudioKind.cpp
    Source/engine/WorkProfile.cpp
    Source/engine/UserTemplates.cpp
    Source/engine/PluginShelf.cpp
    Source/engine/OfflineChain.cpp
    Source/engine/OfflineFavourites.cpp
    Source/engine/PluginScan.cpp
    Source/engine/Intake.cpp Source/engine/ZipIn.cpp
    Source/engine/ConnectLink.cpp
    Source/engine/Talkback.cpp
    Source/engine/ClockLink.cpp
    Source/engine/AggregateDevice.cpp
    Source/engine/OutputCheck.cpp
    Source/engine/Exporter.cpp
    Source/engine/Mp3.cpp
    Source/engine/Automation.cpp
    Source/engine/SurfaceAutomation.cpp
    Source/engine/Sidechain.cpp
    Source/engine/ClipLevel.cpp
    Source/engine/NewTracks.cpp
    Source/engine/TrackGain.cpp
    Source/engine/Listen.cpp
    Source/engine/PairUp.cpp
    Source/engine/Stems.cpp
    Source/engine/TrackFamily.cpp
    Source/engine/Fetch.cpp
    Source/engine/Reference.cpp
    Source/engine/Solo.cpp
    Source/engine/Grid.cpp
    Source/engine/ClipOps.cpp
    Source/engine/Clipboard.cpp
    Source/engine/ClipFormat.cpp
    Source/engine/Folders.cpp
    Source/engine/ClipGain.cpp
    Source/engine/SpeechSegments.cpp
    Source/engine/SilenceCut.cpp
    Source/engine/PanLaw.cpp
    Source/engine/Repeats.cpp
    Source/engine/BasicDsp.cpp
    Source/engine/Basics.cpp
    Source/engine/PreRecord.cpp
    Source/engine/Recorder.cpp
    Source/engine/MidiIn.cpp
    Source/engine/InputMonitor.cpp
    Source/engine/ConnectStation.cpp
    Source/engine/UserPresets.cpp
    Source/engine/Takes.cpp)

set(TXSTUDIO_APP_SOURCES
    Source/engine/Guide.cpp
    Source/engine/StudioEngine.cpp
    Source/engine/MeterTapPlugin.cpp
    Source/engine/TrackHelpers.cpp
    Source/engine/Templates.cpp
    Source/engine/Timecode.cpp
    Source/engine/SessionTimecode.cpp
    Source/engine/Markers.cpp
    Source/engine/Routing.cpp
    Source/engine/Monitor.cpp
    Source/engine/Normalize.cpp
    Source/engine/HuiSurface.cpp
    Source/engine/StudioMackie.cpp
    Source/engine/FaderCalibrator.cpp
    Source/engine/Controllers.cpp
    ${TXSTUDIO_S2C_SOURCES}
    Source/ui/MainComponent.cpp
    Source/ui/EditToolbar.cpp
    Source/ui/AutoLanes.cpp
    Source/ui/InfoBar.cpp
    Source/ui/SyncKey.cpp
    Source/ui/WindowOwner.cpp Source/ui/WindowPlace.cpp Source/ui/WindowMemory.cpp Source/ui/MainKey.cpp
    Source/ui/PluginHosting.cpp
    Source/edu/KeyboardLayout.cpp
    Source/engine/PluginTypes.cpp
    Source/ui/TransportBar.cpp
    Source/ui/EditView.cpp
    Source/ui/Menus.cpp
    Source/ui/MixerView.cpp
    Source/ui/FloatingWindow.cpp
    Source/ui/VideoWindow.cpp
    Source/ui/VideoLane.cpp
    Source/ui/TrackList.cpp
    Source/ui/VideoImport.cpp
    Source/ui/SaveAs.cpp
    Source/ui/InstrumentPanel.cpp
    Source/ui/AafImportPanel.cpp
    Source/ui/IntakePanel.cpp
    Source/ui/PluginManagerPanel.cpp
    Source/ui/OfflinePanel.cpp
    Source/ui/TemplateUi.cpp
    Source/ui/TalkbackPanel.cpp
    Source/ui/ConnectPanel.cpp
    Source/ui/TrackColours.cpp
    Source/ui/LevelMeter.cpp
    Source/ui/MeterStyle.cpp
    Source/ui/PluginWindow.cpp
    Source/ui/PlayKey.cpp
    Source/ui/FormatCheck.cpp
    Source/ui/TrackActions.cpp
    Source/ui/GroupsUi.cpp
    Source/ui/TrackMatchPanel.cpp
    Source/ui/ScriptPlanPanel.cpp
    Source/ui/IdentifyPanel.cpp
    Source/ui/FetchPanel.cpp
    Source/ui/MusicPanel.cpp
    Source/ui/PluginPicker.cpp
    Source/ui/PluginCatalog.cpp
    Source/ui/PluginShots.cpp
    Source/ui/PluginBrowser.cpp
    Source/ui/MediaBrowser.cpp
    Source/ui/TextLane.cpp
    Source/ui/TextPanel.cpp
    Source/engine/EngineTexts.cpp
    Source/engine/MediaIndex.cpp
    Source/engine/MediaPreview.cpp
    Source/ui/BasicEditor.cpp
    Source/ui/Spectrum.cpp
    Source/ui/ChannelEditor.cpp
    Source/ui/GuidePanel.cpp
    Source/ui/Dialogs.cpp
    Source/ui/AggregatePanel.cpp
    Source/ui/OutputCheckPanel.cpp
    Source/ui/VoiceLevelPanel.cpp
    Source/ui/SilencePanel.cpp
    Source/ui/VersionsPanel.cpp
    Source/ui/VoiceSplitPanel.cpp
    Source/ui/DeliveryPanel.cpp
    Source/ui/SyncPanel.cpp
    Source/ui/ClipRepairPanel.cpp
    Source/ui/ExportDialog.cpp
    Source/ui/MarkerWindow.cpp
    Source/ui/ShortcutEditor.cpp
    Source/ui/HelpBar.cpp
    Source/ui/UiScale.cpp
    Source/edu/HelpCatalog.cpp
    Source/edu/Shortcuts.cpp)

target_sources(TxStudio PRIVATE Source/Main.cpp ${TXSTUDIO_APP_SOURCES})

# La version, solo en los archivos que la muestran: asi cambiarla no obliga a compilar otra vez JUCE y Tracktion
set_source_files_properties(Source/Main.cpp Source/ui/Dialogs.cpp PROPERTIES
    COMPILE_DEFINITIONS "TXSTUDIO_VERSION=\"${PROJECT_VERSION}\"")

target_include_directories(TxStudio PRIVATE Source)

target_compile_definitions(TxStudio PRIVATE
    TXSTUDIO_PRODUCT_NAME="${TXSTUDIO_PRODUCT_NAME}"
    JUCE_APPLICATION_NAME_STRING="${TXSTUDIO_PRODUCT_NAME}"
    JUCE_PLUGINHOST_VST3=1
    JUCE_PLUGINHOST_AU=0
    JUCE_PLUGINHOST_LADSPA=0
    JUCE_ASIO=${TXSTUDIO_ASIO}
    JUCE_WASAPI=1
    JUCE_DIRECTSOUND=1
    JUCE_JACK=$<IF:$<PLATFORM_ID:Linux>,1,0>
    JUCE_MODAL_LOOPS_PERMITTED=1
    JUCE_STRICT_REFCOUNTEDPOINTER=1
    JUCE_USE_CURL=0
    JUCE_WEB_BROWSER=0
    JUCE_DISPLAY_SPLASH_SCREEN=0
    JUCE_REPORT_APP_USAGE=0
    TRACKTION_ENABLE_TIMESTRETCH_SOUNDTOUCH=1
    TRACKTION_ENABLE_CONTROL_SURFACES=1
    TXS_TRACKTION_MIDI_LOG=$<IF:$<BOOL:${TXS_TRACKTION_MIDI_LOG}>,1,0>)

if(TXSTUDIO_ASIO)
    target_include_directories(TxStudio PRIVATE "${ASIO_SDK_DIR}/common")
endif()

target_link_libraries(TxStudio PRIVATE
    TxStudioData
    txsound_common
    tracktion::tracktion_core
    tracktion::tracktion_engine
    tracktion::tracktion_graph
    juce::juce_audio_devices
    juce::juce_audio_processors
    juce::juce_audio_utils
    juce::juce_cryptography
    juce::juce_dsp
    juce::juce_recommended_config_flags
    juce::juce_recommended_lto_flags)

txs_ffmpeg(TxStudio)
target_link_libraries(TxStudio PRIVATE txs_libaaf)

if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
    target_link_libraries(TxStudio PRIVATE "-latomic")
endif()

if(APPLE)
    target_compile_options(TxStudio PRIVATE "-fno-aligned-allocation")
endif()


# ---------------------------------------------------------------------------
# Pruebas sin JUCE (timecode). Se compilan con la app; se ejecutan con ctest o directamente.
# ---------------------------------------------------------------------------
option(TXSTUDIO_TESTS "Compilar TxStudioTests" ON)
if(TXSTUDIO_TESTS)
    enable_testing()
    add_executable(TxStudioTests Tests/TimecodeTests.cpp Source/engine/Timecode.cpp)
    target_include_directories(TxStudioTests PRIVATE Source)
    add_test(NAME TxStudioTests COMMAND TxStudioTests)
endif()

# Pruebas de integracion con el motor real (Tracktion): timecode de la sesion, colocar en TC, BWF,
# guardar y abrir. Usan la misma configuracion de JUCE que la app, sin ASIO ni interfaz.
option(TXSTUDIO_ENGINE_TESTS "Compilar TxStudioEngineTests" ON)
if(TXSTUDIO_TESTS AND TXSTUDIO_ENGINE_TESTS)
    juce_add_console_app(TxStudioEngineTests PRODUCT_NAME "TxStudioEngineTests")
    txs_recurso_al_dia(TxStudioEngineTests)
    target_sources(TxStudioEngineTests PRIVATE
        Tests/EngineTests.cpp Tests/TrabajosTests.cpp Tests/EdicionTests.cpp Tests/AutomatizacionTests.cpp Tests/MezclaTests.cpp Tests/ExportarTests.cpp Tests/ColaTests.cpp Tests/MusicaTests.cpp Tests/AutoguardadoTests.cpp Tests/TomasSegurasTests.cpp Tests/PlantillasTests.cpp Tests/FormatoTests.cpp Tests/GuionTests.cpp Tests/RanurasTests.cpp Tests/EdicionMasTests.cpp Tests/SincronizarTests.cpp Tests/SesionNuevaTests.cpp Tests/VideoTests.cpp Tests/TarjetasTests.cpp Tests/VozTests.cpp Tests/ReparaTests.cpp Tests/AafTests.cpp Tests/TalkTests.cpp Tests/BasicosTests.cpp ${TXSTUDIO_S2C_SOURCES} Source/engine/SessionTimecode.cpp Source/engine/Timecode.cpp Source/engine/Markers.cpp Tests/SincroTests.cpp Tests/AzarTests.cpp
        Source/engine/Templates.cpp Source/engine/Routing.cpp Source/engine/TrackHelpers.cpp Source/engine/MeterTapPlugin.cpp Source/engine/Monitor.cpp
        Source/engine/Normalize.cpp Source/engine/HuiSurface.cpp Source/engine/StudioMackie.cpp Source/engine/FaderCalibrator.cpp Source/engine/Controllers.cpp
        common/Source/dsp/Loudness.cpp)
    target_include_directories(TxStudioEngineTests PRIVATE Source common/Source)
    get_target_property(_txdefs TxStudio COMPILE_DEFINITIONS)
    list(FILTER _txdefs EXCLUDE REGEX "^JUCE_ASIO=")
    target_compile_definitions(TxStudioEngineTests PRIVATE ${_txdefs} JUCE_ASIO=0)
    target_link_libraries(TxStudioEngineTests PRIVATE
        tracktion::tracktion_core tracktion::tracktion_engine tracktion::tracktion_graph
        juce::juce_audio_devices juce::juce_audio_processors juce::juce_audio_utils juce::juce_dsp
        juce::juce_recommended_config_flags)
    target_compile_definitions(TxStudioEngineTests PRIVATE TXS_TEST_DATA="${CMAKE_CURRENT_SOURCE_DIR}/Tests/datos")
    txs_ffmpeg(TxStudioEngineTests)
    target_link_libraries(TxStudioEngineTests PRIVATE txs_libaaf)
    add_test(NAME TxStudioEngineTests COMMAND TxStudioEngineTests base)
    add_test(NAME TxStudioEditTests COMMAND TxStudioEngineTests edicion)
    add_test(NAME TxStudioSortTests COMMAND TxStudioEngineTests reparto)
    add_test(NAME TxStudioScriptTests COMMAND TxStudioEngineTests guion)
    add_test(NAME TxStudioSlotTests COMMAND TxStudioEngineTests ranuras)
    add_test(NAME TxStudioSilenceTests COMMAND TxStudioEngineTests silencio)
    add_test(NAME TxStudioSyncTests COMMAND TxStudioEngineTests sincronizar cortas)
    add_test(NAME TxStudioSyncMusicTests COMMAND TxStudioEngineTests sincronizar musica)
    add_test(NAME TxStudioSyncDriftTests COMMAND TxStudioEngineTests sincronizar hora)
    add_test(NAME TxStudioSyncClipTests COMMAND TxStudioEngineTests sincronizar sesion)
    add_test(NAME TxStudioSyncJumpTests COMMAND TxStudioEngineTests sincronizar saltos)
    add_test(NAME TxStudioNewSessionTests COMMAND TxStudioEngineTests sesionnueva)
    add_test(NAME TxStudioRecordTests COMMAND TxStudioEngineTests grabacion)
    add_test(NAME TxStudioAutomationTests COMMAND TxStudioEngineTests automatizacion)
    add_test(NAME TxStudioMixTests COMMAND TxStudioEngineTests mezcla)
    add_test(NAME TxStudioExportTests COMMAND TxStudioEngineTests exportar)
    add_test(NAME TxStudioTailTests COMMAND TxStudioEngineTests cola)
    add_test(NAME TxStudioMusicTests COMMAND TxStudioEngineTests musica)
    add_test(NAME TxStudioVoiceTests COMMAND TxStudioEngineTests voz)
    add_test(NAME TxStudioRepairTests COMMAND TxStudioEngineTests repara)
    add_test(NAME TxStudioAutosaveTests COMMAND TxStudioEngineTests autoguardado)
    add_test(NAME TxStudioPunchTests COMMAND TxStudioEngineTests sincro)
    add_test(NAME TxStudioRandomTests COMMAND TxStudioEngineTests azar)
    add_test(NAME TxStudioExactTests COMMAND TxStudioEngineTests exacto)
    add_test(NAME TxStudioSafeTakesTests COMMAND TxStudioEngineTests tomas)
    add_test(NAME TxStudioTemplateTests COMMAND TxStudioEngineTests plantillas)
    add_test(NAME TxStudioFormatTests COMMAND TxStudioEngineTests formato)
    add_test(NAME TxStudioVideoTests COMMAND TxStudioEngineTests video)
    add_test(NAME TxStudioAafTests COMMAND TxStudioEngineTests aaf)
    add_test(NAME TxStudioTalkTests COMMAND TxStudioEngineTests talkback)
    add_test(NAME TxStudioBasicsTests COMMAND TxStudioEngineTests basicos)
    add_test(NAME TxStudioCardTests COMMAND TxStudioEngineTests tarjetas)

    # Interfaz completa con raton simulado dentro del programa (ventana fuera de la pantalla)
    juce_add_console_app(TxStudioUiTests PRODUCT_NAME "TxStudioUiTests")
    txs_recurso_al_dia(TxStudioUiTests)
    target_sources(TxStudioUiTests PRIVATE Tests/UiTests.cpp Tests/GuiaTests.cpp Tests/InstrumentosTests.cpp Tests/RatonReal.cpp Tests/PistasTests.cpp Tests/ConexionTests.cpp Tests/MaterialTests.cpp Tests/PluginsTests.cpp Tests/OfflineTests.cpp Tests/MediosTests.cpp Tests/TextosTests.cpp Tests/CambioTests.cpp Tests/RevisionTests.cpp Tests/GrandeTests.cpp Tests/NotasTests.cpp Tests/Fallos11Tests.cpp Tests/Manejo75Tests.cpp Tests/MenusTests.cpp Tests/SincronizaTests.cpp Tests/MusicaUiTests.cpp Tests/TeclasTests.cpp Tests/PiezasTests.cpp Tests/ZipTests.cpp Tests/RealTests.cpp Tests/VersionesTests.cpp Tests/EntregaTests.cpp Tests/RepasoTests.cpp Tests/PantallasTests.cpp Tests/MemoriaTests.cpp Tests/ManualTests.cpp Tests/NivelesTests.cpp Tests/ReferenciasTests.cpp Tests/EdicionTests.cpp ${TXSTUDIO_APP_SOURCES})
    target_include_directories(TxStudioUiTests PRIVATE Source common/Source)
    target_compile_definitions(TxStudioUiTests PRIVATE ${_txdefs} JUCE_ASIO=0)
    if(MSVC)    # simbolos: si se cierra de golpe, la pila dice donde
        target_compile_options(TxStudioUiTests PRIVATE /Zi)
        target_link_options(TxStudioUiTests PRIVATE /DEBUG /OPT:REF /OPT:ICF)
    endif()
    target_link_libraries(TxStudioUiTests PRIVATE
        TxStudioData txsound_common
        tracktion::tracktion_core tracktion::tracktion_engine tracktion::tracktion_graph
        juce::juce_audio_devices juce::juce_audio_processors juce::juce_audio_utils juce::juce_cryptography juce::juce_dsp
        juce::juce_recommended_config_flags)
    target_compile_definitions(TxStudioUiTests PRIVATE TXS_TEST_DATA="${CMAKE_CURRENT_SOURCE_DIR}/Tests/datos")
    txs_ffmpeg(TxStudioUiTests)
    target_link_libraries(TxStudioUiTests PRIVATE txs_libaaf)
    add_test(NAME TxStudioUiTests COMMAND TxStudioUiTests)
    add_test(NAME TxStudioGuideTests COMMAND TxStudioUiTests guia)
    foreach(parte sesion edicion teclas escucha micros)     # 0.75
        add_test(NAME TxStudioUi_manejo75_${parte} COMMAND TxStudioUiTests manejo75 ${parte})
        set_tests_properties(TxStudioUi_manejo75_${parte} PROPERTIES RUN_SERIAL TRUE)
    endforeach()
    foreach(parte escucha plantillas ventanas entrega)      # 0.73.2
        add_test(NAME TxStudioUi_fallos11_${parte} COMMAND TxStudioUiTests fallos11 ${parte})
        set_tests_properties(TxStudioUi_fallos11_${parte} PROPERTIES RUN_SERIAL TRUE)
    endforeach()
    foreach(suite menus pistas conexion material plugins offline medios textos cambio revision combina grande notas sincroniza musica teclas piezas zip real versiones entrega repaso pantallas archivos salidas memoria manual niveles referencias vigilante)
        add_test(NAME TxStudioUi_${suite} COMMAND TxStudioUiTests ${suite})
        set_tests_properties(TxStudioUi_${suite} PROPERTIES RUN_SERIAL TRUE)
    endforeach()

    # Tope por bateria. El programa ya sale solo a los 5 minutos y dice donde estaba (Tests/Vigilante.h); esto, por si ni eso puede
    get_property(_txtests DIRECTORY PROPERTY TESTS)
    set_tests_properties(${_txtests} PROPERTIES TIMEOUT 330)
    set_tests_properties(TxStudioUiTests PROPERTIES RUN_SERIAL TRUE)
    set_tests_properties(TxStudioUi_repaso TxStudioUi_pantallas PROPERTIES TIMEOUT 930)
endif()
