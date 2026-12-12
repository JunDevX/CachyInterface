cmake_minimum_required(VERSION 3.21)

project(CachyInterface
    VERSION 0.1.6
    DESCRIPTION "Tray panel and taskbar customisation for Windows"
    LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

if (NOT MSVC)
    message(FATAL_ERROR "CachyInterface currently supports the MSVC toolchain only.")
endif ()

set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

set(DEPS_DIR "${CMAKE_BINARY_DIR}/deps")

# --- Dear ImGui -----------------------------------------------------------
set(IMGUI_DIR "${DEPS_DIR}/imgui-1.90.9")

if (NOT EXISTS "${IMGUI_DIR}/imgui.cpp")
    set(IMGUI_ARCHIVE "${DEPS_DIR}/imgui-1.90.9.zip")
    file(MAKE_DIRECTORY "${DEPS_DIR}")
    message(STATUS "Downloading Dear ImGui v1.90.9")
    file(DOWNLOAD
        "https://github.com/ocornut/imgui/archive/refs/tags/v1.90.9.zip"
        "${IMGUI_ARCHIVE}"
        STATUS IMGUI_DOWNLOAD_STATUS
        TLS_VERIFY ON)
    list(GET IMGUI_DOWNLOAD_STATUS 0 IMGUI_DOWNLOAD_CODE)
    if (NOT IMGUI_DOWNLOAD_CODE EQUAL 0)
        list(GET IMGUI_DOWNLOAD_STATUS 1 IMGUI_DOWNLOAD_ERROR)
        message(FATAL_ERROR "Failed to download Dear ImGui: ${IMGUI_DOWNLOAD_ERROR}")
    endif ()
    file(ARCHIVE_EXTRACT INPUT "${IMGUI_ARCHIVE}" DESTINATION "${DEPS_DIR}")
endif ()

set(IMGUI_SOURCES
    ${IMGUI_DIR}/imgui.cpp
    ${IMGUI_DIR}/imgui_draw.cpp
    ${IMGUI_DIR}/imgui_tables.cpp
    ${IMGUI_DIR}/imgui_widgets.cpp
    ${IMGUI_DIR}/backends/imgui_impl_win32.cpp
    ${IMGUI_DIR}/backends/imgui_impl_dx11.cpp)

# --- nlohmann/json (single header) ---------------------------------------
set(JSON_INCLUDE_DIR "${DEPS_DIR}")
set(JSON_HEADER "${DEPS_DIR}/nlohmann/json.hpp")

if (NOT EXISTS "${JSON_HEADER}")
    file(MAKE_DIRECTORY "${DEPS_DIR}/nlohmann")
    file(DOWNLOAD
        "https://raw.githubusercontent.com/nlohmann/json/v3.11.3/single_include/nlohmann/json.hpp"
        "${JSON_HEADER}"
        STATUS JSON_DOWNLOAD_STATUS
        TLS_VERIFY ON)
    list(GET JSON_DOWNLOAD_STATUS 0 JSON_DOWNLOAD_CODE)
    if (NOT JSON_DOWNLOAD_CODE EQUAL 0)
        list(GET JSON_DOWNLOAD_STATUS 1 JSON_DOWNLOAD_ERROR)
        message(FATAL_ERROR "Failed to download nlohmann/json: ${JSON_DOWNLOAD_ERROR}")
    endif ()
endif ()

# --- Application ----------------------------------------------------------
add_executable(CachyInterface WIN32
    src/main.cpp
    src/core/App.cpp
    src/core/AppCatalog.cpp
    src/core/Autostart.cpp
    src/core/Settings.cpp
    src/core/SettingsSchema.cpp
    src/core/Text.cpp
    src/ui/Panel.cpp
    src/ui/SettingsWindow.cpp
    src/ui/SettingsWindowPages.cpp
    src/ui/StartMenu.cpp
    src/ui/TextureLoader.cpp
    ${IMGUI_SOURCES}
    resources/app.rc)

target_include_directories(CachyInterface PRIVATE
    src
    ${CMAKE_SOURCE_DIR}/resources
    ${IMGUI_DIR}
    ${IMGUI_DIR}/backends
    ${JSON_INCLUDE_DIR})

target_compile_definitions(CachyInterface PRIVATE
    UNICODE
    _UNICODE
    NOMINMAX
    WIN32_LEAN_AND_MEAN
    _CRT_SECURE_NO_WARNINGS
    CACHY_VERSION="0.1.6"
    CACHY_EDITION="Public Beta")

target_compile_options(CachyInterface PRIVATE /utf-8 /W3 /EHsc /MP)

target_link_libraries(CachyInterface PRIVATE
    d3d11 dxgi d3dcompiler dwmapi
    gdiplus windowscodecs uuid imm32
    shlwapi shell32 ole32 oleaut32 comdlg32
    user32 gdi32 advapi32 comctl32 wininet winmm)

target_link_options(CachyInterface PRIVATE /MANIFEST:NO)

set_target_properties(CachyInterface PROPERTIES
    OUTPUT_NAME "CachyInterface"
    VS_DEBUGGER_WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}")

set_property(DIRECTORY "${CMAKE_SOURCE_DIR}" PROPERTY VS_STARTUP_PROJECT CachyInterface)
