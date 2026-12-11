#include "core/Autostart.h"

#include <windows.h>

#include <string>
#include <vector>

namespace {

constexpr const wchar_t* kRunKey = L"Software\\Microsoft\\Windows\\CurrentVersion\\Run";
constexpr const wchar_t* kValueName = L"CachyInterface";

std::wstring ExecutablePath() {
    std::vector<wchar_t> buffer(MAX_PATH);
    for (;;) {
        DWORD written = GetModuleFileNameW(nullptr, buffer.data(), static_cast<DWORD>(buffer.size()));
        if (written == 0) return std::wstring();
        if (written < buffer.size() - 1) break;
        buffer.resize(buffer.size() * 2);
    }
    return std::wstring(buffer.data());
}

}  // namespace

bool IsAutostartEnabled() {
    HKEY key = nullptr;
    if (RegOpenKeyExW(HKEY_CURRENT_USER, kRunKey, 0, KEY_QUERY_VALUE, &key) != ERROR_SUCCESS) return false;
    wchar_t value[MAX_PATH * 2] = {};
    DWORD size = sizeof(value);
    DWORD type = 0;
    LONG result = RegQueryValueExW(key, kValueName, nullptr, &type, reinterpret_cast<LPBYTE>(value), &size);
    RegCloseKey(key);
    return result == ERROR_SUCCESS && type == REG_SZ && value[0] != L'\0';
}

bool ApplyAutostart(bool enabled) {
    HKEY key = nullptr;
    if (RegCreateKeyExW(HKEY_CURRENT_USER, kRunKey, 0, nullptr, 0, KEY_SET_VALUE, nullptr, &key, nullptr) !=
        ERROR_SUCCESS) {
        return false;
    }

    bool ok = false;
    if (enabled) {
        std::wstring command = L"\"" + ExecutablePath() + L"\" --autostart";
        ok = RegSetValueExW(key, kValueName, 0, REG_SZ, reinterpret_cast<const BYTE*>(command.c_str()),
                            static_cast<DWORD>((command.size() + 1) * sizeof(wchar_t))) == ERROR_SUCCESS;
    } else {
        LONG result = RegDeleteValueW(key, kValueName);
        ok = result == ERROR_SUCCESS || result == ERROR_FILE_NOT_FOUND;
    }

    RegCloseKey(key);
    return ok;
}

namespace {

BOOL CALLBACK HideSecondaryTaskbarProc(HWND hwnd, LPARAM lparam) {
    wchar_t cls[64] = {};
    if (GetClassNameW(hwnd, cls, 64) != 0 && wcscmp(cls, L"Shell_SecondaryTrayWnd") == 0) {
        ShowWindow(hwnd, lparam ? SW_SHOW : SW_HIDE);
    }
    return TRUE;
}

}  // namespace

bool SetNativeTaskbarVisible(bool visible) {
    HWND primary = FindWindowW(L"Shell_TrayWnd", nullptr);
    if (primary) ShowWindow(primary, visible ? SW_SHOW : SW_HIDE);
    EnumWindows(&HideSecondaryTaskbarProc, visible ? 1 : 0);
    return primary != nullptr;
}
