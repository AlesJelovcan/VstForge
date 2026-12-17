cmake_minimum_required(VERSION 3.22)
project(PedalForge VERSION 1.0.0)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# Windows: link the Visual C++ runtime statically, so the plugin runs on any PC without installing redistributables
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
# copy the finished plugins into your plugin folders (~/.vst3, ~/.lv2 ...). CI builds switch this off.
option(PLUGINS_INSTALL_AFTER_BUILD "Copy built plugins into the system plugin folders" ON)

# The FX Loop hosts VST3 plugins: switch JUCE's VST3 hosting on for everything built here
add_compile_definitions(JUCE_PLUGINHOST_VST3=1)


# JUCE is downloaded the first time you configure (once, shared when building from the top folder)
include(FetchContent)
FetchContent_Declare(
    JUCE
    GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
    GIT_TAG        8.0.4
    GIT_SHALLOW    ON
)
FetchContent_MakeAvailable(JUCE)

juce_add_plugin(PedalForge
    COMPANY_NAME                "PedalForge"
    PLUGIN_MANUFACTURER_CODE    Pdlf
    PLUGIN_CODE                 Pdf1
    FORMATS                     VST3 LV2 AU AAX Standalone   # AU on macOS only, AAX on Windows/macOS only (JUCE skips them elsewhere)
    LV2URI                      "https://github.com/pedalforge/pedalforge"
    PRODUCT_NAME                "PedalForge"
    IS_SYNTH                    FALSE
    NEEDS_MIDI_INPUT            TRUE
    NEEDS_MIDI_OUTPUT           FALSE
    COPY_PLUGIN_AFTER_BUILD     ${PLUGINS_INSTALL_AFTER_BUILD}
    VST3_CATEGORIES             Fx Modulation Delay Reverb
    AU_MAIN_TYPE                kAudioUnitType_Effect
)

target_sources(PedalForge PRIVATE
    Source/PluginProcessor.cpp
    Source/PluginEditor.cpp
)
target_include_directories(PedalForge PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/../common)   # UiZoom.h, shared by all plugins

# the built-in "Faces" skin: its pictures, fonts and settings are compiled into the plugin
file(GLOB_RECURSE PEDALFORGE_SKIN_FILES CONFIGURE_DEPENDS
    "${CMAKE_CURRENT_SOURCE_DIR}/skins/Faces/*.jpg"
    "${CMAKE_CURRENT_SOURCE_DIR}/skins/Faces/*.png"
    "${CMAKE_CURRENT_SOURCE_DIR}/skins/Faces/*.ttf"
    "${CMAKE_CURRENT_SOURCE_DIR}/skins/Faces/*.txt")
juce_add_binary_data(PedalForgeSkin HEADER_NAME SkinData.h NAMESPACE SkinData SOURCES ${PEDALFORGE_SKIN_FILES})
set_target_properties(PedalForgeSkin PROPERTIES POSITION_INDEPENDENT_CODE ON)

target_compile_definitions(PedalForge PUBLIC
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
    JUCE_PLUGINHOST_VST3=1
)

target_link_libraries(PedalForge
    PRIVATE
        juce::juce_audio_utils
        PedalForgeSkin
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags
        juce::juce_recommended_warning_flags
)
