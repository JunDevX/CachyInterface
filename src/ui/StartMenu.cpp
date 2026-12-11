#include "ui/StartMenu.h"

#include <windowsx.h>
#include <shellapi.h>

#include <algorithm>
#include <cmath>
#include <string>

#include "core/App.h"
#include "core/Text.h"

namespace {

constexpr UINT_PTR kAnimationTimer = 2;
constexpr UINT kFrameMs = 15;
constexpr UINT kIdleMs = 80;
constexpr int kColumns = 4;

// PixelFormat32bppPARGB is a macro in the Platform SDK and cannot follow a
// namespace qualifier, so the value is spelled out here as well.
constexpr Gdiplus::PixelFormat kFormatPremultipliedArgb = static_cast<Gdiplus::PixelFormat>(0x000E200B);

Gdiplus::Color Rgba(BYTE r, BYTE g, BYTE b, BYTE a = 255) { return Gdiplus::Color(a, r, g, b); }

struct Palette {
    Gdiplus::Color background;
    Gdiplus::Color border;
    Gdiplus::Color accent;
    Gdiplus::Color text;
    Gdiplus::Color textDim;
    bool light = false;
};

Palette PaletteFor(PanelTheme theme) {
    switch (theme) {
        case PanelTheme::Cachy:
            return {Rgba(11, 26, 39), Rgba(90, 190, 255, 60), Rgba(90, 190, 255), Rgba(236, 245, 250),
                    Rgba(236, 245, 250, 155), false};
        case PanelTheme::Midnight:
            return {Rgba(13, 14, 22), Rgba(150, 160, 255, 50), Rgba(150, 160, 255), Rgba(232, 234, 245),
                    Rgba(232, 234, 245, 155), false};
        case PanelTheme::Frost:
            return {Rgba(243, 246, 249), Rgba(20, 26, 34, 40), Rgba(13, 118, 110), Rgba(24, 30, 38),
                    Rgba(24, 30, 38, 150), true};
        case PanelTheme::Graphite:
        default:
            return {Rgba(26, 28, 33), Rgba(255, 255, 255, 30), Rgba(47, 212, 180), Rgba(236, 241, 246),
                    Rgba(236, 241, 246, 150), false};
    }
}

void AddRoundRect(Gdiplus::GraphicsPath& path, const Gdiplus::RectF& rect, float radius) {
    const float maxRadius = std::min(rect.Width, rect.Height) * 0.5f;
    const float r = std::max(0.0f, std::min(radius, maxRadius));
    if (r <= 0.5f) {
        path.AddRectangle(rect);
        return;
    }
    const float d = r * 2.0f;
    path.AddArc(rect.X, rect.Y, d, d, 180.0f, 90.0f);
    path.AddArc(rect.X + rect.Width - d, rect.Y, d, d, 270.0f, 90.0f);
    path.AddArc(rect.X + rect.Width - d, rect.Y + rect.Height - d, d, d, 0.0f, 90.0f);
    path.AddArc(rect.X, rect.Y + rect.Height - d, d, d, 90.0f, 90.0f);
    path.CloseFigure();
}

void FillRoundRect(Gdiplus::Graphics& graphics, const Gdiplus::RectF& rect, float radius, const Gdiplus::Color& color) {
    Gdiplus::GraphicsPath path;
    AddRoundRect(path, rect, radius);
    Gdiplus::SolidBrush brush(color);
    graphics.FillPath(&brush, &path);
}

float DpiScaleFor(HWND hwnd) {
    HDC dc = hwnd ? GetDC(hwnd) : GetDC(nullptr);
    int dpi = dc ? GetDeviceCaps(dc, LOGPIXELSY) : 96;
    if (dc) ReleaseDC(hwnd, dc);
    if (dpi <= 0) dpi = 96;
    return static_cast<float>(dpi) / 96.0f;
}

}  // namespace

