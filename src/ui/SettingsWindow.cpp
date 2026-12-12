#include "ui/SettingsWindow.h"

#include <dwmapi.h>
#include <shellapi.h>
#include <windowsx.h>

#include <algorithm>
#include <cmath>
#include <string>

#include "imgui.h"
#include "imgui_impl_dx11.h"
#include "imgui_impl_win32.h"

#include "core/App.h"
#include "core/SettingsSchema.h"
#include "core/Text.h"
#include "resource.h"
#include "ui/TextureLoader.h"

extern IMGUI_IMPL_API LRESULT ImGui_ImplWin32_WndProcHandler(HWND hwnd, UINT message, WPARAM wparam, LPARAM lparam);

namespace {

const ImVec4 kAccent(0.184f, 0.878f, 0.760f, 1.0f);
const ImVec4 kAccentSoft(0.184f, 0.878f, 0.760f, 0.14f);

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

    RECT work{};
    SystemParametersInfoW(SPI_GETWORKAREA, 0, &work, 0);
    const int workWidth = std::max(640, static_cast<int>(work.right - work.left));
    const int workHeight = std::max(480, static_cast<int>(work.bottom - work.top));

    const Settings& settings = App::Instance().S();
    int width = settings.storeWindowSize
                    ? static_cast<int>(std::lround(settings.settingsWindowWidth * scale_))
                    : static_cast<int>(std::lround(1180 * scale_));
    int height = settings.storeWindowSize
                     ? static_cast<int>(std::lround(settings.settingsWindowHeight * scale_))
                     : static_cast<int>(std::lround(800 * scale_));

    width = std::max(820, std::min(width, static_cast<int>(workWidth * 0.96f)));
    height = std::max(560, std::min(height, static_cast<int>(workHeight * 0.94f)));

    page_ = settings.rememberPage ? std::max(0, std::min(static_cast<int>(PageAbout), settings.lastPage)) : 0;
    lastPage_ = page_;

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

    hwnd_ = CreateWindowExW(WS_EX_APPWINDOW, wc.lpszClassName, L"CachyInterface",
                            WS_POPUP | WS_THICKFRAME | WS_MINIMIZEBOX | WS_SYSMENU, CW_USEDEFAULT, CW_USEDEFAULT,
                            width, height, nullptr, nullptr, instance, this);
    if (!hwnd_) return false;

    BOOL dark = TRUE;
    DwmSetWindowAttribute(hwnd_, 20, &dark, sizeof(dark));
    const int cornerPreference = 2;
    DwmSetWindowAttribute(hwnd_, 33, &cornerPreference, sizeof(cornerPreference));

    CenterOnScreen();

