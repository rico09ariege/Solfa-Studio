cmake_minimum_required(VERSION 3.24)

project(SolfaStudio VERSION 0.9.1 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_OSX_DEPLOYMENT_TARGET "11.0" CACHE STRING "macOS minimum")
if(APPLE)
    set(CMAKE_OSX_ARCHITECTURES "arm64;x86_64" CACHE STRING "Mac universel")
endif()

option(SOLFA_BUILD_PLUGIN "Construire l'appli et le plugin (JUCE)" ON)
option(SOLFA_BUILD_TESTS "Construire les tests" ON)
option(SOLFA_DEV_HOOKS "Crochets de capture d'écran (développement uniquement)" OFF)

include(FetchContent)

# Dépendances épinglées sur des versions précises (sécurité et reproductibilité)
FetchContent_Declare(signalsmith_stretch
    GIT_REPOSITORY https://github.com/Signalsmith-Audio/signalsmith-stretch.git
    GIT_TAG        a670068d9aeb64913331d5cc29337b19a457a7df # 1.4.0
)
FetchContent_MakeAvailable(signalsmith_stretch)

# ---- Coeur audio (sans JUCE, testable) ---------------------------------
add_library(solfa_core STATIC
    Source/core/PitchAnalyzer.cpp
    Source/core/NoteSegmenter.cpp
    Source/core/NoteTracker.cpp
    Source/core/Renderer.cpp
    Source/core/Scale.cpp
    Source/core/Choir.cpp
    Source/core/Harmonizer.cpp
    Source/core/MidiSynth.cpp)
target_include_directories(solfa_core PUBLIC Source/core)
target_link_libraries(solfa_core PUBLIC signalsmith-stretch)
set_target_properties(solfa_core PROPERTIES POSITION_INDEPENDENT_CODE ON)
if(MSVC)
    target_compile_options(solfa_core PRIVATE /W4 /O2)
else()
    target_compile_options(solfa_core PRIVATE -Wall -Wextra -O2)
endif()

if(SOLFA_BUILD_TESTS)
    enable_testing()
    add_executable(solfa_tests Tests/CoreTests.cpp)
    target_link_libraries(solfa_tests PRIVATE solfa_core)
    target_include_directories(solfa_tests PRIVATE Tests)
    add_executable(solfa_harmony_demo Tests/HarmonyDemo.cpp)
    target_link_libraries(solfa_harmony_demo PRIVATE solfa_core)
    target_include_directories(solfa_harmony_demo PRIVATE Tests)
    add_test(NAME core COMMAND solfa_tests)
endif()

