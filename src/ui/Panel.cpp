#include "ui/Panel.h"

#include <windowsx.h>

#include <dwmapi.h>
#include <mmsystem.h>
#include <shellapi.h>
#include <shlwapi.h>
#include <wininet.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cwchar>
#include <iterator>
#include <string>
#include <vector>

#include "core/App.h"
#include "core/AppCatalog.h"
#include "core/Autostart.h"
#include "resource.h"
#include "ui/Theme.h"

namespace {

constexpr UINT_PTR kTickTimer = 1;
constexpr UINT kTickIntervalMs = 80;
constexpr UINT kAppBarCallback = WM_APP + 10;

BOOL CALLBACK CollectMonitorProc(HMONITOR monitor, HDC, LPRECT, LPARAM lparam) {
    reinterpret_cast<std::vector<HMONITOR>*>(lparam)->push_back(monitor);
    return TRUE;
}

void DrawShowDesktopIcon(Gdiplus::Graphics& graphics, const Gdiplus::RectF& rect, const Gdiplus::Color& color,
                         float scale) {
    const float width = rect.Width * 0.44f;
    const float height = width * 0.76f;
    const Gdiplus::RectF box(rect.X + (rect.Width - width) * 0.5f, rect.Y + (rect.Height - height) * 0.5f, width,
                             height);

    Gdiplus::Pen pen(color, std::max(1.0f, 1.2f * scale));
    graphics.DrawRectangle(&pen, box);

    Gdiplus::SolidBrush brush(color);
    const float barWidth = std::max(1.5f, 2.0f * scale);
    graphics.FillRectangle(&brush, box.X + box.Width - barWidth - 3.0f * scale, box.Y + 3.0f * scale, barWidth,
                           box.Height - 6.0f * scale);
}

Gdiplus::Image* ImageFromResource(HINSTANCE instance, int resourceId, IStream** keepAlive) {
    HRSRC res = FindResourceW(instance, MAKEINTRESOURCEW(resourceId), RT_RCDATA);
    if (!res) return nullptr;
    HGLOBAL handle = LoadResource(instance, res);
    if (!handle) return nullptr;
    const void* data = LockResource(handle);
    DWORD size = SizeofResource(instance, res);
    if (!data || size == 0) return nullptr;

    IStream* stream = SHCreateMemStream(static_cast<const BYTE*>(data), size);
    if (!stream) return nullptr;

    Gdiplus::Image* image = Gdiplus::Image::FromStream(stream, FALSE);
    if (!image || image->GetLastStatus() != Gdiplus::Ok) {
        delete image;
        stream->Release();
        return nullptr;
    }
    *keepAlive = stream;
    return image;
}

struct EnumContext {
    std::vector<HWND> found;
    DWORD processId = 0;
};

BOOL CALLBACK CollectWindowsProc(HWND hwnd, LPARAM lparam) {
    auto* ctx = reinterpret_cast<EnumContext*>(lparam);
    if (!IsWindowVisible(hwnd)) return TRUE;
    if (GetWindowTextLengthW(hwnd) == 0) return TRUE;
    if (GetAncestor(hwnd, GA_ROOT) != hwnd) return TRUE;

    const LONG_PTR exStyle = GetWindowLongPtrW(hwnd, GWL_EXSTYLE);
    if (exStyle & WS_EX_TOOLWINDOW) return TRUE;

    DWORD pid = 0;
    GetWindowThreadProcessId(hwnd, &pid);
    if (pid == ctx->processId) return TRUE;

    int cloaked = 0;
    if (SUCCEEDED(DwmGetWindowAttribute(hwnd, DWMWA_CLOAKED, &cloaked, sizeof(cloaked))) && cloaked != 0) {
        return TRUE;
    }

    ctx->found.push_back(hwnd);
    return TRUE;
}

Gdiplus::Bitmap* LoadWindowBitmap(HWND window) {
    DWORD_PTR big = 0;
    if (SendMessageTimeoutW(window, WM_GETICON, ICON_BIG, 0, SMTO_ABORTIFHUNG, 40, &big) && big != 0) {
        Gdiplus::Bitmap* bitmap = Gdiplus::Bitmap::FromHICON(reinterpret_cast<HICON>(big));
        if (bitmap && bitmap->GetLastStatus() == Gdiplus::Ok) return bitmap;
        delete bitmap;
    }

    HICON fallback = reinterpret_cast<HICON>(GetClassLongPtrW(window, GCLP_HICON));
    if (!fallback) fallback = reinterpret_cast<HICON>(GetClassLongPtrW(window, GCLP_HICONSM));
    if (!fallback) fallback = LoadIconW(nullptr, IDI_APPLICATION);
    if (!fallback) return nullptr;

    Gdiplus::Bitmap* bitmap = Gdiplus::Bitmap::FromHICON(fallback);
    if (bitmap && bitmap->GetLastStatus() == Gdiplus::Ok) return bitmap;
    delete bitmap;
    return nullptr;
}

}  // namespace

bool Panel::Create(HINSTANCE instance) {
    instance_ = instance;

    WNDCLASSEXW wc{};
    wc.cbSize = sizeof(wc);
    wc.style = CS_DBLCLKS;
    wc.lpfnWndProc = &Panel::WndProc;
    wc.hInstance = instance;
    wc.lpszClassName = L"CachyInterface.Panel";
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    RegisterClassExW(&wc);

    hwnd_ = CreateWindowExW(WS_EX_LAYERED | WS_EX_TOOLWINDOW | WS_EX_TOPMOST | WS_EX_NOACTIVATE, wc.lpszClassName,
                            L"CachyInterface", WS_POPUP, 0, 0, 10, 10, nullptr, nullptr, instance, this);
    if (!hwnd_) return false;

    CreateTipWindow();
    LoadIcons();
    LoadPinned();
    hoverTick_ = GetTickCount64();
    SetTimer(hwnd_, kTickTimer, kTickIntervalMs, nullptr);
    return true;
}

bool Panel::CreateTipWindow() {
    WNDCLASSEXW wc{};
    wc.cbSize = sizeof(wc);
    wc.lpfnWndProc = &Panel::TipProc;
    wc.hInstance = instance_;
    wc.lpszClassName = L"CachyInterface.PanelTip";
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    RegisterClassExW(&wc);

    tipHwnd_ = CreateWindowExW(WS_EX_LAYERED | WS_EX_TOOLWINDOW | WS_EX_TOPMOST | WS_EX_NOACTIVATE | WS_EX_TRANSPARENT,
                               wc.lpszClassName, L"CachyInterface", WS_POPUP, 0, 0, 10, 10, nullptr, nullptr,
                               instance_, this);
    return tipHwnd_ != nullptr;
}

void Panel::Destroy() {
    HideTip();
    if (tipHwnd_) {
        DestroyWindow(tipHwnd_);
        tipHwnd_ = nullptr;
    }
    if (hwnd_) {
        KillTimer(hwnd_, kTickTimer);
        if (appbarRegistered_) {
            APPBARDATA abd{};
            abd.cbSize = sizeof(abd);
            abd.hWnd = hwnd_;
            SHAppBarMessage(ABM_REMOVE, &abd);
            appbarRegistered_ = false;
        }
        DestroyWindow(hwnd_);
        hwnd_ = nullptr;
    }

    for (auto& entry : icons_) delete entry.second;
    icons_.clear();
    for (PinnedApp& app : pinned_) delete app.icon;
    pinned_.clear();
    ReleaseIcons();
}

bool Panel::LoadIcons() {
    iconBlue_ = ImageFromResource(instance_, IDB_CACHY_BLUE, &iconBlueStream_);
    iconWhite_ = ImageFromResource(instance_, IDB_CACHY_WHITE, &iconWhiteStream_);
    return iconBlue_ != nullptr || iconWhite_ != nullptr;
}

void Panel::ReleaseIcons() {
    delete iconBlue_;
    delete iconWhite_;
    iconBlue_ = nullptr;
    iconWhite_ = nullptr;
    if (iconBlueStream_) {
        iconBlueStream_->Release();
        iconBlueStream_ = nullptr;
    }
    if (iconWhiteStream_) {
        iconWhiteStream_->Release();
        iconWhiteStream_ = nullptr;
    }
}

void Panel::LoadPinned() {
    for (PinnedApp& app : pinned_) delete app.icon;
    pinned_.clear();

    std::vector<AppShortcut> shortcuts = LoadPinnedApps();
    for (AppShortcut& shortcut : shortcuts) {
        PinnedApp app;
        app.name = shortcut.name;
        app.path = shortcut.path;
        app.icon = shortcut.icon;
        shortcut.icon = nullptr;
        pinned_.push_back(std::move(app));
        if (pinned_.size() >= 24) break;
    }
    FreeAppShortcuts(shortcuts);
}

void Panel::LaunchPinned(int index) const {
    if (index < 0 || index >= static_cast<int>(pinned_.size())) return;
    ShellExecuteW(nullptr, L"open", pinned_[static_cast<size_t>(index)].path.c_str(), nullptr, nullptr,
                  SW_SHOWNORMAL);
}

bool Panel::RefreshItems() {
    EnumContext ctx;
    ctx.processId = GetCurrentProcessId();
    EnumWindows(&CollectWindowsProc, reinterpret_cast<LPARAM>(&ctx));

    std::vector<HWND> ordered;
    ordered.reserve(ctx.found.size());
    for (HWND window : windows_) {
        if (!IsWindow(window)) continue;
        if (std::find(ctx.found.begin(), ctx.found.end(), window) == ctx.found.end()) continue;
        ordered.push_back(window);
    }
    for (HWND window : ctx.found) {
        if (std::find(ordered.begin(), ordered.end(), window) == ordered.end()) ordered.push_back(window);
    }

    const int limit = std::max(1, std::min(64, settings_.maxTaskButtons));
    if (ordered.size() > static_cast<size_t>(limit)) ordered.resize(static_cast<size_t>(limit));

    const bool changed = (ordered != windows_);
    windows_ = std::move(ordered);
    PruneIconCache();
    return changed;
}

Gdiplus::Bitmap* Panel::IconFor(HWND window) {
    const auto it = icons_.find(window);
    if (it != icons_.end()) return it->second;

    Gdiplus::Bitmap* bitmap = LoadWindowBitmap(window);
    icons_.emplace(window, bitmap);
    return bitmap;
}

