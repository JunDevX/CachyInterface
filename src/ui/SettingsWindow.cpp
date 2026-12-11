#include "ui/SettingsWindow.h"

#include <dwmapi.h>
#include <shellapi.h>

#include <algorithm>
#include <cmath>
#include <string>

#include "imgui.h"
#include "imgui_impl_dx11.h"
#include "imgui_impl_win32.h"

#include "core/App.h"
#include "core/Text.h"
#include "resource.h"
#include "ui/TextureLoader.h"

// ImGui 1.90 keeps the Win32 message handler out of the public header, but the
// backend still expects the application to feed window messages into it.
extern IMGUI_IMPL_API LRESULT ImGui_ImplWin32_WndProcHandler(HWND hwnd, UINT message, WPARAM wparam, LPARAM lparam);

namespace {

const ImVec4 kAccent(0.184f, 0.831f, 0.706f, 1.0f);
const ImVec4 kAccentSoft(0.184f, 0.831f, 0.706f, 0.16f);
const ImVec4 kText(0.902f, 0.929f, 0.953f, 1.0f);
const ImVec4 kTextDim(0.525f, 0.576f, 0.627f, 1.0f);
const ImVec4 kAmber(0.902f, 0.702f, 0.290f, 1.0f);

float DpiScaleOf(HWND hwnd) {
    HDC dc = hwnd ? GetDC(hwnd) : GetDC(nullptr);
    int dpi = dc ? GetDeviceCaps(dc, LOGPIXELSY) : 96;
    if (dc) ReleaseDC(hwnd, dc);
    if (dpi <= 0) dpi = 96;
    return static_cast<float>(dpi) / 96.0f;
}

}  // namespace

bool SettingsWindow::Create(HINSTANCE instance) {
    instance_ = instance;
    scale_ = DpiScaleOf(nullptr);

    WNDCLASSEXW wc{};
    wc.cbSize = sizeof(wc);
    wc.style = CS_HREDRAW | CS_VREDRAW;
    wc.lpfnWndProc = &SettingsWindow::WndProc;
    wc.hInstance = instance;
    wc.hIcon = LoadIconW(instance, MAKEINTRESOURCEW(IDI_APP));
    wc.hIconSm = static_cast<HICON>(LoadImageW(instance, MAKEINTRESOURCEW(IDI_APP), IMAGE_ICON,
                                               GetSystemMetrics(SM_CXSMICON), GetSystemMetrics(SM_CYSMICON), 0));
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.lpszClassName = L"CachyInterface.Settings";
    RegisterClassExW(&wc);

    const int preferredWidth = static_cast<int>(1080 * scale_);
    const int preferredHeight = static_cast<int>(720 * scale_);

    RECT work{};
    SystemParametersInfoW(SPI_GETWORKAREA, 0, &work, 0);
    const int workWidth = work.right - work.left;
    const int workHeight = work.bottom - work.top;

    // 4:3 and low resolution displays must not receive an oversized window.
    int width = std::min(preferredWidth, static_cast<int>(workWidth * 0.94f));
    int height = std::min(preferredHeight, static_cast<int>(workHeight * 0.92f));
    width = std::max(width, 640);
    height = std::max(height, 480);

    hwnd_ = CreateWindowExW(0, wc.lpszClassName, L"CachyInterface", WS_OVERLAPPEDWINDOW, CW_USEDEFAULT,
                            CW_USEDEFAULT, width, height, nullptr, nullptr, instance, this);
    if (!hwnd_) return false;

    BOOL dark = TRUE;
    DwmSetWindowAttribute(hwnd_, 20, &dark, sizeof(dark));
    CenterOnScreen();

    if (!CreateDevice()) return false;
    InitImGui();
    return true;
}

