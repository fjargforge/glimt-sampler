cmake_minimum_required(VERSION 3.22)

# Universal build: native on Apple Silicon and also loads in REAPER running under Rosetta
set(CMAKE_OSX_ARCHITECTURES "arm64;x86_64" CACHE STRING "")
set(CMAKE_OSX_DEPLOYMENT_TARGET "11.0" CACHE STRING "")

project(Glimt VERSION 1.3.0)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

include(FetchContent)
# show what happens while JUCE downloads, instead of a silent wait
set(FETCHCONTENT_QUIET OFF)
# once JUCE is here, use it as it is: no checking or downloading again on every build
if(FETCHCONTENT_SOURCE_DIR_JUCE AND EXISTS ${FETCHCONTENT_SOURCE_DIR_JUCE}/CMakeLists.txt)
    message(STATUS "JUCE: using ${FETCHCONTENT_SOURCE_DIR_JUCE}")
elseif(EXISTS ${CMAKE_BINARY_DIR}/_deps/juce-src/CMakeLists.txt)
    set(FETCHCONTENT_SOURCE_DIR_JUCE ${CMAKE_BINARY_DIR}/_deps/juce-src CACHE PATH "" FORCE)
    message(STATUS "JUCE: using the copy already downloaded in build/_deps")
else()
    message(STATUS "JUCE: downloading (about 100 MB, takes a few minutes the first time)...")
endif()
FetchContent_Declare(
    JUCE
    URL https://github.com/juce-framework/JUCE/archive/refs/tags/8.0.4.zip
    TIMEOUT 600
    INACTIVITY_TIMEOUT 60)
FetchContent_MakeAvailable(JUCE)

juce_add_plugin(Glimt
    COMPANY_NAME                "Fjarg"
    BUNDLE_ID                   "com.fjarg.glimt"
    PLUGIN_MANUFACTURER_CODE    Fjrg
    PLUGIN_CODE                 Glmt
    PRODUCT_NAME                "Glimt"
    FORMATS                     VST3
    IS_SYNTH                    TRUE
    NEEDS_MIDI_INPUT            TRUE
    NEEDS_MIDI_OUTPUT           FALSE
    IS_MIDI_EFFECT              FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS FALSE
    COPY_PLUGIN_AFTER_BUILD     FALSE
    VST3_CATEGORIES             Instrument Sampler
    AU_MAIN_TYPE                kAudioUnitType_MusicDevice)

# Fonts (SIL Open Font License, see Resources/FONTS.txt): fetched once from the Google Fonts
# repository on GitHub into Resources/, then built in. If there is no network the plugin
# simply falls back to the system font.
set(GLIMT_FONTS
    "VT323-Regular.ttf|https://raw.githubusercontent.com/google/fonts/main/ofl/vt323/VT323-Regular.ttf"
    "BarlowCondensed-Bold.ttf|https://raw.githubusercontent.com/google/fonts/main/ofl/barlowcondensed/BarlowCondensed-Bold.ttf")
set(GLIMT_RESOURCES
    ${CMAKE_CURRENT_SOURCE_DIR}/Resources/metal.jpg
    ${CMAKE_CURRENT_SOURCE_DIR}/Resources/wood_l.jpg
    ${CMAKE_CURRENT_SOURCE_DIR}/Resources/wood_r.jpg
    ${CMAKE_CURRENT_SOURCE_DIR}/Resources/keys.jpg
    ${CMAKE_CURRENT_SOURCE_DIR}/Resources/rubber.jpg
    ${CMAKE_CURRENT_SOURCE_DIR}/Resources/bakelite.jpg
    ${CMAKE_CURRENT_SOURCE_DIR}/Resources/plate.jpg
    ${CMAKE_CURRENT_SOURCE_DIR}/Resources/badge.jpg)
# kept in the build folder, so replacing Resources/ with a new version doesn't throw them away
set(GLIMT_FONT_DIR ${CMAKE_BINARY_DIR}/glimt-fonts)
file(MAKE_DIRECTORY ${GLIMT_FONT_DIR})
foreach(entry ${GLIMT_FONTS})
    string(REPLACE "|" ";" parts "${entry}")
    list(GET parts 0 fname)
    list(GET parts 1 furl)
    set(fpath ${GLIMT_FONT_DIR}/${fname})
    if(EXISTS ${CMAKE_CURRENT_SOURCE_DIR}/Resources/${fname} AND NOT EXISTS ${fpath})
        file(COPY ${CMAKE_CURRENT_SOURCE_DIR}/Resources/${fname} DESTINATION ${GLIMT_FONT_DIR})
    endif()
    if(NOT EXISTS ${fpath})
        message(STATUS "Downloading font ${fname} (gives up after 30 seconds)")
        file(DOWNLOAD ${furl} ${fpath}.part STATUS dl TLS_VERIFY ON TIMEOUT 30 INACTIVITY_TIMEOUT 15)
        list(GET dl 0 dlcode)
        if(dlcode EQUAL 0)
            file(RENAME ${fpath}.part ${fpath})
        else()
            file(REMOVE ${fpath}.part)
            message(WARNING "Could not download ${fname}, the system font will be used")
        endif()
    endif()
    if(EXISTS ${fpath})
        file(SIZE ${fpath} fsize)
        if(fsize GREATER 1000)
            list(APPEND GLIMT_RESOURCES ${fpath})
        endif()
    endif()
endforeach()

juce_add_binary_data(GlimtData SOURCES ${GLIMT_RESOURCES})
set_target_properties(GlimtData PROPERTIES POSITION_INDEPENDENT_CODE ON)

target_sources(Glimt PRIVATE
    Source/PluginProcessor.cpp
    Source/PluginEditor.cpp)

target_include_directories(Glimt PRIVATE Source)

target_compile_definitions(Glimt PUBLIC
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
    JUCE_USE_MP3AUDIOFORMAT=1)

target_link_libraries(Glimt
    PRIVATE
        GlimtData
        juce::juce_audio_utils
        juce::juce_audio_formats
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags
        juce::juce_recommended_warning_flags)
