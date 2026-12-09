#include "keeper.h"
#include <algorithm>
#include <dxgi1_2.h>
#include <d3d11.h>
#include <wrl/client.h>

using Microsoft::WRL::ComPtr;
using winrt::check_hresult;

namespace {
struct FrameLease {
    IDXGIOutputDuplication* duplication;
    ~FrameLease() { duplication->ReleaseFrame(); }
};

void openOutput(HMONITOR target, ComPtr<IDXGIAdapter1>& gpu, ComPtr<IDXGIOutput1>& output) {
    ComPtr<IDXGIFactory1> factory;
    check_hresult(CreateDXGIFactory1(IID_PPV_ARGS(&factory)));
    for (UINT a = 0;; ++a) {
        ComPtr<IDXGIAdapter1> adapter;
        const auto hr = factory->EnumAdapters1(a, &adapter);
        if (hr == DXGI_ERROR_NOT_FOUND) break;
        check_hresult(hr);
        for (UINT n = 0;; ++n) {
            ComPtr<IDXGIOutput> candidate;
            const auto status = adapter->EnumOutputs(n, &candidate);
            if (status == DXGI_ERROR_NOT_FOUND) break;
            check_hresult(status);
            DXGI_OUTPUT_DESC desc{};
            check_hresult(candidate->GetDesc(&desc));
            if (desc.AttachedToDesktop && desc.Monitor == target) {
                check_hresult(candidate.As(&output));
                gpu = adapter;
                return;
            }
        }
    }
    winrt::throw_hresult(DXGI_ERROR_NOT_FOUND);
}
}

// Only the selected screen's upper-left pixel is copied to CPU memory.
// This D3D device and duplication instance exist only during a requested measurement.
Measurement measurePixel(const Display& display, int seconds, HANDLE cancel,
                         const std::atomic<uint64_t>& submitted) {
    Measurement r;
    try {
        ComPtr<IDXGIAdapter1> gpu;
        ComPtr<IDXGIOutput1> output;
        openOutput(display.monitor, gpu, output);
        ComPtr<ID3D11Device> dev;
        ComPtr<ID3D11DeviceContext> ctx;
        check_hresult(D3D11CreateDevice(gpu.Get(), D3D_DRIVER_TYPE_UNKNOWN, nullptr,
            D3D11_CREATE_DEVICE_BGRA_SUPPORT, nullptr, 0, D3D11_SDK_VERSION, &dev, nullptr, &ctx));
        ComPtr<IDXGIOutputDuplication> duplication;
        check_hresult(output->DuplicateOutput(dev.Get(), &duplication));
        DXGI_OUTDUPL_DESC desc{};
        duplication->GetDesc(&desc);
        // Map displayed top-left to the unrotated duplication surface.
        const auto rot = desc.Rotation;
        const UINT x = rot == DXGI_MODE_ROTATION_ROTATE180 || rot == DXGI_MODE_ROTATION_ROTATE270
            ? desc.ModeDesc.Width - 1 : 0;
        const UINT y = rot == DXGI_MODE_ROTATION_ROTATE180 || rot == DXGI_MODE_ROTATION_ROTATE90
            ? desc.ModeDesc.Height - 1 : 0;
        const D3D11_BOX box{x, y, 0, x + 1, y + 1, 1};
        D3D11_TEXTURE2D_DESC td{};
        td.Width = td.Height = td.MipLevels = td.ArraySize = td.SampleDesc.Count = 1;
        td.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
        td.Usage = D3D11_USAGE_STAGING;
        td.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
        ComPtr<ID3D11Texture2D> readback;
        check_hresult(dev->CreateTexture2D(&td, nullptr, &readback));
        const auto hz = frequency(), start = ticks(), end = start + hz * seconds;
        const auto before = submitted.load();
        uint32_t last{};
        bool seeded = false;
        while (true) {
            if (WaitForSingleObject(cancel, 0) == WAIT_OBJECT_0)
                winrt::throw_hresult(HRESULT_FROM_WIN32(ERROR_CANCELLED));
            const auto remaining = end - ticks();
            if (remaining <= 0) break;
            const auto timeout = static_cast<UINT>((std::clamp)(remaining * 1000 / hz, 1LL, 75LL));
            DXGI_OUTDUPL_FRAME_INFO info{};
            ComPtr<IDXGIResource> frame;
            const auto hr = duplication->AcquireNextFrame(timeout, &info, &frame);
            if (hr == DXGI_ERROR_WAIT_TIMEOUT) continue;
            check_hresult(hr);
            FrameLease lease{duplication.Get()};
            if (!info.LastPresentTime.QuadPart) continue;
            ++r.frames;
            ComPtr<ID3D11Texture2D> tex;
            check_hresult(frame.As(&tex));
            ctx->CopySubresourceRegion(readback.Get(), 0, 0, 0, 0, tex.Get(), 0, &box);
            D3D11_MAPPED_SUBRESOURCE mapped{};
            check_hresult(ctx->Map(readback.Get(), 0, D3D11_MAP_READ, 0, &mapped));
            const auto pixel = *static_cast<const uint32_t*>(mapped.pData) & 0xffffff;
            ctx->Unmap(readback.Get(), 0);
            if (seeded && pixel != last) ++r.changes;
            last = pixel;
            seeded = true;
        }
        r.seconds = static_cast<double>(ticks() - start) / hz;
        r.desktopHz = r.frames / r.seconds;
        r.pixelHz = r.changes / r.seconds;
        r.submittedHz = (submitted.load() - before) / r.seconds;
        r.hr = S_OK;
    } catch (const winrt::hresult_error& e) {
        r.hr = e.code();
    }
    return r;
}
