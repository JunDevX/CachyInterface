cmake_minimum_required(VERSION 3.21)

project(CachyInterface
    VERSION 0.1.0
    DESCRIPTION "Tray panel and taskbar customisation for Windows"
    LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

if (NOT MSVC)
    message(FATAL_ERROR "CachyInterface currently supports the MSVC toolchain only.")
endif ()

set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

include(FetchContent)

# --- Dear ImGui -----------------------------------------------------------
FetchContent_Declare(
    imgui
    GIT_REPOSITORY https://github.com/ocornut/imgui.git
    GIT_TAG v1.90.9
    GIT_SHALLOW TRUE)

FetchContent_MakeAvailable(imgui)

set(IMGUI_SOURCES
    ${imgui_SOURCE_DIR}/imgui.cpp
    ${imgui_SOURCE_DIR}/imgui_draw.cpp
    ${imgui_SOURCE_DIR}/imgui_tables.cpp
    ${imgui_SOURCE_DIR}/imgui_widgets.cpp
    ${imgui_SOURCE_DIR}/backends/imgui_impl_win32.cpp
    ${imgui_SOURCE_DIR}/backends/imgui_impl_dx11.cpp)

# --- nlohmann/json (single header) ---------------------------------------
set(JSON_INCLUDE_DIR "${CMAKE_BINARY_DIR}/deps")
set(JSON_HEADER "${JSON_INCLUDE_DIR}/nlohmann/json.hpp")

if (NOT EXISTS "${JSON_HEADER}")
    file(MAKE_DIRECTORY "${JSON_INCLUDE_DIR}/nlohmann")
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
    src/core/Autostart.cpp
    src/core/Settings.cpp
    src/core/Text.cpp
    src/ui/Panel.cpp
    src/ui/SettingsWindow.cpp
    src/ui/TextureLoader.cpp
    ${IMGUI_SOURCES}
    resources/app.rc)

target_include_directories(CachyInterface PRIVATE
    src
    ${CMAKE_SOURCE_DIR}/resources
    ${imgui_SOURCE_DIR}
    ${imgui_SOURCE_DIR}/backends
    ${JSON_INCLUDE_DIR})

target_compile_definitions(CachyInterface PRIVATE
    UNICODE
    _UNICODE
    NOMINMAX
    WIN32_LEAN_AND_MEAN
    _CRT_SECURE_NO_WARNINGS
    CACHY_VERSION="0.1"
    CACHY_EDITION="Public Beta")

target_compile_options(CachyInterface PRIVATE /utf-8 /W3 /EHsc /MP)

target_link_libraries(CachyInterface PRIVATE
    d3d11 dxgi d3dcompiler dwmapi
    gdiplus windowscodecs uuid imm32
    shlwapi shell32 ole32 oleaut32 comdlg32
    user32 gdi32 advapi32 comctl32)

target_link_options(CachyInterface PRIVATE /MANIFEST:NO)

set_target_properties(CachyInterface PROPERTIES
    OUTPUT_NAME "CachyInterface"
    VS_DEBUGGER_WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}")

set_property(DIRECTORY "${CMAKE_SOURCE_DIR}" PROPERTY VS_STARTUP_PROJECT CachyInterface)
