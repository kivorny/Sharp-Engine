cmake_minimum_required(VERSION 3.16)
project(SharpEngine LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# Enable compiler warnings
if(MSVC)
    add_compile_options(/W4)
else()
    add_compile_options(-Wall -Wextra -Wpedantic)
endif()

# Include directories
include_directories(${CMAKE_CURRENT_SOURCE_DIR})

# Engine 2D Library
file(GLOB_RECURSE ENGINE_2D_SOURCES
    "Engine/2D/*.cpp"
)
file(GLOB_RECURSE ENGINE_2D_HEADERS
    "Engine/2D/*.hpp"
)

find_package(X11 QUIET)

add_library(Engine2D STATIC ${ENGINE_2D_SOURCES} ${ENGINE_2D_HEADERS})
target_include_directories(Engine2D PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})

if(X11_FOUND)
    target_compile_definitions(Engine2D PUBLIC SHARP_HAS_X11=1)
    if(TARGET X11::X11)
        target_link_libraries(Engine2D PUBLIC X11::X11)
    else()
        target_link_libraries(Engine2D PUBLIC ${X11_LIBRARIES})
    endif()
endif()

# Examples
add_executable(SharpEngineSandbox2D examples/sandbox2d.cpp)
target_link_libraries(SharpEngineSandbox2D PRIVATE Engine2D)
if(X11_FOUND)
    if(TARGET X11::X11)
        target_link_libraries(SharpEngineSandbox2D PRIVATE X11::X11)
    else()
        target_link_libraries(SharpEngineSandbox2D PRIVATE ${X11_LIBRARIES})
    endif()
endif()

# Tests
enable_testing()

file(GLOB_RECURSE TEST_SOURCES
    "tests/*.cpp"
)

if(TEST_SOURCES)
    add_executable(SharpEngineTests ${TEST_SOURCES})
    target_link_libraries(SharpEngineTests PRIVATE Engine2D)
    if(X11_FOUND)
        if(TARGET X11::X11)
            target_link_libraries(SharpEngineTests PRIVATE X11::X11)
        else()
            target_link_libraries(SharpEngineTests PRIVATE ${X11_LIBRARIES})
        endif()
    endif()
    add_test(NAME AllTests COMMAND SharpEngineTests)
endif()
