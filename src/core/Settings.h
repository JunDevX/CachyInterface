#pragma once

#include <string>

#include "core/Text.h"

enum class PanelEdge { Bottom = 0, Top = 1, Left = 2, Right = 3 };
enum class ContentAlign { Start = 0, Center = 1, End = 2 };
enum class IconStyle { Blue = 0, White = 1 };
enum class PanelTheme { Graphite = 0, Cachy = 1, Midnight = 2, Frost = 3 };

struct Settings {
    int schema = 1;

    PanelEdge edge = PanelEdge::Bottom;
    int thickness = 56;
    int cornerRadius = 14;
    int edgeInset = 8;
    int contentPadding = 10;
    ContentAlign contentAlign = ContentAlign::Start;

    bool startButtonLeading = true;
    IconStyle iconStyle = IconStyle::Blue;
    int iconSize = 26;
    int appSpacing = 6;

    PanelTheme theme = PanelTheme::Graphite;
    int opacity = 96;
    bool showBorder = true;

    bool showClock = true;
    bool showDate = true;
    bool showDesktopButton = true;

    bool hideNativeTaskbar = false;
    bool panelEnabled = true;
    bool runAtStartup = false;

    std::string language;
};

class SettingsStore {
public:
    Settings data;

    bool Load();
    bool Save() const;

    bool ExportTo(const std::wstring& path) const;
    bool ImportFrom(const std::wstring& path);

    static std::wstring Directory();
    static std::wstring FilePath();
};