void SettingsWindow::CenterOnScreen() {
    if (!hwnd_) return;
    RECT work{};
    SystemParametersInfoW(SPI_GETWORKAREA, 0, &work, 0);
    RECT rect{};
    GetWindowRect(hwnd_, &rect);
    const int w = rect.right - rect.left;
    const int h = rect.bottom - rect.top;
    const int x = work.left + ((work.right - work.left) - w) / 2;
    const int y = work.top + ((work.bottom - work.top) - h) / 2;
    SetWindowPos(hwnd_, nullptr, x, y, 0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
}

bool SettingsWindow::CreateDevice() {
    DXGI_SWAP_CHAIN_DESC sd{};
    sd.BufferCount = 2;
    sd.BufferDesc.Width = 0;
    sd.BufferDesc.Height = 0;
    sd.BufferDesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    sd.BufferDesc.RefreshRate.Numerator = 60;
    sd.BufferDesc.RefreshRate.Denominator = 1;
    sd.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
    sd.OutputWindow = hwnd_;
    sd.SampleDesc.Count = 1;
    sd.SampleDesc.Quality = 0;
    sd.Windowed = TRUE;
    sd.SwapEffect = DXGI_SWAP_EFFECT_DISCARD;

    const D3D_FEATURE_LEVEL levels[] = {D3D_FEATURE_LEVEL_11_0, D3D_FEATURE_LEVEL_10_0};
    D3D_FEATURE_LEVEL obtained = D3D_FEATURE_LEVEL_11_0;

    HRESULT result = D3D11CreateDeviceAndSwapChain(
        nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, 0, levels, 2, D3D11_SDK_VERSION, &sd, &swapChain_, &device_,
        &obtained, &context_);
    if (FAILED(result)) {
        result = D3D11CreateDeviceAndSwapChain(nullptr, D3D_DRIVER_TYPE_WARP, nullptr, 0, levels, 2,
                                               D3D11_SDK_VERSION, &sd, &swapChain_, &device_, &obtained, &context_);
    }
    if (FAILED(result)) return false;

    CreateRenderTarget();
    return renderTarget_ != nullptr;
}

void SettingsWindow::DestroyDevice() {
    DestroyRenderTarget();
    if (swapChain_) {
        swapChain_->Release();
        swapChain_ = nullptr;
    }
    if (context_) {
        context_->Release();
        context_ = nullptr;
    }
    if (device_) {
        device_->Release();
        device_ = nullptr;
    }
}

void SettingsWindow::CreateRenderTarget() {
    if (!swapChain_ || !device_) return;
    ID3D11Texture2D* backBuffer = nullptr;
    if (SUCCEEDED(swapChain_->GetBuffer(0, IID_PPV_ARGS(&backBuffer))) && backBuffer) {
        device_->CreateRenderTargetView(backBuffer, nullptr, &renderTarget_);
        backBuffer->Release();
    }
}

void SettingsWindow::DestroyRenderTarget() {
    if (renderTarget_) {
        renderTarget_->Release();
        renderTarget_ = nullptr;
    }
}

void SettingsWindow::InitImGui() {
    IMGUI_CHECKVERSION();
    ImGui::CreateContext();

    ImGuiIO& io = ImGui::GetIO();
    io.IniFilename = nullptr;
    io.LogFilename = nullptr;
    io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;
    io.ConfigWindowsMoveFromTitleBarOnly = true;

    scale_ = DpiScaleOf(hwnd_);
    LoadFonts();
    ApplyTheme();
    io.FontDefault = fontRegular_;

    ImGui_ImplWin32_Init(hwnd_);
    ImGui_ImplDX11_Init(device_, context_);
    imguiReady_ = true;

    logoBlue_ = CreateTextureFromResource(instance_, IDB_CACHY_BLUE, device_, nullptr, nullptr);
    logoWhite_ = CreateTextureFromResource(instance_, IDB_CACHY_WHITE, device_, nullptr, nullptr);
}

void SettingsWindow::LoadFonts() {
    wchar_t windowsDir[MAX_PATH] = {};
    GetWindowsDirectoryW(windowsDir, MAX_PATH);
    const std::wstring base = std::wstring(windowsDir) + L"\\Fonts\\";
    const std::wstring regularPath = base + L"segoeui.ttf";
    const std::wstring boldPath = base + L"segoeuib.ttf";

    const bool hasRegular = GetFileAttributesW(regularPath.c_str()) != INVALID_FILE_ATTRIBUTES;
    const bool hasBold = GetFileAttributesW(boldPath.c_str()) != INVALID_FILE_ATTRIBUTES;

    ImGuiIO& io = ImGui::GetIO();

    static ImVector<ImWchar> glyphRanges;
    if (glyphRanges.empty()) {
        ImFontGlyphRangesBuilder builder;
        builder.AddRanges(io.Fonts->GetGlyphRangesCyrillic());
        builder.AddRanges(io.Fonts->GetGlyphRangesDefault());
        builder.AddText("—–«»“”„…·");
        builder.BuildRanges(&glyphRanges);
    }
    const ImWchar* ranges = glyphRanges.Data;

    ImFontConfig config;
    config.OversampleH = 2;
    config.OversampleV = 2;
    config.PixelSnapH = false;

    if (hasRegular) {
        fontRegular_ = io.Fonts->AddFontFromFileTTF(ToUtf8(regularPath).c_str(), 16.0f * scale_, &config, ranges);
    }
    if (!fontRegular_) fontRegular_ = io.Fonts->AddFontDefault();

    if (hasBold) {
        ImFontConfig bodyConfig = config;
        fontBold_ = io.Fonts->AddFontFromFileTTF(ToUtf8(boldPath).c_str(), 15.0f * scale_, &bodyConfig, ranges);
        ImFontConfig titleConfig = config;
        fontTitle_ = io.Fonts->AddFontFromFileTTF(ToUtf8(boldPath).c_str(), 26.0f * scale_, &titleConfig, ranges);
    }
    if (!fontBold_) fontBold_ = fontRegular_;
    if (!fontTitle_) fontTitle_ = fontBold_;
}

void SettingsWindow::ApplyTheme() {
    ImGuiStyle& style = ImGui::GetStyle();

    style.WindowPadding = ImVec2(0.0f, 0.0f);
    style.FramePadding = ImVec2(12.0f * scale_, 7.0f * scale_);
    style.ItemSpacing = ImVec2(10.0f * scale_, 10.0f * scale_);
    style.ItemInnerSpacing = ImVec2(8.0f * scale_, 6.0f * scale_);
    style.ScrollbarSize = 12.0f * scale_;
    style.GrabMinSize = 14.0f * scale_;
    style.IndentSpacing = 20.0f * scale_;

    style.WindowRounding = 0.0f;
    style.ChildRounding = 12.0f * scale_;
    style.FrameRounding = 8.0f * scale_;
    style.PopupRounding = 10.0f * scale_;
    style.ScrollbarRounding = 8.0f * scale_;
    style.GrabRounding = 8.0f * scale_;

    style.WindowBorderSize = 0.0f;
    style.ChildBorderSize = 1.0f;
    style.FrameBorderSize = 0.0f;
    style.PopupBorderSize = 1.0f;

    ImVec4* colors = style.Colors;
    colors[ImGuiCol_Text] = kText;
    colors[ImGuiCol_TextDisabled] = kTextDim;
    colors[ImGuiCol_WindowBg] = ImVec4(0.051f, 0.063f, 0.082f, 1.0f);
    colors[ImGuiCol_ChildBg] = ImVec4(0.0f, 0.0f, 0.0f, 0.0f);
    colors[ImGuiCol_PopupBg] = ImVec4(0.078f, 0.094f, 0.122f, 0.98f);
    colors[ImGuiCol_Border] = ImVec4(1.0f, 1.0f, 1.0f, 0.07f);
    colors[ImGuiCol_BorderShadow] = ImVec4(0.0f, 0.0f, 0.0f, 0.0f);
    colors[ImGuiCol_FrameBg] = ImVec4(0.106f, 0.129f, 0.161f, 1.0f);
    colors[ImGuiCol_FrameBgHovered] = ImVec4(0.137f, 0.169f, 0.208f, 1.0f);
    colors[ImGuiCol_FrameBgActive] = ImVec4(0.161f, 0.200f, 0.247f, 1.0f);
    colors[ImGuiCol_TitleBg] = ImVec4(0.051f, 0.063f, 0.082f, 1.0f);
    colors[ImGuiCol_TitleBgActive] = ImVec4(0.051f, 0.063f, 0.082f, 1.0f);
    colors[ImGuiCol_MenuBarBg] = ImVec4(0.051f, 0.063f, 0.082f, 1.0f);
    colors[ImGuiCol_ScrollbarBg] = ImVec4(0.0f, 0.0f, 0.0f, 0.0f);
    colors[ImGuiCol_ScrollbarGrab] = ImVec4(1.0f, 1.0f, 1.0f, 0.12f);
    colors[ImGuiCol_ScrollbarGrabHovered] = ImVec4(1.0f, 1.0f, 1.0f, 0.22f);
    colors[ImGuiCol_ScrollbarGrabActive] = kAccent;
    colors[ImGuiCol_CheckMark] = kAccent;
    colors[ImGuiCol_SliderGrab] = kAccent;
    colors[ImGuiCol_SliderGrabActive] = ImVec4(0.353f, 0.925f, 0.812f, 1.0f);
    colors[ImGuiCol_Button] = ImVec4(0.125f, 0.153f, 0.188f, 1.0f);
    colors[ImGuiCol_ButtonHovered] = ImVec4(0.161f, 0.196f, 0.243f, 1.0f);
    colors[ImGuiCol_ButtonActive] = ImVec4(0.196f, 0.239f, 0.294f, 1.0f);
    colors[ImGuiCol_Header] = kAccentSoft;
    colors[ImGuiCol_HeaderHovered] = ImVec4(1.0f, 1.0f, 1.0f, 0.06f);
    colors[ImGuiCol_HeaderActive] = ImVec4(0.184f, 0.831f, 0.706f, 0.24f);
    colors[ImGuiCol_Separator] = ImVec4(1.0f, 1.0f, 1.0f, 0.08f);
    colors[ImGuiCol_TextSelectedBg] = ImVec4(0.184f, 0.831f, 0.706f, 0.30f);
    colors[ImGuiCol_NavHighlight] = kAccent;
    colors[ImGuiCol_ResizeGrip] = ImVec4(0.0f, 0.0f, 0.0f, 0.0f);
}

void SettingsWindow::Show() {
    if (!hwnd_) return;
    SetWindowTextW(hwnd_, ToWide(S("CachyInterface settings", "CachyInterface — настройки")).c_str());
    visible_ = true;
    ShowWindow(hwnd_, SW_SHOW);
    SetForegroundWindow(hwnd_);
    SetWindowPos(hwnd_, HWND_TOP, 0, 0, 0, 0, SWP_NOSIZE | SWP_NOACTIVATE);
}

void SettingsWindow::Hide() {
    if (!hwnd_) return;
    visible_ = false;
    ShowWindow(hwnd_, SW_HIDE);
}

bool SettingsWindow::Render() {
    if (!visible_ || !imguiReady_ || !swapChain_ || !renderTarget_) return false;
    if (IsIconic(hwnd_)) return false;

    ImGui_ImplDX11_NewFrame();
    ImGui_ImplWin32_NewFrame();
    ImGui::NewFrame();
    BuildUi();
    ImGui::Render();

    const float clear[4] = {0.051f, 0.063f, 0.082f, 1.0f};
    context_->OMSetRenderTargets(1, &renderTarget_, nullptr);
    context_->ClearRenderTargetView(renderTarget_, clear);
    ImGui_ImplDX11_RenderDrawData(ImGui::GetDrawData());
    swapChain_->Present(1, 0);
    return true;
}

void SettingsWindow::Destroy() {
    if (logoBlue_) {
        logoBlue_->Release();
        logoBlue_ = nullptr;
    }
    if (logoWhite_) {
        logoWhite_->Release();
        logoWhite_ = nullptr;
    }
    if (imguiReady_) {
        ImGui_ImplDX11_Shutdown();
        ImGui_ImplWin32_Shutdown();
        ImGui::DestroyContext();
        imguiReady_ = false;
    }
    fontRegular_ = nullptr;
    fontBold_ = nullptr;
    fontTitle_ = nullptr;
    DestroyDevice();
    if (hwnd_) {
        DestroyWindow(hwnd_);
        hwnd_ = nullptr;
    }
}

LRESULT CALLBACK SettingsWindow::WndProc(HWND hwnd, UINT message, WPARAM wparam, LPARAM lparam) {
    SettingsWindow* self = nullptr;
    if (message == WM_NCCREATE) {
        auto* create = reinterpret_cast<CREATESTRUCTW*>(lparam);
        self = static_cast<SettingsWindow*>(create->lpCreateParams);
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
        if (self) self->hwnd_ = hwnd;
    } else {
        self = reinterpret_cast<SettingsWindow*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    }

    if (self) {
        if (self->imguiReady_) {
            ImGui_ImplWin32_WndProcHandler(hwnd, message, wparam, lparam);
        }
        return self->HandleMessage(hwnd, message, wparam, lparam);
    }
    return DefWindowProcW(hwnd, message, wparam, lparam);
}

LRESULT SettingsWindow::HandleMessage(HWND hwnd, UINT message, WPARAM wparam, LPARAM lparam) {
    switch (message) {
        case WM_CLOSE:
            Hide();
            return 0;

        case WM_SIZE:
            if (device_ && swapChain_ && wparam != SIZE_MINIMIZED) {
                const UINT width = LOWORD(lparam);
                const UINT height = HIWORD(lparam);
                if (width > 0 && height > 0) {
                    DestroyRenderTarget();
                    swapChain_->ResizeBuffers(0, width, height, DXGI_FORMAT_UNKNOWN, 0);
                    CreateRenderTarget();
                }
            }
            return 0;

        case WM_GETMINMAXINFO: {
            auto* info = reinterpret_cast<MINMAXINFO*>(lparam);
            RECT work{};
            SystemParametersInfoW(SPI_GETWORKAREA, 0, &work, 0);
            info->ptMinTrackSize.x =
                std::min(static_cast<LONG>(760 * scale_), static_cast<LONG>(work.right - work.left));
            info->ptMinTrackSize.y =
                std::min(static_cast<LONG>(520 * scale_), static_cast<LONG>(work.bottom - work.top));
            return 0;
        }

        case WM_ERASEBKGND:
            return 1;

        default:
            break;
    }
    return DefWindowProcW(hwnd, message, wparam, lparam);
}

void SettingsWindow::BuildUi() {
    const float sc = scale_;
    const ImGuiIO& io = ImGui::GetIO();

    if (section_ != lastSection_) {
        lastSection_ = section_;
        pageFade_ = 0.0f;
    }
    pageFade_ = std::min(1.0f, pageFade_ + io.DeltaTime * 7.0f);

    ImGui::SetNextWindowPos(ImVec2(0.0f, 0.0f));
    ImGui::SetNextWindowSize(io.DisplaySize);
    ImGui::Begin("##root", nullptr,
                 ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoBringToFrontOnFocus |
                     ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);

    const float sidebarWidth = std::min(std::max(io.DisplaySize.x * 0.24f, 184.0f * sc), 250.0f * sc);
    const float contentPadding = std::min(34.0f * sc, std::max(16.0f * sc, io.DisplaySize.x * 0.035f));

    ImGui::PushStyleColor(ImGuiCol_ChildBg, ImVec4(0.063f, 0.075f, 0.098f, 1.0f));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(18.0f * sc, 22.0f * sc));
    ImGui::BeginChild("##sidebar", ImVec2(sidebarWidth, 0), false, ImGuiWindowFlags_NoScrollbar);
    DrawSidebar();
    ImGui::EndChild();
    ImGui::PopStyleVar();
    ImGui::PopStyleColor();

    ImGui::SameLine(0.0f, 0.0f);

    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(contentPadding, 28.0f * sc));
    ImGui::PushStyleVar(ImGuiStyleVar_Alpha, pageFade_);
    ImGui::BeginChild("##content", ImVec2(0, 0), false);
    DrawPage();
    ImGui::EndChild();
    ImGui::PopStyleVar(2);

    ImGui::End();

    DrawToast();
}

