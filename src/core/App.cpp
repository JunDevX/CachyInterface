#include "core/App.h"

#include <commdlg.h>
#include <shellapi.h>

#include <cstring>
#include <string>

#include "core/Autostart.h"
#include "core/Text.h"
#include "resource.h"
#include "ui/Panel.h"
#include "ui/SettingsWindow.h"
#include "ui/StartMenu.h"

namespace {

constexpr const wchar_t* kHostClass = L"CachyInterface.Host";
constexpr UINT kTrayId = 1;

enum MenuCommand : UINT {
    kMenuSettings = 40001,
    kMenuStartup = 40002,
    kMenuPanel = 40003,
    kMenuHideTaskbar = 40004,
    kMenuExit = 40005,
};

const wchar_t* kFileFilter =
    L"CachyInterface settings (*.cinter)\0*.cinter\0Cachy profile (*.cachy)\0*.cachy\0All files (*.*)\0*.*\0\0";

void DetectLanguage(std::string& tag) {
    tag = (PRIMARYLANGID(GetUserDefaultUILanguage()) == LANG_RUSSIAN) ? "ru" : "en";
}

}  // namespace

App& App::Instance() {
    static App instance;
    return instance;
}

App::~App() = default;

bool App::Initialize(HINSTANCE instance) {
    instance_ = instance;
    trayMessage_ = WM_APP + 1;
    showMessage_ = RegisterWindowMessageW(L"CachyInterface.ShowSettings");
    taskbarCreatedMessage_ = RegisterWindowMessageW(L"TaskbarCreated");

    const int bigCx = GetSystemMetrics(SM_CXICON);
    const int bigCy = GetSystemMetrics(SM_CYICON);
    const int smallCx = GetSystemMetrics(SM_CXSMICON);
    const int smallCy = GetSystemMetrics(SM_CYSMICON);

    icon_ = static_cast<HICON>(
        LoadImageW(instance, MAKEINTRESOURCEW(IDI_APP), IMAGE_ICON, bigCx, bigCy, LR_DEFAULTCOLOR));
    iconSmall_ = static_cast<HICON>(
        LoadImageW(instance, MAKEINTRESOURCEW(IDI_APP), IMAGE_ICON, smallCx, smallCy, LR_DEFAULTCOLOR));

    store_.Load();
    if (store_.data.language.empty()) DetectLanguage(store_.data.language);
    SetLanguageFromTag(store_.data.language);
    store_.data.runAtStartup = IsAutostartEnabled();

    WNDCLASSEXW wc{};
    wc.cbSize = sizeof(wc);
    wc.lpfnWndProc = &App::HostProc;
    wc.hInstance = instance;
    wc.lpszClassName = kHostClass;
    RegisterClassExW(&wc);

    host_ = CreateWindowExW(0, kHostClass, L"CachyInterface", WS_POPUP, 0, 0, 0, 0, nullptr, nullptr, instance, this);
    if (!host_) return false;
    SetTimer(host_, 1, 2000, nullptr);

    settings_ = std::make_unique<SettingsWindow>();
    settingsReady_ = settings_->Create(instance);

    panel_ = std::make_unique<Panel>();
    if (!panel_->Create(instance)) return false;

    startMenu_ = std::make_unique<StartMenu>();
    if (!startMenu_->Create(instance)) startMenu_.reset();

    ApplyAll();
    AddTrayIcon();
    return true;
}

void App::Run() {
    MSG message{};
    bool running = true;

    while (running && !quit_) {
        while (PeekMessageW(&message, nullptr, 0, 0, PM_REMOVE)) {
            if (message.message == WM_QUIT) {
                running = false;
                break;
            }
            TranslateMessage(&message);
            DispatchMessageW(&message);
        }
        if (!running || quit_) break;

        if (SettingsVisible()) {
            settings_->Render();
            MsgWaitForMultipleObjectsEx(0, nullptr, 8, QS_ALLINPUT, MWMO_INPUTAVAILABLE);
        } else {
            MsgWaitForMultipleObjectsEx(0, nullptr, 100, QS_ALLINPUT, MWMO_INPUTAVAILABLE);
        }
    }
}

