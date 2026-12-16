#pragma once
#include "board_render.h"
#include <d2d1_1.h>
#include <d3d11on12.h>
#include <d3d12.h>
#include <dxgi1_4.h>
#include <wrl/client.h>
#include <wincodec.h>
#include <array>
#include <cstdint>
#include <functional>
#include <filesystem>
#include <string>
#include <vector>

using Microsoft::WRL::ComPtr;
ComPtr<IWICFormatConverter> decodeBitmap(const std::filesystem::path& path);
ComPtr<IWICFormatConverter> decodeArtwork(WORD id);
ComPtr<ID2D1Bitmap1> loadBitmap(ID2D1DeviceContext* context, const std::filesystem::path& path);

struct Capture {
    UINT width = 0, height = 0;
    std::vector<std::uint32_t> pixels;
};

class Graphics {
public:
    explicit Graphics(HWND window,bool disableDxr);
    ~Graphics();
    void resize(UINT width, UINT height);
    Capture frame(const BoardDrawing& board, const std::function<void(ID2D1DeviceContext*)>& overlay, bool readPixels);
    BoardRenderer& boardRenderer() { return renderer; }
    D2D1_SIZE_U size() const { return buffers[0].target->GetPixelSize(); }
    ID2D1Factory1* geometryFactory() const { return factory2d.Get(); }
    const std::wstring& adapter() const { return adapterName; }
    bool vsync=true,profileNoPresent=false;
    void startProfiling();
    void stopProfiling();
    void awaitRendering();
    double gpuMs=0,recordMs=0;
    // CPU wall times for the live profiler, without a blocking GPU readback.
    struct Times { double reuse=0,scene=0,overlay=0,present=0; };
    Times* timings=nullptr;
    UINT64 localUsage() const;

private:
    void beginCommands();
    void submit();
    void awaitFence(UINT64 value);
    void waitForGpu();
    void transition(ID3D12Resource* resource, D3D12_RESOURCE_STATES from, D3D12_RESOURCE_STATES to);
    Capture readBack(ID3D12Resource* resource);

    std::wstring adapterName;
    ComPtr<ID3D12Device> device;
    ComPtr<ID3D12CommandQueue> queue;
    ComPtr<ID3D12CommandAllocator> allocator;
    ComPtr<ID3D12GraphicsCommandList> commands;
    ComPtr<ID3D12Fence> fence;
    UINT64 fenceValue=0,reusable=0;
    UINT previousEffects=0;
    ComPtr<IDXGIAdapter3> memoryAdapter;
    ComPtr<ID3D12QueryHeap> timestamps;
    ComPtr<ID3D12Resource> timingData;
    UINT64 frequency=0;
    ComPtr<ID3D11DeviceContext> context11;
    ComPtr<ID3D11On12Device> bridge;
    ComPtr<ID2D1Factory1> factory2d;
    ComPtr<ID2D1DeviceContext> context2d;
    ComPtr<IDXGISwapChain3> chain;
    struct Buffer {
        ComPtr<ID3D12Resource> texture;
        ComPtr<ID3D11Resource> wrapped;
        ComPtr<ID2D1Bitmap1> target;
    };
    // Leave a presentation buffer available while the compositor owns the
    // last image. We still fence the one set of writable render resources.
    std::array<Buffer, 3> buffers;
    BoardRenderer renderer;
};
