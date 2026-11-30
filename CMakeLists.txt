cmake_minimum_required (VERSION 3.22)
project (AutoMixUnderground VERSION 0.1.0)

set (CMAKE_CXX_STANDARD 17)
set (CMAKE_CXX_STANDARD_REQUIRED ON)
set (CMAKE_OSX_DEPLOYMENT_TARGET "10.13" CACHE STRING "")
if (MSVC)
    set (CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
endif()

# JUCE: usa uma copia local se JUCE_DIR for passado, senao baixa do GitHub
set (JUCE_DIR "" CACHE PATH "Caminho para uma copia local do JUCE")
if (JUCE_DIR)
    add_subdirectory (${JUCE_DIR} JUCE)
else()
    include (FetchContent)
    FetchContent_Declare (JUCE
        GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
        GIT_TAG 8.0.4
        GIT_SHALLOW TRUE)
    FetchContent_MakeAvailable (JUCE)
endif()

set (AMU_SOURCES
    Source/PluginProcessor.cpp
    Source/PluginEditor.cpp)

juce_add_plugin (AutoMixUnderground
    COMPANY_NAME "Joao Lorena"
    BUNDLE_ID com.joaolorena.automixunderground
    PLUGIN_MANUFACTURER_CODE Jlor
    PLUGIN_CODE AmUg
    FORMATS VST3
    PRODUCT_NAME "AutoMix Underground"
    IS_SYNTH FALSE
    NEEDS_MIDI_INPUT FALSE
    NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS FALSE
    COPY_PLUGIN_AFTER_BUILD FALSE
    VST3_AUTO_MANIFEST FALSE
    VST3_CATEGORIES Fx Dynamics EQ)

target_sources (AutoMixUnderground PRIVATE ${AMU_SOURCES})
target_compile_definitions (AutoMixUnderground PUBLIC
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
    JUCE_DISPLAY_SPLASH_SCREEN=0
    JUCE_PLUGINHOST_VST3=1)
target_link_libraries (AutoMixUnderground
    PRIVATE juce::juce_audio_utils juce::juce_dsp
    PUBLIC juce::juce_recommended_config_flags juce::juce_recommended_lto_flags juce::juce_recommended_warning_flags)

# ---------------------------------------------------------------- testes
option (AMU_BUILD_TESTS "Compilar os testes" ON)
if (AMU_BUILD_TESTS)
    juce_add_console_app (AutoMixTests PRODUCT_NAME "AutoMixTests")
    target_sources (AutoMixTests PRIVATE Tests/TestMain.cpp ${AMU_SOURCES})
    target_include_directories (AutoMixTests PRIVATE Source)
    target_compile_definitions (AutoMixTests PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_STANDALONE_APPLICATION=1 JUCE_PLUGINHOST_VST3=1)
    target_link_libraries (AutoMixTests PRIVATE juce::juce_audio_utils juce::juce_dsp juce::juce_recommended_config_flags)
endif()

if (AMU_BUILD_TESTS)
    juce_add_console_app (AutoMixPreview PRODUCT_NAME "AutoMixPreview")
    target_sources (AutoMixPreview PRIVATE Tests/Preview.cpp ${AMU_SOURCES})
    target_include_directories (AutoMixPreview PRIVATE Source)
    target_compile_definitions (AutoMixPreview PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_STANDALONE_APPLICATION=1 JUCE_PLUGINHOST_VST3=1)
    target_link_libraries (AutoMixPreview PRIVATE juce::juce_audio_utils juce::juce_dsp juce::juce_recommended_config_flags)
endif()
