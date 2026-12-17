cmake_minimum_required(VERSION 3.16)
project(SharpEngine LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

find_program(CARGO_EXECUTABLE cargo)
if(NOT CARGO_EXECUTABLE)
    message(FATAL_ERROR "Rust Cargo is required to build Sharp Engine's Rust core.")
endif()

set(RUST_TARGET_DIR "${CMAKE_BINARY_DIR}/cargo")
set(RUST_BUILD_ARGS build --manifest-path
    "${CMAKE_CURRENT_SOURCE_DIR}/Engine/RustCore/Cargo.toml" --release
    --target-dir "${RUST_TARGET_DIR}")
set(RUST_BUILD_ENV)
if(ANDROID)
    if(NOT ANDROID_ABI STREQUAL "arm64-v8a")
        message(FATAL_ERROR "The Rust core currently supports Android arm64-v8a only.")
    endif()
    set(RUST_ANDROID_NDK "${CMAKE_ANDROID_NDK}")
    if(NOT RUST_ANDROID_NDK)
        set(RUST_ANDROID_NDK "${ANDROID_NDK}")
    endif()
    if(NOT RUST_ANDROID_NDK)
        message(FATAL_ERROR "CMAKE_ANDROID_NDK is required to cross-compile the Rust core.")
    endif()
    set(RUST_TARGET "aarch64-linux-android")
    set(RUST_LINKER
        "${RUST_ANDROID_NDK}/toolchains/llvm/prebuilt/linux-x86_64/bin/aarch64-linux-android${CMAKE_SYSTEM_VERSION}-clang")
    list(APPEND RUST_BUILD_ARGS --target "${RUST_TARGET}")
    list(APPEND RUST_BUILD_ENV
        "CARGO_TARGET_AARCH64_LINUX_ANDROID_LINKER=${RUST_LINKER}")
else()
    set(RUST_TARGET "${CMAKE_HOST_SYSTEM_PROCESSOR}-unknown-linux-gnu")
endif()

if(MSVC)
    set(RUST_LIBRARY "${RUST_TARGET_DIR}/release/sharp_rust_core.lib")
else()
    if(ANDROID)
        set(RUST_LIBRARY "${RUST_TARGET_DIR}/${RUST_TARGET}/release/libsharp_rust_core.a")
    else()
        set(RUST_LIBRARY "${RUST_TARGET_DIR}/release/libsharp_rust_core.a")
    endif()
endif()

add_custom_command(
    OUTPUT "${RUST_LIBRARY}"
    COMMAND ${CMAKE_COMMAND} -E env ${RUST_BUILD_ENV}
        "${CARGO_EXECUTABLE}" ${RUST_BUILD_ARGS}
    DEPENDS
        Engine/RustCore/Cargo.toml
        Engine/RustCore/Cargo.lock
        Engine/RustCore/src/lib.rs
    WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}"
    COMMENT "Building Sharp Engine Rust core"
    VERBATIM
)
add_custom_target(sharp_rust_core_build DEPENDS "${RUST_LIBRARY}")
add_library(SharpRustCore STATIC IMPORTED GLOBAL)
set_target_properties(SharpRustCore PROPERTIES IMPORTED_LOCATION "${RUST_LIBRARY}")

# Enable compiler warnings
if(MSVC)
    add_compile_options(/W4)
else()
    add_compile_options(-Wall -Wextra -Wpedantic)
endif()

# Include directories
include_directories(${CMAKE_CURRENT_SOURCE_DIR})

# Engine 2D Library
file(GLOB_RECURSE ENGINE_2D_SOURCES CONFIGURE_DEPENDS
    "Engine/2D/*.cpp"
    "Engine/Platform/*.cpp"
    "Engine/Scene/*.cpp"
)
file(GLOB_RECURSE ENGINE_2D_HEADERS CONFIGURE_DEPENDS
    "Engine/2D/*.hpp"
    "Engine/Platform/*.hpp"
    "Engine/Scene/*.hpp"
)

# Engine 3D Library
file(GLOB_RECURSE ENGINE_3D_SOURCES CONFIGURE_DEPENDS
    "Engine/3D/*.cpp"
)
file(GLOB_RECURSE ENGINE_3D_HEADERS CONFIGURE_DEPENDS
    "Engine/3D/*.hpp"
)

# Functions Library
file(GLOB_RECURSE FUNCTIONS_SOURCES CONFIGURE_DEPENDS
    "Functions/*.cpp"
)
file(GLOB_RECURSE FUNCTIONS_HEADERS CONFIGURE_DEPENDS
    "Functions/*.hpp"
)

