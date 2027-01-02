// Olive's window on Windows: a Win32 window with Direct3D 11.
#include "app.h"

#include <imgui_impl_dx11.h>
#include <imgui_impl_win32.h>

#include <d3d11.h>
#include <dwmapi.h>
#include <windows.h>

#include <cstdio>
#include <string>

extern IMGUI_IMPL_API LRESULT ImGui_ImplWin32_WndProcHandler(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam);

namespace {
ID3D11Device *g_device = nullptr;
ID3D11DeviceContext *g_context = nullptr;
IDXGISwapChain *g_swapChain = nullptr;
ID3D11RenderTargetView *g_target = nullptr;
UINT g_resizeW = 0, g_resizeH = 0;

void createTarget() {
    ID3D11Texture2D *back = nullptr;
    g_swapChain->GetBuffer(0, IID_PPV_ARGS(&back));
    if (back) {
        g_device->CreateRenderTargetView(back, nullptr, &g_target);
        back->Release();
    }
}

void releaseTarget() {
    if (g_target) g_target->Release();
    g_target = nullptr;
}

bool createDevice(HWND hwnd) {
    DXGI_SWAP_CHAIN_DESC sd{};
    sd.BufferCount = 2;
    sd.BufferDesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    sd.BufferDesc.RefreshRate.Numerator = 60;
    sd.BufferDesc.RefreshRate.Denominator = 1;
    sd.Flags = DXGI_SWAP_CHAIN_FLAG_ALLOW_MODE_SWITCH;
    sd.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
    sd.OutputWindow = hwnd;
    sd.SampleDesc.Count = 1;
    sd.Windowed = TRUE;
    sd.SwapEffect = DXGI_SWAP_EFFECT_DISCARD;
    const D3D_FEATURE_LEVEL levels[] = {D3D_FEATURE_LEVEL_11_0, D3D_FEATURE_LEVEL_10_0};
    D3D_FEATURE_LEVEL got;
    HRESULT hr = D3D11CreateDeviceAndSwapChain(nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, 0, levels, 2, D3D11_SDK_VERSION,
                                               &sd, &g_swapChain, &g_device, &got, &g_context);
    if (hr == DXGI_ERROR_UNSUPPORTED)  // no usable GPU: the software renderer
        hr = D3D11CreateDeviceAndSwapChain(nullptr, D3D_DRIVER_TYPE_WARP, nullptr, 0, levels, 2, D3D11_SDK_VERSION, &sd,
                                           &g_swapChain, &g_device, &got, &g_context);
    if (FAILED(hr)) return false;
    createTarget();
    return true;
}

void releaseDevice() {
    releaseTarget();
    if (g_swapChain) g_swapChain->Release();
    if (g_context) g_context->Release();
    if (g_device) g_device->Release();
    g_swapChain = nullptr;
    g_context = nullptr;
    g_device = nullptr;
}

LRESULT WINAPI wndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    if (ImGui_ImplWin32_WndProcHandler(hwnd, msg, wParam, lParam)) return true;
    switch (msg) {
    case WM_SIZE:
        if (wParam == SIZE_MINIMIZED) return 0;
        g_resizeW = LOWORD(lParam);
        g_resizeH = HIWORD(lParam);
        return 0;
    case WM_GETMINMAXINFO: {
        auto *info = reinterpret_cast<MINMAXINFO *>(lParam);
        info->ptMinTrackSize = {640, 440};
        return 0;
    }
    case WM_SYSCOMMAND:
        if ((wParam & 0xfff0) == SC_KEYMENU) return 0;  // Alt doesn't open the window menu
        break;
    case WM_CLOSE:
        if (appMayClose()) DestroyWindow(hwnd);
        return 0;
    case WM_DESTROY:
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcW(hwnd, msg, wParam, lParam);
}
} // namespace

ImTextureID platformTexture(const unsigned char *rgba, int width, int height) {
    D3D11_TEXTURE2D_DESC desc{};
    desc.Width = UINT(width);
    desc.Height = UINT(height);
    desc.MipLevels = 1;
    desc.ArraySize = 1;
    desc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    desc.SampleDesc.Count = 1;
    desc.Usage = D3D11_USAGE_DEFAULT;
    desc.BindFlags = D3D11_BIND_SHADER_RESOURCE;
    D3D11_SUBRESOURCE_DATA data{rgba, UINT(width) * 4, 0};
    ID3D11Texture2D *tex = nullptr;
    if (FAILED(g_device->CreateTexture2D(&desc, &data, &tex))) return 0;
    D3D11_SHADER_RESOURCE_VIEW_DESC view{};
    view.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    view.ViewDimension = D3D11_SRV_DIMENSION_TEXTURE2D;
    view.Texture2D.MipLevels = 1;
    ID3D11ShaderResourceView *srv = nullptr;
    g_device->CreateShaderResourceView(tex, &view, &srv);
    tex->Release();
    return reinterpret_cast<ImTextureID>(srv);
}

void platformFreeTexture(ImTextureID id) {
    if (auto *srv = reinterpret_cast<ID3D11ShaderResourceView *>(id)) srv->Release();
}

static HWND g_hwnd = nullptr;
void platformMinimise() { ShowWindow(g_hwnd, SW_MINIMIZE); }

