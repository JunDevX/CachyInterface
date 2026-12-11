#pragma once

#include <windows.h>

#include <d3d11.h>

struct ImFont;
struct ImDrawList;

class SettingsWindow {
public:
    bool Create(HINSTANCE instance);
    void Destroy();

    void Show();
    void Hide();
    bool Visible() const { return visible_; }
    HWND Hwnd() const { return hwnd_; }

    bool Render();

private:
    static LRESULT CALLBACK WndProc(HWND hwnd, UINT message, WPARAM wparam, LPARAM lparam);
    LRESULT HandleMessage(HWND hwnd, UINT message, WPARAM wparam, LPARAM lparam);

    bool CreateDevice();
    void DestroyDevice();
    void CreateRenderTarget();
    void DestroyRenderTarget();

    void InitImGui();
    void LoadFonts();
    void ApplyTheme();
    void CenterOnScreen();

    void BuildUi();
    void DrawSidebar();
    void DrawPage();
    void DrawToast();

    void DrawAbout();
    void DrawCustomization();
    void DrawSystem();
    void DrawCloud();

    void NavItem(const char* label, int index);
    void PageHeader(const char* title, const char* subtitle);
    void InfoRow(const char* label, const char* value);
    bool ToggleRow(const char* label, bool* value, float column);
    void LinkText(const char* label, const char* url);
    void DrawWarningIcon(ImDrawList* drawList, float x, float y);

    HWND hwnd_ = nullptr;
    HINSTANCE instance_ = nullptr;

    ID3D11Device* device_ = nullptr;
    ID3D11DeviceContext* context_ = nullptr;
    IDXGISwapChain* swapChain_ = nullptr;
    ID3D11RenderTargetView* renderTarget_ = nullptr;

    ID3D11ShaderResourceView* logoBlue_ = nullptr;
    ID3D11ShaderResourceView* logoWhite_ = nullptr;

    ImFont* fontRegular_ = nullptr;
    ImFont* fontBold_ = nullptr;
    ImFont* fontTitle_ = nullptr;

    bool imguiReady_ = false;
    bool visible_ = false;
    int section_ = 0;
    int lastSection_ = 0;
    float pageFade_ = 1.0f;
    float scale_ = 1.0f;
};