bool StartMenu::Create(HINSTANCE instance) {
    instance_ = instance;

    WNDCLASSEXW wc{};
    wc.cbSize = sizeof(wc);
    wc.lpfnWndProc = &StartMenu::WndProc;
    wc.hInstance = instance;
    wc.lpszClassName = L"CachyInterface.StartMenu";
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    RegisterClassExW(&wc);

    hwnd_ = CreateWindowExW(WS_EX_LAYERED | WS_EX_TOOLWINDOW | WS_EX_TOPMOST | WS_EX_NOACTIVATE, wc.lpszClassName,
                            L"CachyInterface", WS_POPUP, 0, 0, 10, 10, nullptr, nullptr, instance, this);
    return hwnd_ != nullptr;
}

void StartMenu::Destroy() {
    if (hwnd_) {
        KillTimer(hwnd_, kAnimationTimer);
        DestroyWindow(hwnd_);
        hwnd_ = nullptr;
    }
    FreeAppShortcuts(apps_);
    appsLoaded_ = false;
}

void StartMenu::LoadApps() {
    if (appsLoaded_) return;
    apps_ = LoadStartMenuApps();
    appsLoaded_ = true;
}

void StartMenu::Toggle(const RECT& anchor, PanelEdge edge) {
    if (visible_ && !closing_) {
        RequestClose();
        return;
    }
    Show(anchor, edge);
}

void StartMenu::Show(const RECT& anchor, PanelEdge edge) {
    if (!hwnd_) return;

    if (visible_) {
        closing_ = false;
        return;
    }

    LoadApps();
    scale_ = DpiScaleFor(hwnd_);
    edge_ = edge;

    HMONITOR monitor = MonitorFromRect(&anchor, MONITOR_DEFAULTTONEAREST);
    MONITORINFO info{};
    info.cbSize = sizeof(info);
    if (!GetMonitorInfoW(monitor, &info)) return;
    const RECT work = info.rcWork;

    int width = static_cast<int>(std::min(600.0f * scale_, (work.right - work.left) * 0.72f));
    int height = static_cast<int>(std::min(470.0f * scale_, (work.bottom - work.top) * 0.72f));
    width = std::max(width, 360);
    height = std::max(height, 300);

    int x = anchor.left;
    int y = anchor.top - height - static_cast<int>(8 * scale_);
    switch (edge) {
        case PanelEdge::Top:
            y = anchor.bottom + static_cast<int>(8 * scale_);
            break;
        case PanelEdge::Left:
            x = anchor.right + static_cast<int>(8 * scale_);
            y = anchor.bottom - height;
            break;
        case PanelEdge::Right:
            x = anchor.left - width - static_cast<int>(8 * scale_);
            y = anchor.bottom - height;
            break;
        case PanelEdge::Bottom:
        default:
            break;
    }

    x = std::max<int>(work.left + 8, std::min<int>(x, work.right - width - 8));
    y = std::max<int>(work.top + 8, std::min<int>(y, work.bottom - height - 8));

    basePosition_ = POINT{x, y};
    windowSize_ = SIZE{width, height};

    anim_ = 0.0f;
    closing_ = false;
    visible_ = true;
    hover_ = -1;
    mouseDown_ = false;
    scrollRow_ = 0;
    hits_.clear();

    SetWindowPos(hwnd_, HWND_TOPMOST, x, y + static_cast<int>(12 * scale_), width, height,
                 SWP_NOACTIVATE | SWP_SHOWWINDOW);
    SetTimer(hwnd_, kAnimationTimer, kFrameMs, nullptr);
    Paint();
}

void StartMenu::RequestClose() {
    if (!visible_ || closing_) return;
    closing_ = true;
    SetTimer(hwnd_, kAnimationTimer, kFrameMs, nullptr);
}

void StartMenu::HideNow() {
    visible_ = false;
    closing_ = false;
    hover_ = -1;
    if (hwnd_) {
        KillTimer(hwnd_, kAnimationTimer);
        ShowWindow(hwnd_, SW_HIDE);
    }
}