void Panel::PruneIconCache() {
    for (auto it = icons_.begin(); it != icons_.end();) {
        const bool alive =
            IsWindow(it->first) && std::find(windows_.begin(), windows_.end(), it->first) != windows_.end();
        if (!alive) {
            delete it->second;
            it = icons_.erase(it);
        } else {
            ++it;
        }
    }
}

void Panel::Apply(const Settings& settings) {
    if (!hwnd_) return;

    settings_ = settings;
    scale_ = theme::DpiScaleFor(hwnd_);

    if (!settings_.panelEnabled) {
        if (appbarRegistered_) {
            APPBARDATA abd{};
            abd.cbSize = sizeof(abd);
            abd.hWnd = hwnd_;
            SHAppBarMessage(ABM_REMOVE, &abd);
            appbarRegistered_ = false;
        }
        hasRequest_ = false;
        HideTip();
        ShowWindow(hwnd_, SW_HIDE);
        visible_ = false;
        return;
    }

    const bool wasVisible = visible_;
    visible_ = true;
    suppressed_ = false;
    if (!settings_.autoHide) hideProgress_ = 0.0f;
    RefreshItems();
    UpdateClockText();
    Position();

    if (!wasVisible) ShowWindow(hwnd_, SW_SHOWNOACTIVATE);
    ApplyWindowOffset();
    Paint();
}

void Panel::InvalidatePosition() {
    hasRequest_ = false;
    hideProgress_ = 0.0f;
}

void Panel::Tick() {
    if (!hwnd_ || !visible_) return;

    const ULONGLONG now = GetTickCount64();

    if (settings_.hideWhenFullscreen) {
        const bool fullscreen = IsFullscreenForeground();
        if (fullscreen && !suppressed_) {
            suppressed_ = true;
            HideTip();
            ShowWindow(hwnd_, SW_HIDE);
        } else if (!fullscreen && suppressed_) {
            suppressed_ = false;
            ShowWindow(hwnd_, SW_SHOWNOACTIVATE);
            ApplyWindowOffset();
        }
    }

    if (suppressed_) return;

    UpdateAutoHide(now);

    if (now - lastRefresh_ >= static_cast<ULONGLONG>(std::max(250, settings_.refreshInterval))) {
        lastRefresh_ = now;
        bool changed = RefreshItems();
        if (settings_.watchTaskbar && settings_.hideNativeTaskbar && settings_.panelEnabled &&
            IsNativeTaskbarVisible()) {
            SetNativeTaskbarVisible(false, settings_.hideSecondaryTaskbars);
            hasRequest_ = false;
            Position();
            changed = true;
        }
        if (changed) Paint();
    }

    SYSTEMTIME local{};
    GetLocalTime(&local);
    const int minute = local.wHour * 60 + local.wMinute;
    const bool secondTick = settings_.showSeconds && local.wSecond != lastSecond_;
    if (minute != lastMinute_ || secondTick) {
        UpdateClockText();
        Paint();
    }

    UpdateTooltip(now);
}

void Panel::Position() {
    if (!hwnd_) return;

    HMONITOR monitor = TargetMonitor();
    MONITORINFO info{};
    info.cbSize = sizeof(info);
    if (!GetMonitorInfoW(monitor, &info)) return;

    const RECT& screen = info.rcMonitor;

    int thicknessPx = static_cast<int>(std::lround(settings_.thickness * scale_));
    if (settings_.matchNativeThickness) {
        const int native = NativeTaskbarThickness();
        if (native > 0) thicknessPx = native;
    }
    thicknessPx = std::max(20, thicknessPx);

    const int inset = static_cast<int>(std::lround(settings_.edgeInset * scale_));
    const int reserve = thicknessPx + inset * 2;
    const bool horizontal = (settings_.edge == static_cast<int>(PanelEdge::Bottom) ||
                             settings_.edge == static_cast<int>(PanelEdge::Top));

    RECT bar = screen;
    UINT edge = ABE_BOTTOM;

    switch (static_cast<PanelEdge>(settings_.edge)) {
        case PanelEdge::Top:
            edge = ABE_TOP;
            bar.bottom = screen.top + reserve;
            break;
        case PanelEdge::Left:
            edge = ABE_LEFT;
            bar.right = screen.left + reserve;
            break;
        case PanelEdge::Right:
            edge = ABE_RIGHT;
            bar.left = screen.right - reserve;
            break;
        case PanelEdge::Bottom:
        default:
            edge = ABE_BOTTOM;
            bar.top = screen.bottom - reserve;
            break;
    }

    const int fullLength = horizontal ? (screen.right - screen.left) : (screen.bottom - screen.top);
    if (!settings_.fullWidth) {
        const int length = std::max(80, fullLength * std::max(10, std::min(100, settings_.panelWidthPercent)) / 100);
        int offset = 0;
        switch (static_cast<ContentAlign>(settings_.panelAnchor)) {
            case ContentAlign::Center:
                offset = (fullLength - length) / 2;
                break;
            case ContentAlign::End:
                offset = fullLength - length;
                break;
            case ContentAlign::Start:
            default:
                break;
        }
        if (horizontal) {
            bar.left = screen.left + offset;
            bar.right = bar.left + length;
        } else {
            bar.top = screen.top + offset;
            bar.bottom = bar.top + length;
        }
    }

    const bool useAppBar = settings_.reserveWorkArea && settings_.fullWidth;

    if (hasRequest_ && lastEdge_ == edge && EqualRect(&lastRequest_, &bar) &&
        appbarRegistered_ == useAppBar) {
        baseRect_ = bar;
        ApplyWindowOffset();
        return;
    }

    if (!useAppBar && appbarRegistered_) {
        APPBARDATA abd{};
        abd.cbSize = sizeof(abd);
        abd.hWnd = hwnd_;
        SHAppBarMessage(ABM_REMOVE, &abd);
        appbarRegistered_ = false;
    }

    if (useAppBar) {
        APPBARDATA abd{};
        abd.cbSize = sizeof(abd);
        abd.hWnd = hwnd_;
        abd.uCallbackMessage = kAppBarCallback;

        if (!appbarRegistered_) {
            SHAppBarMessage(ABM_NEW, &abd);
            appbarRegistered_ = true;
        }

        abd.uEdge = edge;
        abd.rc = bar;
        SHAppBarMessage(ABM_QUERYPOS, &abd);

        switch (edge) {
            case ABE_TOP:
                abd.rc.bottom = abd.rc.top + reserve;
                break;
            case ABE_LEFT:
                abd.rc.right = abd.rc.left + reserve;
                break;
            case ABE_RIGHT:
                abd.rc.left = abd.rc.right - reserve;
                break;
            default:
                abd.rc.top = abd.rc.bottom - reserve;
                break;
        }

        SHAppBarMessage(ABM_SETPOS, &abd);

        RECT target = abd.rc;
        if (target.right - target.left < 8 || target.bottom - target.top < 8) target = bar;
        bar = target;
    }

    baseRect_ = bar;
    lastRequest_ = bar;
    lastEdge_ = edge;
    hasRequest_ = true;
    ApplyWindowOffset();
}

void Panel::ApplyWindowOffset() {
    if (!hwnd_ || suppressed_) return;

    const bool horizontal = (settings_.edge == static_cast<int>(PanelEdge::Bottom) ||
                             settings_.edge == static_cast<int>(PanelEdge::Top));
    const int reserve = horizontal ? (baseRect_.bottom - baseRect_.top) : (baseRect_.right - baseRect_.left);
    const int strip = std::max(1, static_cast<int>(std::lround(settings_.autoHideStrip * scale_)));
    const float progress = std::max(0.0f, std::min(1.0f, hideProgress_));
    const int offset = static_cast<int>(std::lround((reserve - strip) * progress));

    int x = baseRect_.left;
    int y = baseRect_.top;
    switch (static_cast<PanelEdge>(settings_.edge)) {
        case PanelEdge::Top:
            y -= offset;
            break;
        case PanelEdge::Left:
            x -= offset;
            break;
        case PanelEdge::Right:
            x += offset;
            break;
        case PanelEdge::Bottom:
        default:
            y += offset;
            break;
    }

    SetWindowPos(hwnd_, settings_.alwaysOnTop ? HWND_TOPMOST : HWND_NOTOPMOST, x, y,
                 baseRect_.right - baseRect_.left, baseRect_.bottom - baseRect_.top,
                 SWP_NOACTIVATE | (visible_ ? SWP_SHOWWINDOW : 0));
}

HMONITOR Panel::TargetMonitor() const {
    if (settings_.monitorIndex < 0) return MonitorFromPoint(POINT{0, 0}, MONITOR_DEFAULTTOPRIMARY);

    std::vector<HMONITOR> monitors;
    EnumDisplayMonitors(nullptr, nullptr, CollectMonitorProc, reinterpret_cast<LPARAM>(&monitors));
    if (settings_.monitorIndex < static_cast<int>(monitors.size())) {
        return monitors[static_cast<size_t>(settings_.monitorIndex)];
    }
    return MonitorFromPoint(POINT{0, 0}, MONITOR_DEFAULTTOPRIMARY);
}

RECT Panel::ScreenRect(const Gdiplus::RectF& rect) const {
    RECT window{};
    GetWindowRect(hwnd_, &window);
    return RECT{window.left + static_cast<LONG>(std::lround(rect.X)),
                window.top + static_cast<LONG>(std::lround(rect.Y)),
                window.left + static_cast<LONG>(std::lround(rect.X + rect.Width)),
                window.top + static_cast<LONG>(std::lround(rect.Y + rect.Height))};
}

