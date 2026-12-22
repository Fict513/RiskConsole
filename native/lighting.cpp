#include "lighting.h"
#include "indirect_cs.h"
#include "sun_cs.h"
#include <d3d11on12.h>
#include <winrt/base.h>
#include <algorithm>
#include <cmath>
#include <cstring>
#include <stdexcept>

using winrt::check_hresult;
using Microsoft::WRL::ComPtr;
namespace {
constexpr UINT side=1024, groundCount=side*side;
static_assert(sizeof(LightPoint)==28);
ComPtr<ID3D12Resource> buffer(ID3D12Device* device,UINT64 bytes,D3D12_HEAP_TYPE kind,
                              D3D12_RESOURCE_STATES state,const void* data=nullptr) {
    D3D12_HEAP_PROPERTIES heap{};
    heap.Type=kind;
    heap.CreationNodeMask=heap.VisibleNodeMask=1;
    D3D12_RESOURCE_DESC desc{};
    desc.Dimension=D3D12_RESOURCE_DIMENSION_BUFFER;
    desc.Width=bytes;desc.Height=1;desc.DepthOrArraySize=desc.MipLevels=1;
    desc.SampleDesc.Count=1;
    desc.Layout=D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
    if (kind==D3D12_HEAP_TYPE_DEFAULT) desc.Flags=D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS;
    ComPtr<ID3D12Resource> result;
    check_hresult(device->CreateCommittedResource(&heap,D3D12_HEAP_FLAG_NONE,&desc,state,nullptr,IID_PPV_ARGS(&result)));
    if (data) {
        D3D12_RANGE empty{0,0};
        void* address=nullptr;
        check_hresult(result->Map(0,&empty,&address));
        std::memcpy(address,data,size_t(bytes));
        result->Unmap(0,nullptr);
    }
    return result;
}
}

void CityLighting::initialize(ID3D12Device* device,ID3D12CommandQueue* graphicsQueue,bool nvidia) {
    geforce=nvidia;
    D3D12_FEATURE_DATA_D3D12_OPTIONS5 feature{};
    D3D12_FEATURE_DATA_SHADER_MODEL shader{D3D_SHADER_MODEL_6_5};
    if (SUCCEEDED(device->CheckFeatureSupport(D3D12_FEATURE_D3D12_OPTIONS5,&feature,sizeof(feature))))
        tier=UINT(feature.RaytracingTier);
    if (tier<UINT(D3D12_RAYTRACING_TIER_1_1) ||
        FAILED(device->CheckFeatureSupport(D3D12_FEATURE_SHADER_MODEL,&shader,sizeof(shader))) ||
        shader.HighestShaderModel<D3D_SHADER_MODEL_6_5 ||
        FAILED(device->QueryInterface(IID_PPV_ARGS(rayDevice.ReleaseAndGetAddressOf())))) return;
    queue=graphicsQueue;
    try {setup();}
    catch (const winrt::hresult_error& e) {failure="DXR pipeline: "+winrt::to_string(e.message());}
}

void CityLighting::setup() {
    D3D12_ROOT_PARAMETER params[5]{};
    for (UINT i=0;i<3;++i) {
        params[i].ParameterType=D3D12_ROOT_PARAMETER_TYPE_SRV;
        params[i].Descriptor.ShaderRegister=i;
    }
    params[3].ParameterType=D3D12_ROOT_PARAMETER_TYPE_UAV;
    params[4].ParameterType=D3D12_ROOT_PARAMETER_TYPE_32BIT_CONSTANTS;
    params[4].Constants.Num32BitValues=2;
    D3D12_ROOT_SIGNATURE_DESC desc{5,params,0,nullptr,D3D12_ROOT_SIGNATURE_FLAG_NONE};
    ComPtr<ID3DBlob> blob;
    check_hresult(D3D12SerializeRootSignature(&desc,D3D_ROOT_SIGNATURE_VERSION_1,&blob,nullptr));
    check_hresult(rayDevice->CreateRootSignature(0,blob->GetBufferPointer(),blob->GetBufferSize(),IID_PPV_ARGS(&signature)));
    D3D12_COMPUTE_PIPELINE_STATE_DESC cs{};
    cs.pRootSignature=signature.Get();
    cs.CS={lightingCS,sizeof(lightingCS)};
    check_hresult(rayDevice->CreateComputePipelineState(&cs,IID_PPV_ARGS(&pipeline)));
}

