cmake_minimum_required(VERSION 3.22)
project(ismel_juce_example VERSION 0.1.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

if(MSVC)
    # Otherwise read in the system code page.
    add_compile_options(/utf-8)
endif()

# To build with a copy of your own: -DFETCHCONTENT_SOURCE_DIR_JUCE=<folder>
include(FetchContent)
FetchContent_Declare(juce
    GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
    GIT_TAG 9.0.7
    GIT_SHALLOW ON)
FetchContent_MakeAvailable(juce)

set(ISMEL_DIR ${CMAKE_CURRENT_SOURCE_DIR}/../..)
add_subdirectory(${ISMEL_DIR} ismel)

juce_add_gui_app(IsmelExample PRODUCT_NAME "ISMEL Example")

juce_add_binary_data(IsmelExampleData SOURCES
    ${ISMEL_DIR}/flutter/fonts/Bravura.otf
    ${ISMEL_DIR}/flutter/example/assets/auld_lang_syne.musicxml)

target_sources(IsmelExample PRIVATE
    Main.cpp
    PlayedMeasures.cpp
    ScoreComponent.cpp
    ScoreViewport.cpp)

target_compile_definitions(IsmelExample PRIVATE
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_APPLICATION_NAME_STRING="$<TARGET_PROPERTY:IsmelExample,JUCE_PRODUCT_NAME>"
    JUCE_APPLICATION_VERSION_STRING="$<TARGET_PROPERTY:IsmelExample,JUCE_VERSION>")

target_link_libraries(IsmelExample PRIVATE
    IsmelExampleData
    ismel
    juce::juce_gui_extra
    juce::juce_recommended_config_flags
    juce::juce_recommended_warning_flags)
