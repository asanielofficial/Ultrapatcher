cmake_minimum_required(VERSION 3.22)
project(Ultrapatcher VERSION 0.23.2)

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
    Source/Bundle.cpp
    Source/Mapping.cpp
    Source/MidiMap.cpp
    Source/RackEngine.cpp
    Source/BuiltIns.cpp
    Source/Modules.cpp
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
    Source/Updater.cpp
    Source/PanelLooks.cpp
    Source/UpdateWindow.cpp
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

# The scanner helper: plugins are probed in this separate process, so one that
# crashes or hangs while being scanned cannot take the app down.
add_executable(UltrapatcherScanner
    Source/Scanner.cpp
    Source/ClapHost.cpp
    Source/LadspaHost.cpp)
target_compile_definitions(UltrapatcherScanner PRIVATE
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_PLUGINHOST_VST3=1
    JUCE_PLUGINHOST_LV2=1
    $<$<BOOL:${APPLE}>:JUCE_PLUGINHOST_AU=1>
    JUCE_STANDALONE_APPLICATION=1
    JUCE_USE_XINPUT=0)
target_include_directories(UltrapatcherScanner PRIVATE external/clap/include external/ladspa Source)
if(APPLE)
    target_link_libraries(UltrapatcherScanner PRIVATE "-framework CoreAudioKit" "-framework AudioUnit")
endif()
target_link_libraries(UltrapatcherScanner
    PRIVATE
        juce::juce_audio_processors
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags
        juce::juce_recommended_warning_flags)

target_link_libraries(Ultrapatcher
    PRIVATE
        juce::juce_audio_utils
        juce::juce_cryptography
        juce::juce_dsp
        juce::juce_osc
        classic::classic_look
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags
        juce::juce_recommended_warning_flags)

# Ship the scanner next to the standalone app and next to the plugin's binary.
add_dependencies(Ultrapatcher UltrapatcherScanner)
foreach(target Ultrapatcher_Standalone Ultrapatcher_VST3)
    if(TARGET ${target})
        add_dependencies(${target} UltrapatcherScanner)
        add_custom_command(TARGET ${target} POST_BUILD
            COMMAND ${CMAKE_COMMAND} -E copy_if_different
                $<TARGET_FILE:UltrapatcherScanner> $<TARGET_FILE_DIR:${target}>
            VERBATIM)
    endif()
endforeach()
