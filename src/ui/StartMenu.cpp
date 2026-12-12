#include "ui/StartMenu.h"

#include <windowsx.h>
#include <shellapi.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>

#include "core/App.h"
#include "core/Text.h"
#include "resource.h"
#include "ui/Theme.h"

namespace {

constexpr UINT_PTR kAnimationTimer = 2;
constexpr UINT kFrameMs = 15;
constexpr UINT kIdleMs = 80;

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
    const int limit = std::max(20, std::min(500, App::Instance().S().menuMaxApps));
    if (static_cast<int>(apps_.size()) > limit) {
        for (size_t i = static_cast<size_t>(limit); i < apps_.size(); ++i) delete apps_[i].icon;
        apps_.resize(static_cast<size_t>(limit));
    }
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
    const Settings& settings = App::Instance().S();
    scale_ = theme::DpiScaleFor(hwnd_);
    edge_ = edge;

    HMONITOR monitor = MonitorFromRect(&anchor, MONITOR_DEFAULTTONEAREST);
    MONITORINFO info{};
    info.cbSize = sizeof(info);
    if (!GetMonitorInfoW(monitor, &info)) return;
    const RECT work = info.rcWork;

    const int workWidth = work.right - work.left;
    const int workHeight = work.bottom - work.top;
    int width = static_cast<int>(std::min(settings.menuWidth * scale_, workWidth * 0.82f));
    int height = static_cast<int>(std::min(settings.menuHeight * scale_, workHeight * 0.82f));
    width = std::max(width, std::min(360, workWidth));
    height = std::max(height, std::min(300, workHeight));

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

    const bool animate = settings.animations && settings.menuAnimations;
    anim_ = animate ? 0.0f : 1.0f;
    closing_ = false;
    visible_ = true;
    hover_ = -1;
    mouseDown_ = false;
    scrollRow_ = 0;
    hits_.clear();

    SetWindowPos(hwnd_, HWND_TOPMOST, x, y + (animate ? static_cast<int>(12 * scale_) : 0), width, height,
                 SWP_NOACTIVATE | SWP_SHOWWINDOW);
    SetTimer(hwnd_, kAnimationTimer, animate ? kFrameMs : kIdleMs, nullptr);
    Paint();
}

