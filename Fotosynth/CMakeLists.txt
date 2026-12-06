cmake_minimum_required(VERSION 3.22)

# Fotosynth: a music-reactive visualizer plugin (VST3 / AU / Standalone).
# Lives beside Signalizer in this repository and shares its JUCE submodule.
# Licensed under GPLv3 or later, like the rest of this repository.

set(CMAKE_OSX_DEPLOYMENT_TARGET "11.0" CACHE STRING "Minimum macOS version")

project(Fotosynth VERSION 0.15.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

add_subdirectory(${CMAKE_CURRENT_SOURCE_DIR}/../External/juce juce EXCLUDE_FROM_ALL)

set(FOTOSYNTH_FORMATS VST3 Standalone)
if(APPLE)
    list(APPEND FOTOSYNTH_FORMATS AU)
endif()

# The manufacturer code must contain an upper case letter, and the
# manufacturer/plugin code pair must be unique to this plugin.
juce_add_plugin(Fotosynth
    PRODUCT_NAME "Fotosynth"
    COMPANY_NAME "Eldrin"
    BUNDLE_ID com.eldrin.fotosynth
    PLUGIN_MANUFACTURER_CODE Eldr
    PLUGIN_CODE Foto
    FORMATS ${FOTOSYNTH_FORMATS}
    IS_SYNTH FALSE
    NEEDS_MIDI_INPUT FALSE
    NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS TRUE
    AU_MAIN_TYPE kAudioUnitType_Effect
    VST3_CATEGORIES Fx Analyzer
    VST3_AUTO_MANIFEST FALSE
    HARDENED_RUNTIME_ENABLED TRUE
    MICROPHONE_PERMISSION_ENABLED TRUE
    MICROPHONE_PERMISSION_TEXT "Fotosynth listens to the audio input you choose so the visuals can react to it."
    COPY_PLUGIN_AFTER_BUILD FALSE)

target_sources(Fotosynth PRIVATE
    Source/PluginProcessor.cpp
    Source/PluginEditor.cpp
    Source/Parameters.cpp
    Source/Analysis/Analyzer.cpp
    Source/Analysis/Spectrum.cpp
    Source/Presets/PresetManager.cpp
    Source/UI/Look.cpp)

if(APPLE)
    target_sources(Fotosynth PRIVATE
        Source/Render/Renderer.mm Source/Render/VisualEngine.mm Source/Recording/Recorder.mm
        Source/Recording/BounceExport.mm)
    # The Metal side is plain Objective-C++ with ARC; it includes no JUCE headers.
    set_source_files_properties(
        Source/Render/Renderer.mm Source/Render/VisualEngine.mm Source/Recording/Recorder.mm
        Source/Recording/BounceExport.mm
        PROPERTIES COMPILE_FLAGS "-fobjc-arc")
    target_link_libraries(Fotosynth PRIVATE
        "-framework Metal" "-framework MetalKit" "-framework QuartzCore" "-framework AppKit"
        "-framework AVFoundation" "-framework CoreMedia" "-framework CoreVideo")
endif()

target_compile_definitions(Fotosynth PUBLIC
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
    JUCE_REPORT_APP_USAGE=0
    FOTOSYNTH_VERSION_STRING="${PROJECT_VERSION}")

target_link_libraries(Fotosynth
    PRIVATE
        juce::juce_audio_utils
        juce::juce_gui_extra
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_warning_flags)

# The analyzer has no JUCE dependency, so its tests are a plain executable:
#   cmake --build <build dir> --target FotosynthTests && ctest --test-dir <build dir>
enable_testing()
add_executable(FotosynthTests EXCLUDE_FROM_ALL
    Tests/AnalyzerTests.cpp
    Source/Analysis/Analyzer.cpp)
add_test(NAME FotosynthAnalyzer COMMAND FotosynthTests)

add_executable(FotosynthGuardTests EXCLUDE_FROM_ALL Tests/FlashGuardTests.cpp)
add_test(NAME FotosynthFlashGuard COMMAND FotosynthGuardTests)

add_executable(FotosynthSpectrumTests EXCLUDE_FROM_ALL Tests/SpectrumTests.cpp Source/Analysis/Spectrum.cpp)
add_test(NAME FotosynthSpectrum COMMAND FotosynthSpectrumTests)

find_package(Threads REQUIRED)
add_executable(FotosynthTapTests EXCLUDE_FROM_ALL Tests/AudioTapTests.cpp)
target_link_libraries(FotosynthTapTests PRIVATE Threads::Threads)
add_test(NAME FotosynthAudioTap COMMAND FotosynthTapTests)

if(APPLE)
    # Compiles the Metal shaders and builds every pipeline on this Mac's GPU.
    add_executable(FotosynthShaderCheck EXCLUDE_FROM_ALL Tests/ShaderCheck.mm Source/Render/Renderer.mm)
    set_source_files_properties(Tests/ShaderCheck.mm PROPERTIES COMPILE_FLAGS "-fobjc-arc")
    target_link_libraries(FotosynthShaderCheck PRIVATE "-framework Metal" "-framework Foundation" "-framework QuartzCore")
    add_test(NAME FotosynthShaders COMMAND FotosynthShaderCheck)
    set_tests_properties(FotosynthShaders PROPERTIES SKIP_RETURN_CODE 77)

    # Draws every scene with the real renderer, without a window.
    add_executable(FotosynthRenderCheck EXCLUDE_FROM_ALL Tests/RenderCheck.mm Source/Render/Renderer.mm)
    set_source_files_properties(Tests/RenderCheck.mm PROPERTIES COMPILE_FLAGS "-fobjc-arc")
    target_link_libraries(FotosynthRenderCheck PRIVATE
        "-framework Metal" "-framework Foundation" "-framework QuartzCore"
        "-framework CoreGraphics" "-framework ImageIO")
    add_test(NAME FotosynthRender COMMAND FotosynthRenderCheck)
    set_tests_properties(FotosynthRender PROPERTIES SKIP_RETURN_CODE 77)

    # Records a short take without a window, then opens and checks the file.
    add_executable(FotosynthRecordCheck EXCLUDE_FROM_ALL
        Tests/RecordCheck.mm Source/Render/Renderer.mm Source/Recording/Recorder.mm)
    set_source_files_properties(Tests/RecordCheck.mm PROPERTIES COMPILE_FLAGS "-fobjc-arc")
    target_link_libraries(FotosynthRecordCheck PRIVATE
        "-framework Metal" "-framework Foundation" "-framework QuartzCore"
        "-framework CoreGraphics" "-framework ImageIO"
        "-framework AVFoundation" "-framework CoreMedia" "-framework CoreVideo")
    add_test(NAME FotosynthRecord COMMAND FotosynthRecordCheck)
    set_tests_properties(FotosynthRecord PROPERTIES SKIP_RETURN_CODE 77)

    # Measures, in a recorded file, how far the picture is from the sound.
    add_executable(FotosynthSyncCheck EXCLUDE_FROM_ALL
        Tests/SyncCheck.mm Source/Render/Renderer.mm Source/Recording/Recorder.mm Source/Recording/BounceExport.mm
        Source/Analysis/Analyzer.cpp)
    set_source_files_properties(Tests/SyncCheck.mm Source/Recording/BounceExport.mm PROPERTIES COMPILE_FLAGS "-fobjc-arc")
    target_link_libraries(FotosynthSyncCheck PRIVATE
        "-framework Metal" "-framework Foundation" "-framework QuartzCore"
        "-framework AVFoundation" "-framework CoreMedia" "-framework CoreVideo" "-framework AppKit")
endif()