void CityLighting::trace(const LightMesh& mesh,std::vector<UINT>& pixels,bool dusk) {
    auto d=rayDevice.Get();
    auto upload=[&](const void* data,size_t bytes) {
        return buffer(d,bytes,D3D12_HEAP_TYPE_UPLOAD,D3D12_RESOURCE_STATE_GENERIC_READ,data);
    };
    auto deviceBuffer=[&](UINT64 bytes,bool acceleration=false) {
        return buffer(d,bytes,D3D12_HEAP_TYPE_DEFAULT,acceleration?
            D3D12_RESOURCE_STATE_RAYTRACING_ACCELERATION_STRUCTURE:D3D12_RESOURCE_STATE_UNORDERED_ACCESS);
    };
    auto verts=upload(mesh.points.data(),mesh.points.size()*sizeof(LightPoint));
    auto indices=upload(mesh.indices.data(),mesh.indices.size()*sizeof(UINT));
    D3D12_RAYTRACING_GEOMETRY_DESC geometry{};
    geometry.Type=D3D12_RAYTRACING_GEOMETRY_TYPE_TRIANGLES;
    geometry.Flags=D3D12_RAYTRACING_GEOMETRY_FLAG_OPAQUE;
    auto& tri=geometry.Triangles;
    tri.VertexBuffer={verts->GetGPUVirtualAddress(),sizeof(LightPoint)};
    tri.VertexCount=UINT(mesh.points.size());
    tri.VertexFormat=DXGI_FORMAT_R32G32B32_FLOAT;
    tri.IndexBuffer=indices->GetGPUVirtualAddress();
    tri.IndexCount=UINT(mesh.indices.size());
    tri.IndexFormat=DXGI_FORMAT_R32_UINT;
    D3D12_BUILD_RAYTRACING_ACCELERATION_STRUCTURE_DESC bottom{},top{};
    bottom.Inputs.Type=D3D12_RAYTRACING_ACCELERATION_STRUCTURE_TYPE_BOTTOM_LEVEL;
    bottom.Inputs.Flags=D3D12_RAYTRACING_ACCELERATION_STRUCTURE_BUILD_FLAG_PREFER_FAST_TRACE;
    bottom.Inputs.NumDescs=1;
    bottom.Inputs.pGeometryDescs=&geometry;
    D3D12_RAYTRACING_ACCELERATION_STRUCTURE_PREBUILD_INFO lower{},upper{};
    d->GetRaytracingAccelerationStructurePrebuildInfo(&bottom.Inputs,&lower);
    check_hresult(lower.ResultDataMaxSizeInBytes?S_OK:E_FAIL);
    auto blas=deviceBuffer(lower.ResultDataMaxSizeInBytes,true);
    bottom.DestAccelerationStructureData=blas->GetGPUVirtualAddress();
    D3D12_RAYTRACING_INSTANCE_DESC object{};
    object.InstanceMask=255;
    object.Transform[0][0]=object.Transform[1][1]=object.Transform[2][2]=1;
    object.AccelerationStructure=bottom.DestAccelerationStructureData;
    auto instance=upload(&object,sizeof(object));
    top.Inputs.Type=D3D12_RAYTRACING_ACCELERATION_STRUCTURE_TYPE_TOP_LEVEL;
    top.Inputs.NumDescs=1;
    top.Inputs.InstanceDescs=instance->GetGPUVirtualAddress();
    d->GetRaytracingAccelerationStructurePrebuildInfo(&top.Inputs,&upper);
    check_hresult(upper.ResultDataMaxSizeInBytes?S_OK:E_FAIL);
    auto tlas=deviceBuffer(upper.ResultDataMaxSizeInBytes,true);
    auto scratch=deviceBuffer(std::max(lower.ScratchDataSizeInBytes,upper.ScratchDataSizeInBytes));
    top.DestAccelerationStructureData=tlas->GetGPUVirtualAddress();
    bottom.ScratchAccelerationStructureData=top.ScratchAccelerationStructureData=scratch->GetGPUVirtualAddress();
    // With GI disabled the same city geometry still casts shadows. In that
    // case only the bottom-level structure is needed for the dynamic pass.
    const size_t bytes=std::max<size_t>(4,pixels.size()*sizeof(UINT));
    auto light=deviceBuffer(bytes);
    auto readback=buffer(d,bytes,D3D12_HEAP_TYPE_READBACK,D3D12_RESOURCE_STATE_COPY_DEST);
    ComPtr<ID3D12CommandAllocator> allocator;
    ComPtr<ID3D12GraphicsCommandList4> cmd;
    ComPtr<ID3D12Fence> complete;
    check_hresult(d->CreateFence(0,D3D12_FENCE_FLAG_NONE,IID_PPV_ARGS(&complete)));
    check_hresult(d->CreateCommandAllocator(D3D12_COMMAND_LIST_TYPE_DIRECT,IID_PPV_ARGS(&allocator)));
    check_hresult(d->CreateCommandList(0,D3D12_COMMAND_LIST_TYPE_DIRECT,allocator.Get(),pipeline.Get(),IID_PPV_ARGS(&cmd)));
    D3D12_RESOURCE_BARRIER order{};
    order.Type=D3D12_RESOURCE_BARRIER_TYPE_UAV;
    cmd->BuildRaytracingAccelerationStructure(&bottom,0,nullptr);
    cmd->ResourceBarrier(1,&order);
    if (!pixels.empty()) {
        cmd->BuildRaytracingAccelerationStructure(&top,0,nullptr);
        cmd->ResourceBarrier(1,&order);
        cmd->SetComputeRootSignature(signature.Get());
        cmd->SetComputeRootShaderResourceView(0,tlas->GetGPUVirtualAddress());
        cmd->SetComputeRootShaderResourceView(1,verts->GetGPUVirtualAddress());
        cmd->SetComputeRootShaderResourceView(2,indices->GetGPUVirtualAddress());
        cmd->SetComputeRootUnorderedAccessView(3,light->GetGPUVirtualAddress());
        cmd->SetComputeRoot32BitConstant(4,tri.VertexCount,0);
        cmd->SetComputeRoot32BitConstant(4,UINT(dusk),1);
        cmd->Dispatch(side/8,UINT(pixels.size()/side+7)/8,1);
        D3D12_RESOURCE_BARRIER transition{};
        transition.Type=D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
        transition.Transition={light.Get(),0,D3D12_RESOURCE_STATE_UNORDERED_ACCESS,D3D12_RESOURCE_STATE_COPY_SOURCE};
        cmd->ResourceBarrier(1,&transition);
        cmd->CopyBufferRegion(readback.Get(),0,light.Get(),0,bytes);
    }
    check_hresult(cmd->Close());
    ID3D12CommandList* lists[]={cmd.Get()};
    queue->ExecuteCommandLists(1,lists);
    check_hresult(queue->Signal(complete.Get(),1));
    check_hresult(complete->SetEventOnCompletion(1,nullptr));
    check_hresult(d->GetDeviceRemovedReason());
    cityBLAS=blas;
    if (pixels.empty()) return;
    // Transfer once per layout change. Lighting then lives in the rasterizer's
    // immutable SRV without any per-frame queue hand-offs or staging copies.
    void* data=nullptr;
    D3D12_RANGE range{0,bytes},none{0,0};
    check_hresult(readback->Map(0,&range,&data));
    std::memcpy(pixels.data(),data,(groundCount+mesh.points.size())*sizeof(UINT));
    readback->Unmap(0,&none);
}

