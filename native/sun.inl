// One compute dispatch precedes the raster passes on the shared direct queue.
// Graphics checks the previous render fence before reusing the allocator
// and upload storage. No mid-frame wait or readback is needed here.
namespace {
struct DirectData {
    float groundX[4],groundZ[4],eye[4];
    float pixel[2]; UINT rays,flags;
    float step[2],footprint;UINT lights;
    float sources[8][4];
};
static_assert(sizeof(DirectData)==208);
using Address=D3D12_GPU_VIRTUAL_ADDRESS;
using Build=D3D12_BUILD_RAYTRACING_ACCELERATION_STRUCTURE_DESC;
using RayObject=D3D12_RAYTRACING_INSTANCE_DESC;
void ensureResource(ID3D12Device* d,ComPtr<ID3D12Resource>& resource,UINT64 bytes,D3D12_RESOURCE_STATES state) {
    if (resource && resource->GetDesc().Width>=bytes) return;
    auto heap=state==D3D12_RESOURCE_STATE_GENERIC_READ?D3D12_HEAP_TYPE_UPLOAD:D3D12_HEAP_TYPE_DEFAULT;
    resource=buffer(d,(bytes+4095)&~UINT64(4095),heap,state);
}
void uploadDynamic(ID3D12Device* d,ComPtr<ID3D12Resource>& resource,const void* source,size_t length) {
    ensureResource(d,resource,length,D3D12_RESOURCE_STATE_GENERIC_READ);
    void* dst=nullptr;
    D3D12_RANGE empty{0,0};
    check_hresult(resource->Map(0,&empty,&dst));
    std::memcpy(dst,source,length);
    D3D12_RANGE range{0,length};
    resource->Unmap(0,&range);
}
struct Structure {
    ComPtr<ID3D12Resource> data,tmp,storage;
    Address address() const {return storage->GetGPUVirtualAddress();}
    void build(ID3D12Device5* d,ID3D12GraphicsCommandList4* list,Build& buildDesc) {
        D3D12_RAYTRACING_ACCELERATION_STRUCTURE_PREBUILD_INFO info{};
        d->GetRaytracingAccelerationStructurePrebuildInfo(&buildDesc.Inputs,&info);
        check_hresult(info.ResultDataMaxSizeInBytes?S_OK:E_FAIL);
        ensureResource(d,storage,info.ResultDataMaxSizeInBytes,D3D12_RESOURCE_STATE_RAYTRACING_ACCELERATION_STRUCTURE);
        ensureResource(d,tmp,info.ScratchDataSizeInBytes,D3D12_RESOURCE_STATE_UNORDERED_ACCESS);
        buildDesc.DestAccelerationStructureData=address();
        buildDesc.ScratchAccelerationStructureData=tmp->GetGPUVirtualAddress();
        list->BuildRaytracingAccelerationStructure(&buildDesc,0,nullptr);
    }
    void triangles(ID3D12Device5* d,ID3D12GraphicsCommandList4* list,const std::vector<FieldUnits::V3>& points,bool fixed) {
        static_assert(sizeof(FieldUnits::V3)==12);
        uploadDynamic(d,data,points.data(),points.size()*sizeof(points[0]));
        D3D12_RAYTRACING_GEOMETRY_DESC shape{};
        shape.Type=D3D12_RAYTRACING_GEOMETRY_TYPE_TRIANGLES;
        shape.Flags=D3D12_RAYTRACING_GEOMETRY_FLAG_OPAQUE;
        shape.Triangles.VertexBuffer={data->GetGPUVirtualAddress(),sizeof(points[0])};
        shape.Triangles.VertexFormat=DXGI_FORMAT_R32G32B32_FLOAT;
        shape.Triangles.VertexCount=UINT(points.size());
        Build desc{};
        desc.Inputs.Type=D3D12_RAYTRACING_ACCELERATION_STRUCTURE_TYPE_BOTTOM_LEVEL;
        desc.Inputs.Flags=fixed?D3D12_RAYTRACING_ACCELERATION_STRUCTURE_BUILD_FLAG_PREFER_FAST_TRACE:
                                D3D12_RAYTRACING_ACCELERATION_STRUCTURE_BUILD_FLAG_PREFER_FAST_BUILD;
        desc.Inputs.pGeometryDescs=&shape;
        desc.Inputs.NumDescs=1;
        build(d,list,desc);
    }
};
RayObject objectFor(Address mesh,UINT mask) {
    RayObject object{};
    object.InstanceMask=mask;
    object.AccelerationStructure=mesh;
    object.Transform[0][0]=object.Transform[1][1]=object.Transform[2][2]=1;
    return object;
}
// Match UnitVS: joint pivot in YZ, body fall, yaw, uniform scale, translation.
RayObject poseFor(Address address,UINT joint,const FieldUnits::Instance& i) {
    RayObject desc=objectFor(address,2);
    float angle=joint==1?i.legs:joint==2?-i.legs:joint==3?i.arms:0;
    float h=joint==3?.715f:.44f;
    float c=std::cos(angle-i.fall),s=std::sin(angle-i.fall);
    float dy=h*(std::cos(i.fall)-c)+.133f*std::sin(i.fall)+.048f*std::abs(i.legs);
    float dz=h*(-std::sin(i.fall)-s);
    float k=i.scale;
    const float pose[3][4]={
        {k*i.cs,k*i.sn*s,k*i.sn*c,i.origin.x+k*i.sn*dz},
        {0,k*c,-k*s,i.origin.y+k*dy},
        {-k*i.sn,k*i.cs*s,k*i.cs*c,i.origin.z+k*i.cs*dz}
    };
    std::memcpy(desc.Transform,pose,sizeof(pose));
    return desc;
}
}
struct CityLighting::Dynamic {
    Ptr<ID3D11On12Device> bridge;
    Ptr<ID3D12RootSignature> root;
    Ptr<ID3D12PipelineState> program;
    Ptr<ID3D12DescriptorHeap> heap;
    Ptr<ID3D12CommandAllocator> allocator;
    Ptr<ID3D12GraphicsCommandList4> cmd;
    Ptr<ID3D12Resource> params,image;
    Ptr<ID3D11Texture2D> shared;
    Ptr<ID3D11ShaderResourceView> view;
    Structure actors[FieldUnits::Ground*4],extra,top;
    std::vector<RayObject> poses;
    UINT w=0,h=0,lastActors=0;
    bool acquired=false;
    void init(ID3D12Device5* d,ID3D11Device* raster) {
        check_hresult(raster->QueryInterface(IID_PPV_ARGS(&bridge)));
        D3D12_ROOT_PARAMETER args[3]{};
        args[0].ParameterType=D3D12_ROOT_PARAMETER_TYPE_SRV;
        args[1].ParameterType=D3D12_ROOT_PARAMETER_TYPE_CBV;
        args[1].Descriptor.ShaderRegister=1;
        D3D12_DESCRIPTOR_RANGE range{D3D12_DESCRIPTOR_RANGE_TYPE_UAV,1,0,0,0};
        args[2].ParameterType=D3D12_ROOT_PARAMETER_TYPE_DESCRIPTOR_TABLE;
        args[2].DescriptorTable={1,&range};
        D3D12_ROOT_SIGNATURE_DESC layout{3,args,0,nullptr,D3D12_ROOT_SIGNATURE_FLAG_NONE};
        Ptr<ID3DBlob> blob;
        check_hresult(D3D12SerializeRootSignature(&layout,D3D_ROOT_SIGNATURE_VERSION_1,&blob,nullptr));
        check_hresult(d->CreateRootSignature(0,blob->GetBufferPointer(),blob->GetBufferSize(),IID_PPV_ARGS(&root)));
        D3D12_COMPUTE_PIPELINE_STATE_DESC cs{};cs.pRootSignature=root.Get();cs.CS={sunCS,sizeof(sunCS)};
        check_hresult(d->CreateComputePipelineState(&cs,IID_PPV_ARGS(&program)));
        D3D12_DESCRIPTOR_HEAP_DESC hd{D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV,1,D3D12_DESCRIPTOR_HEAP_FLAG_SHADER_VISIBLE,0};
        check_hresult(d->CreateDescriptorHeap(&hd,IID_PPV_ARGS(&heap)));
        check_hresult(d->CreateCommandAllocator(D3D12_COMMAND_LIST_TYPE_DIRECT,IID_PPV_ARGS(&allocator)));
        check_hresult(d->CreateCommandList(0,D3D12_COMMAND_LIST_TYPE_DIRECT,allocator.Get(),nullptr,IID_PPV_ARGS(&cmd)));
        check_hresult(cmd->Close());
    }
    void resize(ID3D12Device5* d,ID3D11Device* raster,UINT width,UINT height) {
        if (width==w && height==h) return;
        view.Reset();shared.Reset();image.Reset();
        D3D12_RESOURCE_DESC desc{};
        desc.Dimension=D3D12_RESOURCE_DIMENSION_TEXTURE2D;
        desc.Width=width;desc.Height=height;
        desc.SampleDesc.Count=desc.DepthOrArraySize=desc.MipLevels=1;
        desc.Format=DXGI_FORMAT_R16G16B16A16_FLOAT;
        desc.Flags=D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS;
        D3D12_HEAP_PROPERTIES memory{D3D12_HEAP_TYPE_DEFAULT};
        memory.CreationNodeMask=memory.VisibleNodeMask=1;
        check_hresult(d->CreateCommittedResource(&memory,D3D12_HEAP_FLAG_NONE,&desc,D3D12_RESOURCE_STATE_UNORDERED_ACCESS,
                                                 nullptr,IID_PPV_ARGS(&image)));
        d->CreateUnorderedAccessView(image.Get(),nullptr,nullptr,heap->GetCPUDescriptorHandleForHeapStart());
        D3D11_RESOURCE_FLAGS resourceFlags{D3D11_BIND_SHADER_RESOURCE};
        check_hresult(bridge->CreateWrappedResource(image.Get(),&resourceFlags,D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE,
                     D3D12_RESOURCE_STATE_UNORDERED_ACCESS,IID_PPV_ARGS(&shared)));
        check_hresult(raster->CreateShaderResourceView(shared.Get(),nullptr,&view));
        w=width;h=height;
    }