# ---- Application autonome + plugin (JUCE 8) ------------------------------
if(SOLFA_BUILD_PLUGIN)
    FetchContent_Declare(JUCE
        GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
        GIT_TAG        8.0.10
        GIT_SHALLOW    ON)
    FetchContent_MakeAvailable(JUCE)

    # ---- Extension ARA2 (Celemony ARA SDK, licence Apache 2.0) -------------
    option(SOLFA_ARA "Activer l'extension ARA2 (lecture directe des objets du DAW)" ON)
    if(SOLFA_ARA)
        FetchContent_Declare(ara_sdk
            GIT_REPOSITORY https://github.com/Celemony/ARA_SDK.git
            GIT_TAG        e723ce48a917b1ce2d7851c78e468f36b51ea151 # releases/2.2.0
            GIT_SUBMODULES ARA_API ARA_Library
            GIT_SUBMODULES_RECURSE OFF)
        FetchContent_GetProperties(ara_sdk)
        if(NOT ara_sdk_POPULATED)
            FetchContent_Populate(ara_sdk)
        endif()
        juce_set_ara_sdk_path("${ara_sdk_SOURCE_DIR}")
        set(SOLFA_ARA_ARGS IS_ARA_EFFECT TRUE)
    endif()

    set(SOLFA_FORMATS VST3 Standalone)
    if(APPLE)
        list(APPEND SOLFA_FORMATS AU)
    endif()

    juce_add_plugin(SolfaStudio
        PRODUCT_NAME "Solfa Studio"
        COMPANY_NAME "Solfa"
        COMPANY_WEBSITE "https://github.com/rico09ariege/Solfa-Studio"
        BUNDLE_ID "io.github.rico09ariege.solfastudio"
        PLUGIN_MANUFACTURER_CODE Slfa
        PLUGIN_CODE Slst
        FORMATS ${SOLFA_FORMATS}
        IS_SYNTH FALSE
        NEEDS_MIDI_INPUT FALSE
        NEEDS_MIDI_OUTPUT FALSE
        EDITOR_WANTS_KEYBOARD_FOCUS TRUE
        COPY_PLUGIN_AFTER_BUILD FALSE
        VST3_CATEGORIES Fx Pitch Shift
        AU_MAIN_TYPE kAudioUnitType_Effect
        MICROPHONE_PERMISSION_ENABLED FALSE
        DESCRIPTION "Editeur de notes : chaque note a sa juste place"
        ${SOLFA_ARA_ARGS})

    juce_add_binary_data(SolfaAssets SOURCES
        Resources/Fonts/SpaceGrotesk-Variable.ttf
        Resources/Fonts/JetBrainsMono-Variable.ttf)

    target_sources(SolfaStudio PRIVATE
        Source/app/PluginProcessor.cpp
        Source/app/PluginEditor.cpp
        Source/app/Session.cpp
        Source/app/PianoRoll.cpp
        Source/app/ModeBar.cpp
        Source/app/Shortcuts.cpp
        Source/app/Theme.cpp
        Source/app/AraSupport.cpp)
    target_include_directories(SolfaStudio PRIVATE Source/app)

    target_compile_definitions(SolfaStudio PUBLIC
        JUCE_WEB_BROWSER=0
        JUCE_USE_CURL=0
        JUCE_VST3_CAN_REPLACE_VST2=0
        JUCE_USE_MP3AUDIOFORMAT=1
        JUCE_USE_FLAC=1
        JUCE_USE_OGGVORBIS=1
        JUCE_DISPLAY_SPLASH_SCREEN=0
        JUCE_REPORT_APP_USAGE=0
        SOLFA_DEV_HOOKS=$<BOOL:${SOLFA_DEV_HOOKS}>)

    target_link_libraries(SolfaStudio
        PRIVATE
            solfa_core
            SolfaAssets
            juce::juce_audio_utils
            juce::juce_audio_formats
            juce::juce_dsp
        PUBLIC
            juce::juce_recommended_config_flags
            juce::juce_recommended_lto_flags
            juce::juce_recommended_warning_flags)

    if(SOLFA_DEV_HOOKS)
        # Test d'intégration : faux DAW qui joue une piste à travers le plugin
        add_executable(solfa_host_test Tests/HostTest.cpp)
        if(SOLFA_ARA)
            target_sources(solfa_host_test PRIVATE Tests/AraLink.cpp)
            target_link_libraries(solfa_host_test PRIVATE juce_ara_sdk)
        endif()
        target_include_directories(solfa_host_test PRIVATE Source/app)
        target_link_libraries(solfa_host_test PRIVATE SolfaStudio solfa_core juce::juce_audio_utils juce::juce_audio_formats juce::juce_dsp)
        target_compile_definitions(solfa_host_test PRIVATE $<TARGET_PROPERTY:SolfaStudio,COMPILE_DEFINITIONS>)

        # Test d'intégration : couper / recoller des notes, rendu, sauvegarde, annulation
        add_executable(solfa_edit_test Tests/EditTest.cpp)
        if(SOLFA_ARA)
            target_sources(solfa_edit_test PRIVATE Tests/AraLink.cpp)
            target_link_libraries(solfa_edit_test PRIVATE juce_ara_sdk)
        endif()
        target_include_directories(solfa_edit_test PRIVATE Source/app)
        target_link_libraries(solfa_edit_test PRIVATE SolfaStudio solfa_core juce::juce_audio_utils juce::juce_audio_formats juce::juce_dsp)
        target_compile_definitions(solfa_edit_test PRIVATE $<TARGET_PROPERTY:SolfaStudio,COMPILE_DEFINITIONS>)
    endif()
endif()