void App::Shutdown() {
    store_.Save();
    RemoveTrayIcon();

    if (taskbarHidden_) {
        SetNativeTaskbarVisible(true);
        taskbarHidden_ = false;
    }
    if (startMenu_) {
        startMenu_->Destroy();
        startMenu_.reset();
    }
    if (panel_) {
        panel_->Destroy();
        panel_.reset();
    }
    if (settings_) {
        settings_->Destroy();
        settings_.reset();
    }
    if (host_) {
        DestroyWindow(host_);
        host_ = nullptr;
    }
    if (icon_) {
        DestroyIcon(icon_);
        icon_ = nullptr;
    }
    if (iconSmall_) {
        DestroyIcon(iconSmall_);
        iconSmall_ = nullptr;
    }
}

void App::ShowSettings() {
    if (!settingsReady_ || !settings_) {
        const std::wstring message = ToWide(::S("CachyInterface settings are unavailable.",
                                              "Настройки CachyInterface недоступны."));
        MessageBoxW(nullptr, message.c_str(), L"CachyInterface", MB_ICONERROR);
        return;
    }
    settings_->Show();
}

void App::HideSettings() {
    if (settingsReady_ && settings_) settings_->Hide();
}

bool App::SettingsVisible() const { return settingsReady_ && settings_ && settings_->Visible(); }

void App::ToggleStartMenu(const RECT& anchor, PanelEdge edge) {
    if (!startMenu_) return;
    startMenu_->Toggle(anchor, edge);
}
void App::ShowDesktop() {
    INPUT inputs[4] = {};
    inputs[0].type = INPUT_KEYBOARD;
    inputs[0].ki.wVk = VK_LWIN;
    inputs[1].type = INPUT_KEYBOARD;
    inputs[1].ki.wVk = 'D';
    inputs[2].type = INPUT_KEYBOARD;
    inputs[2].ki.wVk = 'D';
    inputs[2].ki.dwFlags = KEYEVENTF_KEYUP;
    inputs[3].type = INPUT_KEYBOARD;
    inputs[3].ki.wVk = VK_LWIN;
    inputs[3].ki.dwFlags = KEYEVENTF_KEYUP;
    SendInput(4, inputs, sizeof(INPUT));
}

void App::Quit() {
    quit_ = true;
    PostQuitMessage(0);
}

void App::ApplyAll() {
    ApplyNativeTaskbar();
    if (panel_) panel_->Apply(store_.data);
    UpdateTrayTip();
    store_.Save();
}

void App::ApplyLive() {
    if (panel_) panel_->Apply(store_.data);
}

void App::SaveNow() { store_.Save(); }

void App::ApplyNativeTaskbar() {
    bool changed = false;
    if (store_.data.hideNativeTaskbar) {
        if (!taskbarHidden_) {
            SetNativeTaskbarVisible(false);
            taskbarHidden_ = true;
            changed = true;
        }
    } else if (taskbarHidden_) {
        SetNativeTaskbarVisible(true);
        taskbarHidden_ = false;
        changed = true;
    }

    // Hiding the taskbar changes the work area, so the panel has to re-ask the
    // shell for its strip instead of keeping the previous allocation.
    if (changed && panel_) panel_->InvalidatePosition();
}

void App::SetLanguage(const std::string& tag) {
    store_.data.language = (tag == "ru") ? "ru" : "en";
    SetLanguageFromTag(store_.data.language);
    UpdateTrayTip();
    store_.Save();
}

void App::SetAutostart(bool enabled) {
    store_.data.runAtStartup = enabled;
    ApplyAutostart(enabled);
    store_.Save();
}

void App::SetPanelEnabled(bool enabled) {
    store_.data.panelEnabled = enabled;
    ApplyLive();
    store_.Save();
}

void App::SetHideNativeTaskbar(bool hidden) {
    store_.data.hideNativeTaskbar = hidden;
    ApplyNativeTaskbar();
    ApplyLive();
    store_.Save();
}

void App::Notify(const std::string& text) {
    toast_ = text;
    toastUntil_ = GetTickCount64() + 6000;
}

bool App::ToastActive() const { return !toast_.empty() && GetTickCount64() < toastUntil_; }

const char* App::ToastText() const { return ToastActive() ? toast_.c_str() : nullptr; }

void App::AddTrayIcon() {
    if (!host_) return;

    NOTIFYICONDATAW nid{};
    nid.cbSize = sizeof(nid);
    nid.hWnd = host_;
    nid.uID = kTrayId;
    nid.uFlags = NIF_ICON | NIF_MESSAGE | NIF_TIP;
    nid.uCallbackMessage = trayMessage_;
    nid.hIcon = iconSmall_ ? iconSmall_ : icon_;
    wcscpy_s(nid.szTip, L"CachyInterface");

    trayAdded_ = Shell_NotifyIconW(NIM_ADD, &nid) != FALSE;
    if (trayAdded_) UpdateTrayTip();
}

