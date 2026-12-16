#include "graphics.h"
#include <chrono>
#include <winrt/base.h>
#include <cstring>
#include <wincodec.h>

using winrt::check_hresult;
static constexpr DXGI_FORMAT surfaceFormat = DXGI_FORMAT_B8G8R8A8_UNORM;

static ComPtr<IWICFormatConverter> firstFrame(IWICImagingFactory* wic,IWICBitmapDecoder* decoder) {
    ComPtr<IWICBitmapFrameDecode> frame;
    ComPtr<IWICFormatConverter> converter;
    check_hresult(decoder->GetFrame(0, &frame));
    check_hresult(wic->CreateFormatConverter(&converter));
    check_hresult(converter->Initialize(frame.Get(), GUID_WICPixelFormat32bppPBGRA, WICBitmapDitherTypeNone,
                                        nullptr, 0., WICBitmapPaletteTypeCustom));
    return converter;
}

ComPtr<IWICFormatConverter> decodeBitmap(const std::filesystem::path& path) {
    ComPtr<IWICImagingFactory> wic;
    check_hresult(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&wic)));
    ComPtr<IWICBitmapDecoder> decoder;
    check_hresult(wic->CreateDecoderFromFilename(path.c_str(), nullptr, GENERIC_READ, WICDecodeMetadataCacheOnLoad, &decoder));
    return firstFrame(wic.Get(),decoder.Get());
}

ComPtr<IWICFormatConverter> decodeArtwork(WORD id) {
    auto resource=FindResourceW(nullptr,MAKEINTRESOURCEW(id),RT_RCDATA);
    if (!resource) winrt::throw_last_error();
    auto data=static_cast<BYTE*>(LockResource(LoadResource(nullptr,resource)));
    if (!data) throw std::runtime_error("Missing embedded artwork");
    ComPtr<IWICImagingFactory> wic;
    check_hresult(CoCreateInstance(CLSID_WICImagingFactory,nullptr,CLSCTX_INPROC_SERVER,IID_PPV_ARGS(&wic)));
    ComPtr<IWICStream> stream;
    ComPtr<IWICBitmapDecoder> decoder;
    check_hresult(wic->CreateStream(&stream));
    check_hresult(stream->InitializeFromMemory(data,SizeofResource(nullptr,resource)));
    check_hresult(wic->CreateDecoderFromStream(stream.Get(),nullptr,WICDecodeMetadataCacheOnLoad,&decoder));
    return firstFrame(wic.Get(),decoder.Get());
}

ComPtr<ID2D1Bitmap1> loadBitmap(ID2D1DeviceContext* ctx, const std::filesystem::path& path) {
    auto converter=decodeBitmap(path);
    ComPtr<ID2D1Bitmap1> result;
    check_hresult(ctx->CreateBitmapFromWicBitmap(converter.Get(), nullptr, &result));
    return result;
}