void CityLighting::contact(const LightMesh& mesh,std::vector<UINT>& pixels) {
    // Fallback AO: project the actual footprints, then measure nearby coverage
    // at two radii with a summed-area table. This path never needs DXR.
    constexpr int width=int(side);
    struct XY {float x,y;};
    auto project=[](const LightPoint& p) {return XY{(p.x+120)*side/240.f,(p.z+120)*side/240.f};};
    auto edge=[](XY a,XY b,XY c) {return (b.x-a.x)*(c.y-a.y)-(b.y-a.y)*(c.x-a.x);};
    std::vector<int> sum((width+1)*(width+1));
    for (size_t i=0;i<mesh.indices.size();i+=3) {
        XY a=project(mesh.points[mesh.indices[i]]),b=project(mesh.points[mesh.indices[i+1]]),
           c=project(mesh.points[mesh.indices[i+2]]);
        float area=edge(a,b,c);
        if (std::abs(area)<.00001f) continue;
        int x0=std::max(0,int(std::min({a.x,b.x,c.x}))),x1=std::min(width-1,int(std::max({a.x,b.x,c.x})));
        int y0=std::max(0,int(std::min({a.y,b.y,c.y}))),y1=std::min(width-1,int(std::max({a.y,b.y,c.y})));
        for (int y=y0;y<=y1;++y) for (int x=x0;x<=x1;++x) {
            XY p{x+.5f,y+.5f};
            if (edge(a,b,p)*area>=0 && edge(b,c,p)*area>=0 && edge(c,a,p)*area>=0)
                sum[(y+1)*(width+1)+x+1]=1;
        }
    }
    for (int y=1;y<=width;++y) {
        int row=0;
        for (int x=1;x<=width;++x) {
            int i=y*(width+1)+x;
            row+=sum[i];sum[i]=row+sum[i-width-1];
        }
    }
    auto density=[&](int x,int y,int r) {
        int x0=std::max(0,x-r),x1=std::min(width,x+r+1);
        int top=std::max(0,y-r)*(width+1),bottom=std::min(width,y+r+1)*(width+1);
        return float(sum[bottom+x1]-sum[top+x1]-sum[bottom+x0]+sum[top+x0])/float((2*r+1)*(2*r+1));
    };
    for (int y=0;y<width;++y) for (int x=0;x<width;++x)
        pixels[y*width+x]=UINT(160*density(x,y,3)+95*density(x,y,9))<<24;
    for (size_t i=0;i<mesh.points.size();++i) {
        auto& v=mesh.points[i];
        auto p=project(v);
        float coverage=density(std::clamp(int(p.x),0,width-1),std::clamp(int(p.y),0,width-1),6);
        pixels[groundCount+i]=UINT(255*coverage*std::clamp(1-v.y*.48f,0.f,1.f))<<24;
    }
}

