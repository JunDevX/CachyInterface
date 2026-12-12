#pragma once

#include <windows.h>

#include <objidl.h>
#include <gdiplus.h>

#include <string>
#include <unordered_map>
#include <vector>

#include "core/Settings.h"

class Panel {
public:
    bool Create(HINSTANCE instance);
    void Destroy();

    void Apply(const Settings& settings);
    void InvalidatePosition();

    HWND Hwnd() const { return hwnd_; }
    bool IsVisible() const { return visible_; }

private:
    enum class HitKind { Start, Task, Desktop, Pinned, Clock, TrayVolume, TrayNetwork, TrayBattery };

    struct Hit {
        Gdiplus::RectF rect;
        HWND window = nullptr;
        int pinned = -1;
        HitKind kind = HitKind::Task;
        std::wstring label;
        std::wstring tip;
    };

    struct PinnedApp {
        std::wstring name;
        std::wstring path;
        Gdiplus::Bitmap* icon = nullptr;
    };

    static LRESULT CALLBACK WndProc(HWND hwnd, UINT message, WPARAM wparam, LPARAM lparam);
    static LRESULT CALLBACK TipProc(HWND hwnd, UINT message, WPARAM wparam, LPARAM lparam);
    LRESULT HandleMessage(UINT message, WPARAM wparam, LPARAM lparam);

    bool CreateTipWindow();
    void Tick();
    bool RefreshItems();
    void Position();
    void Paint();
    void Draw(Gdiplus::Graphics& graphics, int width, int height);
    void DrawClock(Gdiplus::Graphics& graphics, const Gdiplus::RectF& rect, bool hovered);
    void DrawTrayIcon(Gdiplus::Graphics& graphics, HitKind kind, const Gdiplus::RectF& rect, bool hovered);
    void DrawBitmap(Gdiplus::Graphics& graphics, Gdiplus::Bitmap* bitmap, const Gdiplus::RectF& rect, BYTE alpha,
                    int shadowOpacity);

    int HitTest(int x, int y) const;
    void ActivateWindow(HWND window) const;
    void ActivateNext(int direction) const;
    void OpenSystemTarget(HitKind kind) const;

    bool LoadIcons();
    void ReleaseIcons();
    void LoadPinned();
    void LaunchPinned(int index) const;

    Gdiplus::Bitmap* IconFor(HWND window);
    void PruneIconCache();

    HMONITOR TargetMonitor() const;
    RECT ScreenRect(const Gdiplus::RectF& rect) const;
    bool IsFullscreenForeground() const;
    void UpdateClockText();
    void UpdateAutoHide(ULONGLONG now);
    void UpdateTooltip(ULONGLONG now);
    void ApplyWindowOffset();
    void ShowTip(const std::wstring& text, const RECT& anchor);
    void HideTip();
    void PaintTip();
    std::wstring WindowTitle(HWND window) const;

    HWND hwnd_ = nullptr;
    HWND tipHwnd_ = nullptr;
    HINSTANCE instance_ = nullptr;
    Settings settings_;
    bool appbarRegistered_ = false;
    bool visible_ = false;
    bool suppressed_ = false;
    float scale_ = 1.0f;

    RECT lastRequest_{};
    RECT baseRect_{};
    UINT lastEdge_ = 0;
    bool hasRequest_ = false;
    int lastMinute_ = -1;
    int lastSecond_ = -1;
    ULONGLONG lastPaintTick_ = 0;
    ULONGLONG lastRefresh_ = 0;
    ULONGLONG hoverTick_ = 0;

    std::wstring timeText_;
    std::wstring dateText_;
    std::vector<HWND> windows_;
    std::vector<PinnedApp> pinned_;
    std::unordered_map<HWND, Gdiplus::Bitmap*> icons_;
    std::vector<Hit> hits_;
    int hover_ = -1;
    bool trackingLeave_ = false;

    float hideProgress_ = 0.0f;
    int tipHover_ = -1;
    ULONGLONG tipSince_ = 0;
    std::wstring tipText_;
    bool tipVisible_ = false;

    Gdiplus::Image* iconBlue_ = nullptr;
    Gdiplus::Image* iconWhite_ = nullptr;
    IStream* iconBlueStream_ = nullptr;
    IStream* iconWhiteStream_ = nullptr;
};
