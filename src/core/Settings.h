#pragma once

#include <string>

#include "core/Text.h"

enum class PanelEdge { Bottom = 0, Top = 1, Left = 2, Right = 3 };
enum class ContentAlign { Start = 0, Center = 1, End = 2 };
enum class IconStyle { Blue = 0, White = 1 };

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

    bool showClock = true;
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