void App::UpdateTrayTip() {
    if (!trayAdded_) return;

    NOTIFYICONDATAW nid{};
    nid.cbSize = sizeof(nid);
    nid.hWnd = host_;
    nid.uID = kTrayId;
    nid.uFlags = NIF_TIP;

    std::wstring tip = L"CachyInterface · ";
    tip += ToWide(::S("panel and customization", "панель и кастомизация"));
    wcsncpy_s(nid.szTip, tip.c_str(), _TRUNCATE);
    Shell_NotifyIconW(NIM_MODIFY, &nid);
}

void App::RemoveTrayIcon() {
    if (!trayAdded_) return;

    NOTIFYICONDATAW nid{};
    nid.cbSize = sizeof(nid);
    nid.hWnd = host_;
    nid.uID = kTrayId;
    Shell_NotifyIconW(NIM_DELETE, &nid);
    trayAdded_ = false;
}

void App::ShowStartMenu(POINT screenPoint) {
    HMENU menu = CreatePopupMenu();
    if (!menu) return;

    auto append = [&](UINT flags, UINT id, const char* text) {
        AppendMenuW(menu, flags, id, ToWide(text).c_str());
    };

    append(MF_STRING, kMenuSettings, ::S("Settings", "Настройки"));
    AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
    append(MF_STRING | (store_.data.runAtStartup ? MF_CHECKED : MF_UNCHECKED), kMenuStartup,
           ::S("Start with Windows", "Запускать с Windows"));
    append(MF_STRING | (store_.data.panelEnabled ? MF_CHECKED : MF_UNCHECKED), kMenuPanel,
           ::S("Show panel", "Показывать панель"));
    append(MF_STRING | (store_.data.hideNativeTaskbar ? MF_CHECKED : MF_UNCHECKED), kMenuHideTaskbar,
           ::S("Hide Windows taskbar", "Скрывать панель задач Windows"));
    AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
    append(MF_STRING, kMenuExit, ::S("Exit", "Выход"));

    SetForegroundWindow(host_);
    const UINT command = TrackPopupMenu(menu, TPM_RETURNCMD | TPM_RIGHTBUTTON | TPM_NONOTIFY, screenPoint.x,
                                        screenPoint.y, 0, host_, nullptr);
    DestroyMenu(menu);
    PostMessageW(host_, WM_NULL, 0, 0);

    switch (command) {
        case kMenuSettings:
            ShowSettings();
            break;
        case kMenuStartup:
            SetAutostart(!store_.data.runAtStartup);
            break;
        case kMenuPanel:
            SetPanelEnabled(!store_.data.panelEnabled);
            break;
        case kMenuHideTaskbar:
            SetHideNativeTaskbar(!store_.data.hideNativeTaskbar);
            break;
        case kMenuExit:
            Quit();
            break;
        default:
            break;
    }
}

void App::ExportSettings(bool cachyProfile) {
    wchar_t path[MAX_PATH] = {};
    wcscpy_s(path, cachyProfile ? L"cachyinterface-profile.cachy" : L"cachyinterface-settings.cinter");

    OPENFILENAMEW dialog{};
    dialog.lStructSize = sizeof(dialog);
    dialog.hwndOwner = SettingsVisible() ? settings_->Hwnd() : nullptr;
    dialog.lpstrFilter = kFileFilter;
    dialog.lpstrFile = path;
    dialog.nMaxFile = MAX_PATH;
    dialog.lpstrDefExt = cachyProfile ? L"cachy" : L"cinter";
    dialog.Flags = OFN_OVERWRITEPROMPT | OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR;

    if (!GetSaveFileNameW(&dialog)) return;

    if (store_.ExportTo(path)) {
        Notify(::S("Settings exported successfully.", "Настройки успешно экспортированы."));
    } else {
        Notify(::S("Could not write the settings file.", "Не удалось записать файл настроек."));
    }
}

void App::ImportSettings() {
    wchar_t path[MAX_PATH] = {};

    OPENFILENAMEW dialog{};
    dialog.lStructSize = sizeof(dialog);
    dialog.hwndOwner = SettingsVisible() ? settings_->Hwnd() : nullptr;
    dialog.lpstrFilter = kFileFilter;
    dialog.lpstrFile = path;
    dialog.nMaxFile = MAX_PATH;
    dialog.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR;

    if (!GetOpenFileNameW(&dialog)) return;

    if (!store_.ImportFrom(path)) {
        Notify(::S("This file is not a valid CachyInterface profile.",
                 "Этот файл не является профилем CachyInterface."));
        return;
    }

    if (store_.data.language.empty()) DetectLanguage(store_.data.language);
    SetLanguageFromTag(store_.data.language);
    ApplyAutostart(store_.data.runAtStartup);
    ApplyAll();
    Notify(::S("Settings imported.", "Настройки импортированы."));
}

