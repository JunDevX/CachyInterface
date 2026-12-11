#pragma once

#include <windows.h>

#include <objidl.h>
#include <gdiplus.h>

#include <string>
#include <vector>

struct AppShortcut {
    std::wstring name;
    std::wstring path;
    Gdiplus::Bitmap* icon = nullptr;
};

// Shortcuts from both Start Menu program folders, sorted by name.
std::vector<AppShortcut> LoadStartMenuApps();

// Shortcuts pinned to the Windows taskbar (Quick Launch\User Pinned\TaskBar).
std::vector<AppShortcut> LoadPinnedApps();

void FreeAppShortcuts(std::vector<AppShortcut>& shortcuts);