void Panel::UpdateClockText() {
    SYSTEMTIME now{};
    GetLocalTime(&now);

    wchar_t timeBuffer[64] = {};
    const wchar_t* timeFormat = L"HH:mm";
    if (settings_.use24Hour) {
        timeFormat = settings_.showSeconds ? L"HH:mm:ss" : L"HH:mm";
    } else {
        timeFormat = settings_.showSeconds ? L"h:mm:ss tt" : L"h:mm tt";
    }
    if (GetTimeFormatW(LOCALE_USER_DEFAULT, 0, &now, timeFormat, timeBuffer, 64) == 0) {
        swprintf_s(timeBuffer, L"%02d:%02d", now.wHour, now.wMinute);
    }

    std::wstring time = timeBuffer;
    std::wstring date;
    if (settings_.showDate) {
        std::wstring format;
        if (settings_.showWeekday) format = settings_.showWeekdayShort ? L"ddd, " : L"dddd, ";
        format += L"dd MMM";
        if (settings_.dateShowYear) format += L" yyyy";

        wchar_t dateBuffer[128] = {};
        if (GetDateFormatW(LOCALE_USER_DEFAULT, 0, &now, format.c_str(), dateBuffer, 128) != 0) {
            date = dateBuffer;
        }
    }

    if (settings_.uppercaseClock) {
        time = theme::Uppercase(time);
        date = theme::Uppercase(date);
    }

    timeText_ = time;
    dateText_ = date;
    lastMinute_ = now.wHour * 60 + now.wMinute;
    lastSecond_ = now.wSecond;
}

void Panel::UpdateAutoHide(ULONGLONG now) {
    if (!settings_.autoHide) {
        if (hideProgress_ != 0.0f) {
            hideProgress_ = 0.0f;
            ApplyWindowOffset();
        }
        hoverTick_ = now;
        return;
    }

    if (settings_.autoHideMaximizedOnly) {
        HWND foreground = GetForegroundWindow();
        if (!foreground || !IsZoomed(foreground)) {
            if (hideProgress_ != 0.0f) {
                hideProgress_ = 0.0f;
                ApplyWindowOffset();
            }
            hoverTick_ = now;
            return;
        }
    }

    POINT cursor{};
    GetCursorPos(&cursor);

    RECT window{};
    GetWindowRect(hwnd_, &window);
    const bool inside = PtInRect(&window, cursor) != FALSE;

    MONITORINFO info{};
    info.cbSize = sizeof(info);
    const int strip = std::max(4, static_cast<int>(std::lround(settings_.autoHideStrip * scale_)) + 3);
    bool nearEdge = false;
    if (GetMonitorInfoW(TargetMonitor(), &info)) {
        switch (static_cast<PanelEdge>(settings_.edge)) {
            case PanelEdge::Top:
                nearEdge = cursor.y <= info.rcMonitor.top + strip;
                break;
            case PanelEdge::Left:
                nearEdge = cursor.x <= info.rcMonitor.left + strip;
                break;
            case PanelEdge::Right:
                nearEdge = cursor.x >= info.rcMonitor.right - strip;
                break;
            case PanelEdge::Bottom:
            default:
                nearEdge = cursor.y >= info.rcMonitor.bottom - strip;
                break;
        }
    }

    const bool keepVisible = inside || nearEdge || App::Instance().SettingsVisible() ||
                             App::Instance().StartMenuVisible();
    if (keepVisible) hoverTick_ = now;

    const bool hide = !keepVisible &&
                      (now - hoverTick_ >= static_cast<ULONGLONG>(std::max(100, settings_.autoHideDelay)));

    const float target = hide ? 1.0f : 0.0f;
    if (hideProgress_ == target) return;

    if (settings_.autoHideAnimation && settings_.animations) {
        const float speed = 0.06f + std::max(1, settings_.animationSpeed) * 0.012f;
        hideProgress_ += (target - hideProgress_) * speed;
        if (std::fabs(target - hideProgress_) < 0.004f) hideProgress_ = target;
    } else {
        hideProgress_ = target;
    }

    ApplyWindowOffset();
    if (hideProgress_ > 0.25f) HideTip();
}

bool Panel::IsFullscreenForeground() const {
    HWND foreground = GetForegroundWindow();
    if (!foreground) return false;

    DWORD pid = 0;
    GetWindowThreadProcessId(foreground, &pid);
    if (pid == GetCurrentProcessId()) return false;

    wchar_t className[64] = {};
    if (GetClassNameW(foreground, className, 64) != 0) {
        if (wcscmp(className, L"Progman") == 0 || wcscmp(className, L"WorkerW") == 0 ||
            wcscmp(className, L"Shell_TrayWnd") == 0) {
            return false;
        }
    }

    if (!IsWindowVisible(foreground)) return false;

    RECT window{};
    if (!GetWindowRect(foreground, &window)) return false;

    MONITORINFO info{};
    info.cbSize = sizeof(info);
    if (!GetMonitorInfoW(MonitorFromWindow(foreground, MONITOR_DEFAULTTONEAREST), &info)) return false;

    const RECT& screen = info.rcMonitor;
    return window.left <= screen.left + 1 && window.top <= screen.top + 1 &&
           window.right >= screen.right - 1 && window.bottom >= screen.bottom - 1;
}

void Panel::Paint() {
    if (!hwnd_ || !visible_ || suppressed_) return;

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

    BLENDFUNCTION blend{};
    blend.BlendOp = AC_SRC_OVER;
    blend.SourceConstantAlpha = 255;
    blend.AlphaFormat = AC_SRC_ALPHA;

    POINT source{0, 0};
    SIZE size{width, height};
    POINT destination{rc.left, rc.top};
    UpdateLayeredWindow(hwnd_, screen, &destination, &size, memory, &source, 0, &blend, ULW_ALPHA);

    SelectObject(memory, previous);
    DeleteObject(dib);
    DeleteDC(memory);
    ReleaseDC(nullptr, screen);
    lastPaintTick_ = GetTickCount64();
}

