cmake_minimum_required(VERSION 3.22)
project(Ultrapatcher VERSION 0.9.0)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

add_subdirectory(external/JUCE)
add_subdirectory(external/classic-look)

juce_add_plugin(Ultrapatcher
    COMPANY_NAME "Ultrapatcher"
    PLUGIN_MANUFACTURER_CODE Upat
    PLUGIN_CODE Upt1
    FORMATS VST3 Standalone
    PRODUCT_NAME "Ultrapatcher"
    IS_SYNTH FALSE
    NEEDS_MIDI_INPUT TRUE
    NEEDS_MIDI_OUTPUT TRUE
    VST3_CATEGORIES Fx
    COPY_PLUGIN_AFTER_BUILD FALSE)

target_sources(Ultrapatcher PRIVATE
    Source/PluginProcessor.cpp
    Source/PatchEngine.cpp
    Source/Mapping.cpp
    Source/RackEngine.cpp
    Source/BuiltIns.cpp
    Source/PanelEngine.cpp
    Source/HistoryEngine.cpp
    Source/PatchCanvas.cpp
    Source/PanelView.cpp
    Source/RackView.cpp
    Source/SurfacePanel.cpp
    Source/ModulatorPanel.cpp
    Source/ParameterBrowser.cpp
    Source/PresetBrowser.cpp
    Source/ClapHost.cpp
    Source/LadspaHost.cpp
    Source/PluginInstall.cpp
    Source/PluginLibrary.cpp
    Source/PluginEditor.cpp)

target_compile_definitions(Ultrapatcher PUBLIC
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=$<IF:$<PLATFORM_ID:Linux>,1,0>
    JUCE_VST3_CAN_REPLACE_VST2=0
    JUCE_PLUGINHOST_VST3=1
    JUCE_STRICT_REFCOUNTEDPOINTER=1
    JUCE_USE_XINPUT=0)

# The plugin formats this build can host. VST3 and LV2 everywhere (JUCE brings its
# own LV2 libraries), Audio Units on macOS. LADSPA and CLAP are our own hosts.
target_compile_definitions(Ultrapatcher PUBLIC JUCE_PLUGINHOST_LV2=1)

if(APPLE)
    target_compile_definitions(Ultrapatcher PUBLIC JUCE_PLUGINHOST_AU=1)
endif()

target_include_directories(Ultrapatcher PRIVATE external/clap/include external/ladspa)

# Online features (GitHub index) need https; JUCE uses libcurl for that on Linux.
if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
    find_package(CURL REQUIRED)
    target_link_libraries(Ultrapatcher PUBLIC CURL::libcurl)
endif()

target_link_libraries(Ultrapatcher
    PRIVATE
        juce::juce_audio_utils
        juce::juce_cryptography
        juce::juce_dsp
        classic::classic_look
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags
        juce::juce_recommended_warning_flags)