Graphics::Graphics(HWND window,bool disableDxr) {
    ComPtr<IDXGIFactory4> dxgi;
    check_hresult(CreateDXGIFactory1(IID_PPV_ARGS(&dxgi)));
    // Hybrid laptops may enumerate the integrated adapter first.
    for (UINT i=0;!disableDxr;++i) {
        ComPtr<IDXGIAdapter1> candidate;
        if (FAILED(dxgi->EnumAdapters1(i,&candidate))) break;
        DXGI_ADAPTER_DESC1 desc{};
        if (FAILED(candidate->GetDesc1(&desc)) || desc.VendorId!=0x10de || (desc.Flags&DXGI_ADAPTER_FLAG_SOFTWARE)) continue;
        ComPtr<ID3D12Device> check;
        if (FAILED(D3D12CreateDevice(candidate.Get(),D3D_FEATURE_LEVEL_11_0,IID_PPV_ARGS(&check)))) continue;
        D3D12_FEATURE_DATA_D3D12_OPTIONS5 options{};
        D3D12_FEATURE_DATA_SHADER_MODEL model{D3D_SHADER_MODEL_6_5};
        if (SUCCEEDED(check->CheckFeatureSupport(D3D12_FEATURE_D3D12_OPTIONS5,&options,sizeof(options))) &&
            options.RaytracingTier>=D3D12_RAYTRACING_TIER_1_1 &&
            SUCCEEDED(check->CheckFeatureSupport(D3D12_FEATURE_SHADER_MODEL,&model,sizeof(model))) &&
            model.HighestShaderModel>=D3D_SHADER_MODEL_6_5) {
            device=std::move(check);
            break;
        }
    }
    if (!device && FAILED(D3D12CreateDevice(nullptr, D3D_FEATURE_LEVEL_11_0, IID_PPV_ARGS(&device)))) {
        ComPtr<IDXGIAdapter> warp;
        check_hresult(dxgi->EnumWarpAdapter(IID_PPV_ARGS(&warp)));
        check_hresult(D3D12CreateDevice(warp.Get(), D3D_FEATURE_LEVEL_11_0, IID_PPV_ARGS(&device)));
    }
    ComPtr<IDXGIAdapter1> adapter;
    check_hresult(dxgi->EnumAdapterByLuid(device->GetAdapterLuid(), IID_PPV_ARGS(&adapter)));
    DXGI_ADAPTER_DESC1 details{};
    check_hresult(adapter->GetDesc1(&details));
    adapterName = details.Description;
    adapter.As(&memoryAdapter);
    D3D12_COMMAND_QUEUE_DESC queueDesc{};
    queueDesc.Type = D3D12_COMMAND_LIST_TYPE_DIRECT;
    check_hresult(device->CreateCommandQueue(&queueDesc, IID_PPV_ARGS(&queue)));
    check_hresult(device->CreateCommandAllocator(queueDesc.Type, IID_PPV_ARGS(&allocator)));
    check_hresult(device->CreateCommandList(0, queueDesc.Type, allocator.Get(), nullptr, IID_PPV_ARGS(&commands)));
    check_hresult(commands->Close());
    check_hresult(device->CreateFence(0, D3D12_FENCE_FLAG_NONE, IID_PPV_ARGS(&fence)));

    ComPtr<ID3D11Device> device11;
    IUnknown* queues[] = {queue.Get()};
    check_hresult(D3D11On12CreateDevice(device.Get(), D3D11_CREATE_DEVICE_BGRA_SUPPORT, nullptr, 0,
                                        queues, 1, 0, &device11, &context11, nullptr));
    check_hresult(device11.As(&bridge));
    renderer.initialize(device11.Get(),context11.Get(),surfaceFormat);
    if (disableDxr) renderer.lighting.disabled=true;
    else renderer.lighting.initialize(device.Get(),queue.Get(),details.VendorId==0x10de);
    check_hresult(D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED, factory2d.GetAddressOf()));
    ComPtr<IDXGIDevice> dxgiDevice;
    ComPtr<ID2D1Device> device2d;
    check_hresult(device11.As(&dxgiDevice));
    check_hresult(factory2d->CreateDevice(dxgiDevice.Get(), &device2d));
    check_hresult(device2d->CreateDeviceContext(D2D1_DEVICE_CONTEXT_OPTIONS_NONE, &context2d));
    context2d->SetUnitMode(D2D1_UNIT_MODE_DIPS);

    DXGI_SWAP_CHAIN_DESC1 desc{};
    desc.Format = surfaceFormat;
    desc.SampleDesc.Count = 1;
    desc.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
    desc.BufferCount = static_cast<UINT>(buffers.size());
    desc.SwapEffect = DXGI_SWAP_EFFECT_FLIP_DISCARD;
    ComPtr<IDXGISwapChain1> initialChain;
    check_hresult(dxgi->CreateSwapChainForHwnd(queue.Get(), window, &desc, nullptr, nullptr, &initialChain));
    check_hresult(initialChain.As(&chain));
    check_hresult(dxgi->MakeWindowAssociation(window, DXGI_MWA_NO_ALT_ENTER));
}

Graphics::~Graphics() {
    // The last submitted image may still be in flight when the window closes.
    if (SUCCEEDED(queue->Signal(fence.Get(),++fenceValue)) && fence->GetCompletedValue()<fenceValue)
        fence->SetEventOnCompletion(fenceValue,nullptr);
}

void Graphics::awaitFence(UINT64 value) {
    if (fence->GetCompletedValue()<value) check_hresult(fence->SetEventOnCompletion(value,nullptr));
    check_hresult(device->GetDeviceRemovedReason());
}

void Graphics::awaitRendering() {
    awaitFence(fenceValue);
}

void Graphics::waitForGpu() {
    check_hresult(queue->Signal(fence.Get(), ++fenceValue));
    awaitRendering();
}

void Graphics::beginCommands() {
    check_hresult(allocator->Reset());
    check_hresult(commands->Reset(allocator.Get(), nullptr));
}

void Graphics::submit() {
    check_hresult(commands->Close());
    ID3D12CommandList* lists[] = {commands.Get()};
    queue->ExecuteCommandLists(1, lists);
}

void Graphics::transition(ID3D12Resource* resource, D3D12_RESOURCE_STATES from, D3D12_RESOURCE_STATES to) {
    D3D12_RESOURCE_BARRIER barrier{};
    barrier.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
    barrier.Transition = {resource, D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES, from, to};
    commands->ResourceBarrier(1, &barrier);
}

