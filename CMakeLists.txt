cmake_minimum_required(VERSION 3.22)

# The visible product name. Change it here before a public release if needed.
set(QEX_PRODUCT_NAME "Queen Elmyra Expanded" CACHE STRING "Name shown by hosts")
set(QEX_COMPANY_NAME "Independent" CACHE STRING "Manufacturer shown by hosts")

project(QueenElmyraExpanded VERSION 1.0.0 LANGUAGES C CXX)

# Windows: the runtime is built in, so no Visual C++ package has to be installed.
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

option(QEX_BUILD_PLUGIN "Build VST3 / AU / Standalone (needs JUCE)" ON)
option(QEX_BUILD_TESTS  "Build the DSP tests and tools" ON)
set(QEX_JUCE_DIR "" CACHE PATH "Existing JUCE 9 checkout. Empty: download JUCE 9.0.7")

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_CXX_VISIBILITY_PRESET hidden)
set(CMAKE_VISIBILITY_INLINES_HIDDEN ON)
if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE Release CACHE STRING "" FORCE)
endif()

# ---- DSP engine: plain C++20, no JUCE --------------------------------------
add_library(qex_dsp STATIC
    Source/Core/SynthEngine.cpp
    Source/Oscillators/WavetableEngine.cpp
    Source/Modulation/ModulationMatrix.cpp
    Source/Effects/EffectUnit.cpp
    Source/Effects/MasterEffects.cpp
    Source/Performance/Randomizer.cpp
    Source/Oscillators/WavetableEditing.cpp
    Source/Voices/Voice.cpp
    Source/Presets/StarterPatches.cpp
    Source/Presets/FactoryPresets.cpp)
target_include_directories(qex_dsp PUBLIC Source)
set_target_properties(qex_dsp PROPERTIES POSITION_INDEPENDENT_CODE ON)
if(MSVC)
    target_compile_options(qex_dsp PRIVATE /W4 $<$<CONFIG:Release>:/O2>)
else()
    target_compile_options(qex_dsp PRIVATE -Wall -Wextra -Wshadow $<$<CONFIG:Release>:-O3>)
endif()

if(QEX_BUILD_TESTS)
    enable_testing()
    add_executable(qex_tests Tests/DspTests.cpp)
    target_link_libraries(qex_tests PRIVATE qex_dsp)
    foreach(part 1 2 3 4)
        add_test(NAME dsp_${part} COMMAND qex_tests --part ${part} 4)
    endforeach()

    add_executable(qex_presets Tools/PresetCheck.cpp)
    find_package(Threads REQUIRED)
    target_link_libraries(qex_presets PRIVATE qex_dsp Threads::Threads)
    add_test(NAME presets COMMAND qex_presets)

    add_executable(qex_soak Tools/Soak.cpp)   # hours of random playing; ctest runs three minutes of it
    target_link_libraries(qex_soak PRIVATE qex_dsp Threads::Threads)
    add_test(NAME soak COMMAND qex_soak 3 7)

    add_executable(qex_render Tools/RenderDemo.cpp)
    target_link_libraries(qex_render PRIVATE qex_dsp)
    if(MSVC)   # several 0.7 MB engines live on the stack; the Windows default is 1 MB
        target_link_options(qex_tests PRIVATE /STACK:33554432)
        target_link_options(qex_soak PRIVATE /STACK:33554432)
        target_link_options(qex_presets PRIVATE /STACK:33554432)
        target_link_options(qex_render PRIVATE /STACK:33554432)
    endif()
endif()

