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
replaces the Windows taskbar with its own panel along any screen edge: bottom, top, left or right. The
panel shows the CachyOS start icon, pinned applications, buttons for open windows, a clock, and tray
indicators. Everything is configured from a modern dark settings window with instant preview, search and
**more than 200 working parameters**, and every change is applied immediately.

The interface is fully localised in **English** and **Russian**; the language can be switched at any
time in the settings sidebar.

## Features

| | |
|---|---|
| **Taskbar replacement** | On first launch the native Windows taskbar is hidden and the CachyInterface panel takes its place on the same screen edge. The original returns on exit or when the option is disabled. |
| **Tray first** | Lives quietly in the notification area. Left click opens settings, right click opens the menu. |
| **Start menu** | The CachyOS button opens a grid of every application from the Start Menu, with configurable columns, tile height, icons and a clock in the header. |
| **Pinned apps** | Shortcuts pinned to the Windows taskbar appear next to the start button, with optional labels and shadows. |
| **Task buttons** | Live window list with icons, optional titles, active/hover states, three running-indicator styles, tooltips, middle-click close and wheel switching. |
| **Tray indicators** | Volume, network and battery with a real mute state, connection state, percentage and level colours. |
| **Motion** | The launcher slides and fades in, toggles and hover states animate, settings pages cross-fade. |
| **Tray menu** | Run at startup · Settings · Show panel · Replace the Windows taskbar · Export/Import `.cinter` · Exit. |
| **Panel placement** | Bottom (default), top, left or right; any monitor; full width or a percentage with start/centre/end anchoring. |
| **Auto-hide** | Reveal strip, delay, animation and “only when maximised”, plus hiding in fullscreen applications. |
| **Themes and colours** | Six palettes, custom background, accent, border, text, hover, active and indicator colours, gradients and opacity. |
| **Shape** | Panel thickness (or native taskbar height), corner radius, edge gap, inner padding, per-element offsets and button radius. |
| **Clock** | 12/24-hour time, seconds, weekday, year, custom width and font sizes, alignment and date-settings click. |
| **Window buttons** | Click to focus, click again to minimise; double click to maximise; middle click to close. |
| **Portable settings** | `.cinter` files export and import all 200+ parameters; `.cachy` is the full profile format; Google Drive hand-off is built in. |
| **Beta notice** | The About page keeps the warning banner you see above. |

## Requirements

- Windows 10 (1809 or newer) or Windows 11, x64
- DirectX 11 capable GPU (the renderer falls back to WARP in software)
- No runtime, no Visual C++ redistributable: the build links the static CRT

## Installation

1. Download `CachyInterface-0.1.6-win64.zip` from the [latest release](https://github.com/JunDevX/CachyInterface/releases/latest).
2. Unpack it to a folder you keep, for example `%LOCALAPPDATA%\CachyInterface`.
3. Run `CachyInterface.exe`. The application appears in the tray, hides the Windows taskbar and draws the panel in its place.
4. Right click the tray icon → **Settings** to open the configuration window.

CachyInterface is portable: settings live in `%APPDATA%\CachyInterface\settings.json`, and nothing is
written to the installation folder.

## Using the panel

- **Start button** opens the application launcher (application grid, settings and exit).
- **Pinned buttons** launch the shortcuts pinned to the Windows taskbar.
- **Task buttons** switch between open windows; clicking the focused window minimises it. Hover shows the
  full title after the configured delay.
- **Clock** opens the Windows date and time settings when clicked.
- **Tray icons** open the volume mixer, network connections and battery settings.
- **Show desktop** minimises every window.
- **Right click** opens the CachyInterface menu; **double click** on empty panel space opens settings.

## Settings

The settings window has nine pages in the left sidebar, a live search field across every page, a live
taskbar preview, and a custom title bar. All **206 parameters** are grouped into cards.

- **Taskbar** — edge, monitor, thickness, native-height matching, width, anchoring, offsets, corner radius,
  padding, start button and icon.
- **Appearance** — themes, custom colours, gradient, border, accent line, highlight, hover/active opacity,
  icon shadows, separators, animation and preview.
- **Task buttons** — pinned apps, icon sizes, automatic width, labels, running indicators, tooltips,
  separators and click behaviour.
- **Clock and tray** — time format, seconds, weekday, date, clock geometry, volume/network/battery,
  percentages and the show-desktop button.
- **Behaviour** — taskbar replacement, Explorer watch, secondary monitors, auto-hide, fullscreen hiding,
  interaction, refresh interval, notifications and saving.
- **Start menu** — size, columns, tiles, icons, names, opacity, radius, animation, header, clock, version,
  footer buttons and close behaviour.
- **System** — start with Windows, settings-window size, last page, beta notice, configuration folder.
- **Profiles** — profile name, export/import `.cinter`, export `.cachy`, copy the settings path, Google
  Drive hand-off and a guarded reset to defaults.
- **About** — version, author, repository, parameter count, licence and the beta banner.

## Configuration files

Settings are a readable JSON document with 206 parameters. A short excerpt:

```json
{
  "schema": 3,
  "edge": 0,
  "thickness": 52,
  "matchNativeThickness": true,
  "fullWidth": true,
  "cornerRadius": 0,
  "edgeInset": 0,
  "theme": 0,
  "opacity": 94,
  "hideNativeTaskbar": true,
  "restoreTaskbarOnExit": true,
  "autoHide": false,
  "showClock": true,
  "showSeconds": false,
  "menuColumns": 4,
  "language": "en"
}
```

`.cinter` and `.cachy` wrap the same object in a small envelope with the app name, format version, build
and parameter count, so a profile can be validated before import. Missing keys are filled with defaults,
so files from 0.1.5 remain compatible; older files are migrated to the taskbar-replacement layout.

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
    Settings.cpp/.h         JSON persistence, .cinter export/import and migration
    SettingsSchema.cpp/.h   the table of all 206 parameters, pages and labels
    Autostart.cpp/.h        HKCU Run entry, native taskbar visibility and thickness
    Text.cpp/.h             English/Russian string selection, UTF-8 conversions
  ui/
    Theme.h                 shared palette and GDI+ drawing helpers
    Panel.cpp/.h            layered AppBar taskbar, clock, tray, tooltips, auto-hide
    SettingsWindow.cpp/.h   DirectX 11 + Dear ImGui window, custom chrome
    SettingsWindowPages.cpp settings pages, cards, search, profiles and about
    StartMenu.cpp/.h        application launcher
    TextureLoader.cpp/.h    PNG resource decoding through WIC
resources/                  icons, manifest, version info
.github/workflows/build.yml CI build and release
```

## Roadmap

- Per-app icon overrides and custom pinned shortcuts
- Direct Google Drive upload through OAuth
- Per-monitor panels with independent layouts
- Hotkey and gesture actions

## Contributing

Issues and pull requests are very welcome — this is a public beta and feedback shapes the roadmap.
Please keep pull requests focused, describe what you changed and why, and attach a screenshot for UI
changes.

## License

Distributed under the **GNU General Public License v3.0 or later**. See [LICENSE](LICENSE).

Made by [JunnDeveloperX](https://github.com/JunDevX).