    if (!CreateDevice()) return false;
    InitImGui();
    SyncProfileName();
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
        builder.AddText("—–«»“”„…·•→←↑↓✓");
        builder.BuildRanges(&glyphRanges);
    }
    const ImWchar* ranges = glyphRanges.Data;

    ImFontConfig config;
    config.OversampleH = 2;
    config.OversampleV = 2;
    config.PixelSnapH = false;

    if (hasRegular) {
        fontRegular_ = io.Fonts->AddFontFromFileTTF(ToUtf8(regularPath).c_str(), 15.5f * scale_, &config, ranges);
        fontSmall_ = io.Fonts->AddFontFromFileTTF(ToUtf8(regularPath).c_str(), 12.0f * scale_, &config, ranges);
    }
    if (!fontRegular_) fontRegular_ = io.Fonts->AddFontDefault();
    if (!fontSmall_) fontSmall_ = fontRegular_;

    if (hasBold) {
        ImFontConfig bodyConfig = config;
        fontBold_ = io.Fonts->AddFontFromFileTTF(ToUtf8(boldPath).c_str(), 15.0f * scale_, &bodyConfig, ranges);
        ImFontConfig titleConfig = config;
        fontTitle_ = io.Fonts->AddFontFromFileTTF(ToUtf8(boldPath).c_str(), 27.0f * scale_, &titleConfig, ranges);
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
    style.ScrollbarSize = 10.0f * scale_;
    style.GrabMinSize = 12.0f * scale_;
    style.IndentSpacing = 18.0f * scale_;

    style.WindowRounding = 0.0f;
    style.ChildRounding = 14.0f * scale_;
    style.FrameRounding = 10.0f * scale_;
    style.PopupRounding = 12.0f * scale_;
    style.ScrollbarRounding = 10.0f * scale_;
    style.GrabRounding = 10.0f * scale_;

    style.WindowBorderSize = 0.0f;
    style.ChildBorderSize = 1.0f;
    style.FrameBorderSize = 0.0f;
    style.PopupBorderSize = 1.0f;
    style.AntiAliasedLines = true;
    style.AntiAliasedFill = true;

    ImVec4* colors = style.Colors;
    colors[ImGuiCol_Text] = ImVec4(0.902f, 0.929f, 0.953f, 1.0f);
    colors[ImGuiCol_TextDisabled] = ImVec4(0.525f, 0.588f, 0.647f, 1.0f);
    colors[ImGuiCol_WindowBg] = ImVec4(0.035f, 0.047f, 0.063f, 1.0f);
    colors[ImGuiCol_ChildBg] = ImVec4(0.0f, 0.0f, 0.0f, 0.0f);
    colors[ImGuiCol_PopupBg] = ImVec4(0.067f, 0.082f, 0.106f, 0.99f);
    colors[ImGuiCol_Border] = ImVec4(1.0f, 1.0f, 1.0f, 0.07f);
    colors[ImGuiCol_BorderShadow] = ImVec4(0.0f, 0.0f, 0.0f, 0.0f);
    colors[ImGuiCol_FrameBg] = ImVec4(0.086f, 0.106f, 0.133f, 1.0f);
    colors[ImGuiCol_FrameBgHovered] = ImVec4(0.117f, 0.145f, 0.180f, 1.0f);
    colors[ImGuiCol_FrameBgActive] = ImVec4(0.137f, 0.170f, 0.212f, 1.0f);
    colors[ImGuiCol_TitleBg] = ImVec4(0.035f, 0.047f, 0.063f, 1.0f);
    colors[ImGuiCol_TitleBgActive] = ImVec4(0.035f, 0.047f, 0.063f, 1.0f);
    colors[ImGuiCol_MenuBarBg] = ImVec4(0.035f, 0.047f, 0.063f, 1.0f);
    colors[ImGuiCol_ScrollbarBg] = ImVec4(0.0f, 0.0f, 0.0f, 0.0f);
    colors[ImGuiCol_ScrollbarGrab] = ImVec4(1.0f, 1.0f, 1.0f, 0.13f);
    colors[ImGuiCol_ScrollbarGrabHovered] = ImVec4(1.0f, 1.0f, 1.0f, 0.22f);
    colors[ImGuiCol_ScrollbarGrabActive] = kAccent;
    colors[ImGuiCol_CheckMark] = kAccent;
    colors[ImGuiCol_SliderGrab] = kAccent;
    colors[ImGuiCol_SliderGrabActive] = ImVec4(0.353f, 0.949f, 0.831f, 1.0f);
    colors[ImGuiCol_Button] = ImVec4(0.094f, 0.118f, 0.149f, 1.0f);
    colors[ImGuiCol_ButtonHovered] = ImVec4(0.125f, 0.157f, 0.196f, 1.0f);
    colors[ImGuiCol_ButtonActive] = ImVec4(0.157f, 0.196f, 0.243f, 1.0f);
    colors[ImGuiCol_Header] = kAccentSoft;
    colors[ImGuiCol_HeaderHovered] = ImVec4(1.0f, 1.0f, 1.0f, 0.06f);
    colors[ImGuiCol_HeaderActive] = ImVec4(0.184f, 0.878f, 0.760f, 0.22f);
    colors[ImGuiCol_Separator] = ImVec4(1.0f, 1.0f, 1.0f, 0.06f);
    colors[ImGuiCol_SeparatorHovered] = ImVec4(0.184f, 0.878f, 0.760f, 0.4f);
    colors[ImGuiCol_SeparatorActive] = kAccent;
    colors[ImGuiCol_ResizeGrip] = ImVec4(0.0f, 0.0f, 0.0f, 0.0f);
    colors[ImGuiCol_TextSelectedBg] = ImVec4(0.184f, 0.878f, 0.760f, 0.30f);
    colors[ImGuiCol_NavHighlight] = kAccent;
    colors[ImGuiCol_ModalWindowDimBg] = ImVec4(0.0f, 0.0f, 0.0f, 0.60f);
}