void Panel::Draw(Gdiplus::Graphics& graphics, int width, int height) {
    const Settings& s = settings_;
    const theme::Palette palette = theme::PaletteFor(s);
    const bool horizontal = (s.edge == static_cast<int>(PanelEdge::Bottom) ||
                             s.edge == static_cast<int>(PanelEdge::Top));
    const float sc = scale_;

    const float inset = static_cast<float>(s.edgeInset) * sc;
    const float radius = static_cast<float>(s.cornerRadius) * sc;
    const Gdiplus::RectF panelRect(inset, inset, static_cast<float>(width) - inset * 2.0f,
                                   static_cast<float>(height) - inset * 2.0f);
    if (panelRect.Width <= 4.0f || panelRect.Height <= 4.0f) return;

    Gdiplus::GraphicsPath panelPath;
    theme::AddRoundRect(panelPath, panelRect, radius);

    if (s.gradient) {
        float angle = 90.0f;
        switch (static_cast<PanelEdge>(s.edge)) {
            case PanelEdge::Top:
                angle = 270.0f;
                break;
            case PanelEdge::Left:
                angle = 0.0f;
                break;
            case PanelEdge::Right:
                angle = 180.0f;
                break;
            case PanelEdge::Bottom:
            default:
                break;
        }
        Gdiplus::LinearGradientBrush background(panelRect, palette.background, palette.backgroundAlt, angle);
        graphics.FillPath(&background, &panelPath);
    } else {
        Gdiplus::SolidBrush background(palette.background);
        graphics.FillPath(&background, &panelPath);
    }

    if (s.showBorder && s.borderThickness > 0) {
        Gdiplus::Pen border(palette.border, std::max(1.0f, s.borderThickness * sc));
        graphics.DrawPath(&border, &panelPath);
    }

    float innerEdgeX = 0.0f;
    float innerEdgeY = 0.0f;
    switch (static_cast<PanelEdge>(s.edge)) {
        case PanelEdge::Top:
            innerEdgeY = panelRect.Y + panelRect.Height - 0.6f;
            break;
        case PanelEdge::Left:
            innerEdgeX = panelRect.X + panelRect.Width - 0.6f;
            break;
        case PanelEdge::Right:
            innerEdgeX = panelRect.X + 0.6f;
            break;
        case PanelEdge::Bottom:
        default:
            innerEdgeY = panelRect.Y + 0.6f;
            break;
    }

    if (s.showTopHighlight && s.topHighlightOpacity > 0) {
        const Gdiplus::Color highlight =
            theme::WithAlpha(palette.light ? Gdiplus::Color(0, 0, 0) : Gdiplus::Color(255, 255, 255),
                             s.topHighlightOpacity);
        Gdiplus::Pen pen(highlight, std::max(1.0f, 1.0f * sc));
        if (horizontal) {
            graphics.DrawLine(&pen, panelRect.X + radius + 6.0f * sc, innerEdgeY,
                              panelRect.X + panelRect.Width - radius - 6.0f * sc, innerEdgeY);
        } else {
            graphics.DrawLine(&pen, innerEdgeX, panelRect.Y + radius + 6.0f * sc, innerEdgeX,
                              panelRect.Y + panelRect.Height - radius - 6.0f * sc);
        }
    }

    if (s.accentLine && s.accentLineOpacity > 0) {
        const Gdiplus::Color accent = theme::WithAlpha(palette.accent, s.accentLineOpacity);
        const float thickness = std::max(1.0f, s.accentLineThickness * sc);
        if (horizontal) {
            const float start = panelRect.X + radius + 8.0f * sc;
            const float end = panelRect.X + panelRect.Width - radius - 8.0f * sc;
            const float available = std::max(0.0f, end - start);
            const float length = available * std::max(0, std::min(100, s.accentLineLength)) / 100.0f;
            const float x = s.accentLineCentered ? start + (available - length) * 0.5f : start;
            Gdiplus::Pen pen(accent, thickness);
            graphics.DrawLine(&pen, x, innerEdgeY, x + length, innerEdgeY);
        } else {
            const float start = panelRect.Y + radius + 8.0f * sc;
            const float end = panelRect.Y + panelRect.Height - radius - 8.0f * sc;
            const float available = std::max(0.0f, end - start);
            const float length = available * std::max(0, std::min(100, s.accentLineLength)) / 100.0f;
            const float y = s.accentLineCentered ? start + (available - length) * 0.5f : start;
            Gdiplus::Pen pen(accent, thickness);
            graphics.DrawLine(&pen, innerEdgeX, y, innerEdgeX, y + length);
        }
    }

    const float pad = static_cast<float>(s.contentPadding) * sc;
    const float alongOffset = (horizontal ? s.contentOffsetX : s.contentOffsetY) * sc;
    const float crossOffset = (horizontal ? s.contentOffsetY : s.contentOffsetX) * sc;
    const float alongStart = (horizontal ? panelRect.X : panelRect.Y) + pad + alongOffset;
    const float alongEnd = (horizontal ? panelRect.X + panelRect.Width : panelRect.Y + panelRect.Height) - pad +
                           alongOffset;
    const float crossStart = (horizontal ? panelRect.Y : panelRect.X) + pad + crossOffset;
    const float crossEnd = (horizontal ? panelRect.Y + panelRect.Height : panelRect.X + panelRect.Width) - pad +
                           crossOffset;
    const float crossSize = std::max(16.0f, crossEnd - crossStart);
    const float gap = std::max(0.0f, static_cast<float>(s.appSpacing) * sc);

    auto makeAlongRect = [&](float along, float length) {
        if (horizontal) return Gdiplus::RectF(along, crossStart, length, crossSize);
        return Gdiplus::RectF(crossStart, along, crossSize, length);
    };

    Gdiplus::Font fontLabel(L"Segoe UI", std::max(8.5f, 10.0f * sc),
                            s.boldTaskLabels ? Gdiplus::FontStyleBold : Gdiplus::FontStyleRegular,
                            Gdiplus::UnitPixel);
    Gdiplus::Font fontStart(L"Segoe UI", std::max(8.5f, 10.0f * sc),
                            s.boldStartLabel ? Gdiplus::FontStyleBold : Gdiplus::FontStyleRegular,
                            Gdiplus::UnitPixel);
    Gdiplus::StringFormat measureFormat;
    measureFormat.SetFormatFlags(Gdiplus::StringFormatFlagsNoWrap);
    measureFormat.SetTrimming(Gdiplus::StringTrimmingEllipsisCharacter);

    auto measure = [&](Gdiplus::Font& font, const std::wstring& text) {
        if (text.empty()) return 0.0f;
        Gdiplus::RectF bounds;
        graphics.MeasureString(text.c_str(), -1, &font, Gdiplus::PointF(0.0f, 0.0f), &measureFormat, &bounds);
        return bounds.Width;
    };

    hits_.clear();

    const float desktopWidth = s.showDesktopButton ? std::max(20.0f, s.desktopButtonWidth * sc) : 0.0f;
    const float clockWidth = s.showClock ? (horizontal ? std::max(50.0f, s.clockWidth * sc) : crossSize) : 0.0f;

    std::vector<HitKind> trayOrder;
    float trayWidth = 0.0f;
    if (s.showTray) {
        auto slotWidth = [&](HitKind kind) {
            float slot = s.trayIconSize * sc + s.traySpacing * sc * 2.0f;
            if (kind == HitKind::TrayBattery && s.showBatteryPercent) slot += 30.0f * sc;
            return slot;
        };
        if (s.showVolume) {
            trayOrder.push_back(HitKind::TrayVolume);
            trayWidth += slotWidth(HitKind::TrayVolume);
        }
        if (s.showNetwork) {
            trayOrder.push_back(HitKind::TrayNetwork);
            trayWidth += slotWidth(HitKind::TrayNetwork);
        }
        if (s.showBattery) {
            trayOrder.push_back(HitKind::TrayBattery);
            trayWidth += slotWidth(HitKind::TrayBattery);
        }
    }

    float cursor = alongEnd;
    Gdiplus::RectF desktopRect;
    Gdiplus::RectF clockRect;
    Gdiplus::RectF trayRect;
    if (desktopWidth > 0.0f) {
        cursor -= desktopWidth;
        desktopRect = makeAlongRect(cursor, desktopWidth);
        cursor -= gap;
    }
    if (clockWidth > 0.0f) {
        cursor -= clockWidth;
        clockRect = makeAlongRect(cursor, clockWidth);
        cursor -= gap;
    }
    if (trayWidth > 0.0f) {
        cursor -= trayWidth;
        trayRect = makeAlongRect(cursor, trayWidth);
        cursor -= gap;
    }
    const float rightClusterStart = cursor;

    float areaStart = alongStart;
    float areaEnd = std::max(alongStart, rightClusterStart);
    float startWidth = 0.0f;
    Gdiplus::RectF startRect;
    std::wstring startLabel;
    if (s.showStartButton) {
        startLabel = s.startShowLabel ? theme::Truncate(ToWide(S("Start", "Пуск")), s.startLabelMaxChars)
                                      : std::wstring();
        startWidth = std::max(24.0f, s.startButtonWidth * sc);
        if (!startLabel.empty()) {
            startWidth = std::max(startWidth, s.startIconSize * sc + measure(fontStart, startLabel) + 18.0f * sc);
        }
        startWidth = std::min(startWidth, crossSize * 4.0f);

        if (s.startButtonLeading) {
            startRect = makeAlongRect(areaStart, startWidth);
            areaStart += startWidth + gap;
        } else {
            startRect = makeAlongRect(areaEnd - startWidth, startWidth);
            areaEnd -= startWidth + gap;
        }
        areaEnd = std::max(areaStart, areaEnd);
    }

    struct Entry {
        bool pinned = false;
        int index = -1;
        HWND window = nullptr;
        std::wstring label;
        std::wstring tip;
        float width = 0.0f;
    };

    std::vector<Entry> entries;
    const int pinnedLimit = std::max(0, std::min(24, s.maxPinned));
    if (s.showPinned) {
        for (int i = 0; i < static_cast<int>(pinned_.size()) && i < pinnedLimit; ++i) {
            const PinnedApp& app = pinned_[static_cast<size_t>(i)];
            Entry entry;
            entry.pinned = true;
            entry.index = i;
            entry.tip = app.name;
            const float icon = s.pinnedIconSize * sc;
            float width = std::max(crossSize, icon + s.taskIconPadding * sc * 2.0f);
            if (horizontal && s.showPinnedLabels) {
                entry.label = theme::Truncate(app.name, s.labelMaxChars);
                width = std::max(width, icon + s.taskIconPadding * sc * 2.0f + measure(fontLabel, entry.label) +
                                           10.0f * sc);
                width = std::min(width, s.maxTaskWidth * sc);
            }
            entry.width = width;
            entries.push_back(std::move(entry));
        }
    }
    if (s.showTaskButtons) {
        const int taskLimit = std::max(1, std::min(64, s.maxTaskButtons));
        for (int i = 0; i < static_cast<int>(windows_.size()) && i < taskLimit; ++i) {
            HWND window = windows_[static_cast<size_t>(i)];
            Entry entry;
            entry.window = window;
            entry.tip = WindowTitle(window);
            const float icon = s.taskIconSize * sc;
            float width = std::max(crossSize, s.taskButtonWidth * sc);
            if (horizontal && s.showLabels) {
                entry.label = theme::Truncate(WindowTitle(window), s.labelMaxChars);
                if (s.uppercaseTaskLabels) entry.label = theme::Uppercase(entry.label);
                const float natural = icon + s.taskIconPadding * sc * 2.0f + measure(fontLabel, entry.label) +
                                      10.0f * sc;
                const float minWidth = s.taskButtonWidth * sc;
                const float maxWidth = s.autoTaskWidth ? std::max(minWidth, s.maxTaskWidth * sc) : minWidth;
                width = std::max(minWidth, std::min(natural, maxWidth));
            } else if (horizontal && s.autoTaskWidth) {
                width = std::max(width, std::min(s.maxTaskWidth * sc, s.taskButtonWidth * sc + 8.0f * sc));
            }
            entry.width = width;
            entries.push_back(std::move(entry));
        }
    }

    std::vector<Entry> chosen;
    float totalWidth = 0.0f;
    const float available = std::max(0.0f, areaEnd - areaStart);
    for (size_t i = 0; i < entries.size(); ++i) {
        const Entry& entry = entries[i];
        float extra = chosen.empty() ? 0.0f : gap;
        if (!chosen.empty() && s.showPinnedSeparator && chosen.back().pinned != entry.pinned) extra += gap;
        if (totalWidth + extra + entry.width > available + 0.5f) break;
        totalWidth += extra + entry.width;
        chosen.push_back(entry);
    }

    float contentCursor = areaStart;
    if (s.contentAlign == static_cast<int>(ContentAlign::Center)) {
        contentCursor += (available - totalWidth) * 0.5f;
    } else if (s.contentAlign == static_cast<int>(ContentAlign::End)) {
        contentCursor += available - totalWidth;
    }
    contentCursor = std::max(areaStart, contentCursor);

    float pinnedBoundary = -1.0f;
    bool previousPinned = false;
    bool havePrevious = false;
    for (size_t i = 0; i < chosen.size(); ++i) {
        const Entry& entry = chosen[i];
        if (havePrevious) {
            contentCursor += gap;
            if (s.showPinnedSeparator && entry.pinned != previousPinned) {
                contentCursor += gap;
                pinnedBoundary = contentCursor - gap * 0.5f;
            }
        }
        Gdiplus::RectF rect = makeAlongRect(contentCursor, entry.width);
        Hit hit;
        hit.rect = rect;
        hit.kind = entry.pinned ? HitKind::Pinned : HitKind::Task;
        hit.window = entry.window;
        hit.pinned = entry.index;
        hit.label = entry.label;
        hit.tip = entry.tip;
        hits_.push_back(hit);
        contentCursor += entry.width;
        previousPinned = entry.pinned;
        havePrevious = true;
    }

    if (s.showStartButton) {
        Hit hit;
        hit.kind = HitKind::Start;
        hit.rect = startRect;
        hit.label = startLabel;
        hits_.push_back(hit);
    }

    if (!trayOrder.empty()) {
        float trayCursor = horizontal ? trayRect.X : trayRect.Y;
        for (HitKind kind : trayOrder) {
            float slot = s.trayIconSize * sc + s.traySpacing * sc * 2.0f;
            if (kind == HitKind::TrayBattery && s.showBatteryPercent) slot += 30.0f * sc;
            Hit hit;
            hit.kind = kind;
            hit.rect = makeAlongRect(trayCursor, slot);
            hit.tip = kind == HitKind::TrayVolume ? ToWide(S("Volume", "Громкость"))
                      : kind == HitKind::TrayNetwork ? ToWide(S("Network", "Сеть"))
                                                     : ToWide(S("Battery", "Батарея"));
            hits_.push_back(hit);
            trayCursor += slot;
        }
    }

    if (clockWidth > 0.0f) {
        Hit hit;
        hit.kind = HitKind::Clock;
        hit.rect = clockRect;
        hit.tip = timeText_;
        hits_.push_back(hit);
    }
    if (desktopWidth > 0.0f) {
        Hit hit;
        hit.kind = HitKind::Desktop;
        hit.rect = desktopRect;
        hit.tip = ToWide(S("Show desktop", "Показать рабочий стол"));
        hits_.push_back(hit);
    }

    const Gdiplus::Color hoverBase = s.customHover ? theme::FromArgb(s.colorHover)
                                                   : (palette.light ? Gdiplus::Color(18, 24, 32)
                                                                    : Gdiplus::Color(255, 255, 255));

    auto drawSeparator = [&](float position, int opacity) {
        if (position <= 0.0f || opacity <= 0) return;
        Gdiplus::Pen pen(theme::WithAlpha(palette.border, opacity), std::max(1.0f, 1.0f * sc));
        const float halfExtent = crossSize * std::max(10, std::min(100, s.separatorHeight)) / 200.0f;
        const float center = (crossStart + crossEnd) * 0.5f;
        if (horizontal) {
            graphics.DrawLine(&pen, position, center - halfExtent, position, center + halfExtent);
        } else {
            graphics.DrawLine(&pen, center - halfExtent, position, center + halfExtent, position);
        }
    };

    auto alongOf = [&](const Gdiplus::RectF& rect) { return horizontal ? rect.X : rect.Y; };

    if (s.showStartButton && s.showStartSeparator) {
        const float position = s.startButtonLeading ? startRect.X + startRect.Width + gap * 0.5f
                                                    : startRect.X - gap * 0.5f;
        drawSeparator(position, s.startSeparatorOpacity);
    }
    drawSeparator(pinnedBoundary, 100);
    if (s.showTaskSeparator && rightClusterStart < alongEnd) {
        drawSeparator(rightClusterStart + gap * 0.5f, 100);
    }
    if (s.showClockSeparator && clockWidth > 0.0f) {
        const float position = (desktopWidth > 0.0f ? alongOf(desktopRect) : alongOf(clockRect)) - gap * 0.5f;
        drawSeparator(position, s.clockSeparatorOpacity);
    }
    if (s.trayDivider && trayWidth > 0.0f) {
        const float position = (clockWidth > 0.0f ? alongOf(clockRect) : alongOf(trayRect)) - gap * 0.5f;
        drawSeparator(position, s.trayDividerOpacity);
    }

    const HWND foreground = GetForegroundWindow();

    for (size_t i = 0; i < hits_.size(); ++i) {
        const Hit& hit = hits_[i];
        const bool hovered = (static_cast<int>(i) == hover_);

        if (hit.kind == HitKind::Start) {
            if (hovered) {
                const Gdiplus::Color fill = theme::WithAlpha(palette.accent, s.startHoverOpacity);
                if (s.startCircle) {
                    Gdiplus::SolidBrush brush(fill);
                    graphics.FillEllipse(&brush, hit.rect);
                } else {
                    theme::FillRoundRect(graphics, hit.rect, radius > 0.0f ? std::min(radius, 12.0f * sc) : 10.0f * sc,
                                         fill);
                }
                if (s.startHoverRing) {
                    if (s.startCircle) {
                        Gdiplus::Pen pen(palette.accent, std::max(1.0f, 1.2f * sc));
                        graphics.DrawEllipse(&pen, hit.rect);
                    } else {
                        theme::StrokeRoundRect(graphics, hit.rect, 10.0f * sc, palette.accent,
                                               std::max(1.0f, 1.2f * sc));
                    }
                }
            }

            Gdiplus::Image* startIcon = (s.iconStyle == static_cast<int>(IconStyle::White)) ? iconWhite_ : iconBlue_;
            if (!startIcon) startIcon = iconBlue_ ? iconBlue_ : iconWhite_;
            if (startIcon) {
                const float side = std::max(0.0f, std::min(static_cast<float>(s.startIconSize) * sc, hit.rect.Height - 8.0f * sc));
                float iconX = hit.rect.X + (hit.rect.Width - side) * 0.5f;
                if (!hit.label.empty()) iconX = hit.rect.X + 8.0f * sc;
                const Gdiplus::RectF box(iconX, hit.rect.Y + (hit.rect.Height - side) * 0.5f, side, side);
                graphics.DrawImage(startIcon, box);
            }
            if (!hit.label.empty()) {
                Gdiplus::SolidBrush brush(palette.text);
                Gdiplus::StringFormat format;
                format.SetAlignment(Gdiplus::StringAlignmentNear);
                format.SetLineAlignment(Gdiplus::StringAlignmentCenter);
                format.SetFormatFlags(Gdiplus::StringFormatFlagsNoWrap);
                const float side = std::max(0.0f, std::min(static_cast<float>(s.startIconSize) * sc, hit.rect.Height - 8.0f * sc));
                const Gdiplus::RectF textRect(hit.rect.X + side + 10.0f * sc, hit.rect.Y,
                                              hit.rect.Width - side - 16.0f * sc, hit.rect.Height);
                graphics.DrawString(hit.label.c_str(), -1, &fontStart, textRect, &format, &brush);
            }
            continue;
        }

        if (hit.kind == HitKind::Desktop) {
            if (hovered) {
                theme::FillRoundRect(graphics, hit.rect, 9.0f * sc,
                                     theme::WithAlpha(hoverBase, s.desktopHoverOpacity));
                if (s.desktopHoverOutline) {
                    theme::StrokeRoundRect(graphics, hit.rect, 9.0f * sc, theme::WithAlpha(palette.accent, 160),
                                           std::max(1.0f, 1.0f * sc));
                }
            }
            DrawShowDesktopIcon(graphics, hit.rect, palette.textDim, sc);
            continue;
        }

        if (hit.kind == HitKind::Clock) {
            DrawClock(graphics, hit.rect, hovered);
            continue;
        }

        if (hit.kind == HitKind::TrayVolume || hit.kind == HitKind::TrayNetwork ||
            hit.kind == HitKind::TrayBattery) {
            DrawTrayIcon(graphics, hit.kind, hit.rect, hovered);
            continue;
        }

        const bool active = (hit.window != nullptr && hit.window == foreground);
        if (hit.kind == HitKind::Task) {
            if (active && s.taskActiveGlow) {
                Gdiplus::RectF glow = hit.rect;
                glow.Inflate(2.0f * sc, 2.0f * sc);
                theme::FillRoundRect(graphics, glow, (s.taskButtonRadius + 2.0f) * sc,
                                     theme::WithAlpha(palette.accent, 32));
            }
            if (active) {
                theme::FillRoundRect(graphics, hit.rect, s.taskButtonRadius * sc, palette.active);
            } else if (hovered) {
                theme::FillRoundRect(graphics, hit.rect, s.taskButtonRadius * sc, palette.hover);
            }
            if (active && s.taskActiveBorder) {
                theme::StrokeRoundRect(graphics, hit.rect, s.taskButtonRadius * sc, palette.indicator,
                                       std::max(1.0f, 1.2f * sc));
            }
            if (s.taskButtonBorder) {
                theme::StrokeRoundRect(graphics, hit.rect, s.taskButtonRadius * sc,
                                       theme::WithAlpha(palette.text, s.taskButtonBorderOpacity),
                                       std::max(1.0f, 1.0f * sc));
            }
            if (s.taskHoverOutline && hovered) {
                theme::StrokeRoundRect(graphics, hit.rect, s.taskButtonRadius * sc,
                                       theme::WithAlpha(palette.accent, s.taskHoverOutlineOpacity),
                                       std::max(1.0f, 1.0f * sc));
            }
        } else if (hovered) {
            theme::FillRoundRect(graphics, hit.rect, s.taskButtonRadius * sc, palette.hover);
        }

        const bool pinnedHit = (hit.kind == HitKind::Pinned);
        const bool drawIcon = pinnedHit ? s.showPinnedIcon : s.showTaskIcon;
        if (!drawIcon && hit.label.empty()) continue;

        const float iconSide = std::max(0.0f, std::min((pinnedHit ? s.pinnedIconSize : s.taskIconSize) * sc,
                                                       hit.rect.Height - s.taskIconPadding * sc * 2.0f));
        Gdiplus::RectF iconRect = hit.rect;
        if (hit.label.empty()) {
            iconRect = Gdiplus::RectF(hit.rect.X + (hit.rect.Width - iconSide) * 0.5f,
                                      hit.rect.Y + (hit.rect.Height - iconSide) * 0.5f, iconSide, iconSide);
        } else if (horizontal) {
            const bool below = s.labelPosition == static_cast<int>(LabelPosition::Below);
            if (below) {
                iconRect = Gdiplus::RectF(hit.rect.X + (hit.rect.Width - iconSide) * 0.5f,
                                          hit.rect.Y + 4.0f * sc, iconSide, iconSide);
            } else {
                iconRect = Gdiplus::RectF(hit.rect.X + s.taskIconPadding * sc,
                                          hit.rect.Y + (hit.rect.Height - iconSide) * 0.5f, iconSide, iconSide);
            }
        } else {
            iconRect = Gdiplus::RectF(hit.rect.X + (hit.rect.Width - iconSide) * 0.5f,
                                      hit.rect.Y + (hit.rect.Height - iconSide) * 0.5f, iconSide, iconSide);
        }

        if (drawIcon) {
            Gdiplus::Bitmap* bitmap = nullptr;
            if (pinnedHit) {
                if (hit.pinned >= 0 && hit.pinned < static_cast<int>(pinned_.size())) {
                    bitmap = pinned_[static_cast<size_t>(hit.pinned)].icon;
                }
            } else {
                bitmap = IconFor(hit.window);
            }

            BYTE alpha = 255;
            if (!pinnedHit && s.dimInactiveIcons && !active) {
                alpha = static_cast<BYTE>(s.inactiveIconOpacity * 255 / 100);
            }
            const int shadowOpacity = pinnedHit ? (s.showPinnedShadow ? s.pinnedShadowOpacity : 0)
                                                : (s.iconShadow ? s.iconShadowOpacity : 0);
            DrawBitmap(graphics, bitmap, iconRect, alpha, shadowOpacity);
        }

        if (!hit.label.empty()) {
            Gdiplus::SolidBrush brush(palette.text);
            Gdiplus::StringFormat format;
            format.SetAlignment(Gdiplus::StringAlignmentNear);
            format.SetLineAlignment(Gdiplus::StringAlignmentCenter);
            format.SetFormatFlags(Gdiplus::StringFormatFlagsNoWrap);
            format.SetTrimming(Gdiplus::StringTrimmingEllipsisCharacter);
            const bool below = drawIcon && s.labelPosition == static_cast<int>(LabelPosition::Below);
            Gdiplus::RectF textRect;
            if (below) {
                textRect = Gdiplus::RectF(hit.rect.X + 4.0f * sc, hit.rect.Y + hit.rect.Height * 0.55f,
                                          hit.rect.Width - 8.0f * sc, hit.rect.Height * 0.42f);
                format.SetAlignment(Gdiplus::StringAlignmentCenter);
            } else {
                const float textLeft = drawIcon ? iconRect.X + iconRect.Width + 6.0f * sc
                                                : hit.rect.X + 8.0f * sc;
                textRect = Gdiplus::RectF(textLeft, hit.rect.Y, hit.rect.X + hit.rect.Width - 4.0f * sc - textLeft,
                                          hit.rect.Height);
            }
            if (textRect.Width > 4.0f) {
                graphics.DrawString(hit.label.c_str(), -1, &fontLabel, textRect, &format, &brush);
            }
        }

        if (hit.kind == HitKind::Task && s.showRunningIndicator) {
            const Gdiplus::Color base = active ? palette.indicator : theme::WithAlpha(palette.indicator, 170);
            const float thickness = std::max(1.0f, s.indicatorThickness * sc);
            const float fraction = std::max(0, std::min(100, s.indicatorLength)) / 100.0f;

            bool positiveEnd = s.indicatorOuter;
            if (s.edge == static_cast<int>(PanelEdge::Top) || s.edge == static_cast<int>(PanelEdge::Left)) {
                positiveEnd = !positiveEnd;
            }

            if (s.indicatorStyle == static_cast<int>(IndicatorStyle::Dot)) {
                const float radiusDot = std::max(1.5f, thickness * 1.4f);
                float cx = hit.rect.X + hit.rect.Width * 0.5f;
                float cy = hit.rect.Y + hit.rect.Height * 0.5f;
                if (horizontal) {
                    cy = positiveEnd ? hit.rect.Y + hit.rect.Height - radiusDot - 2.0f * sc
                                     : hit.rect.Y + radiusDot + 2.0f * sc;
                } else {
                    cx = positiveEnd ? hit.rect.X + hit.rect.Width - radiusDot - 2.0f * sc
                                     : hit.rect.X + radiusDot + 2.0f * sc;
                }
                Gdiplus::SolidBrush brush(base);
                graphics.FillEllipse(&brush, cx - radiusDot, cy - radiusDot, radiusDot * 2.0f, radiusDot * 2.0f);
            } else {
                const float length = std::max(4.0f, hit.rect.Width * fraction);
                Gdiplus::RectF marker;
                if (horizontal) {
                    const float x = hit.rect.X + (hit.rect.Width - length) * 0.5f;
                    const float y = positiveEnd ? hit.rect.Y + hit.rect.Height - thickness : hit.rect.Y;
                    marker = Gdiplus::RectF(x, y, length, thickness);
                } else {
                    const float y = hit.rect.Y + (hit.rect.Height - length) * 0.5f;
                    const float x = positiveEnd ? hit.rect.X + hit.rect.Width - thickness : hit.rect.X;
                    marker = Gdiplus::RectF(x, y, thickness, length);
                }
                const float markerRadius = s.indicatorStyle == static_cast<int>(IndicatorStyle::Pill)
                                               ? thickness * 0.5f
                                               : 1.0f * sc;
                theme::FillRoundRect(graphics, marker, markerRadius, base);
            }
        }
    }

    (void)iconRadius;
}

