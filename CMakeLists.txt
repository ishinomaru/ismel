cmake_minimum_required(VERSION 3.18)
project(ismel VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

option(ISMEL_ASAN "Build with AddressSanitizer" OFF)
if(ISMEL_ASAN)
    if(MSVC)
        add_compile_options(/fsanitize=address /Zi)
        add_link_options(/INCREMENTAL:NO)
    else()
        add_compile_options(-fsanitize=address,undefined
                            -fno-sanitize-recover=undefined
                            -fno-omit-frame-pointer -g)
        add_link_options(-fsanitize=address,undefined)
    endif()
endif()

if(MSVC)
    # Otherwise read in the system code page.
    add_compile_options(/utf-8)
endif()

add_library(ismel_pugixml STATIC third_party/pugixml/pugixml.cpp)
target_include_directories(ismel_pugixml SYSTEM PUBLIC third_party/pugixml)
# Halves what a score takes. All that includes its header must agree on it.
target_compile_definitions(ismel_pugixml PUBLIC PUGIXML_COMPACT)

add_library(ismel STATIC
    src/c_api.cpp
    src/edit.cpp
    src/engraving.cpp
    src/layout.cpp
    src/marks.cpp
    src/order.cpp
    src/playback.cpp
    src/rational.cpp
    src/score.cpp
    src/spacing.cpp
    src/transpose.cpp
    src/unroll.cpp
)
target_include_directories(ismel PUBLIC include PRIVATE src)
target_compile_features(ismel PUBLIC cxx_std_17)
target_link_libraries(ismel PRIVATE ismel_pugixml)

# It may go into a shared library.
set_target_properties(ismel ismel_pugixml PROPERTIES
                      POSITION_INDEPENDENT_CODE ON)

if(CMAKE_SOURCE_DIR STREQUAL CMAKE_CURRENT_SOURCE_DIR)
    if(MSVC)
        # C4062: an enumerator that a switch leaves out.
        set(ISMEL_WARNINGS /W4 /WX /w34062)
    else()
        set(ISMEL_WARNINGS -Wall -Wextra -Wpedantic -Werror)
    endif()
    target_compile_options(ismel PRIVATE ${ISMEL_WARNINGS})
    foreach(tool render_svg digest)
        add_executable(${tool} tools/${tool}.cpp)
        target_link_libraries(${tool} PRIVATE ismel)
        target_compile_options(${tool} PRIVATE ${ISMEL_WARNINGS})
    endforeach()
    enable_testing()
    add_subdirectory(tests)
endif()
