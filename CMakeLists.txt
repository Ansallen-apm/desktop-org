cmake_minimum_required(VERSION 3.16)
project(DesktopOrg VERSION 2.0.0 LANGUAGES CXX)

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE Release CACHE STRING "" FORCE)  # single-config generators would otherwise build unoptimised
endif()
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
option(DESKTOPORG_TESTS "Build tests" ON)

if(MSVC)
    add_compile_options(/W4 /utf-8 /permissive- /guard:cf /Zi)
    # Control-flow guard and shadow-stack compatibility; symbols in a separate .pdb so crash reports can be read.
    add_link_options(/guard:cf /CETCOMPAT /DEBUG /OPT:REF /OPT:ICF)
    set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")  # single-file exe
    set(gtest_force_shared_crt OFF CACHE BOOL "" FORCE)
else()
    add_compile_options(-Wall -Wextra)
endif()

# Platform-independent logic
add_library(desktoporg_core STATIC
    src/core/rules.cpp src/core/sort_planner.cpp src/core/config_format.cpp src/core/zone_editor.cpp
    src/core/desktop_ops.cpp src/core/app_logic.cpp src/core/ui_text.cpp)
target_include_directories(desktoporg_core PUBLIC src/core)

if(WIN32)
    enable_language(RC)
    add_library(desktoporg_win STATIC
        src/win/desktop_view.cpp src/win/backdrop.cpp src/win/zone_painter.cpp
        src/win/config_store.cpp src/win/dialogs.cpp src/win/edit_window.cpp src/win/screen.cpp src/win/autostart.cpp)
    target_include_directories(desktoporg_win PUBLIC src/win res)
    target_compile_definitions(desktoporg_win PUBLIC UNICODE _UNICODE NOMINMAX WIN32_LEAN_AND_MEAN
        _WIN32_WINNT=0x0A00 WINVER=0x0A00 NTDDI_VERSION=0x0A000006 DESKTOPORG_VERSION="${PROJECT_VERSION}"
        VER_MAJOR=${PROJECT_VERSION_MAJOR} VER_MINOR=${PROJECT_VERSION_MINOR} VER_PATCH=${PROJECT_VERSION_PATCH})
    target_link_libraries(desktoporg_win PUBLIC desktoporg_core
        user32 gdi32 shell32 shlwapi ole32 oleaut32 uuid comctl32 comdlg32 advapi32 shcore)

    add_executable(DesktopOrg WIN32 src/win/main.cpp res/app.rc)
    target_link_libraries(DesktopOrg PRIVATE desktoporg_win)
    if(MSVC)
        target_link_options(DesktopOrg PRIVATE /MANIFEST:NO)  # res/app.rc embeds our own
    else()
        target_link_options(DesktopOrg PRIVATE -static)
    endif()
endif()

if(DESKTOPORG_TESTS)
    enable_testing()
    include(FetchContent)
    FetchContent_Declare(googletest
        URL https://github.com/google/googletest/archive/refs/tags/v1.14.0.zip
        URL_HASH SHA256=1f357c27ca988c3f7c6b4bf68a9395005ac6761f034046e9dde0896e3aba00e4
        DOWNLOAD_EXTRACT_TIMESTAMP TRUE)
    FetchContent_MakeAvailable(googletest)

    add_executable(core_tests tests/core/test_rules.cpp tests/core/test_config.cpp tests/core/test_planner.cpp
        tests/core/test_editor.cpp tests/core/test_desktop_ops.cpp tests/core/test_app_logic.cpp)
    target_link_libraries(core_tests PRIVATE desktoporg_core gtest_main)
    add_test(NAME core COMMAND core_tests)

    if(WIN32)
        add_executable(win_tests tests/win_tests.cpp)
        target_link_libraries(win_tests PRIVATE desktoporg_win gtest_main)
        add_test(NAME win COMMAND win_tests)
        # Needs a real Explorer desktop, so it is run explicitly rather than through ctest.
        add_executable(desktop_check tests/desktop_check.cpp res/app.rc)
        target_link_libraries(desktop_check PRIVATE desktoporg_win)
        if(MSVC)
            target_link_options(desktop_check PRIVATE /MANIFEST:NO)
        else()
            target_link_options(core_tests PRIVATE -static)
            target_link_options(win_tests PRIVATE -static)
            target_link_options(desktop_check PRIVATE -static)
        endif()
    endif()
endif()
