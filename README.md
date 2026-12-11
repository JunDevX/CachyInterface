<div align="center">

<img src="https://cdn.jsdelivr.net/gh/selfhst/icons/png/cachyos.png" width="88" alt="CachyInterface" />

# CachyInterface

**A calm, CachyOS-flavoured panel for Windows.** Live in the tray, reshape the screen edge, and keep the desktop consistent across machines.

[![build](https://github.com/JunDevX/CachyInterface/actions/workflows/build.yml/badge.svg)](https://github.com/JunDevX/CachyInterface/actions/workflows/build.yml)
[![release](https://img.shields.io/github/v/release/JunDevX/CachyInterface?color=2FD4B4)](https://github.com/JunDevX/CachyInterface/releases)
[![license](https://img.shields.io/badge/license-GPL--3.0--or--later-2FD4B4)](LICENSE)
[![platform](https://img.shields.io/badge/platform-Windows%2010%20%7C%2011-0078D4)](#requirements)

<a href="README.ru.md"><img src="https://img.shields.io/badge/🇷🇺_Читать_по--русски-2FD4B4?style=for-the-badge" alt="Читать по-русски" /></a>

</div>

---

> [!WARNING]
> **ATTENTION!** CachyInterface is in public beta. Please report bugs and rough edges in
> [Issues](https://github.com/JunDevX/CachyInterface/issues), or send pull requests that fix them.

## What it is

CachyInterface is a small Windows desktop application written in C++. It starts in the system tray and
draws its own rounded panel along any screen edge: bottom, top, left or right. The panel shows the
CachyOS start icon, buttons for the windows you have open, and a clock. Everything is configurable from
a native dark settings window, and every change is applied instantly.

The interface is fully localised in **English** and **Russian**; the language can be switched at any
time in the settings sidebar.

## Features

| | |
|---|---|
| **Tray first** | Lives quietly in the notification area. Left click opens settings, right click opens the menu. |
| **Start menu** | The CachyOS button opens a paged grid of every application from the Start Menu, with icons. |
| **Pinned apps** | Shortcuts pinned to the Windows taskbar appear next to the start button and launch on click. |
| **Motion** | The launcher fades and slides in, toggles and hover states animate, settings pages cross-fade. |
| **Tray menu** | Run at startup · Settings · Show panel · Hide the native taskbar · Exit. |
| **Panel placement** | Bottom (default), top, left or right screen edge, reserved through the Windows AppBar API. |
| **Shape** | Panel thickness, corner radius, gap from the screen edge and inner padding — all in pixels. |
| **Themes** | Dark, Cachy Blue, Midnight and Frost palettes, background opacity, border and icon spacing. |
| **Right cluster** | Clock with the date underneath and a show-desktop button, separated from the app buttons. |
| **Start icon** | Original CachyOS logo in blue or white, rendered from embedded PNG resources. |
| **Layout** | Start button on either side, application buttons left, centre or right. |
| **Window buttons** | Live list of open windows; click to focus, click again to minimise. |
| **Autostart** | A single HKCU `Run` entry, toggled from the tray menu or the System page. |
| **Portable settings** | Export and import `.cinter` / `.cachy` files, or hand the profile to Google Drive. |
| **Beta notice** | The About page keeps the warning banner you see above. |

## Requirements

- Windows 10 (1809 or newer) or Windows 11, x64
- DirectX 11 capable GPU (the renderer falls back to WARP in software)
- No runtime, no Visual C++ redistributable: the build links the static CRT

## Installation

1. Download `CachyInterface-win64.zip` from the [latest release](https://github.com/JunDevX/CachyInterface/releases/latest).
2. Unpack it to a folder you keep, for example `%LOCALAPPDATA%\CachyInterface`.
3. Run `CachyInterface.exe`. The application appears in the tray and draws the panel.
4. Right click the tray icon → **Settings** to open the configuration window.

CachyInterface is portable: settings live in `%APPDATA%\CachyInterface\settings.json`, and nothing is
written to the installation folder.

## Using the panel

- **Start button** opens the application menu (settings, autostart, panel and taskbar switches, exit).
- **Application buttons** switch between open windows; clicking the focused window minimises it.
- **Clock** shows the current local time and can be disabled in Customization.

## Settings

The settings window has four pages in the left sidebar.

### About

Application name, author, repository link, version, edition — and the yellow beta banner that asks for
bug reports and fixes.

### Customization

- **Panel position** — bottom, top, left, right
- **Start button** — leading or trailing edge
- **Application buttons** — left, centre, right
- **Panel thickness** — 32–120 px
- **Corner radius** — 0–48 px
- **Screen edge gap** — 0–48 px
- **Content padding** — 0–40 px
- **Start icon** — blue or white CachyOS logo
- **Icon size** — 16–48 px
- **Panel theme** — Dark, Cachy Blue, Midnight, Frost
- **Background opacity** — 40–100 %
- **Spacing between icons** — 0–24 px
- **Panel border** — on or off
- **Clock** — time only, or time with the date underneath
- **Desktop button** — show the desktop from the right edge of the panel

### System

- Start CachyInterface with Windows (the same setting as the tray menu item)
- Show or hide the CachyInterface panel
- Hide the native Windows taskbar — restored automatically when disabled or when the app exits
- Path to the configuration file and a shortcut to its folder

### Cloud

- Export `.cinter` — a configuration backup
- Export `.cachy` — a complete profile
- Import either format
- Send to Google Drive — writes the profile to a temporary folder, copies its path to the clipboard and
  opens Google Drive in your default browser, ready for a manual upload

## Configuration files

Settings are a readable JSON document:

```json
{
  "schema": 1,
  "edge": 0,
  "thickness": 56,
  "cornerRadius": 14,
  "edgeInset": 8,
  "contentPadding": 10,
  "contentAlign": 0,
  "startButtonLeading": true,
  "iconStyle": 0,
  "iconSize": 26,
  "appSpacing": 6,
  "theme": 0,
  "opacity": 96,
  "showBorder": true,
  "showClock": true,
  "showDate": true,
  "showDesktopButton": true,
  "hideNativeTaskbar": false,
  "panelEnabled": true,
  "runAtStartup": false,
  "language": "en"
}
```

`.cinter` and `.cachy` wrap the same object in a small envelope with the app name, format and version, so
a profile can be validated before import.

## Building from source

Requires **CMake 3.21+** and **Visual Studio 2022** (or the Build Tools with the C++ workload).

```powershell
cmake -S . -B build -G "Visual Studio 17 2022" -A x64
cmake --build build --config Release --parallel
```

The executable is produced at `build\Release\CachyInterface.exe`.

Dependencies are fetched during configuration:

- [Dear ImGui](https://github.com/ocornut/imgui) `v1.90.9` — settings UI
- [nlohmann/json](https://github.com/nlohmann/json) `v3.11.3` — configuration serialisation

Both are used under their respective MIT licences. The CachyOS icons come from
[selfhst/icons](https://github.com/selfhst/icons).

## Continuous integration

Every push and pull request builds the project on `windows-latest` through
[`.github/workflows/build.yml`](.github/workflows/build.yml). The workflow compiles with MSVC, packages a
portable ZIP and uploads it as an artifact. Pushing a `v*` tag also publishes a GitHub release with the
same archive attached.

## Project layout

```
src/
  main.cpp                  process entry point, single-instance guard, GDI+ lifetime
  core/
    App.cpp/.h              orchestration: tray, menu, settings, panel
    Settings.cpp/.h         JSON persistence, export and import
    Autostart.cpp/.h        HKCU Run entry, native taskbar visibility
    Text.cpp/.h             English/Russian string selection, UTF-8 conversions
  ui/
    Panel.cpp/.h            layered AppBar panel drawn with GDI+
    SettingsWindow.cpp/.h   DirectX 11 + Dear ImGui settings window
    TextureLoader.cpp/.h    PNG resource decoding through WIC
resources/                  icons, manifest, version info
.github/workflows/build.yml CI build and release
```

## Roadmap

- Multi-monitor panel selection
- Pinned application shortcuts and a compact start menu
- Per-app icon overrides
- Direct Google Drive upload through OAuth

## Contributing

Issues and pull requests are very welcome — this is a public beta and feedback shapes the roadmap.
Please keep pull requests focused, describe what you changed and why, and attach a screenshot for UI
changes.

## License

Distributed under the **GNU General Public License v3.0 or later**. See [LICENSE](LICENSE).

Made by [JunnDeveloperX](https://github.com/JunDevX).