void Panel::DrawClock(Gdiplus::Graphics& graphics, const Gdiplus::RectF& rect, bool hovered) {
    const Settings& s = settings_;
    const theme::Palette palette = theme::PaletteFor(s);
    const float sc = scale_;
    const bool horizontal = (s.edge == static_cast<int>(PanelEdge::Bottom) ||
                             s.edge == static_cast<int>(PanelEdge::Top));

    if (hovered) {
        const Gdiplus::Color hoverBase = s.customHover ? theme::FromArgb(s.colorHover)
                                                       : (palette.light ? Gdiplus::Color(18, 24, 32)
                                                                        : Gdiplus::Color(255, 255, 255));
        if (s.clockHoverHighlight) {
            theme::FillRoundRect(graphics, rect, 8.0f * sc, theme::WithAlpha(hoverBase, s.clockHoverOpacity));
        }
        if (s.clockHoverOutline) {
            theme::StrokeRoundRect(graphics, rect, 8.0f * sc, theme::WithAlpha(palette.accent, 150),
                                   std::max(1.0f, 1.0f * sc));
        }
    }

    if (timeText_.empty()) return;

    const float timeSize = horizontal ? std::max(8.0f, s.clockFontSize * sc)
                                      : std::max(8.0f, std::min(s.clockFontSize * sc, rect.Width * 0.38f));
    const float dateSize = horizontal ? std::max(7.0f, s.dateFontSize * sc)
                                      : std::max(7.0f, std::min(s.dateFontSize * sc, rect.Width * 0.3f));

    Gdiplus::Font timeFont(L"Segoe UI", timeSize,
                           s.boldClock ? Gdiplus::FontStyleBold : Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
    Gdiplus::Font dateFont(L"Segoe UI", dateSize, Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
    if (timeFont.GetLastStatus() != Gdiplus::Ok) return;

    Gdiplus::StringFormat format;
    format.SetFormatFlags(Gdiplus::StringFormatFlagsNoWrap);
    format.SetTrimming(Gdiplus::StringTrimmingEllipsisCharacter);
    format.SetLineAlignment(Gdiplus::StringAlignmentCenter);
    switch (static_cast<ContentAlign>(s.clockAlign)) {
        case ContentAlign::Center:
            format.SetAlignment(Gdiplus::StringAlignmentCenter);
            break;
        case ContentAlign::End:
            format.SetAlignment(Gdiplus::StringAlignmentFar);
            break;
        case ContentAlign::Start:
        default:
            format.SetAlignment(Gdiplus::StringAlignmentNear);
            break;
    }

    Gdiplus::SolidBrush clockBrush(palette.clock);
    Gdiplus::SolidBrush dateBrush(palette.date);

    if (horizontal && s.showDate && !dateText_.empty()) {
        const Gdiplus::RectF timeRect(rect.X + 6.0f * sc, rect.Y + rect.Height * 0.08f, rect.Width - 12.0f * sc,
                                      rect.Height * 0.5f);
        const Gdiplus::RectF dateRect(rect.X + 6.0f * sc, rect.Y + rect.Height * 0.56f, rect.Width - 12.0f * sc,
                                      rect.Height * 0.36f);
        graphics.DrawString(timeText_.c_str(), -1, &timeFont, timeRect, &format, &clockBrush);
        if (dateFont.GetLastStatus() == Gdiplus::Ok) {
            graphics.DrawString(dateText_.c_str(), -1, &dateFont, dateRect, &format, &dateBrush);
        }
    } else {
        const Gdiplus::RectF timeRect(rect.X + 6.0f * sc, rect.Y, rect.Width - 12.0f * sc, rect.Height);
        graphics.DrawString(timeText_.c_str(), -1, &timeFont, timeRect, &format, &clockBrush);
    }
}

void Panel::DrawTrayIcon(Gdiplus::Graphics& graphics, HitKind kind, const Gdiplus::RectF& rect, bool hovered) {
    const Settings& s = settings_;
    const theme::Palette palette = theme::PaletteFor(s);
    const float sc = scale_;

    if (hovered && s.trayHoverHighlight) {
        theme::FillRoundRect(graphics, rect, 7.0f * sc, palette.hover);
    }

    const float side = std::max(0.0f, std::min(s.trayIconSize * sc, std::min(rect.Width, rect.Height) - 6.0f * sc));
    const Gdiplus::RectF box(rect.X + 3.0f * sc, rect.Y + (rect.Height - side) * 0.5f, side, side);
    const float penWidth = std::max(1.0f, 1.3f * sc);
    Gdiplus::Color color = palette.tray;
    Gdiplus::Pen pen(color, penWidth);
    Gdiplus::SolidBrush brush(color);

    if (kind == HitKind::TrayVolume) {
        bool muted = false;
        DWORD volume = 0;
        if (waveOutGetVolume(0, &volume) == MMSYSERR_NOERROR) muted = LOWORD(volume) == 0;

        Gdiplus::PointF points[4] = {
            Gdiplus::PointF(box.X, box.Y + box.Height * 0.36f),
            Gdiplus::PointF(box.X + box.Width * 0.26f, box.Y + box.Height * 0.36f),
            Gdiplus::PointF(box.X + box.Width * 0.52f, box.Y + box.Height * 0.12f),
            Gdiplus::PointF(box.X + box.Width * 0.52f, box.Y + box.Height * 0.88f),
        };
        Gdiplus::GraphicsPath speaker;
        speaker.AddPolygon(points, 4);
        speaker.AddRectangle(Gdiplus::RectF(box.X, box.Y + box.Height * 0.36f, box.Width * 0.26f,
                                            box.Height * 0.28f));
        graphics.FillPath(&brush, &speaker);

        if (!(muted && s.trayShowMuteState)) {
            const Gdiplus::RectF arc1(box.X + box.Width * 0.48f, box.Y + box.Height * 0.28f, box.Width * 0.3f,
                                      box.Height * 0.44f);
            const Gdiplus::RectF arc2(box.X + box.Width * 0.44f, box.Y + box.Height * 0.12f, box.Width * 0.5f,
                                      box.Height * 0.76f);
            graphics.DrawArc(&pen, arc1, -60.0f, 120.0f);
            graphics.DrawArc(&pen, arc2, -60.0f, 120.0f);
        } else {
            Gdiplus::Pen cross(color, penWidth);
            graphics.DrawLine(&cross, box.X + box.Width * 0.64f, box.Y + box.Height * 0.34f,
                              box.X + box.Width * 0.9f, box.Y + box.Height * 0.66f);
            graphics.DrawLine(&cross, box.X + box.Width * 0.9f, box.Y + box.Height * 0.34f,
                              box.X + box.Width * 0.64f, box.Y + box.Height * 0.66f);
        }
        return;
    }

    if (kind == HitKind::TrayNetwork) {
        BOOL connected = FALSE;
        DWORD flags = 0;
        InternetGetConnectedState(&flags, 0);
        connected = (flags & INTERNET_CONNECTION_CONFIGURED) != 0 || (flags & INTERNET_CONNECTION_LAN) != 0 ||
                    (flags & INTERNET_CONNECTION_MODEM) != 0;
        if (connected) color = palette.tray;
        else color = theme::WithAlpha(palette.tray, 110);
        Gdiplus::Pen wifi(color, penWidth);
        const float cx = box.X + box.Width * 0.5f;
        const float baseY = box.Y + box.Height * 0.78f;
        for (int i = 0; i < 3; ++i) {
            const float radius = box.Width * (0.18f + i * 0.16f);
            Gdiplus::RectF arc(cx - radius, baseY - radius, radius * 2.0f, radius * 2.0f);
            wifi.SetWidth(penWidth);
            graphics.DrawArc(&wifi, arc, 215.0f, 110.0f);
        }
        Gdiplus::SolidBrush dot(color);
        graphics.FillEllipse(&dot, cx - penWidth, baseY - penWidth, penWidth * 2.0f, penWidth * 2.0f);
        return;
    }

    if (kind == HitKind::TrayBattery) {
        SYSTEM_POWER_STATUS status{};
        const bool ok = GetSystemPowerStatus(&status) != FALSE;
        const bool hasBattery = ok && (status.BatteryFlag & 128) == 0 && status.BatteryLifePercent <= 100;
        const int level = hasBattery ? status.BatteryLifePercent : 100;

        Gdiplus::Color levelColor = color;
        if (hasBattery && s.trayBatteryColorCoded) {
            if ((status.BatteryFlag & 8) != 0) {
                levelColor = Gdiplus::Color(90, 220, 140);
            } else if (level <= s.batteryLowThreshold) {
                levelColor = Gdiplus::Color(240, 96, 96);
            } else if (level <= s.batteryLowThreshold * 2) {
                levelColor = Gdiplus::Color(240, 190, 90);
            }
        }

        const float bodyWidth = box.Width * 0.82f;
        const float bodyHeight = box.Height * 0.5f;
        const Gdiplus::RectF body(box.X, box.Y + (box.Height - bodyHeight) * 0.5f, bodyWidth, bodyHeight);
        Gdiplus::Pen bodyPen(levelColor, penWidth);
        graphics.DrawRectangle(&bodyPen, body);
        Gdiplus::SolidBrush cap(levelColor);
        graphics.FillRectangle(&cap, body.X + body.Width + 1.0f * sc, body.Y + body.Height * 0.28f,
                               2.0f * sc, body.Height * 0.44f);
        if (hasBattery && level > 0) {
            Gdiplus::SolidBrush fill(levelColor);
            const float inset = 1.6f * sc;
            graphics.FillRectangle(&fill, body.X + inset, body.Y + inset,
                                   std::max(0.0f, (body.Width - inset * 2.0f) * level / 100.0f),
                                   std::max(0.0f, body.Height - inset * 2.0f));
        }

        if (hasBattery && s.showBatteryPercent) {
            Gdiplus::Font font(L"Segoe UI", std::max(8.0f, 9.0f * sc), Gdiplus::FontStyleRegular,
                               Gdiplus::UnitPixel);
            Gdiplus::StringFormat format;
            format.SetAlignment(Gdiplus::StringAlignmentNear);
            format.SetLineAlignment(Gdiplus::StringAlignmentCenter);
            format.SetFormatFlags(Gdiplus::StringFormatFlagsNoWrap);
            Gdiplus::SolidBrush text(levelColor);
            wchar_t buffer[8] = {};
            swprintf_s(buffer, L"%d%%", level);
            const Gdiplus::RectF textRect(body.X + body.Width + 6.0f * sc, rect.Y,
                                          rect.Width - body.Width - 8.0f * sc, rect.Height);
            if (textRect.Width > 8.0f * sc) {
                graphics.DrawString(buffer, -1, &font, textRect, &format, &text);
            }
        }
        return;
    }
}

void Panel::DrawBitmap(Gdiplus::Graphics& graphics, Gdiplus::Bitmap* bitmap, const Gdiplus::RectF& rect, BYTE alpha,
                       int shadowOpacity) {
    if (!bitmap) return;

    if (shadowOpacity > 0) {
        const Gdiplus::Color shadowColor(static_cast<BYTE>(shadowOpacity * 255 / 100), 0, 0, 0);
        Gdiplus::RectF shadowRect(rect.X + 1.0f * scale_, rect.Y + 2.0f * scale_, rect.Width, rect.Height);
        theme::FillRoundRect(graphics, shadowRect, 4.0f * scale_, shadowColor);
    }

    if (alpha >= 250) {
        graphics.DrawImage(bitmap, rect);
        return;
    }

    Gdiplus::ImageAttributes attributes;
    Gdiplus::ColorMatrix matrix = {};
    matrix.m[0][0] = 1.0f;
    matrix.m[1][1] = 1.0f;
    matrix.m[2][2] = 1.0f;
    matrix.m[3][3] = alpha / 255.0f;
    attributes.SetColorMatrix(&matrix, Gdiplus::ColorMatrixFlagsDefault, Gdiplus::ColorAdjustTypeBitmap);
    graphics.DrawImage(bitmap, rect, 0.0f, 0.0f, static_cast<Gdiplus::REAL>(bitmap->GetWidth()),
                       static_cast<Gdiplus::REAL>(bitmap->GetHeight()), Gdiplus::UnitPixel, &attributes);
}

int Panel::HitTest(int x, int y) const {
    for (size_t i = 0; i < hits_.size(); ++i) {
        if (hits_[i].rect.Contains(static_cast<float>(x), static_cast<float>(y))) return static_cast<int>(i);
    }
    return -1;
}

void Panel::ActivateWindow(HWND window) const {
    if (!window || !IsWindow(window)) return;

    if (GetForegroundWindow() == window) {
        ShowWindow(window, SW_MINIMIZE);
        return;
    }
    if (IsIconic(window)) ShowWindow(window, SW_RESTORE);

    HWND foreground = GetForegroundWindow();
    const DWORD foregroundThread = foreground ? GetWindowThreadProcessId(foreground, nullptr) : 0;
    const DWORD ownThread = GetCurrentThreadId();
    bool attached = false;
    if (foregroundThread != 0 && foregroundThread != ownThread) {
        attached = AttachThreadInput(foregroundThread, ownThread, TRUE) != FALSE;
    }
    SetForegroundWindow(window);
    if (attached) AttachThreadInput(foregroundThread, ownThread, FALSE);
}

void Panel::ActivateNext(int direction) const {
    if (windows_.empty() || direction == 0) return;

    const HWND foreground = GetForegroundWindow();
    auto it = std::find(windows_.begin(), windows_.end(), foreground);
    int index = (it == windows_.end()) ? -1 : static_cast<int>(std::distance(windows_.begin(), it));
    const int count = static_cast<int>(windows_.size());
    index = (index + direction) % count;
    if (index < 0) index += count;
    ActivateWindow(windows_[static_cast<size_t>(index)]);
}

void Panel::OpenSystemTarget(HitKind kind) const {
    if (!settings_.trayClickActions) return;

    HINSTANCE result = nullptr;
    switch (kind) {
        case HitKind::Clock:
            if (!settings_.clockClickSettings) return;
            result = ShellExecuteW(nullptr, L"open", L"timedate.cpl", nullptr, nullptr, SW_SHOWNORMAL);
            break;
        case HitKind::TrayVolume:
            result = ShellExecuteW(nullptr, L"open", L"sndvol.exe", nullptr, nullptr, SW_SHOWNORMAL);
            if (reinterpret_cast<INT_PTR>(result) <= 32) {
                ShellExecuteW(nullptr, L"open", L"ms-settings:sound", nullptr, nullptr, SW_SHOWNORMAL);
            }
            return;
        case HitKind::TrayNetwork:
            result = ShellExecuteW(nullptr, L"open", L"ncpa.cpl", nullptr, nullptr, SW_SHOWNORMAL);
            break;
        case HitKind::TrayBattery:
            result = ShellExecuteW(nullptr, L"open", L"ms-settings:batterysaver", nullptr, nullptr, SW_SHOWNORMAL);
            break;
        default:
            return;
    }
    if (reinterpret_cast<INT_PTR>(result) <= 32) {
        ShellExecuteW(nullptr, L"open", L"ms-settings:", nullptr, nullptr, SW_SHOWNORMAL);
    }
}

std::wstring Panel::WindowTitle(HWND window) const {
    wchar_t buffer[512] = {};
    const int length = GetWindowTextW(window, buffer, 512);
    if (length <= 0) return ToWide(S("Window", "Окно"));
    return std::wstring(buffer, static_cast<size_t>(length));
}

void Panel::UpdateTooltip(ULONGLONG now) {
    if (!settings_.showTooltips || hover_ < 0 || hideProgress_ > 0.05f) {
        tipHover_ = -1;
        HideTip();
        return;
    }

    if (static_cast<size_t>(hover_) >= hits_.size()) {
        tipHover_ = -1;
        HideTip();
        return;
    }

    const Hit& hit = hits_[static_cast<size_t>(hover_)];
    if (hit.kind != HitKind::Task && hit.kind != HitKind::Pinned) {
        tipHover_ = -1;
        HideTip();
        return;
    }

    if (tipHover_ != hover_) {
        tipHover_ = hover_;
        tipSince_ = now;
        HideTip();
        return;
    }

    if (now - tipSince_ < static_cast<ULONGLONG>(std::max(100, settings_.tooltipDelay))) return;

    const std::wstring text = theme::Truncate(hit.tip, settings_.tooltipMaxChars);
    if (text.empty()) return;
    if (tipVisible_ && text == tipText_) return;
    ShowTip(text, ScreenRect(hit.rect));
}

void Panel::ShowTip(const std::wstring& text, const RECT& anchor) {
    if (!tipHwnd_ || text.empty()) return;

    const float sc = scale_;
    const float padding = 10.0f * sc;
    const float fontSize = std::max(10.0f, 12.0f * sc);
    float textWidth = 0.0f;

    HDC screen = GetDC(nullptr);
    if (screen) {
        {
            Gdiplus::Graphics graphics(screen);
            Gdiplus::Font font(L"Segoe UI", fontSize, Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
            Gdiplus::StringFormat format;
            format.SetFormatFlags(Gdiplus::StringFormatFlagsNoWrap);
            Gdiplus::RectF bounds;
            graphics.MeasureString(text.c_str(), -1, &font, Gdiplus::PointF(0.0f, 0.0f), &format, &bounds);
            textWidth = bounds.Width;
        }
        ReleaseDC(nullptr, screen);
    }

    const float maxWidth = 360.0f * sc;
    const int width = static_cast<int>(std::lround(std::min(maxWidth, std::max(90.0f * sc, textWidth + padding * 2.0f))));
    const int height = static_cast<int>(std::lround(fontSize + padding * 2.0f));

    int x = anchor.left;
    int y = anchor.top;
    const int tooltipOffset = static_cast<int>(std::lround(settings_.tooltipOffset * sc));
    switch (static_cast<PanelEdge>(settings_.edge)) {
        case PanelEdge::Top:
            x = (anchor.left + anchor.right) / 2 - width / 2;
            y = anchor.bottom + tooltipOffset;
            break;
        case PanelEdge::Left:
            x = anchor.right + tooltipOffset;
            y = (anchor.top + anchor.bottom) / 2 - height / 2;
            break;
        case PanelEdge::Right:
            x = anchor.left - width - tooltipOffset;
            y = (anchor.top + anchor.bottom) / 2 - height / 2;
            break;
        case PanelEdge::Bottom:
        default:
            x = (anchor.left + anchor.right) / 2 - width / 2;
            y = anchor.top - height - tooltipOffset;
            break;
    }

    MONITORINFO info{};
    info.cbSize = sizeof(info);
    if (GetMonitorInfoW(TargetMonitor(), &info)) {
        x = std::max<int>(info.rcWork.left, std::min<int>(x, info.rcWork.right - width));
        y = std::max<int>(info.rcWork.top, std::min<int>(y, info.rcWork.bottom - height));
    }

    tipText_ = text;
    tipVisible_ = true;
    SetWindowPos(tipHwnd_, HWND_TOPMOST, x, y, width, height, SWP_NOACTIVATE | SWP_SHOWWINDOW);
    PaintTip();
}

void Panel::HideTip() {
    if (tipHwnd_ && tipVisible_) ShowWindow(tipHwnd_, SW_HIDE);
    tipVisible_ = false;
    tipText_.clear();
}

void Panel::PaintTip() {
    if (!tipHwnd_) return;

    RECT rc{};
    GetWindowRect(tipHwnd_, &rc);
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
            graphics.SetTextRenderingHint(Gdiplus::TextRenderingHintAntiAliasGridFit);
            graphics.Clear(Gdiplus::Color(0, 0, 0, 0));

            const theme::Palette palette = theme::PaletteFor(settings_, 100);
            const Gdiplus::RectF rect(0.5f, 0.5f, width - 1.0f, height - 1.0f);
            theme::FillRoundRect(graphics, rect, 8.0f * scale_, palette.background);
            theme::StrokeRoundRect(graphics, rect, 8.0f * scale_, palette.border, std::max(1.0f, 1.0f * scale_));

            Gdiplus::Font font(L"Segoe UI", std::max(10.0f, 12.0f * scale_), Gdiplus::FontStyleRegular,
                               Gdiplus::UnitPixel);
            Gdiplus::StringFormat format;
            format.SetFormatFlags(Gdiplus::StringFormatFlagsNoWrap);
            format.SetTrimming(Gdiplus::StringTrimmingEllipsisCharacter);
            format.SetAlignment(Gdiplus::StringAlignmentNear);
            format.SetLineAlignment(Gdiplus::StringAlignmentCenter);
            Gdiplus::SolidBrush brush(palette.text);
            const Gdiplus::RectF textRect(10.0f * scale_, 0.0f,
                                          static_cast<Gdiplus::REAL>(width) - 20.0f * scale_,
                                          static_cast<Gdiplus::REAL>(height));
            graphics.DrawString(tipText_.c_str(), -1, &font, textRect, &format, &brush);
        }
    }

    BLENDFUNCTION blend{};
    blend.BlendOp = AC_SRC_OVER;
    blend.SourceConstantAlpha = 255;
    blend.AlphaFormat = AC_SRC_ALPHA;

    POINT source{0, 0};
    SIZE size{width, height};
    POINT destination{rc.left, rc.top};
    UpdateLayeredWindow(tipHwnd_, screen, &destination, &size, memory, &source, 0, &blend, ULW_ALPHA);

    SelectObject(memory, previous);
    DeleteObject(dib);
    DeleteDC(memory);
    ReleaseDC(nullptr, screen);
}

LRESULT CALLBACK Panel::TipProc(HWND hwnd, UINT message, WPARAM wparam, LPARAM lparam) {
    switch (message) {
        case WM_NCHITTEST:
            return HTTRANSPARENT;
        case WM_ERASEBKGND:
            return 1;
        default:
            break;
    }
    return DefWindowProcW(hwnd, message, wparam, lparam);
}

LRESULT CALLBACK Panel::WndProc(HWND hwnd, UINT message, WPARAM wparam, LPARAM lparam) {
    Panel* self = nullptr;
    if (message == WM_NCCREATE) {
        auto* create = reinterpret_cast<CREATESTRUCTW*>(lparam);
        self = static_cast<Panel*>(create->lpCreateParams);
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
        if (self) self->hwnd_ = hwnd;
    } else {
        self = reinterpret_cast<Panel*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    }

    if (self) return self->HandleMessage(message, wparam, lparam);
    return DefWindowProcW(hwnd, message, wparam, lparam);
}

LRESULT Panel::HandleMessage(UINT message, WPARAM wparam, LPARAM lparam) {
    switch (message) {
        case WM_TIMER:
            if (wparam == kTickTimer) {
                Tick();
                return 0;
            }
            break;

        case kAppBarCallback:
            return 0;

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
            if (!trackingLeave_) {
                TRACKMOUSEEVENT track{};
                track.cbSize = sizeof(track);
                track.dwFlags = TME_LEAVE;
                track.hwndTrack = hwnd_;
                TrackMouseEvent(&track);
                trackingLeave_ = true;
            }
            hoverTick_ = GetTickCount64();
            return 0;
        }

        case WM_MOUSELEAVE:
            trackingLeave_ = false;
            if (hover_ != -1) {
                hover_ = -1;
                Paint();
            }
            HideTip();
            tipHover_ = -1;
            return 0;

        case WM_LBUTTONUP: {
            HideTip();
            tipHover_ = -1;
            const int index = HitTest(GET_X_LPARAM(lparam), GET_Y_LPARAM(lparam));
            if (index < 0 || static_cast<size_t>(index) >= hits_.size()) return 0;

            const Hit& hit = hits_[static_cast<size_t>(index)];
            switch (hit.kind) {
                case HitKind::Start: {
                    RECT anchor = ScreenRect(hit.rect);
                    App::Instance().ToggleStartMenu(anchor, static_cast<PanelEdge>(settings_.edge));
                    break;
                }
                case HitKind::Desktop:
                    App::Instance().ShowDesktop();
                    break;
                case HitKind::Pinned:
                    LaunchPinned(hit.pinned);
                    break;
                case HitKind::Clock:
                case HitKind::TrayVolume:
                case HitKind::TrayNetwork:
                case HitKind::TrayBattery:
                    OpenSystemTarget(hit.kind);
                    break;
                case HitKind::Task:
                    if (hit.window && IsWindow(hit.window)) {
                        if (GetForegroundWindow() == hit.window && settings_.clickActiveMinimizes) {
                            ShowWindow(hit.window, SW_MINIMIZE);
                        } else {
                            ActivateWindow(hit.window);
                        }
                        RefreshItems();
                        Paint();
                    }
                    break;
                default:
                    break;
            }
            return 0;
        }

        case WM_LBUTTONDBLCLK: {
            const int index = HitTest(GET_X_LPARAM(lparam), GET_Y_LPARAM(lparam));
            if (index < 0) {
                if (settings_.doubleClickSettings) App::Instance().ShowSettings();
                return 0;
            }
            if (static_cast<size_t>(index) >= hits_.size()) return 0;
            const Hit& hit = hits_[static_cast<size_t>(index)];
            if (hit.kind == HitKind::Task && hit.window && IsWindow(hit.window) && settings_.doubleClickMaximizes) {
                if (IsZoomed(hit.window)) {
                    ShowWindow(hit.window, SW_RESTORE);
                } else {
                    ShowWindow(hit.window, SW_MAXIMIZE);
                }
                ActivateWindow(hit.window);
                RefreshItems();
                Paint();
            }
            return 0;
        }

        case WM_MBUTTONUP: {
            if (!settings_.middleClickCloses) return 0;
            const int index = HitTest(GET_X_LPARAM(lparam), GET_Y_LPARAM(lparam));
            if (index < 0 || static_cast<size_t>(index) >= hits_.size()) return 0;
            const Hit& hit = hits_[static_cast<size_t>(index)];
            if (hit.kind == HitKind::Task && hit.window && IsWindow(hit.window)) {
                PostMessageW(hit.window, WM_CLOSE, 0, 0);
            }
            return 0;
        }

        case WM_RBUTTONUP: {
            if (!settings_.rightClickMenu) return 0;
            POINT point{};
            GetCursorPos(&point);
            App::Instance().ShowStartMenu(point);
            return 0;
        }

        case WM_MOUSEWHEEL: {
            if (!settings_.scrollSwitchesTasks) return 0;
            const int delta = GET_WHEEL_DELTA_WPARAM(wparam) / WHEEL_DELTA;
            if (delta != 0) {
                ActivateNext(-delta * std::max(1, settings_.scrollSteps));
                RefreshItems();
                Paint();
            }
            return 0;
        }

        case WM_DPICHANGED:
        case WM_DISPLAYCHANGE:
            hasRequest_ = false;
            hideProgress_ = 0.0f;
            Apply(settings_);
            return 0;

        default:
            break;
    }
    return DefWindowProcW(hwnd_, message, wparam, lparam);
}
