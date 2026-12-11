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
    enum class HitKind { Start, Task, Desktop, Pinned };

    struct Hit {
        Gdiplus::RectF rect;
        HWND window = nullptr;
        int pinned = -1;
        HitKind kind = HitKind::Task;
    };

    struct PinnedApp {
        std::wstring name;
        std::wstring path;
        Gdiplus::Bitmap* icon = nullptr;
    };

    static LRESULT CALLBACK WndProc(HWND hwnd, UINT message, WPARAM wparam, LPARAM lparam);
    LRESULT HandleMessage(UINT message, WPARAM wparam, LPARAM lparam);

    void Tick();
    bool RefreshItems();
    void Position();
    void Paint();
    void Draw(Gdiplus::Graphics& graphics, int width, int height);

    int HitTest(int x, int y) const;
    void ActivateWindow(HWND window) const;

    bool LoadIcons();
    void ReleaseIcons();
    void LoadPinned();
    void LaunchPinned(int index) const;

    Gdiplus::Bitmap* IconFor(HWND window);
    void PruneIconCache();

    HWND hwnd_ = nullptr;
    HINSTANCE instance_ = nullptr;
    Settings settings_;
    bool appbarRegistered_ = false;
    bool visible_ = false;
    float scale_ = 1.0f;

    RECT lastRequest_{};
    UINT lastEdge_ = 0;
    bool hasRequest_ = false;
    int lastMinute_ = -1;
    ULONGLONG lastPaintTick_ = 0;

    std::vector<HWND> windows_;
    std::vector<PinnedApp> pinned_;
    std::unordered_map<HWND, Gdiplus::Bitmap*> icons_;
    std::vector<Hit> hits_;
    int hover_ = -1;
    bool trackingLeave_ = false;

    Gdiplus::Image* iconBlue_ = nullptr;
    Gdiplus::Image* iconWhite_ = nullptr;
    IStream* iconBlueStream_ = nullptr;
    IStream* iconWhiteStream_ = nullptr;
};