void StartMenu::Tick() {
    if (!visible_) return;

    if (closing_) {
        anim_ -= 0.18f;
        if (anim_ <= 0.0f) {
            anim_ = 0.0f;
            HideNow();
            return;
        }
        ApplyFrame();
        return;
    }

    if (anim_ < 1.0f) {
        anim_ = std::min(1.0f, anim_ + 0.18f);
        ApplyFrame();
        if (anim_ >= 1.0f) SetTimer(hwnd_, kAnimationTimer, kIdleMs, nullptr);
        return;
    }

    const bool down = (GetAsyncKeyState(VK_LBUTTON) & 0x8000) != 0;
    POINT cursor{};
    GetCursorPos(&cursor);
    RECT rect{};
    GetWindowRect(hwnd_, &rect);

    if (down && !mouseDown_ && !PtInRect(&rect, cursor)) {
        HWND under = WindowFromPoint(cursor);
        DWORD pid = 0;
        if (under) GetWindowThreadProcessId(under, &pid);
        if (pid != GetCurrentProcessId()) RequestClose();
    }
    mouseDown_ = down;

    if (GetAsyncKeyState(VK_ESCAPE) & 0x0001) RequestClose();
}

void StartMenu::ApplyFrame() {
    if (!hwnd_) return;
    const float t = std::max(0.0f, std::min(1.0f, anim_));
    const int offset = static_cast<int>(std::lround((1.0f - t) * 12.0f * scale_));
    const int dy = (closing_ || edge_ == PanelEdge::Top) ? -offset : offset;
    SetWindowPos(hwnd_, HWND_TOPMOST, basePosition_.x, basePosition_.y + dy, windowSize_.cx, windowSize_.cy,
                 SWP_NOACTIVATE | SWP_SHOWWINDOW);
    Paint();
}

void StartMenu::Paint() {
    if (!hwnd_ || !visible_) return;

    RECT rc{};
    GetWindowRect(hwnd_, &rc);
    const int width = rc.right - rc.left;
    const int height = rc.bottom - rc.top;
    if (width <= 0 || height <= 0) return;

    HDC screen = GetDC(nullptr);
    if (!screen) return;
    HDC memory = CreateCompatibleDC(screen);
    if (!memory) {
        ReleaseDC(nullptr, screen);
        return;
    }

    BITMAPINFO bmi{};
    bmi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    bmi.bmiHeader.biWidth = width;
    bmi.bmiHeader.biHeight = -height;
    bmi.bmiHeader.biPlanes = 1;
    bmi.bmiHeader.biBitCount = 32;
    bmi.bmiHeader.biCompression = BI_RGB;

    void* bits = nullptr;
    HBITMAP dib = CreateDIBSection(screen, &bmi, DIB_RGB_COLORS, &bits, nullptr, 0);
    if (!dib || !bits) {
        if (dib) DeleteObject(dib);
        DeleteDC(memory);
        ReleaseDC(nullptr, screen);
        return;
    }
    HGDIOBJ previous = SelectObject(memory, dib);

    {
        Gdiplus::Bitmap canvas(width, height, width * 4, kFormatPremultipliedArgb, static_cast<BYTE*>(bits));
        if (canvas.GetLastStatus() == Gdiplus::Ok) {
            Gdiplus::Graphics graphics(&canvas);
            graphics.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
            graphics.SetPixelOffsetMode(Gdiplus::PixelOffsetModeHighQuality);
            graphics.SetTextRenderingHint(Gdiplus::TextRenderingHintAntiAliasGridFit);
            graphics.Clear(Gdiplus::Color(0, 0, 0, 0));
            Draw(graphics, width, height);
        }
    }

    BLENDFUNCTION blend{};
    blend.BlendOp = AC_SRC_OVER;
    blend.SourceConstantAlpha = static_cast<BYTE>(std::lround(255.0f * std::max(0.0f, std::min(1.0f, anim_))));
    blend.AlphaFormat = AC_SRC_ALPHA;

    POINT source{0, 0};
    SIZE size{width, height};
    POINT destination{rc.left, rc.top};
    UpdateLayeredWindow(hwnd_, screen, &destination, &size, memory, &source, 0, &blend, ULW_ALPHA);

    SelectObject(memory, previous);
    DeleteObject(dib);
    DeleteDC(memory);
    ReleaseDC(nullptr, screen);
}