void SettingsWindow::NavItem(const char* label, int index) {
    const bool selected = (section_ == index);
    const float sc = scale_;

    const ImVec2 position = ImGui::GetCursorScreenPos();
    const float width = ImGui::GetContentRegionAvail().x;
    const float height = 38.0f * sc;
    const ImVec2 maximum(position.x + width, position.y + height);

    ImDrawList* draw = ImGui::GetWindowDrawList();
    const bool hovered = ImGui::IsMouseHoveringRect(position, maximum);

    if (selected) {
        draw->AddRectFilled(position, maximum, ImGui::GetColorU32(ImVec4(0.184f, 0.831f, 0.706f, 0.14f)), 9.0f * sc);
        draw->AddRectFilled(position, ImVec2(position.x + 3.0f * sc, maximum.y), ImGui::GetColorU32(kAccent),
                            1.5f * sc);
    } else if (hovered) {
        draw->AddRectFilled(position, maximum, ImGui::GetColorU32(ImVec4(1.0f, 1.0f, 1.0f, 0.05f)), 9.0f * sc);
    }

    ImGui::PushStyleColor(ImGuiCol_Header, ImVec4(0.0f, 0.0f, 0.0f, 0.0f));
    ImGui::PushStyleColor(ImGuiCol_HeaderHovered, ImVec4(0.0f, 0.0f, 0.0f, 0.0f));
    ImGui::PushStyleColor(ImGuiCol_HeaderActive, ImVec4(0.0f, 0.0f, 0.0f, 0.0f));
    ImGui::PushStyleColor(ImGuiCol_Text, selected ? kAccent : ImVec4(0.78f, 0.82f, 0.86f, 1.0f));
    if (ImGui::Selectable(label, selected, ImGuiSelectableFlags_None, ImVec2(width, height))) {
        section_ = index;
    }
    ImGui::PopStyleColor(4);
}

