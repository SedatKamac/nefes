cmake_minimum_required(VERSION 3.22)
project(Nefes VERSION 0.1.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_POSITION_INDEPENDENT_CODE ON)
if(NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE Release)
endif()

option(NEFES_BUILD_PLUGIN "Build the VST3 and standalone (needs JUCE)" ON)
option(NEFES_BUILD_TESTS "Build the unit tests (needs GoogleTest)" ON)
option(NEFES_BUILD_TOOLS "Build the offline renderer and the VST3 host check" OFF)
option(NEFES_SANITIZE "Build with address and undefined behaviour sanitizers" OFF)
set(NEFES_JUCE_DIR "${CMAKE_CURRENT_SOURCE_DIR}/external/JUCE" CACHE PATH "JUCE 9 checkout")

if(MSVC)
    # Turkish text in the sources, and no separate Visual C++ runtime to install (also matters under Wine).
    add_compile_options(/utf-8)
    set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
endif()

if(NEFES_SANITIZE)
    add_compile_options(-fsanitize=address,undefined -fno-omit-frame-pointer)
    add_link_options(-fsanitize=address,undefined)
endif()

# Sound engine and text assistant: plain C++, no JUCE.
file(GLOB NEFES_CORE_SOURCES CONFIGURE_DEPENDS src/dsp/*.cpp src/assist/*.cpp)
add_library(nefes_core STATIC ${NEFES_CORE_SOURCES})
target_include_directories(nefes_core PUBLIC src)
target_compile_options(nefes_core PRIVATE $<$<CXX_COMPILER_ID:GNU,Clang>:-Wall -Wextra -Wshadow>)

if(NEFES_BUILD_TESTS)
    enable_testing()
    find_package(GTest QUIET)
    if(NOT GTest_FOUND)
        include(FetchContent)
        FetchContent_Declare(googletest URL https://github.com/google/googletest/archive/refs/tags/v1.17.0.zip)
        FetchContent_MakeAvailable(googletest)
    endif()
    include(GoogleTest)
    file(GLOB NEFES_TEST_SOURCES CONFIGURE_DEPENDS tests/test_*.cpp)
    add_executable(nefes_tests ${NEFES_TEST_SOURCES})
    target_link_libraries(nefes_tests PRIVATE nefes_core GTest::gtest GTest::gtest_main)
    gtest_discover_tests(nefes_tests DISCOVERY_TIMEOUT 60)
endif()

if(NEFES_BUILD_PLUGIN)
    add_subdirectory("${NEFES_JUCE_DIR}" juce EXCLUDE_FROM_ALL)

    juce_add_plugin(Nefes
        PRODUCT_NAME "Nefes"
        COMPANY_NAME "Nefes Audio"
        BUNDLE_ID "org.nefes.vocal"
        PLUGIN_MANUFACTURER_CODE Nfes
        PLUGIN_CODE Nvoc
        FORMATS VST3 Standalone
        VST3_CATEGORIES Fx "Pitch Shift" Dynamics
        IS_SYNTH FALSE
        NEEDS_MIDI_INPUT FALSE
        NEEDS_MIDI_OUTPUT FALSE
        MICROPHONE_PERMISSION_ENABLED TRUE
        COPY_PLUGIN_AFTER_BUILD FALSE)

    file(GLOB NEFES_PLUGIN_SOURCES CONFIGURE_DEPENDS src/plugin/*.cpp src/plugin/ui/*.cpp)
    target_sources(Nefes PRIVATE ${NEFES_PLUGIN_SOURCES})
    juce_add_binary_data(nefes_fonts HEADER_NAME NefesFonts.h NAMESPACE NefesFonts
        SOURCES resources/fonts/LiberationSans-Regular.ttf resources/fonts/LiberationSans-Bold.ttf)
    target_compile_definitions(Nefes PUBLIC
        JUCE_WEB_BROWSER=0
        JUCE_USE_CURL=0
        JUCE_VST3_CAN_REPLACE_VST2=0
        JUCE_DISPLAY_SPLASH_SCREEN=0)
    target_link_libraries(Nefes
        PRIVATE nefes_core nefes_fonts juce::juce_audio_utils juce::juce_audio_processors juce::juce_gui_basics
        PUBLIC juce::juce_recommended_config_flags juce::juce_recommended_warning_flags)

    if(NEFES_BUILD_TOOLS)
        # Renders a WAV file through the plugin, or takes screenshots of the editor.
        add_executable(nefes_render tools/nefes_render.cpp)
        target_link_libraries(nefes_render PRIVATE Nefes nefes_core juce::juce_audio_utils)
        target_include_directories(nefes_render PRIVATE src
            $<TARGET_PROPERTY:Nefes,INCLUDE_DIRECTORIES>)

        # Loads the finished VST3 the way a DAW does.
        juce_add_console_app(nefes_hostcheck PRODUCT_NAME "nefes_hostcheck")
        target_sources(nefes_hostcheck PRIVATE tools/nefes_hostcheck.cpp)
        target_compile_definitions(nefes_hostcheck PRIVATE
            JUCE_PLUGINHOST_VST3=1 JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0)
        target_link_libraries(nefes_hostcheck
            PRIVATE juce::juce_audio_processors juce::juce_recommended_config_flags)
    endif()
endif()
