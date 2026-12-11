#pragma once

#include <windows.h>

#include <objidl.h>
#include <gdiplus.h>

#include <vector>

#include "core/AppCatalog.h"
#include "core/Settings.h"

class StartMenu {
public:
    bool Create(HINSTANCE instance);
    void Destroy();

    bool IsVisible() const { return visible_; }
    void Toggle(const RECT& anchor, PanelEdge edge);
    void Show(const RECT& anchor, PanelEdge edge);
    void RequestClose();
    void HideNow();

private:
    enum class HitKind { App, Settings, Exit };

    struct Hit {
        Gdiplus::RectF rect;
        int app = -1;
        HitKind kind = HitKind::App;
    };

    static LRESULT CALLBACK WndProc(HWND hwnd, UINT message, WPARAM wparam, LPARAM lparam);
    LRESULT HandleMessage(UINT message, WPARAM wparam, LPARAM lparam);

    void LoadApps();
    void Tick();
    void ApplyFrame();
    void Paint();
    void Draw(Gdiplus::Graphics& graphics, int width, int height);
    int HitTest(int x, int y) const;
    void Launch(int index);

    HWND hwnd_ = nullptr;
    HINSTANCE instance_ = nullptr;

    bool visible_ = false;
    bool closing_ = false;
    bool appsLoaded_ = false;
    float anim_ = 0.0f;
    float scale_ = 1.0f;

    int scrollRow_ = 0;
    int maxScroll_ = 0;
    int visibleRows_ = 1;
    int hover_ = -1;
    bool mouseDown_ = false;

    POINT basePosition_{};
    SIZE windowSize_{};
    PanelEdge edge_ = PanelEdge::Bottom;

    std::vector<AppShortcut> apps_;
    std::vector<Hit> hits_;
};