void StartMenu::Draw(Gdiplus::Graphics& graphics, int width, int height) {
    const Settings& s = App::Instance().S();
    const Palette palette = PaletteFor(s.theme);
    const float sc = scale_;
    const float w = static_cast<float>(width);
    const float h = static_cast<float>(height);
    const float pad = 16.0f * sc;

    Gdiplus::GraphicsPath card;
    AddRoundRect(card, Gdiplus::RectF(1.0f, 1.0f, w - 2.0f, h - 2.0f), 14.0f * sc);
    Gdiplus::SolidBrush background(Gdiplus::Color(250, palette.background.GetRed(), palette.background.GetGreen(),
                                                  palette.background.GetBlue()));
    graphics.FillPath(&background, &card);
    Gdiplus::Pen border(palette.border, 1.0f);
    graphics.DrawPath(&border, &card);

    Gdiplus::StringFormat left;
    left.SetAlignment(Gdiplus::StringAlignmentNear);
    left.SetLineAlignment(Gdiplus::StringAlignmentCenter);

    Gdiplus::Font title(L"Segoe UI", std::max(12.0f, 16.0f * sc), Gdiplus::FontStyleBold, Gdiplus::UnitPixel);
    Gdiplus::SolidBrush textBrush(palette.text);
    if (title.GetLastStatus() == Gdiplus::Ok) {
        const std::wstring titleText = ToWide(S("Applications", "Приложения"));
        graphics.DrawString(titleText.c_str(), -1, &title,
                            Gdiplus::RectF(pad, 8.0f * sc, w - pad * 2.0f, 30.0f * sc), &left, &textBrush);
    }

    Gdiplus::Font hint(L"Segoe UI", std::max(8.0f, 9.0f * sc), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
    Gdiplus::StringFormat right;
    right.SetAlignment(Gdiplus::StringAlignmentFar);
    right.SetLineAlignment(Gdiplus::StringAlignmentCenter);
    if (hint.GetLastStatus() == Gdiplus::Ok) {
        Gdiplus::SolidBrush dimBrush(palette.textDim);
        graphics.DrawString(L"Esc", -1, &hint, Gdiplus::RectF(w - pad - 40.0f * sc, 8.0f * sc, 40.0f * sc, 30.0f * sc),
                            &right, &dimBrush);
    }

    const float gridTop = 44.0f * sc;
    const float footerHeight = 52.0f * sc;
    const float tileWidth = (w - pad * 2.0f) / static_cast<float>(kColumns);
    const float tileHeight = 84.0f * sc;

    visibleRows_ = std::max(1, static_cast<int>(std::floor((h - gridTop - footerHeight - pad * 0.5f) / tileHeight)));
    const int totalItems = static_cast<int>(apps_.size());
    const int totalRows = (totalItems + kColumns - 1) / kColumns;
    maxScroll_ = std::max(0, totalRows - visibleRows_);
    scrollRow_ = std::min(std::max(0, scrollRow_), maxScroll_);

    hits_.clear();
    const int first = scrollRow_ * kColumns;
    const int last = std::min(totalItems, first + visibleRows_ * kColumns);
    for (int index = first; index < last; ++index) {
        const int slot = index - first;
        const int row = slot / kColumns;
        const int column = slot % kColumns;
        Hit hit;
        hit.rect = Gdiplus::RectF(pad + column * tileWidth, gridTop + row * tileHeight, tileWidth, tileHeight);
        hit.kind = HitKind::App;
        hit.app = index;
        hits_.push_back(hit);
    }

    const Gdiplus::Color hoverFill = palette.light ? Rgba(18, 24, 32, 26) : Rgba(255, 255, 255, 22);

    Gdiplus::Font label(L"Segoe UI", std::max(8.5f, 10.0f * sc), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
    Gdiplus::StringFormat nameFormat;
    nameFormat.SetAlignment(Gdiplus::StringAlignmentCenter);
    nameFormat.SetLineAlignment(Gdiplus::StringAlignmentNear);
    nameFormat.SetTrimming(Gdiplus::StringTrimmingEllipsisCharacter);
    nameFormat.SetFormatFlags(Gdiplus::StringFormatFlagsLineLimit);

    for (size_t i = 0; i < hits_.size(); ++i) {
        const Hit& hit = hits_[i];
        const bool hovered = (static_cast<int>(i) == hover_);
        if (hovered) FillRoundRect(graphics, hit.rect, 9.0f * sc, hoverFill);

        if (hit.app < 0 || hit.app >= totalItems) continue;
        const AppShortcut& app = apps_[static_cast<size_t>(hit.app)];

        if (app.icon) {
            const float side = std::min(34.0f * sc, hit.rect.Width - 16.0f * sc);
            const Gdiplus::RectF box(hit.rect.X + (hit.rect.Width - side) * 0.5f, hit.rect.Y + 8.0f * sc, side, side);
            graphics.DrawImage(app.icon, box);
        }

        if (label.GetLastStatus() == Gdiplus::Ok) {
            const Gdiplus::RectF nameRect(hit.rect.X + 4.0f * sc, hit.rect.Y + 46.0f * sc, hit.rect.Width - 8.0f * sc,
                                          hit.rect.Height - 50.0f * sc);
            Gdiplus::SolidBrush nameBrush(palette.text);
            graphics.DrawString(app.name.c_str(), -1, &label, nameRect, &nameFormat, &nameBrush);
        }
    }

    if (totalItems == 0) {
        Gdiplus::SolidBrush dimBrush(palette.textDim);
        const std::wstring emptyText = ToWide(S("No applications found", "Приложения не найдены"));
        graphics.DrawString(emptyText.c_str(), -1, &label, Gdiplus::RectF(pad, gridTop, w - pad * 2.0f, 40.0f * sc),
                            &left, &dimBrush);
    }

    const float buttonHeight = 32.0f * sc;
    const float buttonWidth = std::min(130.0f * sc, (w - pad * 2.0f - 10.0f * sc) * 0.5f);
    const Gdiplus::RectF settingsRect(pad, h - pad - buttonHeight, buttonWidth, buttonHeight);
    const Gdiplus::RectF exitRect(settingsRect.X + settingsRect.Width + 8.0f * sc, settingsRect.Y, buttonWidth,
                                  buttonHeight);

    {
        Hit hit;
        hit.kind = HitKind::Settings;
        hit.rect = settingsRect;
        hits_.push_back(hit);
        hit.kind = HitKind::Exit;
        hit.rect = exitRect;
        hits_.push_back(hit);
    }

    auto drawFooterButton = [&](const Gdiplus::RectF& rect, const std::wstring& text) {
        FillRoundRect(graphics, rect, 9.0f * sc, Rgba(255, 255, 255, palette.light ? 40 : 18));
        Gdiplus::StringFormat centered;
        centered.SetAlignment(Gdiplus::StringAlignmentCenter);
        centered.SetLineAlignment(Gdiplus::StringAlignmentCenter);
        Gdiplus::SolidBrush brush(palette.text);
        if (label.GetLastStatus() == Gdiplus::Ok) {
            graphics.DrawString(text.c_str(), -1, &label, rect, &centered, &brush);
        }
    };
    drawFooterButton(settingsRect, ToWide(S("Settings", "Настройки")));
    drawFooterButton(exitRect, ToWide(S("Exit", "Выход")));

    if (maxScroll_ > 0) {
        const float trackX = w - pad * 0.55f;
        const float trackTop = gridTop;
        const float trackHeight = visibleRows_ * tileHeight;
        FillRoundRect(graphics, Gdiplus::RectF(trackX, trackTop, 3.0f * sc, trackHeight), 1.5f * sc,
                      Rgba(255, 255, 255, palette.light ? 60 : 24));
        const float thumbHeight = std::max(24.0f * sc, trackHeight * static_cast<float>(visibleRows_) /
                                                            static_cast<float>(visibleRows_ + maxScroll_));
        const float travel = trackHeight - thumbHeight;
        const float progress = maxScroll_ > 0 ? static_cast<float>(scrollRow_) / static_cast<float>(maxScroll_) : 0.0f;
        FillRoundRect(graphics, Gdiplus::RectF(trackX - 1.0f * sc, trackTop + travel * progress, 5.0f * sc,
                                               thumbHeight),
                      2.5f * sc, palette.accent);
    }
}

int StartMenu::HitTest(int x, int y) const {
    for (size_t i = 0; i < hits_.size(); ++i) {
        if (hits_[i].rect.Contains(static_cast<float>(x), static_cast<float>(y))) return static_cast<int>(i);
    }
    return -1;
}

void StartMenu::Launch(int index) {
    if (index < 0 || index >= static_cast<int>(apps_.size())) return;
    ShellExecuteW(nullptr, L"open", apps_[static_cast<size_t>(index)].path.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
    RequestClose();
}

LRESULT CALLBACK StartMenu::WndProc(HWND hwnd, UINT message, WPARAM wparam, LPARAM lparam) {
    StartMenu* self = nullptr;
    if (message == WM_NCCREATE) {
        auto* create = reinterpret_cast<CREATESTRUCTW*>(lparam);
        self = static_cast<StartMenu*>(create->lpCreateParams);
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
        if (self) self->hwnd_ = hwnd;
    } else {
        self = reinterpret_cast<StartMenu*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    }

    if (self) return self->HandleMessage(message, wparam, lparam);
    return DefWindowProcW(hwnd, message, wparam, lparam);
}

LRESULT StartMenu::HandleMessage(UINT message, WPARAM wparam, LPARAM lparam) {
    switch (message) {
        case WM_TIMER:
            if (wparam == kAnimationTimer) {
                Tick();
                return 0;
            }
            break;

        case WM_PAINT: {
            PAINTSTRUCT ps{};
            BeginPaint(hwnd_, &ps);
            EndPaint(hwnd_, &ps);
            return 0;
        }

        case WM_ERASEBKGND:
            return 1;

        case WM_MOUSEMOVE: {
            const int x = GET_X_LPARAM(lparam);
            const int y = GET_Y_LPARAM(lparam);
            const int hover = HitTest(x, y);
            if (hover != hover_) {
                hover_ = hover;
                Paint();
            }
            TRACKMOUSEEVENT track{};
            track.cbSize = sizeof(track);
            track.dwFlags = TME_LEAVE;
            track.hwndTrack = hwnd_;
            TrackMouseEvent(&track);
            return 0;
        }

        case WM_MOUSELEAVE:
            if (hover_ != -1) {
                hover_ = -1;
                Paint();
            }
            return 0;

        case WM_LBUTTONUP: {
            if (closing_) return 0;
            const int index = HitTest(GET_X_LPARAM(lparam), GET_Y_LPARAM(lparam));
            if (index < 0 || static_cast<size_t>(index) >= hits_.size()) return 0;
            const Hit& hit = hits_[static_cast<size_t>(index)];
            if (hit.kind == HitKind::Settings) {
                RequestClose();
                App::Instance().ShowSettings();
            } else if (hit.kind == HitKind::Exit) {
                App::Instance().Quit();
            } else {
                Launch(hit.app);
            }
            return 0;
        }

        case WM_MOUSEWHEEL: {
            const int delta = GET_WHEEL_DELTA_WPARAM(wparam) / WHEEL_DELTA;
            scrollRow_ -= delta;
            hover_ = -1;
            Paint();
            return 0;
        }

        case WM_DPICHANGED:
            scale_ = DpiScaleFor(hwnd_);
            Paint();
            return 0;

        default:
            break;
    }
    return DefWindowProcW(hwnd_, message, wparam, lparam);
}
