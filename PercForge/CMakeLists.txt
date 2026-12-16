cmake_minimum_required(VERSION 3.22)
project(PercForge VERSION 1.0.0)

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

juce_add_plugin(PercForge
    COMPANY_NAME                "PercForge"
    PLUGIN_MANUFACTURER_CODE    Prcf
    PLUGIN_CODE                 Pfg1
    FORMATS                     VST3 LV2 AU Standalone   # AU is skipped automatically off macOS
    LV2URI                      "https://github.com/percforge/percforge"
    PRODUCT_NAME                "PercForge"
    IS_SYNTH                    TRUE
    NEEDS_CURL                  TRUE   # https downloads of the real kits on Linux (libcurl); Windows/macOS use the system
    NEEDS_MIDI_INPUT            TRUE
    NEEDS_MIDI_OUTPUT           FALSE
    COPY_PLUGIN_AFTER_BUILD     ${PLUGINS_INSTALL_AFTER_BUILD}
    VST3_CATEGORIES             Instrument Drum Synth
    AU_MAIN_TYPE                kAudioUnitType_MusicDevice
)

target_sources(PercForge PRIVATE
    Source/PluginProcessor.cpp
    Source/PluginEditor.cpp
)

# the artwork behind the panels: the first picture in art/ is built into the plugin (none = plain dark background)
file(GLOB PERCFORGE_ART_FILES CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/art/*.jpg ${CMAKE_CURRENT_SOURCE_DIR}/art/*.png)
if(PERCFORGE_ART_FILES)
    list(SORT PERCFORGE_ART_FILES)
    list(GET PERCFORGE_ART_FILES 0 PERCFORGE_ART_FILE)
    juce_add_binary_data(PercForgeArt HEADER_NAME PercArt.h NAMESPACE PercArt SOURCES ${PERCFORGE_ART_FILE})
    set_target_properties(PercForgeArt PROPERTIES POSITION_INDEPENDENT_CODE ON)
    target_link_libraries(PercForge PRIVATE PercForgeArt)
    target_compile_definitions(PercForge PRIVATE PERCFORGE_ART=1)
endif()

# the 3D kit model: the first .obj in models/ is built into the plugin (none = the 3D view asks for a file)
file(GLOB PERCFORGE_MODEL_FILES CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/models/*.obj)
if(PERCFORGE_MODEL_FILES)
    list(SORT PERCFORGE_MODEL_FILES)
    list(GET PERCFORGE_MODEL_FILES 0 PERCFORGE_MODEL_FILE)
    configure_file(${PERCFORGE_MODEL_FILE} ${CMAKE_CURRENT_BINARY_DIR}/model/drumkit.obj COPYONLY)
    juce_add_binary_data(PercForgeModel HEADER_NAME PercModel.h NAMESPACE PercModel SOURCES ${CMAKE_CURRENT_BINARY_DIR}/model/drumkit.obj)
    set_target_properties(PercForgeModel PROPERTIES POSITION_INDEPENDENT_CODE ON)
    target_link_libraries(PercForge PRIVATE PercForgeModel)
    target_compile_definitions(PercForge PRIVATE PERCFORGE_MODEL=1)
endif()

target_compile_definitions(PercForge PUBLIC
    JUCE_WEB_BROWSER=0
    JUCE_USE_MP3AUDIOFORMAT=1
    JUCE_VST3_CAN_REPLACE_VST2=0
)

target_link_libraries(PercForge
    PRIVATE
        juce::juce_audio_utils
        juce::juce_audio_formats
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags
        juce::juce_recommended_warning_flags
)
