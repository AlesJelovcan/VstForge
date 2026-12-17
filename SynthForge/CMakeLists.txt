cmake_minimum_required(VERSION 3.22)
project(SynthForge VERSION 0.1.0)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# Windows: link the Visual C++ runtime statically, so the plugin runs on any PC without installing redistributables
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
# copy the finished plugins into your plugin folders (~/.vst3, ~/.lv2 ...). CI builds switch this off.
option(PLUGINS_INSTALL_AFTER_BUILD "Copy built plugins into the system plugin folders" ON)

# JUCE is downloaded the first time you configure (once, shared when building from the top folder)
include(FetchContent)
FetchContent_Declare(
    JUCE
    GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
    GIT_TAG        8.0.4
    GIT_SHALLOW    ON
)
FetchContent_MakeAvailable(JUCE)

juce_add_plugin(SynthForge
    COMPANY_NAME                "SynthForge"
    PLUGIN_MANUFACTURER_CODE    Snfg
    PLUGIN_CODE                 Sfg1
    FORMATS                     VST3 LV2 AU AAX Standalone   # AU on macOS only, AAX on Windows/macOS only (JUCE skips them elsewhere)
    LV2URI                      "https://github.com/blenderislove/VstForge/SynthForge"
    PRODUCT_NAME                "SynthForge"
    IS_SYNTH                    TRUE
    NEEDS_MIDI_INPUT            TRUE
    NEEDS_MIDI_OUTPUT           FALSE
    COPY_PLUGIN_AFTER_BUILD     ${PLUGINS_INSTALL_AFTER_BUILD}
    VST3_CATEGORIES             Instrument Synth
    AU_MAIN_TYPE                kAudioUnitType_MusicDevice
)

target_sources(SynthForge PRIVATE
    Source/PluginProcessor.cpp
    Source/PluginEditor.cpp
)
target_include_directories(SynthForge PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/../common)   # UiZoom.h, shared by all plugins

# the artwork behind the panels: the first picture in art/ is built into the plugin (none = a night sky is drawn)
file(GLOB SYNTHFORGE_ART_FILES CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/art/*.jpg ${CMAKE_CURRENT_SOURCE_DIR}/art/*.png)
if(SYNTHFORGE_ART_FILES)
    list(GET SYNTHFORGE_ART_FILES 0 SYNTHFORGE_ART_FILE)
    juce_add_binary_data(SynthForgeArt HEADER_NAME SynthArt.h NAMESPACE SynthArt SOURCES ${SYNTHFORGE_ART_FILE})
    set_target_properties(SynthForgeArt PROPERTIES POSITION_INDEPENDENT_CODE ON)
    target_link_libraries(SynthForge PRIVATE SynthForgeArt)
    target_compile_definitions(SynthForge PRIVATE SYNTHFORGE_ART=1)
endif()

target_compile_definitions(SynthForge PUBLIC
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
)

target_link_libraries(SynthForge
    PRIVATE
        juce::juce_audio_utils
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags
        juce::juce_recommended_warning_flags
)
