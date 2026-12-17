cmake_minimum_required(VERSION 3.22)
project(VoxChain VERSION 1.0.0)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# Windows: link the Visual C++ runtime statically, so the plugin runs on any PC without installing redistributables
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
# copy the finished plugins into your plugin folders (~/.vst3, ~/.lv2 ...). CI builds switch this off.
option(PLUGINS_INSTALL_AFTER_BUILD "Copy built plugins into the system plugin folders" ON)

# A VST3 plugin can be loaded into it (common/PluginSlot.h). Like PedalForge's FX Loop, this has to be a
# directory-level definition: a target-level one wasn't enough there.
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

juce_add_plugin(VoxChain
    COMPANY_NAME                "VoxChain"
    PLUGIN_MANUFACTURER_CODE    Voxc
    PLUGIN_CODE                 Vxc1
    FORMATS                     VST3 LV2 AU AAX Standalone   # AU on macOS only, AAX on Windows/macOS only (JUCE skips them elsewhere)
    LV2URI                      "https://github.com/voxchain/voxchain"
    PRODUCT_NAME                "VoxChain"
    IS_SYNTH                    FALSE
    NEEDS_MIDI_INPUT            FALSE
    NEEDS_MIDI_OUTPUT           FALSE
    COPY_PLUGIN_AFTER_BUILD     ${PLUGINS_INSTALL_AFTER_BUILD}
    VST3_CATEGORIES             Fx Dynamics Reverb Delay
    AU_MAIN_TYPE                kAudioUnitType_Effect
)

target_sources(VoxChain PRIVATE
    Source/PluginProcessor.cpp
    Source/PluginEditor.cpp
)
target_include_directories(VoxChain PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/../common)   # UiZoom.h, shared by all plugins

# the reverb is PedalForge's (plain C++ headers)
target_include_directories(VoxChain SYSTEM PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/../PedalForge/Source)

# the artwork behind the rack: the first picture in art/ is built into the plugin (none = a night sky is drawn)
file(GLOB VOXCHAIN_ART_FILES CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/art/*.jpg ${CMAKE_CURRENT_SOURCE_DIR}/art/*.png)
if(VOXCHAIN_ART_FILES)
    list(GET VOXCHAIN_ART_FILES 0 VOXCHAIN_ART_FILE)
    juce_add_binary_data(VoxChainArt HEADER_NAME VoxArt.h NAMESPACE VoxArt SOURCES ${VOXCHAIN_ART_FILE})
    set_target_properties(VoxChainArt PROPERTIES POSITION_INDEPENDENT_CODE ON)
    target_link_libraries(VoxChain PRIVATE VoxChainArt)
    target_compile_definitions(VoxChain PRIVATE VOXCHAIN_ART=1)
endif()

target_compile_definitions(VoxChain PUBLIC
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
)

target_link_libraries(VoxChain
    PRIVATE
        juce::juce_audio_utils
        juce::juce_dsp
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags
        juce::juce_recommended_warning_flags
)