void Graphics::resize(UINT width, UINT height) {
    if (!width || !height) return;
    awaitRendering();
    context2d->SetTarget(nullptr);
    buffers = {};
    context11->ClearState();
    context11->Flush();
    waitForGpu();
    check_hresult(chain->ResizeBuffers(static_cast<UINT>(buffers.size()), width, height, surfaceFormat, 0));
    D3D11_RESOURCE_FLAGS flags{};
    flags.BindFlags = D3D11_BIND_RENDER_TARGET;
    auto props = D2D1::BitmapProperties1(D2D1_BITMAP_OPTIONS_TARGET | D2D1_BITMAP_OPTIONS_CANNOT_DRAW,
                                         D2D1::PixelFormat(surfaceFormat, D2D1_ALPHA_MODE_IGNORE), 96, 96);
    for (UINT i = 0; i < buffers.size(); ++i) {
        auto& b = buffers[i];
        check_hresult(chain->GetBuffer(i, IID_PPV_ARGS(&b.texture)));
        check_hresult(bridge->CreateWrappedResource(b.texture.Get(), &flags, D3D12_RESOURCE_STATE_RENDER_TARGET,
                                                    D3D12_RESOURCE_STATE_PRESENT, IID_PPV_ARGS(&b.wrapped)));
        ComPtr<IDXGISurface> surface;
        check_hresult(b.wrapped.As(&surface));
        check_hresult(context2d->CreateBitmapFromDxgiSurface(surface.Get(), &props, &b.target));
    }
    renderer.resize(width,height);
}

Capture Graphics::readBack(ID3D12Resource* resource) {
    auto texture = resource->GetDesc();
    D3D12_PLACED_SUBRESOURCE_FOOTPRINT layout{};
    UINT64 bytes = 0;
    device->GetCopyableFootprints(&texture, 0, 1, 0, &layout, nullptr, nullptr, &bytes);
    D3D12_HEAP_PROPERTIES heap{};
    heap.Type = D3D12_HEAP_TYPE_READBACK;
    heap.CreationNodeMask = heap.VisibleNodeMask = 1;
    D3D12_RESOURCE_DESC desc{};
    desc.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER;
    desc.Width = bytes;
    desc.Height = 1;
    desc.DepthOrArraySize = 1;
    desc.MipLevels = 1;
    desc.SampleDesc.Count = 1;
    desc.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
    ComPtr<ID3D12Resource> buffer;
    check_hresult(device->CreateCommittedResource(&heap, D3D12_HEAP_FLAG_NONE, &desc,
                                                  D3D12_RESOURCE_STATE_COPY_DEST, nullptr, IID_PPV_ARGS(&buffer)));
    D3D12_TEXTURE_COPY_LOCATION dest{};
    dest.pResource = buffer.Get();
    dest.Type = D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT;
    dest.PlacedFootprint = layout;
    D3D12_TEXTURE_COPY_LOCATION source{};
    source.pResource = resource;
    source.Type = D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX;
    beginCommands();
    transition(resource, D3D12_RESOURCE_STATE_PRESENT, D3D12_RESOURCE_STATE_COPY_SOURCE);
    commands->CopyTextureRegion(&dest, 0, 0, 0, &source, nullptr);
    transition(resource, D3D12_RESOURCE_STATE_COPY_SOURCE, D3D12_RESOURCE_STATE_PRESENT);
    submit();
    waitForGpu();
    Capture capture{layout.Footprint.Width, layout.Footprint.Height, {}};
    capture.pixels.resize(static_cast<size_t>(capture.width) * capture.height);
    D3D12_RANGE range{0, static_cast<SIZE_T>(bytes)};
    void* mapped = nullptr;
    check_hresult(buffer->Map(0, &range, &mapped));
    for (UINT y = 0; y < capture.height; ++y) {
        auto* from = static_cast<const BYTE*>(mapped) + layout.Offset + size_t(y) * layout.Footprint.RowPitch;
        std::memcpy(capture.pixels.data() + size_t(y) * capture.width, from, size_t(capture.width) * 4);
    }
    D3D12_RANGE noWrites{0, 0};
    buffer->Unmap(0, &noWrites);
    return capture;
}

