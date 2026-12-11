#pragma once

#include <windows.h>

#include <objidl.h>
#include <gdiplus.h>

#include <string>
#include <vector>

#include "core/Settings.h"

class Panel {
public:
    bool Create(HINSTANCE instance);
    void Destroy();

    void Apply(const Settings& settings);
    void RefreshItems();

    HWND Hwnd() const { return hwnd_; }
    bool IsVisible() const { return visible_; }

private:
    enum class HitKind { Start, Task };

    struct Hit {
        Gdiplus::RectF rect;
        HWND window = nullptr;
        HitKind kind = HitKind::Task;
    };

    static LRESULT CALLBACK WndProc(HWND hwnd, UINT message, WPARAM wparam, LPARAM lparam);
    LRESULT HandleMessage(UINT message, WPARAM wparam, LPARAM lparam);

    void Position();
    void Paint();
    void Draw(Gdiplus::Graphics& graphics, int width, int height);

    int HitTest(int x, int y) const;
    void ActivateWindow(HWND window) const;
    bool LoadIcons();
    void ReleaseIcons();

    HWND hwnd_ = nullptr;
    HINSTANCE instance_ = nullptr;
    Settings settings_;
    bool appbarRegistered_ = false;
    bool visible_ = false;
    float scale_ = 1.0f;

    RECT lastBar_{};
    UINT lastEdge_ = 0;
    bool positioned_ = false;

    std::vector<HWND> windows_;
    std::vector<Hit> hits_;
    int hover_ = -1;
    bool trackingLeave_ = false;

    Gdiplus::Image* iconBlue_ = nullptr;
    Gdiplus::Image* iconWhite_ = nullptr;
    IStream* iconBlueStream_ = nullptr;
    IStream* iconWhiteStream_ = nullptr;
};