    UINT traceFrame(ID3D12Device5* d,Address terrain,const FieldUnits& units,const DirectData& settings,UINT columns,UINT rows) {
        uploadDynamic(d,params,&settings,sizeof(settings));
        poses.clear();
        poses.push_back(objectFor(terrain,1));
        if (!units.animated.empty()) {
            extra.triangles(d,cmd.Get(),units.animated,false);
            poses.push_back(objectFor(extra.address(),4));
        }
        UINT actorCount=0;
        for (UINT model=0;model<FieldUnits::Ground;model++) {
            const auto& instances=units.batches[model].instances;
            if (instances.empty()) continue;
            actorCount+=UINT(instances.size());
            for (UINT joint=0;joint<4;joint++) {
                UINT index=model*4+joint;
                if (units.joints[index].empty()) continue;
                auto& shape=actors[index];
                if (!shape.storage) shape.triangles(d,cmd.Get(),units.joints[index],true);
                for (const auto& i:instances) poses.push_back(poseFor(shape.address(),joint,i));
            }
        }
        D3D12_RESOURCE_BARRIER order{};order.Type=D3D12_RESOURCE_BARRIER_TYPE_UAV;
        cmd->ResourceBarrier(1,&order);
        uploadDynamic(d,top.data,poses.data(),poses.size()*sizeof(RayObject));
        Build desc{};
        desc.Inputs.Type=D3D12_RAYTRACING_ACCELERATION_STRUCTURE_TYPE_TOP_LEVEL;
        desc.Inputs.NumDescs=UINT(poses.size());
        desc.Inputs.InstanceDescs=top.data->GetGPUVirtualAddress();
        top.build(d,cmd.Get(),desc);
        cmd->ResourceBarrier(1,&order);
        cmd->SetComputeRootSignature(root.Get());
        cmd->SetComputeRootShaderResourceView(0,top.address());
        cmd->SetComputeRootConstantBufferView(1,params->GetGPUVirtualAddress());
        cmd->SetDescriptorHeaps(1,heap.GetAddressOf());
        cmd->SetComputeRootDescriptorTable(2,heap->GetGPUDescriptorHandleForHeapStart());
        cmd->Dispatch((columns+7)/8,(rows+7)/8,1);
        return actorCount;
    }
    UINT prepareView(ID3D12Device5* d,ID3D12CommandQueue* queue,ID3D11Device* raster,Address terrain,
                     const FieldUnits& units,const DirectData& settings,UINT width,UINT height,
                     bool reuse,UINT& dispatches,UINT columns,UINT rows) {
        if (!program) init(d,raster);
        if (width!=w || height!=h) {
            resize(d,raster,width,height);
            reuse=false;
        }
        check_hresult(allocator->Reset());
        check_hresult(cmd->Reset(allocator.Get(),program.Get()));
        if (!reuse) {
            lastActors=traceFrame(d,terrain,units,settings,columns,rows);
            ++dispatches;
        }
        // The wrapper returns the image to UAV state after every frame,
        // including a frame in which the previous rays are still valid.
        D3D12_RESOURCE_BARRIER handoff{};
        handoff.Type=D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
        handoff.Transition={image.Get(),0,D3D12_RESOURCE_STATE_UNORDERED_ACCESS,D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE};
        cmd->ResourceBarrier(1,&handoff);
        check_hresult(cmd->Close());
        ID3D12CommandList* lists[]={cmd.Get()};
        queue->ExecuteCommandLists(1,lists);
        ID3D11Resource* resource=shared.Get();
        bridge->AcquireWrappedResources(&resource,1);
        acquired=true;
        return lastActors;
    }
};

