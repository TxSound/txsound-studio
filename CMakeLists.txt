cmake_minimum_required(VERSION 3.22)

# Runtime de Visual C++ estatico: la app no depende del "Visual C++ Redistributable"
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
cmake_policy(SET CMP0091 NEW)

project(TxSoundStudio VERSION 0.1.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

if(MSVC)
    add_compile_options(/utf-8 /bigobj)
endif()

# ---------------------------------------------------------------------------
# Edicion: Edu (gratuita, GPLv3) o Pro (de pago, licencia comercial de Tracktion)
# ---------------------------------------------------------------------------
set(TXSTUDIO_EDITION "Edu" CACHE STRING "Edu o Pro")
set_property(CACHE TXSTUDIO_EDITION PROPERTY STRINGS Edu Pro)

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

# Piezas comunes TxSound (submodulo txsound-common): aspecto, LUFS, licencias
add_subdirectory(common)

# ---------------------------------------------------------------------------
# Aplicacion
# ---------------------------------------------------------------------------
if(TXSTUDIO_EDITION STREQUAL "Pro")
    set(TXSTUDIO_PRODUCT_NAME "TxSound Studio")
else()
    set(TXSTUDIO_PRODUCT_NAME "TxSound Studio Edu")
endif()

juce_add_gui_app(TxStudio
    PRODUCT_NAME "${TXSTUDIO_PRODUCT_NAME}"
    COMPANY_NAME "TxSound"
    BUNDLE_ID com.txsound.studio
    ICON_BIG Resources/images/txsound-logo-blanco.png
    MICROPHONE_PERMISSION_ENABLED TRUE
    MICROPHONE_PERMISSION_TEXT "Grabacion de audio"
    NEEDS_CURL FALSE
    NEEDS_WEB_BROWSER FALSE)

juce_add_binary_data(TxStudioData
    SOURCES
        Resources/help/es.json
        Resources/images/txsound-logo-blanco.png)

target_sources(TxStudio PRIVATE
    Source/Main.cpp
    Source/engine/StudioEngine.cpp
    Source/engine/MeterTapPlugin.cpp
    Source/engine/TrackHelpers.cpp
    Source/engine/Templates.cpp
    Source/engine/LoudnessExport.cpp
    Source/ui/MainComponent.cpp
    Source/ui/TransportBar.cpp
    Source/ui/EditView.cpp
    Source/ui/MixerView.cpp
    Source/ui/LevelMeter.cpp
    Source/ui/PluginWindow.cpp
    Source/ui/Dialogs.cpp
    Source/ui/HelpBar.cpp
    Source/edu/HelpCatalog.cpp
    Source/edu/Shortcuts.cpp)

target_include_directories(TxStudio PRIVATE Source)

target_compile_definitions(TxStudio PRIVATE
    TXSTUDIO_VERSION="${PROJECT_VERSION}"
    TXSTUDIO_PRODUCT_NAME="${TXSTUDIO_PRODUCT_NAME}"
    TXSTUDIO_EDU=$<IF:$<STREQUAL:${TXSTUDIO_EDITION},Pro>,0,1>
    JUCE_APPLICATION_NAME_STRING="${TXSTUDIO_PRODUCT_NAME}"
    JUCE_APPLICATION_VERSION_STRING="${PROJECT_VERSION}"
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
    TRACKTION_ENABLE_TIMESTRETCH_SOUNDTOUCH=1)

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

if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
    target_link_libraries(TxStudio PRIVATE "-latomic")
endif()

if(APPLE)
    target_compile_options(TxStudio PRIVATE "-fno-aligned-allocation")
endif()