void App::PushToGoogleDrive() {
    wchar_t tempDirectory[MAX_PATH] = {};
    GetTempPathW(MAX_PATH, tempDirectory);

    SYSTEMTIME now{};
    GetLocalTime(&now);

    wchar_t name[128] = {};
    swprintf_s(name, L"cachyinterface-profile-%04d%02d%02d-%02d%02d.cachy", now.wYear, now.wMonth, now.wDay,
               now.wHour, now.wMinute);

    const std::wstring full = std::wstring(tempDirectory) + name;
    if (!store_.ExportTo(full)) {
        Notify(::S("Could not write the profile file.", "Не удалось сохранить файл профиля."));
        return;
    }

    if (OpenClipboard(host_)) {
        EmptyClipboard();
        const size_t bytes = (full.size() + 1) * sizeof(wchar_t);
        HGLOBAL memory = GlobalAlloc(GMEM_MOVEABLE, bytes);
        if (memory) {
            void* target = GlobalLock(memory);
            if (target) {
                memcpy(target, full.c_str(), bytes);
                GlobalUnlock(memory);
                SetClipboardData(CF_UNICODETEXT, memory);
            } else {
                GlobalFree(memory);
            }
        }
        CloseClipboard();
    }

    ShellExecuteW(nullptr, L"open", L"https://drive.google.com/drive/my-drive", nullptr, nullptr, SW_SHOWNORMAL);
    Notify(::S("Profile saved and its path copied. Upload the file in the opened Google Drive tab.",
             "Профиль сохранён, путь скопирован. Загрузите файл в открывшейся вкладке Google Drive."));
}

void App::OpenRepository() {
    ShellExecuteW(nullptr, L"open", L"https://github.com/JunDevX/CachyInterface", nullptr, nullptr, SW_SHOWNORMAL);
}

LRESULT CALLBACK App::HostProc(HWND hwnd, UINT message, WPARAM wparam, LPARAM lparam) {
    App* self = nullptr;
    if (message == WM_NCCREATE) {
        auto* create = reinterpret_cast<CREATESTRUCTW*>(lparam);
        self = static_cast<App*>(create->lpCreateParams);
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
    } else {
        self = reinterpret_cast<App*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    }
    if (self) return self->HandleHostMessage(hwnd, message, wparam, lparam);
    return DefWindowProcW(hwnd, message, wparam, lparam);
}

LRESULT App::HandleHostMessage(HWND hwnd, UINT message, WPARAM wparam, LPARAM lparam) {
    if (message == trayMessage_) {
        const UINT event = static_cast<UINT>(lparam);
        if (event == WM_LBUTTONUP || event == WM_LBUTTONDBLCLK) {
            ShowSettings();
            return 0;
        }
        if (event == WM_RBUTTONUP || event == WM_CONTEXTMENU) {
            POINT point{};
            GetCursorPos(&point);
            ShowStartMenu(point);
            return 0;
        }
        return 0;
    }

    if (showMessage_ != 0 && message == showMessage_) {
        ShowSettings();
        return 0;
    }

    if (message == WM_TIMER && wparam == 1) {
        // Keep the native taskbar hidden if Explorer brings it back after a
        // refresh, without touching it on every tick.
        if (store_.data.hideNativeTaskbar && IsNativeTaskbarVisible()) {
            SetNativeTaskbarVisible(false);
            if (panel_) panel_->InvalidatePosition();
            ApplyLive();
        }
        return 0;
    }

    if (taskbarCreatedMessage_ != 0 && message == taskbarCreatedMessage_) {
        trayAdded_ = false;
        AddTrayIcon();
        if (store_.data.hideNativeTaskbar) {
            SetNativeTaskbarVisible(false);
            if (panel_) panel_->InvalidatePosition();
            ApplyLive();
        }
        return 0;
    }

    switch (message) {
        case WM_ENDSESSION:
            if (wparam) store_.Save();
            return 0;
        case WM_DESTROY:
            PostQuitMessage(0);
            return 0;
        default:
            break;
    }
    return DefWindowProcW(hwnd, message, wparam, lparam);
}