void StartMenu::RequestClose() {
    if (!visible_ || closing_) return;
    const Settings& settings = App::Instance().S();
    if (!settings.animations || !settings.menuAnimations) {
        HideNow();
        return;
    }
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

    const Settings& settings = App::Instance().S();

    if (closing_) {
        anim_ -= 0.14f + std::max(1, settings.menuAnimationSpeed) * 0.014f;
        if (anim_ <= 0.0f) {
            anim_ = 0.0f;
            HideNow();
            return;
        }
        ApplyFrame();
        return;
    }

    if (anim_ < 1.0f) {
        anim_ = std::min(1.0f, anim_ + 0.14f + std::max(1, settings.menuAnimationSpeed) * 0.014f);
        ApplyFrame();
        if (anim_ >= 1.0f) SetTimer(hwnd_, kAnimationTimer, kIdleMs, nullptr);
        return;
    }

    POINT cursor{};
    GetCursorPos(&cursor);
    RECT rect{};
    GetWindowRect(hwnd_, &rect);

    if (settings.startMenuOutsideClick) {
        const bool down = (GetAsyncKeyState(VK_LBUTTON) & 0x8000) != 0;
        if (down && !mouseDown_ && !PtInRect(&rect, cursor)) {
            HWND under = WindowFromPoint(cursor);
            DWORD pid = 0;
            if (under) GetWindowThreadProcessId(under, &pid);
            if (pid != GetCurrentProcessId()) RequestClose();
        }
        mouseDown_ = down;
    }

    if (settings.startMenuEscapeCloses && (GetAsyncKeyState(VK_ESCAPE) & 0x0001)) RequestClose();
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
        Gdiplus::Bitmap canvas(width, height, width * 4, theme::kPremultipliedArgb, static_cast<BYTE*>(bits));
        if (canvas.GetLastStatus() == Gdiplus::Ok) {
            Gdiplus::Graphics graphics(&canvas);
            graphics.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
            graphics.SetPixelOffsetMode(Gdiplus::PixelOffsetModeHighQuality);
            graphics.SetTextRenderingHint(Gdiplus::TextRenderingHintAntiAliasGridFit);
            graphics.Clear(Gdiplus::Color(0, 0, 0, 0));
            Draw(graphics, width, height);
        }
    }

    const Settings& settings = App::Instance().S();
    const bool animate = settings.animations && settings.menuAnimations;
    BLENDFUNCTION blend{};
    blend.BlendOp = AC_SRC_OVER;
    blend.SourceConstantAlpha =
        animate ? static_cast<BYTE>(std::lround(255.0f * std::max(0.0f, std::min(1.0f, anim_)))) : 255;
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
    const theme::Palette palette = theme::PaletteFor(s, s.menuOpacity);
    const float sc = scale_;
    const float w = static_cast<float>(width);
    const float h = static_cast<float>(height);
    const float pad = s.menuPadding * sc;
    const float radius = s.menuRadius * sc;

    Gdiplus::GraphicsPath card;
    theme::AddRoundRect(card, Gdiplus::RectF(1.0f, 1.0f, w - 2.0f, h - 2.0f), radius);

    if (s.gradient) {
        Gdiplus::LinearGradientBrush background(Gdiplus::RectF(1.0f, 1.0f, w - 2.0f, h - 2.0f),
                                                palette.background, palette.backgroundAlt, 90.0f);
        graphics.FillPath(&background, &card);
    } else {
        Gdiplus::SolidBrush background(palette.background);
        graphics.FillPath(&background, &card);
    }
    Gdiplus::Pen border(palette.border, std::max(1.0f, 1.0f * sc));
    graphics.DrawPath(&border, &card);

    if (s.menuShowAccentLine) {
        Gdiplus::Pen accent(theme::WithAlpha(palette.accent, 190), std::max(1.0f, 1.5f * sc));
        graphics.DrawLine(&accent, pad + 6.0f * sc, 2.0f, w - pad - 6.0f * sc, 2.0f);
    }

    const float headerHeight = s.menuShowHeader ? std::max(30.0f, s.menuHeaderHeight * sc) : 0.0f;
    float contentTop = pad;
    if (s.menuShowHeader) {
        Gdiplus::Font title(L"Segoe UI", std::max(12.0f, 16.0f * sc), Gdiplus::FontStyleBold, Gdiplus::UnitPixel);
        Gdiplus::SolidBrush textBrush(palette.text);
        Gdiplus::StringFormat left;
        left.SetAlignment(Gdiplus::StringAlignmentNear);
        left.SetLineAlignment(Gdiplus::StringAlignmentCenter);
        left.SetFormatFlags(Gdiplus::StringFormatFlagsNoWrap);
        const std::wstring titleText = ToWide(S("Applications", "Приложения"));
        graphics.DrawString(titleText.c_str(), -1, &title,
                            Gdiplus::RectF(pad, pad * 0.4f, w - pad * 2.0f, headerHeight - pad * 0.4f), &left,
                            &textBrush);

        Gdiplus::Font smallFont(L"Segoe UI", std::max(8.0f, 9.0f * sc), Gdiplus::FontStyleRegular,
                            Gdiplus::UnitPixel);
        Gdiplus::SolidBrush dimBrush(palette.textDim);
        Gdiplus::StringFormat right;
        right.SetAlignment(Gdiplus::StringAlignmentFar);
        right.SetLineAlignment(Gdiplus::StringAlignmentCenter);

        float rightEdge = w - pad;
        if (s.menuShowEscHint) {
            const std::wstring hint = L"Esc";
            Gdiplus::RectF hintRect(rightEdge - 36.0f * sc, pad * 0.4f, 36.0f * sc, headerHeight - pad * 0.4f);
            graphics.DrawString(hint.c_str(), -1, &smallFont, hintRect, &right, &dimBrush);
            rightEdge -= 46.0f * sc;
        }

        if (s.menuShowClock) {
            SYSTEMTIME now{};
            GetLocalTime(&now);
            wchar_t clock[32] = {};
            if (s.use24Hour) {
                swprintf_s(clock, L"%02d:%02d", now.wHour, now.wMinute);
            } else {
                const int hour = now.wHour % 12 == 0 ? 12 : now.wHour % 12;
                swprintf_s(clock, L"%d:%02d", hour, now.wMinute);
            }
            const float clockWidth = 58.0f * sc;
            const Gdiplus::RectF clockRect(rightEdge - clockWidth, pad * 0.4f, clockWidth,
                                           headerHeight - pad * 0.4f);
            Gdiplus::SolidBrush clockBrush(palette.clock);
            graphics.DrawString(clock, -1, &smallFont, clockRect, &right, &clockBrush);
            rightEdge -= clockWidth + 8.0f * sc;
        }

        if (s.menuShowVersion) {
            const std::wstring version = ToWide(std::string("v") + CACHY_VERSION);
            const Gdiplus::RectF versionRect(rightEdge - 54.0f * sc, pad * 0.4f, 54.0f * sc,
                                             headerHeight - pad * 0.4f);
            graphics.DrawString(version.c_str(), -1, &smallFont, versionRect, &right, &dimBrush);
        }

        contentTop += headerHeight;
    }

    const float footerHeight =
        (s.menuShowFooter && (s.menuShowSettings || s.menuShowExit)) ? 46.0f * sc : 0.0f;
    const float gridTop = contentTop;
    const float gridHeight = std::max(40.0f * sc, h - gridTop - footerHeight - pad * 0.5f);
    const int columns = std::max(2, std::min(8, s.menuColumns));
    const float tileWidth = (w - pad * 2.0f) / static_cast<float>(columns);
    const float tileHeight = std::max(48.0f * sc, s.menuTileHeight * sc);
    const int visibleRows = std::max(1, static_cast<int>(std::floor(gridHeight / tileHeight)));
    const int totalItems = static_cast<int>(apps_.size());
    const int totalRows = (totalItems + columns - 1) / columns;
    maxScroll_ = std::max(0, totalRows - visibleRows);
    scrollRow_ = std::min(std::max(0, scrollRow_), maxScroll_);

    hits_.clear();
    const int first = scrollRow_ * columns;
    const int last = std::min(totalItems, first + visibleRows * columns);
    for (int index = first; index < last; ++index) {
        const int slot = index - first;
        const int row = slot / columns;
        const int column = slot % columns;
        Hit hit;
        hit.rect = Gdiplus::RectF(pad + column * tileWidth, gridTop + row * tileHeight, tileWidth, tileHeight);
        hit.kind = HitKind::App;
        hit.app = index;
        hits_.push_back(hit);
    }

    const Gdiplus::Color hoverBase = s.customHover ? theme::FromArgb(s.colorHover)
                                                   : (palette.light ? Gdiplus::Color(18, 24, 32)
                                                                    : Gdiplus::Color(255, 255, 255));
    const Gdiplus::Color hoverFill = theme::WithAlpha(hoverBase, s.menuHoverOpacity);

    Gdiplus::Font label(L"Segoe UI", std::max(8.5f, 10.0f * sc),
                        s.menuTextBold ? Gdiplus::FontStyleBold : Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
    Gdiplus::StringFormat nameFormat;
    nameFormat.SetAlignment(Gdiplus::StringAlignmentCenter);
    nameFormat.SetLineAlignment(Gdiplus::StringAlignmentNear);
    nameFormat.SetTrimming(Gdiplus::StringTrimmingEllipsisCharacter);
    nameFormat.SetFormatFlags(Gdiplus::StringFormatFlagsLineLimit);

    for (size_t i = 0; i < hits_.size(); ++i) {
        const Hit& hit = hits_[i];
        if (static_cast<int>(i) == hover_) {
            theme::FillRoundRect(graphics, hit.rect, 10.0f * sc, hoverFill);
        }

        if (hit.app < 0 || hit.app >= totalItems) continue;
        const AppShortcut& app = apps_[static_cast<size_t>(hit.app)];

        if (app.icon) {
            const float side =
                std::max(0.0f, std::min(s.menuIconSize * sc, std::min(hit.rect.Width, hit.rect.Height) - 16.0f * sc));
            const Gdiplus::RectF box(hit.rect.X + (hit.rect.Width - side) * 0.5f, hit.rect.Y + 9.0f * sc, side, side);
            graphics.DrawImage(app.icon, box);
        }

        if (s.menuShowNames) {
            const Gdiplus::RectF nameRect(hit.rect.X + 4.0f * sc, hit.rect.Y + hit.rect.Height * 0.55f,
                                          hit.rect.Width - 8.0f * sc, hit.rect.Height * 0.4f);
            Gdiplus::SolidBrush nameBrush(palette.text);
            graphics.DrawString(app.name.c_str(), -1, &label, nameRect, &nameFormat, &nameBrush);
        }
    }

    if (totalItems == 0) {
        Gdiplus::SolidBrush dimBrush(palette.textDim);
        const std::wstring emptyText = ToWide(S("No applications found", "Приложения не найдены"));
        Gdiplus::StringFormat left;
        left.SetAlignment(Gdiplus::StringAlignmentNear);
        graphics.DrawString(emptyText.c_str(), -1, &label,
                            Gdiplus::RectF(pad, gridTop, w - pad * 2.0f, 40.0f * sc), &left, &dimBrush);
    }

    if (maxScroll_ > 0) {
        const float trackX = w - pad * 0.55f;
        const float trackTop = gridTop;
        const float trackHeight = visibleRows * tileHeight;
        theme::FillRoundRect(graphics, Gdiplus::RectF(trackX, trackTop, 3.0f * sc, trackHeight), 1.5f * sc,
                             theme::WithAlpha(palette.text, 22));
        const float thumbHeight =
            std::max(24.0f * sc, trackHeight * static_cast<float>(visibleRows) /
                                     static_cast<float>(visibleRows + maxScroll_));
        const float travel = trackHeight - thumbHeight;
        const float progress =
            maxScroll_ > 0 ? static_cast<float>(scrollRow_) / static_cast<float>(maxScroll_) : 0.0f;
        theme::FillRoundRect(graphics,
                             Gdiplus::RectF(trackX - 1.0f * sc, trackTop + travel * progress, 5.0f * sc,
                                            thumbHeight),
                             2.5f * sc, palette.accent);
    }

    if (footerHeight > 0.0f) {
        const float buttonHeight = 32.0f * sc;
        const float buttonY = h - pad - buttonHeight;
        const float available = w - pad * 2.0f;
        const int buttonCount = (s.menuShowSettings ? 1 : 0) + (s.menuShowExit ? 1 : 0);
        const float gap = 8.0f * sc;
        const float buttonWidth =
            buttonCount == 2 ? (available - gap) * 0.5f : std::min(180.0f * sc, available);
        float buttonX = pad;

        auto addButton = [&](HitKind kind, const wchar_t* text) {
            Hit hit;
            hit.kind = kind;
            hit.rect = Gdiplus::RectF(buttonX, buttonY, buttonWidth, buttonHeight);
            hits_.push_back(hit);

            theme::FillRoundRect(graphics, hit.rect, 9.0f * sc, theme::WithAlpha(palette.text, 20));
            Gdiplus::StringFormat centered;
            centered.SetAlignment(Gdiplus::StringAlignmentCenter);
            centered.SetLineAlignment(Gdiplus::StringAlignmentCenter);
            Gdiplus::SolidBrush brush(palette.text);
            graphics.DrawString(text, -1, &label, hit.rect, &centered, &brush);
            buttonX += buttonWidth + gap;
        };

        if (s.menuShowSettings) addButton(HitKind::Settings, ToWide(S("Settings", "Настройки")).c_str());
        if (s.menuShowExit) addButton(HitKind::Exit, ToWide(S("Exit", "Выход")).c_str());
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
    if (App::Instance().S().menuCloseOnLaunch) RequestClose();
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
            if (!App::Instance().S().startMenuWheelScroll) return 0;
            const int delta = GET_WHEEL_DELTA_WPARAM(wparam) / WHEEL_DELTA;
            scrollRow_ -= delta;
            hover_ = -1;
            Paint();
            return 0;
        }

        case WM_DPICHANGED:
            scale_ = theme::DpiScaleFor(hwnd_);
            Paint();
            return 0;

        default:
            break;
    }
    return DefWindowProcW(hwnd_, message, wparam, lparam);
}