bool SettingsWindow::ToggleRow(const char* label, bool* value, float column) {
    const float sc = scale_;
    ImGui::PushID(label);

    ImGui::AlignTextToFramePadding();
    ImGui::TextUnformatted(label);
    ImGui::SameLine(column);

    const float height = 22.0f * sc;
    const float width = 42.0f * sc;

    bool changed = false;
    if (ImGui::InvisibleButton("##toggle", ImVec2(width, height))) {
        *value = !*value;
        changed = true;
    }
    const bool hovered = ImGui::IsItemHovered();

    const ImGuiID id = ImGui::GetItemID();
    ImGuiStorage* storage = ImGui::GetStateStorage();
    float knob = storage->GetFloat(id, *value ? 1.0f : 0.0f);
    const float target = *value ? 1.0f : 0.0f;
    knob += (target - knob) * std::min(1.0f, ImGui::GetIO().DeltaTime * 16.0f);
    if (std::fabs(target - knob) < 0.002f) knob = target;
    storage->SetFloat(id, knob);

    ImDrawList* draw = ImGui::GetWindowDrawList();
    const ImVec2 minimum = ImGui::GetItemRectMin();
    const ImVec2 maximum = ImGui::GetItemRectMax();
    const ImVec4 offColor(0.22f, 0.26f, 0.31f, 1.0f);
    const ImVec4 trackColor(offColor.x + (kAccent.x - offColor.x) * knob,
                            offColor.y + (kAccent.y - offColor.y) * knob,
                            offColor.z + (kAccent.z - offColor.z) * knob, 1.0f);
    const ImU32 track = ImGui::GetColorU32(trackColor);
    draw->AddRectFilled(minimum, maximum, track, height * 0.5f);

    const float radius = height * 0.5f - 2.0f * sc;
    const float centerX = minimum.x + height * 0.5f + knob * (width - height);
    draw->AddCircleFilled(ImVec2(centerX, (minimum.y + maximum.y) * 0.5f), radius, IM_COL32(255, 255, 255, 240));
    if (hovered) draw->AddRect(minimum, maximum, IM_COL32(255, 255, 255, 40), height * 0.5f);

    ImGui::PopID();
    return changed;
}

