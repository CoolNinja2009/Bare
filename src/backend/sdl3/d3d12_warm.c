/* d3d12_warm.c: a faster start on Direct3D 12.
 *
 * Creating a D3D12 device is the bulk of Bare's startup (~150-230 ms on an NVIDIA driver), and SDL does it twice:
 * once in D3D12_PrepareDriver to check support, then again for real. But a D3D12 device is a singleton per adapter:
 * while one is alive, D3D12CreateDevice on the same adapter hands back that device at once. So a thread started
 * before SDL_Init creates the device SDL is going to ask for (the adapter that SDL picks, see bare_window_low_power) and holds
 * it until SDL has its own reference. Both of SDL's creations become instant, and the one real creation overlaps
 * SDL_Init and the window. Measured in bench/README.md. */
#include "bare/bare_backend.h"

#ifdef _WIN32
#define COBJMACROS
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <d3d12.h>
#include <dxgi1_6.h>
#include <SDL3/SDL.h>

static struct {
    HANDLE thread;
    ID3D12Device *device;   /* held only so SDL's creations find it alive */
} warm;

static DWORD WINAPI warm_thread(void *arg) {
    DXGI_GPU_PREFERENCE wanted = arg ? DXGI_GPU_PREFERENCE_MINIMUM_POWER : DXGI_GPU_PREFERENCE_HIGH_PERFORMANCE;
    HMODULE d3d12 = LoadLibraryW(L"d3d12.dll");
    PFN_D3D12_CREATE_DEVICE create = d3d12 ? (PFN_D3D12_CREATE_DEVICE)(void (*)(void))GetProcAddress(d3d12, "D3D12CreateDevice") : NULL;
    IDXGIFactory6 *factory = NULL;
    IDXGIAdapter1 *adapter = NULL;
    if (create && SUCCEEDED(CreateDXGIFactory1(&IID_IDXGIFactory6, (void **)&factory)) &&
        SUCCEEDED(IDXGIFactory6_EnumAdapterByGpuPreference(factory, 0, wanted,
                                                           &IID_IDXGIAdapter1, (void **)&adapter)))
        if (FAILED(create((IUnknown *)adapter, D3D_FEATURE_LEVEL_11_0, &IID_ID3D12Device, (void **)&warm.device)))
            warm.device = NULL;
    if (adapter) IDXGIAdapter1_Release(adapter);
    if (factory) IDXGIFactory6_Release(factory);
    /* d3d12.dll stays loaded: SDL loads it again, and the device needs it. */
    return 0;
}

void bare__d3d12_warm_start(bool low_power) {
    if (warm.thread) return;
    /* Only when SDL will pick D3D12, and not with the debug layer, which must be on before the first device. */
    const char *driver = SDL_GetHint(SDL_HINT_GPU_DRIVER);
    if ((driver && SDL_strcasecmp(driver, "direct3d12") != 0) || SDL_getenv("BARE_GPU_DEBUG")) return;
    warm.thread = CreateThread(NULL, 0, warm_thread, low_power ? &warm : NULL, 0, NULL);
}

void bare__d3d12_warm_wait(void) {
    if (!warm.thread) return;
    WaitForSingleObject(warm.thread, INFINITE);
    CloseHandle(warm.thread);
    warm.thread = NULL;
}

void bare__d3d12_warm_release(void) {
    bare__d3d12_warm_wait();
    if (warm.device) ID3D12Device_Release(warm.device);
    warm.device = NULL;
}

#else
void bare__d3d12_warm_start(bool low_power) { (void)low_power; }
void bare__d3d12_warm_wait(void) {}
void bare__d3d12_warm_release(void) {}
#endif
