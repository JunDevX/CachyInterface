#include "core/AppCatalog.h"

#include <shellapi.h>
#include <shlobj.h>

#include <algorithm>
#include <cwctype>
#include <filesystem>
#include <set>
#include <string>
#include <vector>

namespace fs = std::filesystem;

namespace {

std::wstring KnownFolderPath(REFKNOWNFOLDERID id, const wchar_t* suffix) {
    PWSTR raw = nullptr;
    std::wstring result;
    if (SUCCEEDED(SHGetKnownFolderPath(id, 0, nullptr, &raw)) && raw) result = raw;
    if (raw) CoTaskMemFree(raw);
    if (!result.empty() && suffix) result += suffix;
    return result;
}

Gdiplus::Bitmap* IconForPath(const std::wstring& path) {
    SHFILEINFOW info{};
    if (SHGetFileInfoW(path.c_str(), 0, &info, sizeof(info), SHGFI_ICON | SHGFI_LARGEICON) == 0 || !info.hIcon) {
        return nullptr;
    }

    Gdiplus::Bitmap* bitmap = Gdiplus::Bitmap::FromHICON(info.hIcon);
    DestroyIcon(info.hIcon);
    if (bitmap && bitmap->GetLastStatus() == Gdiplus::Ok) return bitmap;
    delete bitmap;
    return nullptr;
}

std::wstring LowerKey(const std::wstring& value) {
    std::wstring key = value;
    std::transform(key.begin(), key.end(), key.begin(),
                   [](wchar_t c) { return static_cast<wchar_t>(std::towlower(c)); });
    return key;
}

void CollectFolder(const std::wstring& folder, bool recursive, std::vector<AppShortcut>& out,
                   std::set<std::wstring>& seen) {
    if (folder.empty()) return;

    std::error_code error;
    const fs::path root(folder);
    if (!fs::exists(root, error) || !fs::is_directory(root, error)) return;

    auto consider = [&](const fs::directory_entry& entry) {
        std::error_code entryError;
        if (!entry.is_regular_file(entryError)) return;
        if (entry.path().extension() != L".lnk") return;

        std::wstring name = entry.path().stem().wstring();
        if (name.empty()) return;
        if (!seen.insert(LowerKey(name)).second) return;

        AppShortcut shortcut;
        shortcut.name = std::move(name);
        shortcut.path = entry.path().wstring();
        shortcut.icon = IconForPath(shortcut.path);
        out.push_back(std::move(shortcut));
    };

    if (recursive) {
        fs::recursive_directory_iterator iterator(root, fs::directory_options::skip_permission_denied, error);
        const fs::recursive_directory_iterator end;
        while (!error && iterator != end) {
            consider(*iterator);
            iterator.increment(error);
        }
    } else {
        for (fs::directory_iterator iterator(root, fs::directory_options::skip_permission_denied, error), end;
             !error && iterator != end; iterator.increment(error)) {
            consider(*iterator);
        }
    }
}

std::vector<AppShortcut> Load(const std::vector<std::wstring>& folders, bool recursive) {
    std::vector<AppShortcut> shortcuts;
    std::set<std::wstring> seen;

    for (const std::wstring& folder : folders) {
        CollectFolder(folder, recursive, shortcuts, seen);
        if (shortcuts.size() >= 320) break;
    }

    std::sort(shortcuts.begin(), shortcuts.end(), [](const AppShortcut& a, const AppShortcut& b) {
        return LowerKey(a.name) < LowerKey(b.name);
    });
    return shortcuts;
}

}  // namespace

std::vector<AppShortcut> LoadStartMenuApps() {
    const std::vector<std::wstring> folders = {
        KnownFolderPath(FOLDERID_CommonStartMenu, L"\\Programs"),
        KnownFolderPath(FOLDERID_StartMenu, L"\\Programs"),
    };
    return Load(folders, true);
}

std::vector<AppShortcut> LoadPinnedApps() {
    const std::wstring folder =
        KnownFolderPath(FOLDERID_RoamingAppData, L"\\Microsoft\\Internet Explorer\\Quick Launch\\User Pinned\\TaskBar");
    return Load({folder}, false);
}

void FreeAppShortcuts(std::vector<AppShortcut>& shortcuts) {
    for (AppShortcut& shortcut : shortcuts) {
        delete shortcut.icon;
        shortcut.icon = nullptr;
    }
    shortcuts.clear();
}