void CityLighting::beginFrame(ID3D11Device* raster,ID3D11DeviceContext* ctx,const CityScene& city,const CityFrame& frame,
                               UINT& flags,UINT width,UINT height,bool weatherOnly,const D3D11_RECT& scene) {
    usingShadows=false;
    shadowActors=0;
    if (!frame.count) return;
    if (!directParams) {
        D3D11_BUFFER_DESC cb{};
        cb.ByteWidth=sizeof(DirectData);cb.BindFlags=D3D11_BIND_CONSTANT_BUFFER;
        check_hresult(raster->CreateBuffer(&cb,nullptr,&directParams));
    }
    const auto& units=city.figures();
    const auto& cam=units.view;
    DirectData light{};
    auto x=cam.x,y=cam.y;
    float det=x[0]*y[2]-x[2]*y[0];
    light.groundX[0]=2*y[2]/det;
    light.groundX[1]=2*x[2]/det;
    light.groundX[2]=((-1-x[3])*y[2]-(1-y[3])*x[2])/det;
    light.groundX[3]=frame.waterTime;
    light.groundZ[0]=-2*y[0]/det;
    light.groundZ[1]=-2*x[0]/det;
    light.groundZ[2]=((1-y[3])*x[0]+(1+x[3])*y[0])/det;
    for (int i=0;i<3;++i) light.eye[i]=-cam.z[i]*512;
    light.eye[3]=frame.rain;
    light.pixel[0]=1.f/width;light.pixel[1]=1.f/height;
    const bool high=(flags&CinematicLight)!=0;
    const float scale=std::min(high?.5f:.375f,(high?1440.f:1080.f)/std::max(width,height));
    UINT w=std::max(1u,UINT(width*scale)),h=std::max(1u,UINT(height*scale));
    light.step[0]=1.f/w;light.step[1]=1.f/h;
    light.footprint=std::hypot(light.groundX[0],light.groundZ[0])/w;
    light.flags=flags;
    if (flags&BlastLight) {
        static_assert(sizeof(units.flashes)==sizeof(light.sources));
        light.lights=units.flashCount;
        std::memcpy(light.sources,units.flashes.data(),light.lights*sizeof(light.sources[0]));
    }
    const bool traceEffects=(high && light.lights) || (flags&WetStreets) || ((flags&Reflections) && (flags&GlobalLight));
    if (((flags&SoftShadows) || traceEffects) && supported() && cityBLAS && shadowFailure.empty() && std::isfinite(light.footprint)) {
        try {
            light.rays=(flags&SoftShadows)?(high?8:4):0;
            light.flags|=512u; // valid GPU-only direct light texture
            if (!dynamic) dynamic=std::make_shared<Dynamic>();
            // Keep the same texel spacing, rays and full TLAS. Include a
            // 32-pixel guard for reflection distortion beyond the scene.
            UINT columns=std::min(w,UINT((UINT64(scene.right+32)*w+width-1)/width)+1);
            UINT first=UINT(UINT64(std::max(0L,scene.top-32))*h/height);
            UINT last=std::min(h,UINT((UINT64(scene.bottom+32)*h+height-1)/height)+1);
            light.groundZ[3]=float(first);
            shadowActors=dynamic->prepareView(rayDevice.Get(),queue.Get(),raster,cityBLAS->GetGPUVirtualAddress(),
                                              units,light,w,h,weatherOnly,rayDispatches,columns,last-first);
            ctx->PSSetShaderResources(5,1,dynamic->view.GetAddressOf());
            usingShadows=light.rays>0;
        } catch (const winrt::hresult_error& e) {
            shadowFailure="Dynamic rays: "+winrt::to_string(e.message());
        }
    }
    if (!dynamic || !dynamic->acquired) {
        flags&=~SoftShadows;
        light.flags=flags;
        light.rays=0;
    }
    ctx->UpdateSubresource(directParams.Get(),0,nullptr,&light,0,0);
    ctx->PSSetConstantBuffers(1,1,directParams.GetAddressOf());
}

void CityLighting::endFrame(ID3D11DeviceContext* ctx) {
    if (!dynamic || !dynamic->acquired) return;
    ID3D11ShaderResourceView* empty=nullptr;
    ctx->PSSetShaderResources(5,1,&empty);
    ID3D11Resource* resource=dynamic->shared.Get();
    dynamic->bridge->ReleaseWrappedResources(&resource,1);
    dynamic->acquired=false;
}
