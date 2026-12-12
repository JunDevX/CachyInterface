#pragma once

#include <windows.h>

#include <objidl.h>
#include <gdiplus.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <string>

#include "core/Settings.h"

namespace theme {

constexpr Gdiplus::PixelFormat kPremultipliedArgb = static_cast<Gdiplus::PixelFormat>(0x000E200B);

inline Gdiplus::Color Rgba(BYTE r, BYTE g, BYTE b, BYTE a = 255) { return Gdiplus::Color(a, r, g, b); }

inline Gdiplus::Color FromArgb(std::uint32_t value) {
    return Gdiplus::Color(static_cast<BYTE>((value >> 24) & 0xFF), static_cast<BYTE>((value >> 16) & 0xFF),
                          static_cast<BYTE>((value >> 8) & 0xFF), static_cast<BYTE>(value & 0xFF));
}

inline Gdiplus::Color WithAlpha(const Gdiplus::Color& color, int percent) {
    const int alpha = std::max(0, std::min(255, static_cast<int>(std::lround(color.GetA() * percent / 100.0f))));
    return Gdiplus::Color(static_cast<BYTE>(alpha), color.GetR(), color.GetG(), color.GetB());
}

inline Gdiplus::Color MixColor(const Gdiplus::Color& a, const Gdiplus::Color& b, float t) {
    t = std::max(0.0f, std::min(1.0f, t));
    const auto mix = [t](int x, int y) {
        return static_cast<BYTE>(std::lround(x + (y - x) * t));
    };
    return Gdiplus::Color(mix(a.GetA(), b.GetA()), mix(a.GetR(), b.GetR()), mix(a.GetG(), b.GetG()),
                          mix(a.GetB(), b.GetB()));
}

inline Gdiplus::Color Shift(const Gdiplus::Color& color, float amount) {
    const Gdiplus::Color target = amount >= 0.0f ? Rgba(255, 255, 255, color.GetA())
                                                 : Rgba(0, 0, 0, color.GetA());
    return MixColor(color, target, std::fabs(amount));
}

struct Palette {
    Gdiplus::Color background;
    Gdiplus::Color backgroundAlt;
    Gdiplus::Color border;
    Gdiplus::Color accent;
    Gdiplus::Color text;
    Gdiplus::Color textDim;
    Gdiplus::Color clock;
    Gdiplus::Color date;
    Gdiplus::Color tray;
    Gdiplus::Color hover;
    Gdiplus::Color active;
    Gdiplus::Color indicator;
    bool light = false;
};

inline Palette PaletteFor(const Settings& s, int backgroundPercent = -1) {
    Gdiplus::Color background = Rgba(26, 28, 33);
    Gdiplus::Color accent = Rgba(47, 212, 180);
    Gdiplus::Color text = Rgba(236, 241, 246);
    Gdiplus::Color textDim = Rgba(150, 160, 173);
    Gdiplus::Color border = Rgba(255, 255, 255, 30);
    bool light = false;

    switch (static_cast<PanelTheme>(s.theme)) {
        case PanelTheme::Cachy:
            background = Rgba(11, 26, 39);
            accent = Rgba(90, 190, 255);
            text = Rgba(236, 245, 250);
            textDim = Rgba(155, 184, 201);
            border = Rgba(90, 190, 255, 60);
            break;
        case PanelTheme::Midnight:
            background = Rgba(13, 14, 22);
            accent = Rgba(150, 160, 255);
            text = Rgba(232, 234, 245);
            textDim = Rgba(160, 166, 200);
            border = Rgba(150, 160, 255, 50);
            break;
        case PanelTheme::Frost:
            background = Rgba(243, 246, 249);
            accent = Rgba(13, 118, 110);
            text = Rgba(24, 30, 38);
            textDim = Rgba(92, 104, 115);
            border = Rgba(20, 26, 34, 40);
            light = true;
            break;
        case PanelTheme::Light:
            background = Rgba(246, 247, 251);
            accent = Rgba(47, 111, 235);
            text = Rgba(18, 23, 33);
            textDim = Rgba(91, 102, 117);
            border = Rgba(18, 23, 33, 36);
            light = true;
            break;
        case PanelTheme::Amoled:
            background = Rgba(0, 0, 0);
            accent = Rgba(47, 212, 180);
            text = Rgba(242, 245, 248);
            textDim = Rgba(138, 148, 158);
            border = Rgba(255, 255, 255, 24);
            break;
        case PanelTheme::Graphite:
        default:
            break;
    }

    if (s.customBackground) background = FromArgb(s.colorBackground);
    if (s.customAccent) accent = FromArgb(s.colorAccent);
    if (s.customBorder) border = FromArgb(s.colorBorder);
    if (s.customText) text = FromArgb(s.colorText);
    if (s.customTextDim) textDim = FromArgb(s.colorTextDim);

    const float strength = std::max(0.0f, std::min(1.0f, s.gradientStrength / 260.0f));
    const Gdiplus::Color alt = light ? Shift(background, -strength * 0.55f) : Shift(background, strength);

    const int alphaPercent = backgroundPercent >= 0 ? backgroundPercent : s.opacity;
    background = WithAlpha(background, alphaPercent);
    Gdiplus::Color backgroundAlt = WithAlpha(alt, alphaPercent);

    border = WithAlpha(border, s.borderOpacity);
    const Gdiplus::Color hoverBase = s.customHover ? FromArgb(s.colorHover) : (light ? Rgba(18, 24, 32) : Rgba(255, 255, 255));
    const Gdiplus::Color activeBase = s.customActive ? FromArgb(s.colorActive) : accent;
    const Gdiplus::Color indicatorBase = s.customIndicator ? FromArgb(s.colorIndicator) : accent;

    Palette palette;
    palette.background = background;
    palette.backgroundAlt = backgroundAlt;
    palette.border = border;
    palette.accent = accent;
    palette.text = text;
    palette.textDim = textDim;
    palette.clock = s.customClock ? FromArgb(s.colorClock) : text;
    palette.date = s.customDate ? FromArgb(s.colorDate) : textDim;
    palette.tray = s.customTray ? FromArgb(s.colorTray) : text;
    palette.hover = WithAlpha(hoverBase, s.hoverOpacity);
    palette.active = WithAlpha(activeBase, s.activeOpacity);
    palette.indicator = indicatorBase;
    palette.light = light;
    return palette;
}

inline void AddRoundRect(Gdiplus::GraphicsPath& path, const Gdiplus::RectF& rect, float radius) {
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

inline void FillRoundRect(Gdiplus::Graphics& graphics, const Gdiplus::RectF& rect, float radius,
                          const Gdiplus::Color& color) {
    Gdiplus::GraphicsPath path;
    AddRoundRect(path, rect, radius);
    Gdiplus::SolidBrush brush(color);
    graphics.FillPath(&brush, &path);
}

inline void StrokeRoundRect(Gdiplus::Graphics& graphics, const Gdiplus::RectF& rect, float radius,
                            const Gdiplus::Color& color, float width) {
    Gdiplus::GraphicsPath path;
    AddRoundRect(path, rect, radius);
    Gdiplus::Pen pen(color, width);
    graphics.DrawPath(&pen, &path);
}

inline float DpiScaleFor(HWND hwnd) {
    HDC dc = hwnd ? GetDC(hwnd) : GetDC(nullptr);
    int dpi = dc ? GetDeviceCaps(dc, LOGPIXELSY) : 96;
    if (dc) ReleaseDC(hwnd, dc);
    if (dpi <= 0) dpi = 96;
    return static_cast<float>(dpi) / 96.0f;
}

inline std::wstring Truncate(const std::wstring& text, int maxChars) {
    if (maxChars <= 0 || static_cast<int>(text.size()) <= maxChars) return text;
    if (maxChars == 1) return L"…";
    return text.substr(0, static_cast<size_t>(maxChars - 1)) + L"…";
}

inline std::wstring Uppercase(std::wstring text) {
    if (!text.empty()) CharUpperBuffW(text.data(), static_cast<DWORD>(text.size()));
    return text;
}

}  // namespace theme
