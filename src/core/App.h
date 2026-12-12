#pragma once

#include <windows.h>

#include <memory>
#include <string>

#include "core/Settings.h"

class Panel;
class StartMenu;
class SettingsWindow;

class App {
public:
    static App& Instance();

    bool Initialize(HINSTANCE instance);
    void Run();
    void Shutdown();

    HINSTANCE HInst() const { return instance_; }
    HICON AppIcon() const { return icon_; }
    HWND Host() const { return host_; }

    Settings& S() { return store_.data; }
    const Settings& S() const { return store_.data; }
    SettingsStore& Store() { return store_; }

    void ShowSettings();
    void HideSettings();
    bool SettingsVisible() const;

    void ShowStartMenu(POINT screenPoint);
    void ToggleStartMenu(const RECT& anchor, PanelEdge edge);
    bool StartMenuVisible() const;
    void ShowDesktop();
    void Quit();

    void ApplyAll();
    void ApplyLive();
    void SaveNow();
    void ResetSettings();
    void SetLanguage(const std::string& tag);
    void SetAutostart(bool enabled);
    void SetPanelEnabled(bool enabled);
    void SetHideNativeTaskbar(bool hidden);

    void Notify(const std::string& text);
    const char* ToastText() const;
    bool ToastActive() const;

    void ExportSettings(bool cachyProfile);
    void ImportSettings();
    void PushToGoogleDrive();
    void OpenRepository();

private:
    App() = default;
    ~App();
    App(const App&) = delete;
    App& operator=(const App&) = delete;

    static LRESULT CALLBACK HostProc(HWND hwnd, UINT message, WPARAM wparam, LPARAM lparam);
    LRESULT HandleHostMessage(HWND hwnd, UINT message, WPARAM wparam, LPARAM lparam);

    void AddTrayIcon();
    void RemoveTrayIcon();
    void UpdateTrayTip();
    void ApplyNativeTaskbar();

    HINSTANCE instance_ = nullptr;
    HWND host_ = nullptr;
    HICON icon_ = nullptr;
    HICON iconSmall_ = nullptr;

    SettingsStore store_;
    std::unique_ptr<Panel> panel_;
    std::unique_ptr<StartMenu> startMenu_;
    std::unique_ptr<SettingsWindow> settings_;

    bool settingsReady_ = false;
    bool quit_ = false;
    bool trayAdded_ = false;
    bool taskbarHidden_ = false;
    UINT trayMessage_ = 0;
    UINT showMessage_ = 0;
    UINT taskbarCreatedMessage_ = 0;

    std::string toast_;
    ULONGLONG toastUntil_ = 0;
};