void SettingsWindow::Show() {
    if (!hwnd_) return;
    SetWindowTextW(hwnd_, ToWide(S("CachyInterface — settings", "CachyInterface — настройки")).c_str());
    visible_ = true;
    if (IsIconic(hwnd_)) {
        ShowWindow(hwnd_, SW_RESTORE);
    } else {
        ShowWindow(hwnd_, SW_SHOW);
    }
    SetForegroundWindow(hwnd_);
    SetWindowPos(hwnd_, HWND_TOP, 0, 0, 0, 0, SWP_NOSIZE | SWP_NOACTIVATE);
}

void SettingsWindow::Hide() {
    if (!hwnd_) return;

    Settings& settings = App::Instance().S();
    if (settings.storeWindowSize && !IsIconic(hwnd_)) {
        RECT rect{};
        GetWindowRect(hwnd_, &rect);
        settings.settingsWindowWidth = static_cast<int>(std::lround((rect.right - rect.left) / scale_));
        settings.settingsWindowHeight = static_cast<int>(std::lround((rect.bottom - rect.top) / scale_));
    }
    if (settings.rememberPage) settings.lastPage = page_;
    if (settings.saveOnChange) App::Instance().SaveNow();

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

    const float clear[4] = {0.035f, 0.047f, 0.063f, 1.0f};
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
    fontSmall_ = nullptr;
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
        if (self->imguiReady_) ImGui_ImplWin32_WndProcHandler(hwnd, message, wparam, lparam);
        return self->HandleMessage(hwnd, message, wparam, lparam);
    }
    return DefWindowProcW(hwnd, message, wparam, lparam);
}