void Graphics::startProfiling() {
    check_hresult(queue->GetTimestampFrequency(&frequency));
    D3D12_QUERY_HEAP_DESC desc{D3D12_QUERY_HEAP_TYPE_TIMESTAMP,2,0};
    check_hresult(device->CreateQueryHeap(&desc,IID_PPV_ARGS(&timestamps)));
    D3D12_HEAP_PROPERTIES heap{D3D12_HEAP_TYPE_READBACK};
    D3D12_RESOURCE_DESC buf{};
    buf.Dimension=D3D12_RESOURCE_DIMENSION_BUFFER;buf.Width=16;buf.Height=1;
    buf.DepthOrArraySize=1;buf.MipLevels=1;buf.SampleDesc.Count=1;
    buf.Layout=D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
    check_hresult(device->CreateCommittedResource(&heap,D3D12_HEAP_FLAG_NONE,&buf,D3D12_RESOURCE_STATE_COPY_DEST,nullptr,IID_PPV_ARGS(&timingData)));
}
void Graphics::stopProfiling() {
    awaitRendering();
    timestamps.Reset();
    timingData.Reset();
    profileNoPresent=false;
}
UINT64 Graphics::localUsage() const {
    DXGI_QUERY_VIDEO_MEMORY_INFO info{};
    if (memoryAdapter) memoryAdapter->QueryVideoMemoryInfo(0,DXGI_MEMORY_SEGMENT_GROUP_LOCAL,&info);
    return info.CurrentUsage;
}
Capture Graphics::frame(const BoardDrawing& board, const std::function<void(ID2D1DeviceContext*)>& overlay, bool readPixels) {
    // The D3D12 allocators and upload buffers can be recycled just after
    // tracing. The raster and UI commands use the same ordered queue, so
    // frame N+1 cannot overwrite an image still being sampled by frame N.
    // Drain all work before reprovisioning targets or reading timestamps.
    const UINT effects=renderer.effects();
    const bool live=board.city.count && !timestamps && !readPixels;
    using Clock=std::chrono::steady_clock;
    auto mark=timings?Clock::now():Clock::time_point{};
    auto measure=[&] {
        auto now=Clock::now();
        auto delta=std::chrono::duration<double,std::milli>(now-mark).count();
        mark=now;
        return delta;
    };
    awaitFence(live && effects==previousEffects?reusable:fenceValue);
    if (timings) timings->reuse=measure();
    previousEffects=effects;
    auto start=std::chrono::steady_clock::now();
    auto& b = buffers[chain->GetCurrentBackBufferIndex()];
    beginCommands();
    if (timestamps) commands->EndQuery(timestamps.Get(),D3D12_QUERY_TYPE_TIMESTAMP,0);
    transition(b.texture.Get(), D3D12_RESOURCE_STATE_PRESENT, D3D12_RESOURCE_STATE_RENDER_TARGET);
    submit();
    ID3D11Resource* resource = b.wrapped.Get();
    bridge->AcquireWrappedResources(&resource, 1);
    bool gpuBoard=renderer.samples()>1 || board.city.count!=0;
    if (gpuBoard) renderer.drawGpu(board,resource);
    if (live) {
        check_hresult(queue->Signal(fence.Get(),++fenceValue));
        reusable=fenceValue;
    }
    if (timings) timings->scene=measure();
    context2d->SetTarget(b.target.Get());
    context2d->SetDpi(board.dpi,board.dpi);
    context2d->BeginDraw();
    if (!gpuBoard) renderer.drawStandard(board,context2d.Get());
    context2d->SetTransform(D2D1::Matrix3x2F::Identity());
    overlay(context2d.Get());
    auto hr = context2d->EndDraw();
    context2d->SetTarget(nullptr);
    bridge->ReleaseWrappedResources(&resource, 1);
    context11->Flush();
    check_hresult(hr);
    Capture capture;
    if (readPixels) {
        waitForGpu();
        capture = readBack(b.texture.Get());
    }
    if (timestamps) {
        check_hresult(commands->Reset(allocator.Get(),nullptr));
        commands->EndQuery(timestamps.Get(),D3D12_QUERY_TYPE_TIMESTAMP,1);
        commands->ResolveQueryData(timestamps.Get(),D3D12_QUERY_TYPE_TIMESTAMP,0,2,timingData.Get(),0);
        submit();
        recordMs=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-start).count();
    }
    // DXGI controls the lifetime of the presented image independently.
    check_hresult(queue->Signal(fence.Get(),++fenceValue));
    if (!live) reusable=fenceValue;
    if (timings) timings->overlay=measure();
    if (!timestamps || !profileNoPresent) check_hresult(chain->Present(vsync?1:0, 0));
    if (timings) timings->present=measure();
    if (timestamps) {
        awaitRendering();
        void* data=nullptr;
        D3D12_RANGE range{0,16},none{};
        check_hresult(timingData->Map(0,&range,&data));
        auto ticks=static_cast<const UINT64*>(data);
        gpuMs=1000.*double(ticks[1]-ticks[0])/double(frequency);
        timingData->Unmap(0,&none);
    }
    return capture;
}