void SettingsWindow::DrawSidebar() {
    const float sc = scale_;

    if (logoBlue_) {
        ImGui::Image((ImTextureID)logoBlue_, ImVec2(38.0f * sc, 38.0f * sc));
        ImGui::SameLine(0.0f, 12.0f * sc);
    }

    ImGui::BeginGroup();
    if (fontBold_) ImGui::PushFont(fontBold_);
    ImGui::TextUnformatted("CachyInterface");
    if (fontBold_) ImGui::PopFont();
    ImGui::TextDisabled("v%s · %s", CACHY_VERSION, S("Public Beta", "Публичная бета"));
    ImGui::EndGroup();

    ImGui::Dummy(ImVec2(0.0f, 26.0f * sc));

    NavItem(S("About", "О программе"), 0);
    NavItem(S("Customization", "Кастомизация"), 1);
    NavItem(S("System", "Система"), 2);
    NavItem(S("Cloud", "Облако"), 3);

    const float footerHeight = 118.0f * sc;
    const float remaining = ImGui::GetContentRegionAvail().y - footerHeight;
    if (remaining > 0.0f) ImGui::Dummy(ImVec2(0.0f, remaining));

    ImGui::Separator();
    ImGui::Dummy(ImVec2(0.0f, 6.0f * sc));
    ImGui::TextDisabled("%s", S("Language", "Язык"));
    ImGui::Dummy(ImVec2(0.0f, 4.0f * sc));

    const bool russian = CurrentLanguage() == Lang::Ru;
    auto languageButton = [&](const char* label, const char* tag, bool active) {
        if (active) {
            ImGui::PushStyleColor(ImGuiCol_Button, kAccentSoft);
            ImGui::PushStyleColor(ImGuiCol_Text, kAccent);
        }
        if (ImGui::Button(label, ImVec2(ImGui::GetContentRegionAvail().x, 32.0f * sc))) {
            App::Instance().SetLanguage(tag);
        }
        if (active) ImGui::PopStyleColor(2);
    };
    languageButton("English", "en", !russian);
    languageButton("Русский", "ru", russian);
}

void SettingsWindow::PageHeader(const char* title, const char* subtitle) {
    if (fontTitle_) ImGui::PushFont(fontTitle_);
    ImGui::TextUnformatted(title);
    if (fontTitle_) ImGui::PopFont();

    ImGui::PushStyleColor(ImGuiCol_Text, kTextDim);
    ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + ImGui::GetContentRegionAvail().x);
    ImGui::TextUnformatted(subtitle);
    ImGui::PopTextWrapPos();
    ImGui::PopStyleColor();

    ImGui::Dummy(ImVec2(0.0f, 14.0f * scale_));
}

void SettingsWindow::InfoRow(const char* label, const char* value) {
    const float column =
        std::min(180.0f * scale_, std::max(110.0f * scale_, ImGui::GetContentRegionAvail().x * 0.38f));
    ImGui::TextDisabled("%s", label);
    ImGui::SameLine(column);
    ImGui::TextWrapped("%s", value);
}

void SettingsWindow::LinkText(const char* label, const char* url) {
    ImGui::PushStyleColor(ImGuiCol_Text, kAccent);
    ImGui::TextUnformatted(label);
    const bool hovered = ImGui::IsItemHovered();
    if (hovered) {
        ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
        const ImVec2 min = ImGui::GetItemRectMin();
        const ImVec2 max = ImGui::GetItemRectMax();
        ImGui::GetWindowDrawList()->AddLine(ImVec2(min.x, max.y + 1.0f), ImVec2(max.x, max.y + 1.0f),
                                            ImGui::GetColorU32(kAccent), 1.0f);
    }
    ImGui::PopStyleColor();
    if (hovered && ImGui::IsMouseClicked(ImGuiMouseButton_Left)) {
        ShellExecuteW(nullptr, L"open", ToWide(url).c_str(), nullptr, nullptr, SW_SHOWNORMAL);
    }
}

void SettingsWindow::DrawWarningIcon(ImDrawList* drawList, float x, float y) {
    const float size = 11.0f * scale_;
    drawList->AddTriangleFilled(ImVec2(x, y - size), ImVec2(x - size * 0.95f, y + size * 0.85f),
                                ImVec2(x + size * 0.95f, y + size * 0.85f), IM_COL32(230, 179, 74, 255));
    if (fontBold_) {
        drawList->AddText(fontBold_, 14.0f * scale_, ImVec2(x - 2.5f * scale_, y - size * 0.35f),
                          IM_COL32(26, 22, 14, 255), "!");
    }
}

void SettingsWindow::DrawAbout() {
    const float sc = scale_;

    PageHeader(S("About", "О программе"),
               S("Application information, version and links.",
                 "Информация о приложении, версия и ссылки."));

    ImGui::PushStyleVar(ImGuiStyleVar_ChildRounding, 12.0f * sc);
    ImGui::PushStyleVar(ImGuiStyleVar_ChildBorderSize, 1.5f);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(18.0f * sc, 15.0f * sc));
    ImGui::PushStyleColor(ImGuiCol_ChildBg, ImVec4(0.902f, 0.702f, 0.290f, 0.08f));
    ImGui::PushStyleColor(ImGuiCol_Border, ImVec4(0.902f, 0.702f, 0.290f, 0.75f));
    ImGui::BeginChild("##attention", ImVec2(0, 152.0f * sc), true, ImGuiWindowFlags_NoScrollbar);
    {
        const ImVec2 origin = ImGui::GetCursorScreenPos();
        DrawWarningIcon(ImGui::GetWindowDrawList(), origin.x + 12.0f * sc, origin.y + 14.0f * sc);

        ImGui::Indent(46.0f * sc);
        if (fontBold_) ImGui::PushFont(fontBold_);
        ImGui::PushStyleColor(ImGuiCol_Text, kAmber);
        ImGui::TextUnformatted(S("ATTENTION!", "ВНИМАНИЕ!"));
        ImGui::PopStyleColor();
        if (fontBold_) ImGui::PopFont();

        ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.87f, 0.90f, 0.93f, 1.0f));
        ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + ImGui::GetContentRegionAvail().x);
        ImGui::TextUnformatted(S(
            "This application is in public beta. Please report bugs and rough edges in Issues, or send pull "
            "requests that fix them.",
            "Данная программа находится в публичном бета-тесте. Просим рассказывать о багах и недочётах в Issue "
            "или присылать исправляющие PR."));
        ImGui::PopTextWrapPos();
        ImGui::PopStyleColor();
        ImGui::Unindent(46.0f * sc);
    }
    ImGui::EndChild();
    ImGui::PopStyleColor(2);
    ImGui::PopStyleVar(3);

    ImGui::Dummy(ImVec2(0.0f, 16.0f * sc));

    InfoRow(S("Name", "Название"), "CachyInterface");
    InfoRow(S("Author", "Автор"), "JunnDeveloperX");

    ImGui::TextDisabled("%s", S("Repository", "Репозиторий"));
    ImGui::SameLine(std::min(180.0f * sc, std::max(110.0f * sc, ImGui::GetContentRegionAvail().x * 0.38f)));
    LinkText("github.com/JunDevX/CachyInterface", "https://github.com/JunDevX/CachyInterface");

    InfoRow(S("Version", "Версия"), CACHY_VERSION);
    InfoRow(S("Edition", "Редакция"), S(CACHY_EDITION, "Публичная бета"));

    ImGui::Dummy(ImVec2(0.0f, 16.0f * sc));

    const float aboutButtonWidth = (ImGui::GetContentRegionAvail().x - 10.0f * sc) * 0.5f;
    if (ImGui::Button(S("Open repository", "Открыть репозиторий"), ImVec2(aboutButtonWidth, 36.0f * sc))) {
        App::Instance().OpenRepository();
    }
    ImGui::SameLine();
    if (ImGui::Button(S("Open configuration folder", "Открыть папку настроек"),
                      ImVec2(aboutButtonWidth, 36.0f * sc))) {
        ShellExecuteW(nullptr, L"open", SettingsStore::Directory().c_str(), nullptr, nullptr, SW_SHOWNORMAL);
    }

    ImGui::Dummy(ImVec2(0.0f, 10.0f * sc));
    ImGui::TextDisabled("GPL-3.0-or-later · %s", S("made by JunnDeveloperX", "автор JunnDeveloperX"));
}