LRESULT SettingsWindow::HandleMessage(HWND hwnd, UINT message, WPARAM wparam, LPARAM lparam) {
    switch (message) {
        case WM_CLOSE:
            Hide();
            return 0;

        case WM_NCCALCSIZE:
            if (wparam == TRUE) return 0;
            break;

        case WM_NCHITTEST: {
            POINT point{GET_X_LPARAM(lparam), GET_Y_LPARAM(lparam)};
            ScreenToClient(hwnd, &point);
            RECT client{};
            GetClientRect(hwnd, &client);
            const int border = std::max(4, static_cast<int>(std::lround(6.0f * scale_)));
            const bool left = point.x < border;
            const bool right = point.x >= client.right - border;
            const bool top = point.y < border;
            const bool bottom = point.y >= client.bottom - border;

            if (top && left) return HTTOPLEFT;
            if (top && right) return HTTOPRIGHT;
            if (bottom && left) return HTBOTTOMLEFT;
            if (bottom && right) return HTBOTTOMRIGHT;
            if (left) return HTLEFT;
            if (right) return HTRIGHT;
            if (top) return HTTOP;
            if (bottom) return HTBOTTOM;
            return HTCLIENT;
        }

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
            const int workWidth = work.right - work.left;
            const int workHeight = work.bottom - work.top;
            info->ptMinTrackSize.x = std::min(static_cast<LONG>(820 * scale_), static_cast<LONG>(workWidth));
            info->ptMinTrackSize.y = std::min(static_cast<LONG>(560 * scale_), static_cast<LONG>(workHeight));
            info->ptMaxTrackSize.x = workWidth;
            info->ptMaxTrackSize.y = workHeight;
            return 0;
        }

        case WM_DPICHANGED: {
            scale_ = DpiScaleOf(hwnd);
            ApplyTheme();
            auto* suggested = reinterpret_cast<RECT*>(lparam);
            if (suggested) {
                SetWindowPos(hwnd, nullptr, suggested->left, suggested->top, suggested->right - suggested->left,
                             suggested->bottom - suggested->top, SWP_NOZORDER | SWP_NOACTIVATE);
            }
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
    const ImGuiIO& io = ImGui::GetIO();

    if (page_ != lastPage_) {
        lastPage_ = page_;
        pageFade_ = 0.0f;
        resetScroll_ = true;
    }
    pageFade_ = std::min(1.0f, pageFade_ + io.DeltaTime * 9.0f);

    if (page_ == PageProfiles && !profileNameSynced_) SyncProfileName();

    DrawBackground();

    ImGui::SetNextWindowPos(ImVec2(0.0f, 0.0f));
    ImGui::SetNextWindowSize(io.DisplaySize);
    ImGui::SetNextWindowBgAlpha(0.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.0f, 0.0f));
    ImGui::PushStyleColor(ImGuiCol_WindowBg, ImVec4(0.0f, 0.0f, 0.0f, 0.0f));
    ImGui::Begin("##root", nullptr,
                 ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoBringToFrontOnFocus |
                     ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);

    const float titleHeight = 58.0f * scale_;
    DrawTitleBar(io.DisplaySize.x, titleHeight);

    ImGui::SetCursorPos(ImVec2(0.0f, titleHeight));
    ImGui::BeginChild("##body", ImVec2(0.0f, 0.0f), false, ImGuiWindowFlags_NoScrollbar);

    const float sidebarWidth =
        std::min(std::max(io.DisplaySize.x * 0.22f, 220.0f * scale_), 272.0f * scale_);

    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(18.0f * scale_, 16.0f * scale_));
    ImGui::BeginChild("##sidebar", ImVec2(sidebarWidth, 0.0f), false);
    DrawSidebar(sidebarWidth);
    ImGui::EndChild();
    ImGui::PopStyleVar();

    ImGui::SameLine(0.0f, 0.0f);

    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(26.0f * scale_, 20.0f * scale_));
    ImGui::PushStyleVar(ImGuiStyleVar_Alpha, pageFade_);
    ImGui::BeginChild("##content", ImVec2(0.0f, 0.0f), false);
    if (resetScroll_) {
        ImGui::SetScrollY(0.0f);
        resetScroll_ = false;
    }
    const ImVec2 available = ImGui::GetContentRegionAvail();
    DrawContent(available.x, available.y);
    ImGui::EndChild();
    ImGui::PopStyleVar(2);

    ImGui::EndChild();
    ImGui::End();
    ImGui::PopStyleColor();
    ImGui::PopStyleVar();

    DrawToast();

    if (changedThisFrame_) {
        const float now = static_cast<float>(ImGui::GetTime());
        if (saveThisFrame_ || now - lastApplyTime_ >= 0.033f) {
            App::Instance().ApplyLive();
            lastApplyTime_ = now;
        }
    }
    if (saveThisFrame_ && App::Instance().S().saveOnChange) App::Instance().SaveNow();

    changedThisFrame_ = false;
    saveThisFrame_ = false;
}

