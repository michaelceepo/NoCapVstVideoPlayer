cmake_minimum_required(VERSION 3.22)

project(Nocap3 VERSION 0.3.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

option(NOCAPVIDEOVST_FETCH_JUCE "Fetch JUCE automatically with FetchContent" ON)
set(FFMPEG_ROOT "C:/ffmpeg" CACHE PATH "Root directory of the FFmpeg development build")
set(FFMPEG_WINGET_ROOT "$ENV{LOCALAPPDATA}/Microsoft/WinGet/Packages/Gyan.FFmpeg.Shared_Microsoft.Winget.Source_8wekyb3d8bbwe/ffmpeg-8.1.1-full_build-shared")

if(NOT EXISTS "${FFMPEG_ROOT}" AND EXISTS "${FFMPEG_WINGET_ROOT}")
    set(FFMPEG_ROOT "${FFMPEG_WINGET_ROOT}" CACHE PATH "Root directory of the FFmpeg development build" FORCE)
endif()

if(NOT EXISTS "${FFMPEG_ROOT}")
    message(FATAL_ERROR
        "FFMPEG_ROOT does not exist: ${FFMPEG_ROOT}\n"
        "Install an FFmpeg development build and point -DFFMPEG_ROOT to it.\n"
        "Expected layout:\n"
        "  ${FFMPEG_ROOT}/include\n"
        "  ${FFMPEG_ROOT}/lib\n"
        "  ${FFMPEG_ROOT}/bin")
endif()

set(FFMPEG_INCLUDE_DIR "${FFMPEG_ROOT}/include")
set(FFMPEG_LIBRARY_DIR "${FFMPEG_ROOT}/lib")
set(FFMPEG_BIN_DIR "${FFMPEG_ROOT}/bin")

foreach(required_dir IN ITEMS "${FFMPEG_INCLUDE_DIR}" "${FFMPEG_LIBRARY_DIR}")
    if(NOT EXISTS "${required_dir}")
        message(FATAL_ERROR
            "Missing FFmpeg directory: ${required_dir}\n"
            "Expected FFmpeg include/lib folders under ${FFMPEG_ROOT}.")
    endif()
endforeach()

if(NOCAPVIDEOVST_FETCH_JUCE)
    include(FetchContent)
    FetchContent_Declare(
        JUCE
        GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
        GIT_TAG 8.0.6
    )
    FetchContent_MakeAvailable(JUCE)
else()
    find_package(JUCE CONFIG REQUIRED)
endif()

function(import_ffmpeg_library target_name library_name)
    set(library_path "${FFMPEG_LIBRARY_DIR}/${library_name}.lib")
    if(NOT EXISTS "${library_path}")
        message(FATAL_ERROR
            "Missing FFmpeg library: ${library_path}\n"
            "Make sure your FFmpeg dev build provides ${library_name}.lib")
    endif()

    add_library(${target_name} UNKNOWN IMPORTED)
    set_target_properties(${target_name} PROPERTIES
        IMPORTED_LOCATION "${library_path}"
        INTERFACE_INCLUDE_DIRECTORIES "${FFMPEG_INCLUDE_DIR}")
endfunction()

import_ffmpeg_library(FFmpeg::avcodec avcodec)
import_ffmpeg_library(FFmpeg::avformat avformat)
import_ffmpeg_library(FFmpeg::avutil avutil)
import_ffmpeg_library(FFmpeg::swscale swscale)
import_ffmpeg_library(FFmpeg::swresample swresample)

juce_add_plugin(Nocap3
    COMPANY_NAME "NoCap"
    COMPANY_WEBSITE "https://example.com"
    COMPANY_EMAIL "support@example.com"
    BUNDLE_ID "com.nocapvideo.nocap3"
    PLUGIN_MANUFACTURER_CODE Nocp
    PLUGIN_CODE NCV3
    FORMATS VST3
    PRODUCT_NAME "Nocap3"
    IS_SYNTH FALSE
    NEEDS_MIDI_INPUT FALSE
    NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS FALSE
    COPY_PLUGIN_AFTER_BUILD FALSE
)

juce_generate_juce_header(Nocap3)

target_sources(Nocap3
    PRIVATE
        Source/PluginEditor.cpp
        Source/PluginEditor.h
        Source/PluginProcessor.cpp
        Source/PluginProcessor.h
        Source/TransportSync.cpp
        Source/TransportSync.h
        Source/VideoDecoder.cpp
        Source/VideoDecoder.h
        Source/VideoFrame.h
)

target_compile_definitions(Nocap3
    PRIVATE
        JUCE_WEB_BROWSER=0
        JUCE_USE_CURL=0
        JUCE_VST3_CAN_REPLACE_VST2=0
)

target_include_directories(Nocap3
    PRIVATE
        "${CMAKE_CURRENT_SOURCE_DIR}/Source"
        "${FFMPEG_INCLUDE_DIR}"
)

target_link_directories(Nocap3
    PRIVATE
        "${FFMPEG_LIBRARY_DIR}"
)

target_link_libraries(Nocap3
    PRIVATE
        FFmpeg::avcodec
        FFmpeg::avformat
        FFmpeg::avutil
        FFmpeg::swscale
        FFmpeg::swresample
        juce::juce_audio_basics
        juce::juce_audio_processors
        juce::juce_audio_utils
        juce::juce_core
        juce::juce_data_structures
        juce::juce_events
        juce::juce_graphics
        juce::juce_gui_basics
        juce::juce_gui_extra
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags
        juce::juce_recommended_warning_flags
)

if(MSVC)
    target_compile_options(Nocap3 PRIVATE /permissive- /Zc:__cplusplus)
endif()

message(STATUS "Using FFMPEG_ROOT=${FFMPEG_ROOT}")
message(STATUS "Remember to make the FFmpeg DLLs from ${FFMPEG_BIN_DIR} available at runtime.")