void SettingsWindow::DrawCustomization() {
    const float sc = scale_;
    App& app = App::Instance();
    Settings& s = app.S();
    bool dirty = false;
    bool persist = false;

    PageHeader(S("Customization", "Кастомизация"),
               S("Panel placement, shape and the start icon. Changes apply instantly.",
                 "Положение панели, форма и значок запуска. Изменения применяются сразу."));

    ImGui::PushStyleVar(ImGuiStyleVar_ChildRounding, 14.0f * sc);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(22.0f * sc, 18.0f * sc));
    ImGui::PushStyleColor(ImGuiCol_ChildBg, ImVec4(0.070f, 0.086f, 0.106f, 1.0f));
    ImGui::PushStyleColor(ImGuiCol_Border, ImVec4(1.0f, 1.0f, 1.0f, 0.05f));
    ImGui::BeginChild("##customization", ImVec2(0, 0), true);
    {
        const float contentWidth = ImGui::GetContentRegionAvail().x;
        const float labelColumn = std::min(280.0f * sc, std::max(150.0f * sc, contentWidth * 0.42f));
        const float controlWidth =
            std::min(220.0f * sc, std::max(110.0f * sc, contentWidth - labelColumn - 24.0f * sc));

        auto row = [&](const char* label) {
            ImGui::AlignTextToFramePadding();
            ImGui::TextUnformatted(label);
            ImGui::SameLine(labelColumn);
        };
        auto section = [&](const char* title) {
            ImGui::Dummy(ImVec2(0.0f, 4.0f * sc));
            ImGui::PushStyleColor(ImGuiCol_Text, kTextDim);
            ImGui::TextUnformatted(title);
            ImGui::PopStyleColor();
            ImGui::Dummy(ImVec2(0.0f, 2.0f * sc));
        };
        auto sliderFmt = [&](const char* label, int* value, int lo, int hi, const char* format) {
            row(label);
            ImGui::PushID(label);
            ImGui::SetNextItemWidth(controlWidth);
            if (ImGui::SliderInt("##value", value, lo, hi, format)) dirty = true;
            if (ImGui::IsItemDeactivatedAfterEdit()) persist = true;
            ImGui::PopID();
        };
        auto slider = [&](const char* label, int* value, int lo, int hi) {
            sliderFmt(label, value, lo, hi, S("%d px", "%d px"));
        };

        section(S("LAYOUT", "РАСПОЛОЖЕНИЕ"));

        row(S("Panel position", "Положение панели"));
        int edge = static_cast<int>(s.edge);
        ImGui::SetNextItemWidth(controlWidth);
        if (ImGui::Combo("##edge", &edge, S("Bottom\0Top\0Left\0Right\0", "Снизу\0Сверху\0Слева\0Справа\0"))) {
            s.edge = static_cast<PanelEdge>(edge);
            dirty = true;
            persist = true;
        }

        row(S("Start button", "Кнопка запуска"));
        int side = s.startButtonLeading ? 0 : 1;
        ImGui::SetNextItemWidth(controlWidth);
        if (ImGui::Combo("##startside", &side, S("Left\0Right\0", "Слева\0Справа\0"))) {
            s.startButtonLeading = (side == 0);
            dirty = true;
            persist = true;
        }

        row(S("Application buttons", "Кнопки приложений"));
        int align = static_cast<int>(s.contentAlign);
        ImGui::SetNextItemWidth(controlWidth);
        if (ImGui::Combo("##alignment", &align,
                         S("Left\0Center\0Right\0", "Слева\0По центру\0Справа\0"))) {
            s.contentAlign = static_cast<ContentAlign>(align);
            dirty = true;
            persist = true;
        }

        ImGui::Dummy(ImVec2(0.0f, 8.0f * sc));
        ImGui::Separator();
        section(S("SHAPE", "ФОРМА"));

        slider(S("Panel thickness", "Толщина панели"), &s.thickness, 32, 120);
        slider(S("Corner radius", "Скругление краёв"), &s.cornerRadius, 0, 48);
        slider(S("Screen edge gap", "Отступ от края экрана"), &s.edgeInset, 0, 48);
        slider(S("Content padding", "Внутренние отступы"), &s.contentPadding, 0, 40);

        ImGui::Dummy(ImVec2(0.0f, 8.0f * sc));
        ImGui::Separator();
        section(S("APPEARANCE", "ВНЕШНИЙ ВИД"));

        row(S("Start icon", "Значок «Пуск»"));
        int iconStyle = static_cast<int>(s.iconStyle);
        ImGui::SetNextItemWidth(controlWidth);
        if (ImGui::Combo("##iconstyle", &iconStyle, S("Blue\0White\0", "Синий\0Белый\0"))) {
            s.iconStyle = static_cast<IconStyle>(iconStyle);
            dirty = true;
            persist = true;
        }
        ImGui::SameLine();
        ID3D11ShaderResourceView* preview =
            (s.iconStyle == IconStyle::White && logoWhite_) ? logoWhite_ : logoBlue_;
        if (preview) ImGui::Image((ImTextureID)preview, ImVec2(22.0f * sc, 22.0f * sc));

        slider(S("Icon size", "Размер значка"), &s.iconSize, 16, 48);

        row(S("Panel theme", "Тема панели"));
        int theme = static_cast<int>(s.theme);
        ImGui::SetNextItemWidth(controlWidth);
        if (ImGui::Combo("##theme", &theme,
                         S("Dark\0Cachy blue\0Midnight\0Frost\0", "Тёмная\0Cachy синяя\0Полночь\0Морозная\0"))) {
            s.theme = static_cast<PanelTheme>(theme);
            dirty = true;
            persist = true;
        }

        sliderFmt(S("Background opacity", "Прозрачность фона"), &s.opacity, 40, 100, S("%d %%", "%d %%"));
        slider(S("Spacing between icons", "Расстояние между значками"), &s.appSpacing, 0, 24);

        if (ToggleRow(S("Show the panel border", "Показывать рамку панели"), &s.showBorder, labelColumn)) {
            dirty = true;
            persist = true;
        }

        ImGui::Dummy(ImVec2(0.0f, 4.0f * sc));
        if (ToggleRow(S("Show the clock in the panel", "Показывать часы в панели"), &s.showClock, labelColumn)) {
            dirty = true;
            persist = true;
        }
        if (ToggleRow(S("Show the date under the clock", "Показывать дату под часами"), &s.showDate, labelColumn)) {
            dirty = true;
            persist = true;
        }
        if (ToggleRow(S("Show the desktop button", "Кнопка «Показать рабочий стол»"), &s.showDesktopButton,
                      labelColumn)) {
            dirty = true;
            persist = true;
        }

        ImGui::Dummy(ImVec2(0.0f, 6.0f * sc));
        ImGui::PushStyleColor(ImGuiCol_Text, kTextDim);
        ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + ImGui::GetContentRegionAvail().x);
        ImGui::TextUnformatted(S("Every change is saved automatically and applied to the panel right away.",
                                 "Каждое изменение сохраняется автоматически и сразу применяется к панели."));
        ImGui::PopTextWrapPos();
        ImGui::PopStyleColor();
    }
    ImGui::EndChild();
    ImGui::PopStyleColor(2);
    ImGui::PopStyleVar(2);

    if (dirty) app.ApplyLive();
    if (persist) {
        app.ApplyLive();
        app.SaveNow();
    }
}