# Scripting Library (linguagem .sharp)
file(GLOB_RECURSE SHSCRIPTS_SOURCES CONFIGURE_DEPENDS
    "Engine/Scripting/ShScripts/*.cpp"
)
file(GLOB_RECURSE SHSCRIPTS_HEADERS CONFIGURE_DEPENDS
    "Engine/Scripting/ShScripts/*.hpp"
)

# Interface Library (Dear ImGui + Software Renderer + MainView + EditorView)
file(GLOB INTERFACE_MAIN_SOURCES CONFIGURE_DEPENDS "Interface/Main/*.cpp")
file(GLOB INTERFACE_SPLASH_SOURCES CONFIGURE_DEPENDS "Interface/Splash/*.cpp")
file(GLOB INTERFACE_EDITOR_SOURCES CONFIGURE_DEPENDS "Interface/Editor/*.cpp")
list(REMOVE_ITEM INTERFACE_EDITOR_SOURCES
    "${CMAKE_CURRENT_SOURCE_DIR}/Interface/Editor/WorldStreaming.cpp"
)
file(GLOB INTERFACE_RENDERER_SOURCES CONFIGURE_DEPENDS "Interface/Renderer/*.cpp")
file(GLOB INTERFACE_FONTS_SOURCES CONFIGURE_DEPENDS "Interface/Fonts/*.cpp")
file(GLOB INTERFACE_ICONS_SOURCES CONFIGURE_DEPENDS "Interface/Icons/*.cpp")
file(GLOB INTERFACE_IMGUI_SOURCES CONFIGURE_DEPENDS "Interface/ThirdParty/imgui/*.cpp")

set(INTERFACE_SOURCES
    ${INTERFACE_MAIN_SOURCES}
    ${INTERFACE_SPLASH_SOURCES}
    ${INTERFACE_EDITOR_SOURCES}
    ${INTERFACE_RENDERER_SOURCES}
    ${INTERFACE_FONTS_SOURCES}
    ${INTERFACE_ICONS_SOURCES}
    ${INTERFACE_IMGUI_SOURCES}
)
file(GLOB_RECURSE INTERFACE_HEADERS CONFIGURE_DEPENDS
    "Interface/*.hpp"
)

find_package(X11 QUIET)
set(NANOSVG_INCLUDE_DIR "${CMAKE_CURRENT_SOURCE_DIR}/Engine/Vendor/nanosvg")

add_library(Engine2D STATIC ${ENGINE_2D_SOURCES} ${ENGINE_2D_HEADERS})
target_include_directories(Engine2D PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})

add_library(Engine3D STATIC ${ENGINE_3D_SOURCES} ${ENGINE_3D_HEADERS})
target_include_directories(Engine3D PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}
)
add_dependencies(Engine3D sharp_rust_core_build)
target_link_libraries(Engine3D PUBLIC Engine2D SharpRustCore)
if(ANDROID)
    target_link_libraries(Engine3D PUBLIC log dl m)
elseif(UNIX AND NOT APPLE)
    target_link_libraries(Engine3D PUBLIC dl pthread m)
endif()

