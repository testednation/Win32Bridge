cmake_minimum_required(VERSION 3.16)
project(Win32Bridge VERSION 3.0.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

if(MSVC)
    # Statically link MSVC runtime across ALL targets so zero vcruntime DLLs are required
    set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
endif()

option(W32B_BUILD_TESTS "Build cross-platform core unit tests" ON)
option(W32B_WINXP_TARGET "Target Windows XP SP3 subsystem 5.01 (32-bit MinGW)" OFF)

# ==============================================================================
# Core cross-platform static library
# Builds on Linux (for unit tests) and Windows (MinGW / MSVC)
# ==============================================================================
add_library(w32b_core STATIC
    src/core/uri.cpp
    src/core/routes.cpp
    src/core/config.cpp
    src/core/wifi_xml.cpp
    src/core/uwp_manager.cpp
    src/core/shells.cpp
    src/core/profile.cpp
    src/core/snapshot.cpp
)
target_include_directories(w32b_core PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}/include
)

if(MSVC)
    target_compile_options(w32b_core PRIVATE /W4 /utf-8 /EHsc)
    target_compile_definitions(w32b_core PUBLIC _CRT_SECURE_NO_WARNINGS)
else()
    target_compile_options(w32b_core PRIVATE -Wall -Wextra -Wpedantic)
endif()

# ==============================================================================
# Cross-platform unit tests (runs on Linux host & Windows)
# ==============================================================================
if(W32B_BUILD_TESTS)
    enable_testing()
    add_executable(w32b_tests tests/test_core.cpp)
    target_link_libraries(w32b_tests PRIVATE w32b_core)
    if(MINGW)
        target_link_options(w32b_tests PRIVATE -static -static-libgcc -static-libstdc++)
    endif()
    add_test(NAME core_tests COMMAND w32b_tests)
endif()

# ==============================================================================
# Windows-only targets: msdispatch.exe + Win32Bridge.exe
# Zero external runtime dependencies: links ONLY stock Windows system DLLs
# ==============================================================================
if(WIN32)
    add_compile_definitions(
        UNICODE
        _UNICODE
        WIN32_LEAN_AND_MEAN
        NOMINMAX
        _WIN32_WINNT=0x0601
        WINVER=0x0601
        W32B_VERSION_STRING="${PROJECT_VERSION}"
    )

    if(MSVC)
        add_compile_options(/W3 /utf-8 /EHsc)
    elseif(MINGW)
        add_compile_options(-Wall -Wextra -Wno-unused-parameter -Wno-cast-function-type $<$<COMPILE_LANGUAGE:CXX>:-fno-exceptions>)
        if(W32B_WINXP_TARGET)
            add_compile_options($<$<COMPILE_LANGUAGE:CXX>:-fno-threadsafe-statics>)
            target_compile_options(w32b_core PRIVATE $<$<COMPILE_LANGUAGE:CXX>:-fno-threadsafe-statics>)
        endif()
    endif()

    set(W32B_MINGW_LINK_FLAGS -municode -static -static-libgcc -static-libstdc++ -Wl,--gc-sections)
    set(W32B_XP_SHIM_SRC "")
    if(W32B_WINXP_TARGET AND MINGW)
        list(APPEND W32B_MINGW_LINK_FLAGS -Wl,--subsystem,windows:5.01)
        set(W32B_XP_SHIM_SRC src/win32/xp_gthr_cond.c)
    endif()

    # Shared Win32 platform & registry library
    add_library(w32b_win32 STATIC
        src/win32/win32_ui.cpp
        src/win32/registry.cpp
    )
    target_link_libraries(w32b_win32 PUBLIC w32b_core)
    target_link_libraries(w32b_win32 PUBLIC
        kernel32 user32 gdi32 advapi32 shell32 shlwapi comctl32 comdlg32 ole32 oleaut32 uuid
    )

    # --------------------------------------------------------------------------
    # 1. msdispatch.exe: Ultra-lightweight protocol router + CLI manager
    # --------------------------------------------------------------------------
    add_executable(msdispatch WIN32
        src/dispatch/msdispatch.cpp
        ${W32B_XP_SHIM_SRC}
        resources/win32bridge.rc
    )
    target_link_libraries(msdispatch PRIVATE w32b_win32)
    if(MINGW)
        target_link_options(msdispatch PRIVATE ${W32B_MINGW_LINK_FLAGS})
    elseif(MSVC)
        target_link_options(msdispatch PRIVATE /ENTRY:wWinMainCRTStartup /SUBSYSTEM:WINDOWS /MANIFEST:NO)
    endif()

    # --------------------------------------------------------------------------
    # 2. Win32Bridge.exe: Unified Classic Control Center + all Win32 applets,
    #    Shell Flyouts, Multi-Shell Bridge, Tweaks, and Inbox App Replacements
    # --------------------------------------------------------------------------
    add_executable(Win32Bridge WIN32
        src/win32/main_gui.cpp
        src/win32/hub_window.cpp
        src/win32/tray_companion.cpp
        src/applets/applet_wifi.cpp
        src/applets/applet_sound.cpp
        src/applets/applet_display.cpp
        src/applets/applet_update.cpp
        src/applets/applet_privacy.cpp
        src/applets/applet_bluetooth_apps.cpp
        src/applets/applet_uwp_manager.cpp
        src/applets/applet_tweaks_shells.cpp
        src/applets/applet_default_apps.cpp
        src/applets/applet_perf_net.cpp
        src/applets/applet_rescue.cpp
        src/applets/applet_powertools.cpp
        src/flyouts/flyout_network.cpp
        src/flyouts/flyout_quickcontrols.cpp
        src/flyouts/flyout_projection.cpp
        src/flyouts/flyout_screenclip.cpp
        src/flyouts/flyout_emoji.cpp
        src/flyouts/flyout_clipboard.cpp
        src/flyouts/flyout_desktops.cpp
        src/apps/app_defender.cpp
        src/apps/app_clock.cpp
        src/apps/app_store.cpp
        src/apps/app_photos.cpp
        src/apps/app_search.cpp
        src/apps/app_recorder_camera.cpp
        ${W32B_XP_SHIM_SRC}
        resources/win32bridge.rc
    )
    target_link_libraries(Win32Bridge PRIVATE
        w32b_win32
        winmm
        iphlpapi
        wbemuuid
        windowscodecs
    )
    if(MINGW)
        target_link_options(Win32Bridge PRIVATE ${W32B_MINGW_LINK_FLAGS})
    elseif(MSVC)
        target_link_options(Win32Bridge PRIVATE /ENTRY:wWinMainCRTStartup /SUBSYSTEM:WINDOWS /MANIFEST:NO)
    endif()
endif()