void SettingsWindow::DrawSystem() {
    const float sc = scale_;
    App& app = App::Instance();
    Settings& s = app.S();
    bool dirty = false;

    PageHeader(S("System", "Система"),
               S("Startup behaviour and how CachyInterface treats the Windows taskbar.",
                 "Автозапуск и работа CachyInterface с панелью задач Windows."));

    ImGui::PushStyleVar(ImGuiStyleVar_ChildRounding, 14.0f * sc);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(22.0f * sc, 18.0f * sc));
    ImGui::PushStyleColor(ImGuiCol_ChildBg, ImVec4(0.070f, 0.086f, 0.106f, 1.0f));
    ImGui::PushStyleColor(ImGuiCol_Border, ImVec4(1.0f, 1.0f, 1.0f, 0.05f));
    ImGui::BeginChild("##system", ImVec2(0, 0), true);
    {
        if (fontBold_) ImGui::PushFont(fontBold_);
        ImGui::TextUnformatted(S("Startup", "Автозапуск"));
        if (fontBold_) ImGui::PopFont();

        bool startup = s.runAtStartup;
        if (ImGui::Checkbox(S("Start CachyInterface with Windows", "Запускать CachyInterface вместе с Windows"),
                            &startup)) {
            app.SetAutostart(startup);
        }

        ImGui::PushStyleColor(ImGuiCol_Text, kTextDim);
        ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + ImGui::GetContentRegionAvail().x);
        ImGui::TextUnformatted(S(
            "The application starts silently in the system tray; the panel and its customisation are restored "
            "with it. The same switch is available in the tray menu.",
            "Программа запускается без окна в системном трее, панель и её настройки восстанавливаются вместе с "
            "ней. Этот же переключатель доступен в меню трея."));
        ImGui::PopTextWrapPos();
        ImGui::PopStyleColor();

        ImGui::Dummy(ImVec2(0.0f, 12.0f * sc));
        ImGui::Separator();
        ImGui::Dummy(ImVec2(0.0f, 10.0f * sc));

        if (fontBold_) ImGui::PushFont(fontBold_);
        ImGui::TextUnformatted(S("Panel", "Панель"));
        if (fontBold_) ImGui::PopFont();

        bool panelEnabled = s.panelEnabled;
        if (ImGui::Checkbox(S("Show the CachyInterface panel", "Показывать панель CachyInterface"),
                            &panelEnabled)) {
            app.SetPanelEnabled(panelEnabled);
        }

        bool hideTaskbar = s.hideNativeTaskbar;
        if (ImGui::Checkbox(S("Hide the native Windows taskbar", "Скрывать стандартную панель задач Windows"),
                            &hideTaskbar)) {
            app.SetHideNativeTaskbar(hideTaskbar);
        }

        ImGui::PushStyleColor(ImGuiCol_Text, kTextDim);
        ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + ImGui::GetContentRegionAvail().x);
        ImGui::TextUnformatted(S(
            "Hiding the native taskbar frees the screen edge for the CachyInterface panel. The taskbar is "
            "restored as soon as the option is disabled or the application exits.",
            "Скрытие стандартной панели освобождает край экрана для панели CachyInterface. Панель задач "
            "возвращается сразу после отключения опции или выхода из программы."));
        ImGui::PopTextWrapPos();
        ImGui::PopStyleColor();

        ImGui::Dummy(ImVec2(0.0f, 12.0f * sc));
        ImGui::Separator();
        ImGui::Dummy(ImVec2(0.0f, 10.0f * sc));

        if (fontBold_) ImGui::PushFont(fontBold_);
        ImGui::TextUnformatted(S("Files", "Файлы"));
        if (fontBold_) ImGui::PopFont();

        ImGui::TextDisabled("%s", ToUtf8(SettingsStore::FilePath()).c_str());
        ImGui::Dummy(ImVec2(0.0f, 4.0f * sc));
        if (ImGui::Button(S("Open configuration folder", "Открыть папку настроек"), ImVec2(240.0f * sc, 34.0f * sc))) {
            ShellExecuteW(nullptr, L"open", SettingsStore::Directory().c_str(), nullptr, nullptr, SW_SHOWNORMAL);
        }
    }
    ImGui::EndChild();
    ImGui::PopStyleColor(2);
    ImGui::PopStyleVar(2);

    if (dirty) app.ApplyLive();
}