# ---- Plugin ----------------------------------------------------------------
if(QEX_BUILD_PLUGIN)
    if(QEX_JUCE_DIR)
        add_subdirectory(${QEX_JUCE_DIR} ${CMAKE_BINARY_DIR}/JUCE EXCLUDE_FROM_ALL)
    else()
        include(FetchContent)
        FetchContent_Declare(JUCE GIT_REPOSITORY https://github.com/juce-framework/JUCE.git GIT_TAG 9.0.7 GIT_SHALLOW TRUE)
        FetchContent_MakeAvailable(JUCE)
    endif()

    set(QEX_FORMATS VST3 Standalone)
    if(APPLE)
        list(APPEND QEX_FORMATS AU)
    endif()

    juce_add_plugin(QueenElmyraExpanded
        PRODUCT_NAME "${QEX_PRODUCT_NAME}"
        COMPANY_NAME "${QEX_COMPANY_NAME}"
        BUNDLE_ID com.independent.queenelmyraexpanded
        PLUGIN_MANUFACTURER_CODE Qexi
        PLUGIN_CODE Qelx
        FORMATS ${QEX_FORMATS}
        IS_SYNTH TRUE
        ICON_BIG "${CMAKE_CURRENT_SOURCE_DIR}/Assets/icon.png"
        NEEDS_MIDI_INPUT TRUE
        NEEDS_MIDI_OUTPUT TRUE
        IS_MIDI_EFFECT FALSE
        VST3_CATEGORIES Instrument Synth
        AU_MAIN_TYPE kAudioUnitType_MusicDevice
        COPY_PLUGIN_AFTER_BUILD FALSE)

    target_sources(QueenElmyraExpanded PRIVATE
        Source/Plugin/PluginProcessor.cpp
        Source/Plugin/PluginEditor.cpp
        Source/GUI/ModPage.cpp
        Source/GUI/SeqPage.cpp
        Source/GUI/FxPage.cpp
        Source/GUI/VoicePage.cpp
        Source/GUI/PerformPage.cpp
        Source/GUI/WavePage.cpp
        Source/GUI/PresetPage.cpp
        Source/Presets/PresetManager.cpp)

    set(QEX_JUCE_DEFS JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_VST3_CAN_REPLACE_VST2=0 JUCE_DISPLAY_SPLASH_SCREEN=0)
    if(UNIX AND NOT APPLE)
        # Build without optional Linux features whose headers are missing.
        include(CheckIncludeFileCXX)
        foreach(pair "alsa/asoundlib.h=JUCE_ALSA" "X11/extensions/Xrandr.h=JUCE_USE_XRANDR"
                     "X11/extensions/Xinerama.h=JUCE_USE_XINERAMA" "X11/Xcursor/Xcursor.h=JUCE_USE_XCURSOR"
                     "X11/extensions/XInput2.h=JUCE_USE_XINPUT")
            string(REPLACE "=" ";" pair "${pair}")
            list(GET pair 0 header)
            list(GET pair 1 flag)
            if(NOT EXISTS "/usr/include/${header}")
                message(WARNING "${header} not found: building with ${flag}=0")
                list(APPEND QEX_JUCE_DEFS ${flag}=0)
                if(flag STREQUAL "JUCE_ALSA")
                    message(WARNING "The standalone application will have no ALSA audio. Install libasound2-dev.")
                endif()
            endif()
        endforeach()
    endif()
    target_compile_definitions(QueenElmyraExpanded PUBLIC ${QEX_JUCE_DEFS})
    target_link_libraries(QueenElmyraExpanded
        PRIVATE qex_dsp juce::juce_audio_utils juce::juce_audio_processors juce::juce_audio_formats
        PUBLIC juce::juce_recommended_config_flags)

    if(QEX_BUILD_TESTS)
        # Loads the finished VST3 file like a DAW does.
        juce_add_console_app(qex_hostcheck PRODUCT_NAME "qex_hostcheck")
        target_sources(qex_hostcheck PRIVATE Tools/HostCheck.cpp)
        target_compile_definitions(qex_hostcheck PRIVATE JUCE_PLUGINHOST_VST3=1 ${QEX_JUCE_DEFS})
        target_link_libraries(qex_hostcheck PRIVATE juce::juce_audio_processors juce::juce_audio_utils juce::juce_recommended_config_flags)
        # Runs the real panel: linked editing, then screenshots at three scales.
        juce_add_console_app(qex_panelcheck PRODUCT_NAME "qex_panelcheck")
        target_sources(qex_panelcheck PRIVATE Tools/PanelCheck.cpp)
        target_compile_definitions(qex_panelcheck PRIVATE JucePlugin_Name="${QEX_PRODUCT_NAME}")
        target_link_libraries(qex_panelcheck PRIVATE QueenElmyraExpanded qex_dsp)
        target_include_directories(qex_panelcheck PRIVATE $<TARGET_PROPERTY:QueenElmyraExpanded,INCLUDE_DIRECTORIES>)
        add_test(NAME panel COMMAND qex_panelcheck)
        add_test(NAME vst3_host COMMAND qex_hostcheck "$<TARGET_GENEX_EVAL:QueenElmyraExpanded_VST3,$<TARGET_PROPERTY:QueenElmyraExpanded_VST3,JUCE_PLUGIN_ARTEFACT_FILE>>")
    endif()
endif()