add_library(Functions STATIC ${FUNCTIONS_SOURCES} ${FUNCTIONS_HEADERS})
target_include_directories(Functions PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_compile_definitions(Functions PRIVATE SHARP_ENGINE_SOURCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}")

add_library(ShScripts STATIC ${SHSCRIPTS_SOURCES} ${SHSCRIPTS_HEADERS})
target_include_directories(ShScripts PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(Functions PUBLIC ShScripts Engine2D z)
# Quando os Bindings forem implementados, descomentar:
# target_link_libraries(ShScripts PUBLIC Engine2D Engine3D)

add_library(SharpWorldStreaming STATIC EXCLUDE_FROM_ALL Interface/Editor/WorldStreaming.cpp)
target_include_directories(SharpWorldStreaming PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(SharpWorldStreaming PUBLIC Engine3D)

add_library(Interface STATIC ${INTERFACE_SOURCES} ${INTERFACE_HEADERS})
target_include_directories(Interface PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}
    ${CMAKE_CURRENT_SOURCE_DIR}/Interface/ThirdParty/imgui
    ${CMAKE_CURRENT_SOURCE_DIR}/Interface/ThirdParty/imgui/backends
    PRIVATE ${NANOSVG_INCLUDE_DIR}
)
target_compile_definitions(Interface PRIVATE SHARP_ENGINE_SOURCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}")
target_link_libraries(Interface PUBLIC Engine2D Engine3D Functions SharpWorldStreaming)

if(X11_FOUND)
    target_compile_definitions(Engine2D PUBLIC SHARP_HAS_X11=1)
    if(TARGET X11::X11)
        target_link_libraries(Engine2D PUBLIC X11::X11)
    else()
        target_link_libraries(Engine2D PUBLIC ${X11_LIBRARIES})
    endif()
endif()

if(ANDROID)
    # Android Platform Library and Native App Glue
    include_directories(${ANDROID_NDK}/sources/android/native_app_glue)
    add_library(native_app_glue STATIC
        ${ANDROID_NDK}/sources/android/native_app_glue/android_native_app_glue.c
    )
    target_include_directories(native_app_glue PUBLIC ${ANDROID_NDK}/sources/android/native_app_glue)

    # Sharp Engine Android NativeActivity Shared Library
    add_library(sharp_engine SHARED
        Platform/Android/AndroidWindow.cpp
        Platform/Android/AndroidWindow.hpp
        Interface/ThirdParty/imgui/backends/imgui_impl_opengl3.cpp
        Interface/ThirdParty/imgui/backends/imgui_impl_opengl3.h
        Interface/ThirdParty/imgui/backends/imgui_impl_android.cpp
        Interface/ThirdParty/imgui/backends/imgui_impl_android.h
    )
    target_include_directories(sharp_engine PUBLIC
        ${CMAKE_CURRENT_SOURCE_DIR}
        ${CMAKE_CURRENT_SOURCE_DIR}/Interface/ThirdParty/imgui
        ${CMAKE_CURRENT_SOURCE_DIR}/Interface/ThirdParty/imgui/backends
        ${ANDROID_NDK}/sources/android/native_app_glue
    )
    target_link_libraries(sharp_engine PRIVATE
        -Wl,-u,ANativeActivity_onCreate
        native_app_glue
        Engine2D
        Engine3D
        Functions
        ShScripts
        Interface
        EGL
        GLESv3
        android
        log
    )
else()
    # Desktop Examples
    add_executable(SharpEngineSandbox2D examples/sandbox2d.cpp)
    target_link_libraries(SharpEngineSandbox2D PRIVATE Engine2D Engine3D)
    if(X11_FOUND)
        if(TARGET X11::X11)
            target_link_libraries(SharpEngineSandbox2D PRIVATE X11::X11)
        else()
            target_link_libraries(SharpEngineSandbox2D PRIVATE ${X11_LIBRARIES})
        endif()
    endif()

    add_executable(SharpEngineProjectHub examples/project_hub.cpp)
    target_link_libraries(SharpEngineProjectHub PRIVATE Interface Functions Engine2D)
    if(X11_FOUND)
        if(TARGET X11::X11)
            target_link_libraries(SharpEngineProjectHub PRIVATE X11::X11)
        else()
            target_link_libraries(SharpEngineProjectHub PRIVATE ${X11_LIBRARIES})
        endif()
    endif()

    add_executable(SharpEngineApp examples/sharp_engine_app.cpp)
    target_link_libraries(SharpEngineApp PRIVATE Interface Functions Engine2D ShScripts)
    if(X11_FOUND)
        if(TARGET X11::X11)
            target_link_libraries(SharpEngineApp PRIVATE X11::X11)
        else()
            target_link_libraries(SharpEngineApp PRIVATE ${X11_LIBRARIES})
        endif()
    endif()

    # Desktop Tests
    enable_testing()

    add_executable(SharpEngineTests2D tests/test_engine2d.cpp)
    target_link_libraries(SharpEngineTests2D PRIVATE Engine2D Engine3D)
    if(X11_FOUND)
        if(TARGET X11::X11)
            target_link_libraries(SharpEngineTests2D PRIVATE X11::X11)
        else()
            target_link_libraries(SharpEngineTests2D PRIVATE ${X11_LIBRARIES})
        endif()
    endif()

    add_executable(SharpEngineTests3D tests/test_engine3d.cpp)
    target_link_libraries(SharpEngineTests3D PRIVATE Engine2D Engine3D)
    if(X11_FOUND)
        if(TARGET X11::X11)
            target_link_libraries(SharpEngineTests3D PRIVATE X11::X11)
        else()
            target_link_libraries(SharpEngineTests3D PRIVATE ${X11_LIBRARIES})
        endif()
    endif()

    add_executable(SharpEngineTests tests/test_engine2d.cpp tests/test_engine3d.cpp)
    target_compile_definitions(SharpEngineTests PRIVATE SHARP_COMBINED_TESTS=1)
    target_link_libraries(SharpEngineTests PRIVATE Engine2D Engine3D)
    if(X11_FOUND)
        if(TARGET X11::X11)
            target_link_libraries(SharpEngineTests PRIVATE X11::X11)
        else()
            target_link_libraries(SharpEngineTests PRIVATE ${X11_LIBRARIES})
        endif()
    endif()

    add_executable(SharpEngineTestsMain tests/test_main_hub.cpp)
    target_link_libraries(SharpEngineTestsMain PRIVATE Interface Functions Engine2D)
    if(X11_FOUND)
        if(TARGET X11::X11)
            target_link_libraries(SharpEngineTestsMain PRIVATE X11::X11)
        else()
            target_link_libraries(SharpEngineTestsMain PRIVATE ${X11_LIBRARIES})
        endif()
    endif()

    add_executable(SharpEngineTestsSplash tests/test_splash_and_transitions.cpp)
    target_link_libraries(SharpEngineTestsSplash PRIVATE Interface Functions Engine2D)
    if(X11_FOUND)
        if(TARGET X11::X11)
            target_link_libraries(SharpEngineTestsSplash PRIVATE X11::X11)
        else()
            target_link_libraries(SharpEngineTestsSplash PRIVATE ${X11_LIBRARIES})
        endif()
    endif()

    add_executable(SharpEngineTestsEditor tests/test_editor.cpp)
    target_compile_definitions(SharpEngineTestsEditor PRIVATE SHARP_TEST_FULL_EDITOR=1)
    target_link_libraries(SharpEngineTestsEditor PRIVATE Interface Functions Engine2D Engine3D)
    if(X11_FOUND)
        if(TARGET X11::X11)
            target_link_libraries(SharpEngineTestsEditor PRIVATE X11::X11)
        else()
            target_link_libraries(SharpEngineTestsEditor PRIVATE ${X11_LIBRARIES})
        endif()
    endif()

    add_executable(SharpEngineTestsEditorMobile tests/test_editor_mobile.cpp)
    target_link_libraries(SharpEngineTestsEditorMobile PRIVATE Interface Functions Engine2D Engine3D)
    if(X11_FOUND)
        if(TARGET X11::X11)
            target_link_libraries(SharpEngineTestsEditorMobile PRIVATE X11::X11)
        else()
            target_link_libraries(SharpEngineTestsEditorMobile PRIVATE ${X11_LIBRARIES})
        endif()
    endif()

    add_executable(SharpEngineTestsShScripts tests/test_shscripts.cpp)
    target_link_libraries(SharpEngineTestsShScripts PRIVATE ShScripts)

    add_executable(SharpEngineTestsExport tests/test_export.cpp)
    target_link_libraries(SharpEngineTestsExport PRIVATE Functions Engine2D)

    add_test(NAME AllTests COMMAND SharpEngineTests)
    set_tests_properties(AllTests PROPERTIES WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}")

    add_test(NAME Engine2DTests COMMAND SharpEngineTests2D)
    set_tests_properties(Engine2DTests PROPERTIES WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}")

    add_test(NAME Engine3DTests COMMAND SharpEngineTests3D)
    set_tests_properties(Engine3DTests PROPERTIES WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}")

    add_test(NAME MainHubTests COMMAND SharpEngineTestsMain)
    set_tests_properties(MainHubTests PROPERTIES WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}")

    add_test(NAME SplashAndTransitionsTests COMMAND SharpEngineTestsSplash)
    set_tests_properties(SplashAndTransitionsTests PROPERTIES WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}")

    add_test(NAME EditorTests COMMAND SharpEngineTestsEditor)
    set_tests_properties(EditorTests PROPERTIES WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}")

    add_test(NAME EditorMobileTests COMMAND SharpEngineTestsEditorMobile)
    set_tests_properties(EditorMobileTests PROPERTIES WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}")

    add_test(NAME ShScriptsTests COMMAND SharpEngineTestsShScripts)
    set_tests_properties(ShScriptsTests PROPERTIES WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}")

    add_test(NAME ExportTests COMMAND SharpEngineTestsExport)
    set_tests_properties(ExportTests PROPERTIES WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}")
endif()
