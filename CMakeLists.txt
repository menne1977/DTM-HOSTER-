cmake_minimum_required(VERSION 3.22)
project(DTMHoster VERSION 0.12.0)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
if(APPLE)
    # Universal: laeuft auf Intel-Macs und Apple Silicon
    set(CMAKE_OSX_ARCHITECTURES "x86_64;arm64" CACHE STRING "" FORCE)
    set(CMAKE_OSX_DEPLOYMENT_TARGET "10.15" CACHE STRING "" FORCE)
endif()

include(FetchContent)
if(DEFINED JUCE_LOCAL_PATH AND EXISTS "${JUCE_LOCAL_PATH}")
    add_subdirectory(${JUCE_LOCAL_PATH} juce_build)
else()
    FetchContent_Declare(JUCE
        GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
        GIT_TAG 8.0.6
        GIT_SHALLOW TRUE)
    FetchContent_MakeAvailable(JUCE)
endif()

juce_add_gui_app(DTMHoster
    PRODUCT_NAME "DTM Hoster"
    COMPANY_NAME "DTM"
    BUNDLE_ID "de.dtm.hoster"
    ICON_BIG "${CMAKE_CURRENT_SOURCE_DIR}/Resources/icon.png"
    ICON_BIG "${CMAKE_CURRENT_SOURCE_DIR}/Resources/icon.png"
    MICROPHONE_PERMISSION_ENABLED TRUE
    MICROPHONE_PERMISSION_TEXT "DTM Hoster nimmt Audio vom Interface auf."
    NEEDS_WEB_BROWSER FALSE)

target_sources(DTMHoster PRIVATE Source/Main.cpp)

target_compile_definitions(DTMHoster PRIVATE
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_PLUGINHOST_VST3=1
    JUCE_PLUGINHOST_LADSPA=0
    JUCE_PLUGINHOST_VST=0
    JUCE_USE_LAME_AUDIO_FORMAT=1
    JUCE_MODAL_LOOPS_PERMITTED=1
    JUCE_VST3_CAN_REPLACE_VST2=0
    JUCE_APPLICATION_NAME_STRING="DTM Hoster"
    JUCE_APPLICATION_VERSION_STRING="0.12.0")

if(APPLE)
    target_compile_definitions(DTMHoster PRIVATE JUCE_PLUGINHOST_AU=1)
endif()

if(CMAKE_SYSTEM_NAME STREQUAL "Linux" AND DEFINED DTM_NO_ALSA)
    target_compile_definitions(DTMHoster PRIVATE JUCE_ALSA=0 JUCE_JACK=0)
endif()

# Windows: ASIO (Dateien aus dem Steinberg ASIO SDK, verwendet unter GPLv3 - siehe asiosdk/LICENSE.txt)
if(WIN32 AND EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/asiosdk/common/asio.h")
    message(STATUS "ASIO-SDK gefunden - ASIO aktiv")
    target_compile_definitions(DTMHoster PRIVATE JUCE_ASIO=1)
    target_include_directories(DTMHoster PRIVATE
        "${CMAKE_CURRENT_SOURCE_DIR}/asiosdk/common")
endif()

target_link_libraries(DTMHoster PRIVATE
    juce::juce_audio_utils
    juce::juce_audio_processors
    juce::juce_audio_formats
    juce::juce_audio_devices
    juce::juce_gui_extra
    PUBLIC
    juce::juce_recommended_config_flags
    juce::juce_recommended_warning_flags)


# Automatische Tests (nur mit -DDTM_TESTS=ON)
option(DTM_TESTS "Tests bauen" OFF)
if(DTM_TESTS)
    function(dtm_test name)
        juce_add_console_app(${name})
        target_sources(${name} PRIVATE tests/${name}.cpp)
        target_compile_definitions(${name} PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_PLUGINHOST_VST3=1
            JUCE_USE_LAME_AUDIO_FORMAT=1 JUCE_MODAL_LOOPS_PERMITTED=1 JUCE_VST3_CAN_REPLACE_VST2=0)
        target_link_libraries(${name} PRIVATE juce::juce_audio_utils juce::juce_gui_extra juce::juce_recommended_config_flags)
        if(WIN32)
            target_compile_definitions(${name} PRIVATE JUCE_ASIO=1)
            target_include_directories(${name} PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/asiosdk/common")
        endif()
    endfunction()
    if(WIN32)
        add_library(testasio SHARED tests/testasio.cpp tests/testasio.def)
        dtm_test(asio_test)
    else()
        dtm_test(bruecke_test)
        dtm_test(zwei_interfaces_test)
        dtm_test(sync_test)
    endif()
endif()