void SettingsWindow::DrawTitleBar(float width, float height) {
    ImDrawList* draw = ImGui::GetWindowDrawList();
    const ImVec2 origin = ImGui::GetCursorScreenPos();
    const ImVec2 maximum(origin.x + width, origin.y + height);

    draw->AddRectFilled(origin, maximum, IM_COL32(9, 13, 18, 255));
    draw->AddLine(ImVec2(origin.x, maximum.y - 1.0f), ImVec2(maximum.x, maximum.y - 1.0f),
                  IM_COL32(255, 255, 255, 16));

    const ImVec2 logoMin(origin.x + 20.0f * scale_, origin.y + 13.0f * scale_);
    const ImVec2 logoMax(origin.x + 52.0f * scale_, origin.y + 45.0f * scale_);
    if (logoBlue_) {
        draw->AddImage((ImTextureID)logoBlue_, logoMin, logoMax);
    } else {
        draw->AddRectFilled(logoMin, logoMax, IM_COL32(47, 212, 180, 255), 9.0f * scale_);
    }

    const std::wstring application = L"CachyInterface";
    if (fontBold_) {
        draw->AddText(fontBold_, 15.0f * scale_, ImVec2(origin.x + 64.0f * scale_, origin.y + 9.0f * scale_),
                      IM_COL32(236, 241, 246, 255), application.c_str());
    }

    const char* pageName = search_[0] != '\0' ? S("Search", "Поиск") : SettingsPageName(page_);
    if (fontSmall_) {
        draw->AddText(fontSmall_, 12.0f * scale_, ImVec2(origin.x + 64.0f * scale_, origin.y + 30.0f * scale_),
                      IM_COL32(139, 152, 169, 255), ToWide(pageName).c_str());
    }

    if (fontSmall_) {
        const std::string version = std::string("v") + CACHY_VERSION;
        const std::wstring versionText = ToWide(version);
        const ImVec2 pillMin(origin.x + width - 208.0f * scale_, origin.y + 16.0f * scale_);
        const ImVec2 pillMax(origin.x + width - 108.0f * scale_, origin.y + 40.0f * scale_);
        draw->AddRectFilled(pillMin, pillMax, IM_COL32(255, 255, 255, 10), 12.0f * scale_);
        draw->AddText(fontSmall_, 11.5f * scale_, ImVec2(pillMin.x + 11.0f * scale_, pillMin.y + 5.0f * scale_),
                      IM_COL32(139, 152, 169, 255), versionText.c_str());
    }

    ImGui::PushID("title");
    ImGui::SetCursorScreenPos(origin);
    ImGui::InvisibleButton("##drag", ImVec2(std::max(10.0f, width - 104.0f * scale_), height));
    if (ImGui::IsItemActive() && ImGui::IsMouseDragging(ImGuiMouseButton_Left)) {
        POINT cursor{};
        GetCursorPos(&cursor);
        if (!dragging_) {
            dragging_ = true;
            dragCursor_ = cursor;
            GetWindowRect(hwnd_, &dragRect_);
        }
        SetWindowPos(hwnd_, nullptr, dragRect_.left + (cursor.x - dragCursor_.x),
                     dragRect_.top + (cursor.y - dragCursor_.y), 0, 0,
                     SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
    } else {
        dragging_ = false;
    }

    ImGui::SetCursorScreenPos(ImVec2(origin.x + width - 96.0f * scale_, origin.y));
    ImGui::InvisibleButton("##minimize", ImVec2(48.0f * scale_, height));
    const bool minimizeHovered = ImGui::IsItemHovered();
    if (minimizeHovered) {
        draw->AddRectFilled(ImVec2(origin.x + width - 96.0f * scale_, origin.y), maximum,
                            IM_COL32(255, 255, 255, 10));
    }
    {
        const ImVec2 center(origin.x + width - 72.0f * scale_, origin.y + height * 0.5f);
        draw->AddLine(ImVec2(center.x - 6.0f * scale_, center.y), ImVec2(center.x + 6.0f * scale_, center.y),
                      IM_COL32(205, 214, 224, 255), 1.4f * scale_);
    }
    if (ImGui::IsItemClicked()) ShowWindow(hwnd_, SW_MINIMIZE);

    ImGui::SetCursorScreenPos(ImVec2(origin.x + width - 48.0f * scale_, origin.y));
    ImGui::InvisibleButton("##close", ImVec2(48.0f * scale_, height));
    const bool closeHovered = ImGui::IsItemHovered();
    if (closeHovered) {
        draw->AddRectFilled(ImVec2(origin.x + width - 48.0f * scale_, origin.y), maximum,
                            IM_COL32(224, 72, 72, 210));
    }
    {
        const ImVec2 center(origin.x + width - 24.0f * scale_, origin.y + height * 0.5f);
        const ImU32 color = closeHovered ? IM_COL32(255, 255, 255, 255) : IM_COL32(205, 214, 224, 255);
        draw->AddLine(ImVec2(center.x - 5.0f * scale_, center.y - 5.0f * scale_),
                      ImVec2(center.x + 5.0f * scale_, center.y + 5.0f * scale_), color, 1.4f * scale_);
        draw->AddLine(ImVec2(center.x - 5.0f * scale_, center.y + 5.0f * scale_),
                      ImVec2(center.x + 5.0f * scale_, center.y - 5.0f * scale_), color, 1.4f * scale_);
    }
    if (ImGui::IsItemClicked()) Hide();

    ImGui::PopID();
}