void SettingsWindow::DrawCloud() {
    const float sc = scale_;
    App& app = App::Instance();

    PageHeader(S("Cloud", "Облако"),
               S("Move your configuration between machines with a single file.",
                 "Переносите конфигурацию между компьютерами одним файлом."));

    ImGui::PushStyleVar(ImGuiStyleVar_ChildRounding, 14.0f * sc);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(22.0f * sc, 18.0f * sc));
    ImGui::PushStyleColor(ImGuiCol_ChildBg, ImVec4(0.070f, 0.086f, 0.106f, 1.0f));
    ImGui::PushStyleColor(ImGuiCol_Border, ImVec4(1.0f, 1.0f, 1.0f, 0.05f));
    ImGui::BeginChild("##cloud", ImVec2(0, 0), true);
    {
        if (fontBold_) ImGui::PushFont(fontBold_);
        ImGui::TextUnformatted(S("Export and import", "Экспорт и импорт"));
        if (fontBold_) ImGui::PopFont();

        ImGui::PushStyleColor(ImGuiCol_Text, kTextDim);
        ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + ImGui::GetContentRegionAvail().x);
        ImGui::TextUnformatted(S(
            "Settings are stored as a small JSON document. Use .cinter for configuration backups and .cachy for "
            "a complete profile. Both formats are interchangeable.",
            "Настройки хранятся в виде небольшого JSON-документа. .cinter — резервная копия конфигурации, "
            ".cachy — полный профиль. Форматы взаимозаменяемы."));
        ImGui::PopTextWrapPos();
        ImGui::PopStyleColor();

        ImGui::Dummy(ImVec2(0.0f, 10.0f * sc));

        const float half = (ImGui::GetContentRegionAvail().x - 10.0f * sc) * 0.5f;
        if (ImGui::Button(S("Export .cinter", "Экспорт .cinter"), ImVec2(half, 40.0f * sc))) {
            app.ExportSettings(false);
        }
        ImGui::SameLine();
        if (ImGui::Button(S("Export .cachy", "Экспорт .cachy"), ImVec2(half, 40.0f * sc))) {
            app.ExportSettings(true);
        }

        ImGui::Dummy(ImVec2(0.0f, 4.0f * sc));
        if (ImGui::Button(S("Import settings...", "Импортировать настройки..."),
                          ImVec2(ImGui::GetContentRegionAvail().x, 38.0f * sc))) {
            app.ImportSettings();
        }

        ImGui::Dummy(ImVec2(0.0f, 14.0f * sc));
        ImGui::Separator();
        ImGui::Dummy(ImVec2(0.0f, 10.0f * sc));

        if (fontBold_) ImGui::PushFont(fontBold_);
        ImGui::TextUnformatted("Google Drive");
        if (fontBold_) ImGui::PopFont();

        ImGui::PushStyleColor(ImGuiCol_Text, kTextDim);
        ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + ImGui::GetContentRegionAvail().x);
        ImGui::TextUnformatted(S(
            "Save the profile as a .cachy file, copy its path and open Google Drive in the browser. Upload the "
            "file to your drive and import it on another computer.",
            "Сохраните профиль в файл .cachy, скопируйте путь и откройте Google Drive в браузере. Загрузите файл "
            "на диск и импортируйте его на другом компьютере."));
        ImGui::PopTextWrapPos();
        ImGui::PopStyleColor();

        ImGui::Dummy(ImVec2(0.0f, 8.0f * sc));
        if (ImGui::Button(S("Send to Google Drive", "Отправить в Google Drive"),
                          ImVec2(ImGui::GetContentRegionAvail().x, 40.0f * sc))) {
            app.PushToGoogleDrive();
        }
    }
    ImGui::EndChild();
    ImGui::PopStyleColor(2);
    ImGui::PopStyleVar(2);
}

void SettingsWindow::DrawPage() {
    switch (section_) {
        case 0:
            DrawAbout();
            break;
        case 1:
            DrawCustomization();
            break;
        case 2:
            DrawSystem();
            break;
        default:
            DrawCloud();
            break;
    }
}

void SettingsWindow::DrawToast() {
    App& app = App::Instance();
    const char* text = app.ToastText();
    if (!text) return;

    const ImGuiViewport* viewport = ImGui::GetMainViewport();
    ImGui::SetNextWindowPos(
        ImVec2(viewport->WorkPos.x + viewport->WorkSize.x - 24.0f * scale_,
               viewport->WorkPos.y + viewport->WorkSize.y - 24.0f * scale_),
        ImGuiCond_Always, ImVec2(1.0f, 1.0f));
    ImGui::SetNextWindowBgAlpha(0.97f);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 10.0f * scale_);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(16.0f * scale_, 12.0f * scale_));
    ImGui::PushStyleColor(ImGuiCol_WindowBg, ImVec4(0.098f, 0.125f, 0.157f, 0.98f));
    ImGui::Begin("##toast", nullptr,
                 ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_AlwaysAutoResize |
                     ImGuiWindowFlags_NoFocusOnAppearing | ImGuiWindowFlags_NoNav | ImGuiWindowFlags_NoMove |
                     ImGuiWindowFlags_NoInputs);
    ImGui::PushTextWrapPos(360.0f * scale_);
    ImGui::TextUnformatted(text);
    ImGui::PopTextWrapPos();
    ImGui::End();
    ImGui::PopStyleColor();
    ImGui::PopStyleVar(2);
}