void CityLighting::prepare(ID3D11Device* raster,const CityScene& city,const CityFrame& frame,UINT options) {
    bool useDxr=(options&GlobalLight) && supported();
    bool geometryNeeded=supported() && (options&(SoftShadows|CinematicLight|WetStreets)) && shadowFailure.empty();
    if (!frame.count || (!useDxr && !geometryNeeded && !(options&Occlusion))) return;
    CityFrame geometry=frame;
    geometry.key=0;geometry.heading=geometry.tilt=0;
    // Moving casters and active lights have their own per-frame structure.
    geometry.landingSite=-1;geometry.landingKey=0;geometry.actor=CityFrame::Dropship;
    geometry.nuclearPreview=0;
    geometry.field={};
    geometry.waterTime=0;geometry.rain=0;geometry.climate=geometry.dayCycle=0;
    for (auto& site:geometry.sites) site.tint={};
    bool dusk=useDxr && (options&Dusk);
    if (map && traced==useDxr && dusk==evening && (!geometryNeeded || cityBLAS) &&
        !std::memcmp(&cached,&geometry,sizeof(geometry))) return;
    cityBLAS.Reset();
    auto mesh=city.lightMesh(geometry);
    triangleCount=UINT(mesh.indices.size()/3);
    if (mesh.indices.empty() || mesh.points.size()>4000000) throw std::runtime_error("Invalid lighting geometry");
    UINT height=side+UINT((mesh.points.size()+side-1)/side);
    std::vector<UINT> pixels(side*height);
    if (useDxr || geometryNeeded) {
        std::vector<UINT> empty;
        try {trace(mesh,useDxr?pixels:empty,dusk);}
        catch (const winrt::hresult_error& e) {
            failure="DXR lighting: "+winrt::to_string(e.message());
            useDxr=false;
        }
    }
    if (!useDxr) contact(mesh,pixels);
    bouncePixels=occludedPixels=0;
    for (UINT p:pixels) {
        bouncePixels+=(p&0xffffff)!=0;
        occludedPixels+=(p>>24)!=0;
    }
    D3D11_TEXTURE2D_DESC image{};
    image.Width=side;image.Height=height;
    image.MipLevels=image.ArraySize=image.SampleDesc.Count=1;
    image.Format=DXGI_FORMAT_R8G8B8A8_UNORM;
    image.Usage=D3D11_USAGE_IMMUTABLE;image.BindFlags=D3D11_BIND_SHADER_RESOURCE;
    D3D11_SUBRESOURCE_DATA init{pixels.data(),side*sizeof(UINT),0};
    ComPtr<ID3D11Texture2D> texture;
    check_hresult(raster->CreateTexture2D(&image,&init,&texture));
    check_hresult(raster->CreateShaderResourceView(texture.Get(),nullptr,map.ReleaseAndGetAddressOf()));
    cached=geometry;
    rows=height;
    traced=useDxr;
    evening=dusk && traced;
    ++generation;
}

#include "sun.inl"
