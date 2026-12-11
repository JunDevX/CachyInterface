#include "ui/Panel.h"

#include <windowsx.h>

#include <dwmapi.h>
#include <shellapi.h>
#include <shlwapi.h>

#include <algorithm>
#include <cmath>
#include <cwchar>

#include "core/App.h"
#include "core/AppCatalog.h"
#include "resource.h"

namespace {

constexpr UINT_PTR kRefreshTimer = 1;
constexpr UINT kRefreshIntervalMs = 1000;
constexpr UINT kAppBarCallback = WM_APP + 10;
constexpr size_t kMaxTaskButtons = 16;

// PixelFormat32bppPARGB is exposed as a macro by the Platform SDK, which
// cannot be used after a namespace qualifier, so the value is spelled out.
constexpr Gdiplus::PixelFormat kFormatPremultipliedArgb = static_cast<Gdiplus::PixelFormat>(0x000E200B);

Gdiplus::Color Rgba(BYTE r, BYTE g, BYTE b, BYTE a = 255) { return Gdiplus::Color(a, r, g, b); }

struct PanelPalette {
    Gdiplus::Color background;
    Gdiplus::Color border;
    Gdiplus::Color accent;
    Gdiplus::Color text;
    Gdiplus::Color textDim;
    bool light = false;
};

PanelPalette PaletteFor(PanelTheme theme) {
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

}  // namespace

bool Panel::Create(HINSTANCE instance) {
    instance_ = instance;

    WNDCLASSEXW wc{};
    wc.cbSize = sizeof(wc);
    wc.lpfnWndProc = &Panel::WndProc;
    wc.hInstance = instance;
    wc.lpszClassName = L"CachyInterface.Panel";
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    RegisterClassExW(&wc);

    hwnd_ = CreateWindowExW(WS_EX_LAYERED | WS_EX_TOOLWINDOW | WS_EX_TOPMOST | WS_EX_NOACTIVATE, wc.lpszClassName,
                            L"CachyInterface", WS_POPUP, 0, 0, 10, 10, nullptr, nullptr, instance, this);
    if (!hwnd_) return false;

    LoadIcons();
    LoadPinned();
    SetTimer(hwnd_, kRefreshTimer, kRefreshIntervalMs, nullptr);
    return true;
}

void Panel::Destroy() {
    if (hwnd_) {
        KillTimer(hwnd_, kRefreshTimer);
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
    std::vector<AppShortcut> shortcuts = LoadPinnedApps();
    for (AppShortcut& shortcut : shortcuts) {
        PinnedApp app;
        app.name = shortcut.name;
        app.path = shortcut.path;
        app.icon = shortcut.icon;
        shortcut.icon = nullptr;
        pinned_.push_back(std::move(app));
        if (pinned_.size() >= 10) break;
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
    if (ordered.size() > kMaxTaskButtons) ordered.resize(kMaxTaskButtons);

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
        const bool alive = IsWindow(it->first) && std::find(windows_.begin(), windows_.end(), it->first) != windows_.end();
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
    scale_ = DpiScaleFor(hwnd_);

    if (!settings.panelEnabled) {
        if (appbarRegistered_) {
            APPBARDATA abd{};
            abd.cbSize = sizeof(abd);
            abd.hWnd = hwnd_;
            SHAppBarMessage(ABM_REMOVE, &abd);
            appbarRegistered_ = false;
        }
        hasRequest_ = false;
        ShowWindow(hwnd_, SW_HIDE);
        visible_ = false;
        return;
    }

    const bool wasVisible = visible_;
    RefreshItems();
    Position();

    visible_ = true;
    if (!wasVisible) {
        ShowWindow(hwnd_, SW_SHOWNOACTIVATE);
    }

    const ULONGLONG now = GetTickCount64();
    if (!wasVisible || now - lastPaintTick_ >= 33) {
        Paint();
        lastPaintTick_ = now;
    }
}

void Panel::InvalidatePosition() { hasRequest_ = false; }

void Panel::Tick() {
    const bool changed = RefreshItems();

    SYSTEMTIME now{};
    GetLocalTime(&now);
    const int minute = now.wHour * 60 + now.wMinute;
    const bool minuteChanged = (minute != lastMinute_);
    if (minuteChanged) lastMinute_ = minute;

    if (changed || minuteChanged) Paint();
}

void Panel::Position() {
    if (!hwnd_) return;

    HMONITOR monitor = MonitorFromWindow(hwnd_, MONITOR_DEFAULTTOPRIMARY);
    MONITORINFO info{};
    info.cbSize = sizeof(info);
    if (!GetMonitorInfoW(monitor, &info)) return;

    // The requested rectangle is derived from the full monitor bounds. Using the
    // work area here made every pass shrink it again, which looped through
    // WM_SETTINGCHANGE and made Explorer re-lay out the desktop continuously.
    const RECT& screen = info.rcMonitor;

    const int inset = static_cast<int>(std::lround(settings_.edgeInset * scale_));
    const int thickness = static_cast<int>(std::lround(settings_.thickness * scale_));
    const int reserve = thickness + inset * 2;

    RECT bar = screen;
    UINT edge = ABE_BOTTOM;
    switch (settings_.edge) {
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

    if (appbarRegistered_ && hasRequest_ && lastEdge_ == edge && EqualRect(&lastRequest_, &bar)) return;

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

    SetWindowPos(hwnd_, HWND_TOPMOST, target.left, target.top, target.right - target.left,
                 target.bottom - target.top, SWP_NOACTIVATE | SWP_SHOWWINDOW);

    lastRequest_ = bar;
    lastEdge_ = edge;
    hasRequest_ = true;
}

void Panel::Paint() {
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
}

void Panel::Draw(Gdiplus::Graphics& graphics, int width, int height) {
    const Settings& s = settings_;
    const PanelPalette palette = PaletteFor(s.theme);
    const bool horizontal = (s.edge == PanelEdge::Bottom || s.edge == PanelEdge::Top);
    const float sc = scale_;

    const float inset = static_cast<float>(s.edgeInset) * sc;
    const float radius = static_cast<float>(s.cornerRadius) * sc;
    const Gdiplus::RectF panelRect(inset, inset, static_cast<float>(width) - inset * 2.0f,
                                   static_cast<float>(height) - inset * 2.0f);
    if (panelRect.Width <= 4.0f || panelRect.Height <= 4.0f) return;

    Gdiplus::GraphicsPath panelPath;
    AddRoundRect(panelPath, panelRect, radius);

    const BYTE alpha = static_cast<BYTE>(std::lround(s.opacity * 2.55f));
    Gdiplus::SolidBrush background(Gdiplus::Color(alpha, palette.background.GetRed(), palette.background.GetGreen(),
                                                  palette.background.GetBlue()));
    graphics.FillPath(&background, &panelPath);

    if (s.showBorder) {
        Gdiplus::Pen border(palette.border, 1.0f);
        graphics.DrawPath(&border, &panelPath);
    }

    Gdiplus::Pen accent(Gdiplus::Color(110, palette.accent.GetRed(), palette.accent.GetGreen(),
                                       palette.accent.GetBlue()), 1.2f);
    if (s.edge == PanelEdge::Bottom) {
        graphics.DrawLine(&accent, panelRect.X + radius + 8.0f, panelRect.Y + 0.6f,
                          panelRect.X + panelRect.Width - radius - 8.0f, panelRect.Y + 0.6f);
    } else if (s.edge == PanelEdge::Top) {
        graphics.DrawLine(&accent, panelRect.X + radius + 8.0f, panelRect.Y + panelRect.Height - 0.6f,
                          panelRect.X + panelRect.Width - radius - 8.0f, panelRect.Y + panelRect.Height - 0.6f);
    } else if (s.edge == PanelEdge::Left) {
        graphics.DrawLine(&accent, panelRect.X + panelRect.Width - 0.6f, panelRect.Y + radius + 8.0f,
                          panelRect.X + panelRect.Width - 0.6f, panelRect.Y + panelRect.Height - radius - 8.0f);
    } else {
        graphics.DrawLine(&accent, panelRect.X + 0.6f, panelRect.Y + radius + 8.0f, panelRect.X + 0.6f,
                          panelRect.Y + panelRect.Height - radius - 8.0f);
    }

    const float pad = static_cast<float>(s.contentPadding) * sc;
    const float crossSize = std::max(24.0f, (horizontal ? panelRect.Height : panelRect.Width) - pad * 2.0f);
    const float gap = std::max(1.0f, static_cast<float>(s.appSpacing) * sc);

    const float alongStart = (horizontal ? panelRect.X : panelRect.Y) + pad;
    const float alongEnd = (horizontal ? panelRect.X + panelRect.Width : panelRect.Y + panelRect.Height) - pad;
    const float crossStart = (horizontal ? panelRect.Y : panelRect.X) + pad;

    auto makeRect = [&](float along) {
        if (horizontal) return Gdiplus::RectF(along, crossStart, crossSize, crossSize);
        return Gdiplus::RectF(crossStart, along, crossSize, crossSize);
    };

    const float clockWidth = (horizontal && s.showClock) ? (s.showDate ? 96.0f * sc : 62.0f * sc) : 0.0f;
    const bool showDesktop = s.showDesktopButton;
    const float rightCluster = (showDesktop ? crossSize + gap : 0.0f) + (clockWidth > 0.0f ? clockWidth + gap : 0.0f);
    const float separatorSpace = (rightCluster > 0.0f) ? 9.0f * sc : 0.0f;

    Gdiplus::RectF desktopRect;
    if (showDesktop) desktopRect = makeRect(alongEnd - crossSize);

    float clockStart = alongEnd - clockWidth;
    if (showDesktop) clockStart -= crossSize + gap;

    const float usableEnd = alongEnd - rightCluster - separatorSpace;
    const float separatorPos = usableEnd + separatorSpace * 0.5f;

    hits_.clear();

    const float startPos = s.startButtonLeading ? alongStart : (usableEnd - crossSize);
    {
        Hit hit;
        hit.rect = makeRect(startPos);
        hit.kind = HitKind::Start;
        hit.window = nullptr;
        hits_.push_back(hit);
    }

    float areaStart = alongStart;
    float areaEnd = usableEnd;
    if (s.startButtonLeading) {
        areaStart = startPos + crossSize + gap;
    } else {
        areaEnd = startPos - gap;
    }

    std::vector<Hit> entries;
    entries.reserve(pinned_.size() + windows_.size());
    for (size_t i = 0; i < pinned_.size(); ++i) {
        Hit hit;
        hit.kind = HitKind::Pinned;
        hit.pinned = static_cast<int>(i);
        entries.push_back(hit);
    }
    for (HWND window : windows_) {
        Hit hit;
        hit.kind = HitKind::Task;
        hit.window = window;
        entries.push_back(hit);
    }

    int capacity = 0;
    if (areaEnd > areaStart) {
        capacity = static_cast<int>(std::floor((areaEnd - areaStart + gap) / (crossSize + gap)));
    }
    capacity = std::max(0, capacity);
    const int count = std::min(static_cast<int>(entries.size()), capacity);

    const float total = count > 0 ? count * crossSize + (count - 1) * gap : 0.0f;
    float cursor = areaStart;
    if (s.contentAlign == ContentAlign::Center) {
        cursor = areaStart + (areaEnd - areaStart - total) * 0.5f;
    } else if (s.contentAlign == ContentAlign::End) {
        cursor = areaEnd - total;
    }
    cursor = std::max(cursor, areaStart);

    int pinnedShown = 0;
    float groupSeparator = 0.0f;
    bool haveGroupSeparator = false;
    for (int i = 0; i < count; ++i) {
        Hit hit = entries[static_cast<size_t>(i)];
        hit.rect = makeRect(cursor);
        hits_.push_back(hit);
        if (hit.kind == HitKind::Pinned) {
            ++pinnedShown;
        } else if (pinnedShown > 0 && !haveGroupSeparator) {
            groupSeparator = cursor - gap * 0.5f;
            haveGroupSeparator = true;
        }
        cursor += crossSize + gap;
    }
    if (showDesktop) {
        Hit hit;
        hit.rect = desktopRect;
        hit.kind = HitKind::Desktop;
        hit.window = nullptr;
        hits_.push_back(hit);
    }

    HWND foreground = GetForegroundWindow();
    Gdiplus::Image* startIcon = (s.iconStyle == IconStyle::White) ? iconWhite_ : iconBlue_;
    if (!startIcon) startIcon = iconBlue_ ? iconBlue_ : iconWhite_;

    graphics.SetInterpolationMode(Gdiplus::InterpolationModeHighQualityBicubic);

    const Gdiplus::Color hoverFill = palette.light ? Rgba(18, 24, 32, 26) : Rgba(255, 255, 255, 18);
    const Gdiplus::Color startHover(70, palette.accent.GetRed(), palette.accent.GetGreen(),
                                    palette.accent.GetBlue());
    const Gdiplus::Color activeFill(64, palette.accent.GetRed(), palette.accent.GetGreen(),
                                    palette.accent.GetBlue());
    const Gdiplus::Color markerColor(235, palette.accent.GetRed(), palette.accent.GetGreen(),
                                     palette.accent.GetBlue());

    for (size_t i = 0; i < hits_.size(); ++i) {
        const Hit& hit = hits_[i];
        const bool hovered = (static_cast<int>(i) == hover_);

        if (hit.kind == HitKind::Start) {
            if (hovered) FillRoundRect(graphics, hit.rect, 10.0f * sc, startHover);
            if (startIcon) {
                const float side = std::min(static_cast<float>(s.iconSize) * sc, hit.rect.Width - 8.0f * sc);
                const Gdiplus::RectF box(hit.rect.X + (hit.rect.Width - side) * 0.5f,
                                         hit.rect.Y + (hit.rect.Height - side) * 0.5f, side, side);
                graphics.DrawImage(startIcon, box);
            }
            continue;
        }

        if (hit.kind == HitKind::Desktop) {
            if (hovered) FillRoundRect(graphics, hit.rect, 9.0f * sc, hoverFill);
            DrawShowDesktopIcon(graphics, hit.rect, palette.textDim, sc);
            continue;
        }        if (hit.kind == HitKind::Pinned) {
            if (hovered) FillRoundRect(graphics, hit.rect, 10.0f * sc, hoverFill);
            if (hit.pinned >= 0 && hit.pinned < static_cast<int>(pinned_.size())) {
                const PinnedApp& app = pinned_[static_cast<size_t>(hit.pinned)];
                if (app.icon) {
                    const float side = std::min(22.0f * sc, hit.rect.Width - 12.0f * sc);
                    const Gdiplus::RectF box(hit.rect.X + (hit.rect.Width - side) * 0.5f,
                                             hit.rect.Y + (hit.rect.Height - side) * 0.5f, side, side);
                    graphics.DrawImage(app.icon, box);
                }
            }
            continue;
        }

        const bool active = (hit.window == foreground);
        if (active) {
            FillRoundRect(graphics, hit.rect, 10.0f * sc, activeFill);
        } else if (hovered) {
            FillRoundRect(graphics, hit.rect, 10.0f * sc, hoverFill);
        }

        Gdiplus::Bitmap* bitmap = IconFor(hit.window);
        if (bitmap) {
            const float side = std::min(22.0f * sc, hit.rect.Width - 12.0f * sc);
            const Gdiplus::RectF box(hit.rect.X + (hit.rect.Width - side) * 0.5f,
                                     hit.rect.Y + (hit.rect.Height - side) * 0.5f, side, side);
            graphics.DrawImage(bitmap, box);
        }

        if (active) {
            if (horizontal) {
                const Gdiplus::RectF marker(hit.rect.X + hit.rect.Width * 0.28f, hit.rect.Y + hit.rect.Height - 3.0f,
                                            hit.rect.Width * 0.44f, 2.0f);
                FillRoundRect(graphics, marker, 1.0f, markerColor);
            } else {
                const Gdiplus::RectF marker(hit.rect.X + 1.0f, hit.rect.Y + hit.rect.Height * 0.28f, 2.0f,
                                            hit.rect.Height * 0.44f);
                FillRoundRect(graphics, marker, 1.0f, markerColor);
            }
        }
    }

    if (haveGroupSeparator) {
        Gdiplus::Pen divider(palette.border, 1.0f);
        if (horizontal) {
            graphics.DrawLine(&divider, groupSeparator, panelRect.Y + pad * 1.15f, groupSeparator,
                              panelRect.Y + panelRect.Height - pad * 1.15f);
        } else {
            graphics.DrawLine(&divider, panelRect.X + pad * 1.15f, groupSeparator,
                              panelRect.X + panelRect.Width - pad * 1.15f, groupSeparator);
        }
    }
    if (horizontal && separatorSpace > 0.0f) {
        Gdiplus::Pen divider(palette.border, 1.0f);
        graphics.DrawLine(&divider, separatorPos, panelRect.Y + pad * 1.15f, separatorPos,
                          panelRect.Y + panelRect.Height - pad * 1.15f);
    }

    if (horizontal && s.showClock && clockWidth > 0.0f) {
        SYSTEMTIME now{};
        GetLocalTime(&now);
        wchar_t timeText[16] = {};
        swprintf_s(timeText, L"%02d:%02d", now.wHour, now.wMinute);

        Gdiplus::StringFormat format;
        format.SetAlignment(Gdiplus::StringAlignmentFar);
        format.SetLineAlignment(Gdiplus::StringAlignmentCenter);

        if (s.showDate) {
            wchar_t dateText[64] = {};
            GetDateFormatW(LOCALE_USER_DEFAULT, DATE_SHORTDATE, &now, nullptr, dateText, 64);

            Gdiplus::Font timeFont(L"Segoe UI", std::max(11.0f, 14.0f * sc), Gdiplus::FontStyleRegular,
                                   Gdiplus::UnitPixel);
            Gdiplus::Font dateFont(L"Segoe UI", std::max(8.0f, 9.5f * sc), Gdiplus::FontStyleRegular,
                                   Gdiplus::UnitPixel);
            Gdiplus::SolidBrush textBrush(palette.text);
            Gdiplus::SolidBrush dimBrush(palette.textDim);

            const Gdiplus::RectF timeRect(clockStart, panelRect.Y + panelRect.Height * 0.13f, clockWidth,
                                          panelRect.Height * 0.46f);
            const Gdiplus::RectF dateRect(clockStart, panelRect.Y + panelRect.Height * 0.57f, clockWidth,
                                          panelRect.Height * 0.30f);
            if (timeFont.GetLastStatus() == Gdiplus::Ok) {
                graphics.DrawString(timeText, -1, &timeFont, timeRect, &format, &textBrush);
            }
            if (dateFont.GetLastStatus() == Gdiplus::Ok) {
                graphics.DrawString(dateText, -1, &dateFont, dateRect, &format, &dimBrush);
            }
        } else {
            Gdiplus::Font font(L"Segoe UI", std::max(9.0f, 13.0f * sc), Gdiplus::FontStyleRegular,
                               Gdiplus::UnitPixel);
            if (font.GetLastStatus() == Gdiplus::Ok) {
                Gdiplus::SolidBrush brush(palette.text);
                const Gdiplus::RectF clockRect(clockStart, panelRect.Y, clockWidth, panelRect.Height);
                graphics.DrawString(timeText, -1, &font, clockRect, &format, &brush);
            }
        }
    }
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
            if (wparam == kRefreshTimer) {
                Tick();
                return 0;
            }
            break;

        case kAppBarCallback:
            // ABN_POSCHANGED and friends: the panel keeps its own place, so the
            // notification is intentionally ignored to stay out of layout loops.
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
            return 0;
        }

        case WM_MOUSELEAVE:
            trackingLeave_ = false;
            if (hover_ != -1) {
                hover_ = -1;
                Paint();
            }
            return 0;

        case WM_LBUTTONUP: {
            const int x = GET_X_LPARAM(lparam);
            const int y = GET_Y_LPARAM(lparam);
            const int index = HitTest(x, y);
            if (index >= 0 && static_cast<size_t>(index) < hits_.size()) {
                const Hit& hit = hits_[static_cast<size_t>(index)];
                if (hit.kind == HitKind::Start) {
                    RECT panelRect{};
                    GetWindowRect(hwnd_, &panelRect);
                    RECT anchor{panelRect.left + static_cast<LONG>(hit.rect.X),
                                panelRect.top + static_cast<LONG>(hit.rect.Y),
                                panelRect.left + static_cast<LONG>(hit.rect.X + hit.rect.Width),
                                panelRect.top + static_cast<LONG>(hit.rect.Y + hit.rect.Height)};
                    App::Instance().ToggleStartMenu(anchor, settings_.edge);
                } else if (hit.kind == HitKind::Desktop) {
                    App::Instance().ShowDesktop();
                } else if (hit.kind == HitKind::Pinned) {
                    LaunchPinned(hit.pinned);
                } else if (hit.window) {
                    ActivateWindow(hit.window);
                    RefreshItems();
                    Paint();
                }
            }
            return 0;
        }

        case WM_RBUTTONUP: {
            POINT point{};
            GetCursorPos(&point);
            App::Instance().ShowStartMenu(point);
            return 0;
        }

        case WM_DPICHANGED:
            hasRequest_ = false;
            Apply(settings_);
            return 0;

        case WM_DISPLAYCHANGE:
            hasRequest_ = false;
            Apply(settings_);
            return 0;

        default:
            break;
    }
    return DefWindowProcW(hwnd_, message, wparam, lparam);
}
