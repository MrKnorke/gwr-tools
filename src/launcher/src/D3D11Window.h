#pragma once

#include <Windows.h>
#include <d3d11.h>

#include <imgui.h>

namespace gwr::launcher {

// Native window + D3D11 flip-model swap chain + Dear ImGui backends.
class D3D11Window {
public:
    // saved: last window rect in screen coordinates; ignored when it is off every monitor.
    bool Create(const wchar_t* title, int width, int height, const RECT* saved = nullptr, bool maximized = false);
    void Destroy();

    // Returns false once the window was closed.
    bool PumpMessages();
    void BeginFrame();
    void EndFrame(ImU32 clear_color);

    [[nodiscard]] HWND Handle() const { return hwnd_; }
    [[nodiscard]] float DpiScale() const { return dpi_scale_; }
    [[nodiscard]] bool Minimized() const { return minimized_; }
    bool ConsumeDpiChanged();

private:
    static LRESULT CALLBACK StaticWndProc(HWND hwnd, UINT msg, WPARAM wparam, LPARAM lparam);
    LRESULT WndProc(UINT msg, WPARAM wparam, LPARAM lparam);
    bool CreateDevice();
    void CreateRenderTarget();
    void CleanupRenderTarget();

    HWND hwnd_ = nullptr;
    WNDCLASSEXW wc_{};
    ID3D11Device* device_ = nullptr;
    ID3D11DeviceContext* context_ = nullptr;
    IDXGISwapChain* swap_chain_ = nullptr;
    ID3D11RenderTargetView* rtv_ = nullptr;
    UINT resize_w_ = 0;
    UINT resize_h_ = 0;
    float dpi_scale_ = 1.0f;
    bool dpi_changed_ = false;
    bool minimized_ = false;
    bool quit_ = false;
};

}
