#pragma once

#include <windows.h>

#include <d3d11.h>

#include <string>

struct ImFont;
struct ImDrawList;
struct ImVec2;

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
    void DrawBackground();
    void DrawTitleBar(float width, float height);
    void DrawSidebar(float width);
    void DrawContent(float width, float height);
    void DrawPage(int page);
    void DrawProfilesPage();
    void DrawAboutPage();
    void DrawSearchResults();
    void DrawPreview();
    void DrawToast();

    void NavItem(int page, const char* label, int icon, int count);
    void DrawNavIcon(ImDrawList* drawList, int icon, ImVec2 center, float size, unsigned int color);
    void PageHeader(int page, int count);
    void SectionTitle(const char* title);

    bool DrawBoolRow(const struct BoolSetting& setting);
    bool DrawIntRow(const struct IntSetting& setting);
    bool DrawColorRow(const struct ColorSetting& setting);
    bool DrawEnumRow(const struct EnumSetting& setting);

    bool ToggleSwitch(const char* id, bool* value);
    bool MatchesSearch(const char* en, const char* ru) const;
    void SyncProfileName();
    void CopyTextToClipboard(const std::wstring& text);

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
    ImFont* fontSmall_ = nullptr;

    bool imguiReady_ = false;
    bool visible_ = false;
    int page_ = 0;
    int lastPage_ = -1;
    bool resetScroll_ = false;
    float pageFade_ = 1.0f;
    float scale_ = 1.0f;
    float lastApplyTime_ = 0.0f;
    bool changedThisFrame_ = false;
    bool saveThisFrame_ = false;

    char search_[128] = {};
    char profileName_[65] = {};
    bool profileNameSynced_ = false;
    bool resetRequested_ = false;

    bool dragging_ = false;
    POINT dragCursor_{};
    RECT dragRect_{};
};