// For pictures of the window in the tests.
static void writeShot(const wchar_t *file) {
    ID3D11Texture2D *back = nullptr, *copy = nullptr;
    g_swapChain->GetBuffer(0, IID_PPV_ARGS(&back));
    D3D11_TEXTURE2D_DESC d{};
    back->GetDesc(&d);
    d.Usage = D3D11_USAGE_STAGING, d.BindFlags = 0, d.CPUAccessFlags = D3D11_CPU_ACCESS_READ, d.MiscFlags = 0;
    D3D11_MAPPED_SUBRESOURCE m{};
    if (SUCCEEDED(g_device->CreateTexture2D(&d, nullptr, &copy))) {
        g_context->CopyResource(copy, back);
        if (SUCCEEDED(g_context->Map(copy, 0, D3D11_MAP_READ, 0, &m))) {
            if (FILE *f = _wfopen(file, L"wb")) {
                std::fprintf(f, "P6\n%u %u\n255\n", d.Width, d.Height);
                for (UINT y = 0; y < d.Height; y++)
                    for (UINT x = 0; x < d.Width; x++) std::fwrite(static_cast<const char *>(m.pData) + y * m.RowPitch + x * 4, 1, 3, f);
                std::fclose(f);
            }
            g_context->Unmap(copy, 0);
        }
        copy->Release();
    }
    back->Release();
}

int WINAPI wWinMain(HINSTANCE instance, HINSTANCE, PWSTR, int) {
    // One window: a second start brings the first one forward.
    HANDLE single = CreateMutexW(nullptr, TRUE, L"catberry-olive-window");
    if (GetLastError() == ERROR_ALREADY_EXISTS) {
        if (HWND other = FindWindowW(L"catberry-olive", nullptr)) {
            ShowWindow(other, SW_RESTORE);
            SetForegroundWindow(other);
        }
        return 0;
    }

    ImGui_ImplWin32_EnableDpiAwareness();
    int width = 1180, height = 760;
    appWindowSize(width, height);
    WNDCLASSEXW wc{};
    wc.cbSize = sizeof wc;
    wc.style = CS_CLASSDC;
    wc.lpfnWndProc = wndProc;
    wc.hInstance = instance;
    wc.hIcon = LoadIconW(instance, L"IDI_ICON1");
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.lpszClassName = L"catberry-olive";
    RegisterClassExW(&wc);

    float scale = ImGui_ImplWin32_GetDpiScaleForMonitor(MonitorFromPoint({0, 0}, MONITOR_DEFAULTTOPRIMARY));
    // The size kept is that of the inside.
    RECT frame{0, 0, LONG(float(width) * scale), LONG(float(height) * scale)};
    AdjustWindowRectEx(&frame, WS_OVERLAPPEDWINDOW, FALSE, 0);
    HWND hwnd = CreateWindowW(wc.lpszClassName, L"Olive", WS_OVERLAPPEDWINDOW, CW_USEDEFAULT, CW_USEDEFAULT, frame.right - frame.left, frame.bottom - frame.top, nullptr, nullptr, instance, nullptr);
    g_hwnd = hwnd;
    BOOL dark = TRUE;  // dark title bar (Windows 10 20H1+ / 11)
    DwmSetWindowAttribute(hwnd, 20 /* DWMWA_USE_IMMERSIVE_DARK_MODE */, &dark, sizeof dark);

    if (!createDevice(hwnd)) {
        releaseDevice();
        MessageBoxW(nullptr, L"Couldn't start Direct3D 11.", L"Olive", MB_ICONERROR);
        return 1;
    }
    ShowWindow(hwnd, SW_SHOWDEFAULT);
    UpdateWindow(hwnd);

    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGui_ImplWin32_Init(hwnd);
    ImGui_ImplDX11_Init(g_device, g_context);
    appInit(scale);

    bool done = false;
    while (!done) {
        // Idle: wait for input (or a half-second tick). Busy: ~30 frames a second.
        MsgWaitForMultipleObjects(0, nullptr, FALSE, appBusy() ? 33 : 500, QS_ALLINPUT);
        MSG msg;
        while (PeekMessageW(&msg, nullptr, 0U, 0U, PM_REMOVE)) {
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
            if (msg.message == WM_QUIT) done = true;
        }
        if (done) break;
        if (g_resizeW && g_resizeH) {
            releaseTarget();
            g_swapChain->ResizeBuffers(0, g_resizeW, g_resizeH, DXGI_FORMAT_UNKNOWN, 0);
            g_resizeW = g_resizeH = 0;
            createTarget();
        }
        if (appWantsClose()) { DestroyWindow(hwnd); break; }
        if (const BOOL want = appIsDark(); want != dark) dark = want, DwmSetWindowAttribute(hwnd, 20, &dark, sizeof dark);
        appBeforeFrame();
        appSetMinimized(IsIconic(hwnd) != FALSE);
        ImGui_ImplDX11_NewFrame();
        ImGui_ImplWin32_NewFrame();
        ImGui::NewFrame();
        appFrame();
        ImGui::Render();
        const ImVec4 back = appBackground();
        const float clear[4] = {back.x, back.y, back.z, 1.f};
        g_context->OMSetRenderTargets(1, &g_target, nullptr);
        g_context->ClearRenderTargetView(g_target, clear);
        ImGui_ImplDX11_RenderDrawData(ImGui::GetDrawData());
        static const wchar_t *shot = _wgetenv(L"OLIVE_SHOT");
        static int frames = 0;
        if (shot && ++frames >= 60 && (!appBusy() || frames > 900)) { writeShot(shot); DestroyWindow(hwnd); break; }
        g_swapChain->Present(1, 0);
    }

    appShutdown();
    ImGui_ImplDX11_Shutdown();
    ImGui_ImplWin32_Shutdown();
    ImGui::DestroyContext();
    releaseDevice();
    DestroyWindow(hwnd);
    UnregisterClassW(wc.lpszClassName, wc.hInstance);
    if (single) CloseHandle(single);
    return 0;
}
