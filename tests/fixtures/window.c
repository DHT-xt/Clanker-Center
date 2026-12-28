/* A tiny Windows program: Direct3D 11 fills the window, a click changes the colour and a second one ends it, the title reports the sandbox.
   winegcc --target x86_64-windows -mwindows window.c -o window.exe -ld3d11 -ldxgi -lws2_32 */
#define COBJMACROS
#define INITGUID
#include <winsock2.h>
#include <windows.h>
#include <d3d11.h>
#include <stdio.h>
static int clicked;
static LRESULT CALLBACK proc(HWND w, UINT m, WPARAM a, LPARAM b) {
    if (m == WM_LBUTTONDOWN && ++clicked == 2) PostQuitMessage(0);
    if (m == WM_DESTROY) PostQuitMessage(0);
    return DefWindowProcA(w, m, a, b);
}
int WINAPI WinMain(HINSTANCE i, HINSTANCE p, LPSTR args, int show) {
    WNDCLASSA c = {0};
    c.lpfnWndProc = proc; c.hInstance = i; c.lpszClassName = "fixture"; c.hCursor = LoadCursorA(0, (LPCSTR)IDC_ARROW);
    RegisterClassA(&c);
    HWND w = CreateWindowA("fixture", "starting", WS_OVERLAPPEDWINDOW | WS_VISIBLE, 0, 0, 500, 400, 0, 0, i, 0);
    DXGI_SWAP_CHAIN_DESC d = {{0, 0, {60, 1}, DXGI_FORMAT_R8G8B8A8_UNORM}, {1, 0}, DXGI_USAGE_RENDER_TARGET_OUTPUT, 2, w, TRUE, DXGI_SWAP_EFFECT_DISCARD, 0};
    IDXGISwapChain *chain = 0; ID3D11Device *device = 0; ID3D11DeviceContext *context = 0; ID3D11RenderTargetView *view = 0; ID3D11Texture2D *back = 0;
    HRESULT ok = D3D11CreateDeviceAndSwapChain(0, D3D_DRIVER_TYPE_HARDWARE, 0, 0, 0, 0, D3D11_SDK_VERSION, &d, &chain, &device, 0, &context);
    if (SUCCEEDED(ok)) {
        IDXGISwapChain_GetBuffer(chain, 0, &IID_ID3D11Texture2D, (void **)&back);
        ID3D11Device_CreateRenderTargetView(device, (ID3D11Resource *)back, 0, &view);
    }
    char gpu[128] = "none", title[800];
    IDXGIDevice *dx = 0; IDXGIAdapter *adapter = 0; DXGI_ADAPTER_DESC about;
    if (device && SUCCEEDED(ID3D11Device_QueryInterface(device, &IID_IDXGIDevice, (void **)&dx)) && SUCCEEDED(IDXGIDevice_GetAdapter(dx, &adapter)) && SUCCEEDED(IDXGIAdapter_GetDesc(adapter, &about)))
        WideCharToMultiByte(CP_ACP, 0, about.Description, -1, gpu, sizeof gpu, 0, 0);
    FILE *f = fopen("made.txt", "w");
    if (f) fclose(f);
    char secret[64] = "", where[MAX_PATH] = "";
    int port = 0;
    FILE *outside = fopen("..\\outside.txt", "r"), *number = fopen("port.txt", "r");
    if (outside) fgets(secret, sizeof secret, outside);
    if (number) fscanf(number, "%d", &port), fclose(number);
    GetCurrentDirectoryA(sizeof where, where);
    WSADATA ws; WSAStartup(MAKEWORD(2, 2), &ws);
    SOCKET s = socket(AF_INET, SOCK_STREAM, 0);
    struct sockaddr_in to = {AF_INET, htons((u_short)port), {{{127, 0, 0, 1}}}};
    int net = !connect(s, (struct sockaddr *)&to, sizeof to);
    snprintf(title, sizeof title, "d3d=%d write=%d outside=%d port=%d net=%d gpu=%s in=%s %s", SUCCEEDED(ok), !!f, !!outside, !!port, net, gpu, where, secret);
    SetWindowTextA(w, title);
    fprintf(stderr, "REPORT %s\n", title); fflush(stderr);
    for (MSG m;;) {
        while (PeekMessageA(&m, 0, 0, 0, PM_REMOVE)) {
            if (m.message == WM_QUIT) return 0;
            TranslateMessage(&m); DispatchMessageA(&m);
        }
        if (view) {
            FLOAT color[4] = {clicked ? 0.f : 1.f, clicked ? 1.f : 0.f, 0, 1};
            ID3D11DeviceContext_OMSetRenderTargets(context, 1, &view, 0);
            ID3D11DeviceContext_ClearRenderTargetView(context, view, color);
            IDXGISwapChain_Present(chain, 1, 0);
        }
        Sleep(8);
    }
}
