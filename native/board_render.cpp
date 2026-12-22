#include "graphics.h"
#include "board_vs.h"
#include "board_ps.h"
#include "ground_ps.h"
#include <winrt/base.h>
#include <wrl/implements.h>
#include <algorithm>
#include <cmath>
#include <cstring>
#include <limits>
#include <stdexcept>

using winrt::check_hresult;

namespace {
struct Vertex {
    D2D1_POINT_2F point;
    UINT layer;
    MapImage image;
    D2D1_POINT_2F normal{};
};

class Triangles final : public Microsoft::WRL::RuntimeClass<
    Microsoft::WRL::RuntimeClassFlags<Microsoft::WRL::ClassicCom>, ID2D1TessellationSink> {
public:
    std::vector<Vertex> vertices;
    UINT layer = 0;
    void STDMETHODCALLTYPE AddTriangles(const D2D1_TRIANGLE* triangles, UINT32 count) noexcept override {
        try {
            for (UINT i=0; i<count; ++i) {
                const auto& t=triangles[i];
                for (auto point : {t.point1,t.point2,t.point3})
                    vertices.push_back({point,layer,MapImage::None});
            }
        } catch (...) { status=E_OUTOFMEMORY; }
    }
    HRESULT STDMETHODCALLTYPE Close() noexcept override { return status; }

    // Keep district boundaries at a constant apparent width while zooming.
    // Store the unscaled edges once. The vertex shader widens them each frame.
    void outline(const std::vector<D2D1_POINT_2F>& ring) {
        using P=D2D1_POINT_2F;
        if (ring.size()<3) return;
        auto offset=[&](P p,P n,float side) {
            return Vertex{p,layer,MapImage::None,{side*n.x,side*n.y}};
        };
        P previous{},first{};
        bool started=false;
        auto join=[&](P p,P a,P b) {
            float cross=a.x*b.y-a.y*b.x;
            if (std::abs(cross)<1e-6f) return;
            float outside=cross>0?-1.f:1.f;
            vertices.push_back(offset(p,a,outside));
            vertices.push_back(offset(p,b,outside));
            vertices.push_back({p,layer,MapImage::None});
        };
        for (size_t i=0;i<ring.size();++i) {
            auto a=ring[i],b=ring[(i+1)%ring.size()];
            float x=b.x-a.x,y=b.y-a.y,length=std::sqrt(x*x+y*y);
            if (length<1e-6f) continue;
            P n{-y/length,x/length};
            if (started) join(a,previous,n);
            else {first=n;started=true;}
            auto u=offset(a,n,1),v=offset(a,n,-1),w=offset(b,n,1),z=offset(b,n,-1);
            vertices.insert(vertices.end(),{u,v,w,w,v,z});
            previous=n;
        }
        if (started) join(ring.front(),previous,first);
    }
    void add(const MapLayer& entry, D2D1_RECT_F area) {
        if (entry.image!=MapImage::None) {
            D2D1_POINT_2F a{area.left,area.top}, b{area.right,area.top};
            D2D1_POINT_2F c{area.left,area.bottom}, d{area.right,area.bottom};
            for (auto point : {a,b,c,c,b,d}) vertices.push_back({point,layer,entry.image});
        } else if (entry.outlines) {
            for (const auto& ring:*entry.outlines) outline(ring);
        } else {
            // Turn strokes into filled paths so joins and holes match the original board paths.
            auto* geometry=entry.shape;
            ComPtr<ID2D1PathGeometry> stroke;
            if (entry.stroke>0) {
                ComPtr<ID2D1Factory> factory;
                geometry->GetFactory(&factory);
                check_hresult(factory->CreatePathGeometry(&stroke));
                ComPtr<ID2D1GeometrySink> sink;
                check_hresult(stroke->Open(&sink));
                check_hresult(geometry->Widen(entry.stroke,nullptr,nullptr,.005f,sink.Get()));
                check_hresult(sink->Close());
                geometry=stroke.Get();
            }
            check_hresult(geometry->Tessellate(nullptr,.005f,this));
            check_hresult(Close());
        }
        ++layer;
    }
private:
    HRESULT status=S_OK;
};
}

void BoardRenderer::initialize(ID3D11Device* d, ID3D11DeviceContext* c, DXGI_FORMAT f) {
    device=d;
    context=c;
    format=f;
    D3D11_FEATURE_DATA_D3D11_OPTIONS capabilities{};
    if (SUCCEEDED(d->CheckFeatureSupport(D3D11_FEATURE_D3D11_OPTIONS,&capabilities,sizeof(capabilities))) && capabilities.ClearView)
        c->QueryInterface(IID_PPV_ARGS(regionalContext.ReleaseAndGetAddressOf()));
}

void BoardRenderer::setMap(const std::filesystem::path& artStem, D2D1_RECT_F area) {
    paths={};
    if (!artStem.empty()) {
        paths[0]=artStem.wstring()+L"-background.dds";
        paths[1]=artStem.wstring()+L"-streets.dds";
    }
    textureArea=area;
    resolvedValid=false;
    cachedLayers.clear();
    mesh.Reset();
    textures={};
    standardImages={};
}
void BoardRenderer::loadCity(const std::filesystem::path& folder,const Board& board) {
    if (!cityArtwork) loadCityArtwork();
    buildings.setCity(device,context,folder,board);
    lighting.invalidate();
    resolvedValid=false;
}

void BoardRenderer::loadCityArtwork() {
    // Independent mip chains for the three frontages, two roof finishes and
    // paving. A single atlas would bleed across materials at overview scale.
    auto source=decodeArtwork(102);
    UINT w,h;
    check_hresult(source->GetSize(&w,&h));
    if (w%3 || h%2 || w/3!=h/2 || w/3<128 || w/3>2048)
        throw std::runtime_error("Invalid city artwork dimensions");
    std::vector<BYTE> pixels(size_t(w)*h*4);
    check_hresult(source->CopyPixels(nullptr,w*4,UINT(pixels.size()),pixels.data()));
    D3D11_TEXTURE2D_DESC desc{};
    desc.Width=desc.Height=w/3;
    desc.ArraySize=6;desc.SampleDesc.Count=1;
    desc.Format=DXGI_FORMAT_B8G8R8A8_UNORM;
    desc.BindFlags=D3D11_BIND_RENDER_TARGET|D3D11_BIND_SHADER_RESOURCE;
    desc.MiscFlags=D3D11_RESOURCE_MISC_GENERATE_MIPS;
    ComPtr<ID3D11Texture2D> image;
    check_hresult(device->CreateTexture2D(&desc,nullptr,&image));
    image->GetDesc(&desc);
    for (UINT i=0;i<desc.ArraySize;++i) {
        size_t offset=(i/3*w+i%3)*desc.Width*4;
        context->UpdateSubresource(image.Get(),D3D11CalcSubresource(0,i,desc.MipLevels),nullptr,
                                   pixels.data()+offset,w*4,0);
    }
    D3D11_SAMPLER_DESC samplerDesc{};
    samplerDesc.Filter=D3D11_FILTER_MIN_MAG_MIP_LINEAR;
    samplerDesc.AddressU=samplerDesc.AddressV=samplerDesc.AddressW=D3D11_TEXTURE_ADDRESS_MIRROR;
    samplerDesc.ComparisonFunc=D3D11_COMPARISON_NEVER;
    samplerDesc.MaxLOD=D3D11_FLOAT32_MAX;
    check_hresult(device->CreateSamplerState(&samplerDesc,&paintSampler));
    check_hresult(device->CreateShaderResourceView(image.Get(),nullptr,&cityArtwork));
    context->GenerateMips(cityArtwork.Get());
}

bool BoardRenderer::supports(UINT count) const {
    if (count==1) return true;
    if (count!=2 && count!=4 && count!=8) return false;
    UINT levels=0, flags=0;
    const UINT required=D3D11_FORMAT_SUPPORT_MULTISAMPLE_RENDERTARGET | D3D11_FORMAT_SUPPORT_MULTISAMPLE_RESOLVE |
                        D3D11_FORMAT_SUPPORT_MIP_AUTOGEN;
    return SUCCEEDED(device->CheckFormatSupport(format,&flags)) && (flags&required)==required &&
           SUCCEEDED(device->CheckMultisampleQualityLevels(format,count,&levels)) && levels>0 &&
           SUCCEEDED(device->CheckMultisampleQualityLevels(DXGI_FORMAT_D32_FLOAT,count,&levels)) && levels>0;
}

void BoardRenderer::resize(UINT w, UINT h) {
    width=w;
    height=h;
    configureTarget();
}

void BoardRenderer::setSamples(UINT requested) {
    if (requested!=1 && requested!=2 && requested!=4 && requested!=8) return;
    requestedSamples=requested;
    configureTarget();
}

void BoardRenderer::configureTarget() {
    mirror={};mirrorDepth.Reset();finalColor={};sceneSource.Reset();sceneDepth.Reset();
    target.Reset();
    depth.Reset();
    multisampleTexture.Reset();
    resolvedBoard.Reset();
    resolvedValid=false;
    activeSamples=1;
    if (!width || !height) return;
    D3D11_TEXTURE2D_DESC desc{};
    desc.Width=width; desc.Height=height;
    desc.MipLevels=desc.ArraySize=1;
    desc.Format=format;
    desc.BindFlags=D3D11_BIND_RENDER_TARGET;
    // A large window can exhaust the available render-target budget even when
    // the device supports the requested sample pattern. Retry on each resize.
    for (UINT count=requestedSamples; count>=1; count/=2) {
        if (!supports(count)) continue;
        desc.SampleDesc={count,0};
        desc.BindFlags=D3D11_BIND_RENDER_TARGET|(count==1?D3D11_BIND_SHADER_RESOURCE:0);
        ComPtr<ID3D11Texture2D> texture;
        if (FAILED(device->CreateTexture2D(&desc,nullptr,&texture))) continue;
        auto z=desc;
        z.Format=DXGI_FORMAT_R32_TYPELESS;
        z.BindFlags=D3D11_BIND_DEPTH_STENCIL|D3D11_BIND_SHADER_RESOURCE;
        ComPtr<ID3D11Texture2D> depthTexture;
        if (FAILED(device->CreateTexture2D(&z,nullptr,&depthTexture))) continue;
        D3D11_DEPTH_STENCIL_VIEW_DESC targetDepth{};
        targetDepth.Format=DXGI_FORMAT_D32_FLOAT;
        targetDepth.ViewDimension=count==1?D3D11_DSV_DIMENSION_TEXTURE2D:D3D11_DSV_DIMENSION_TEXTURE2DMS;
        ComPtr<ID3D11DepthStencilView> view;
        if (FAILED(device->CreateDepthStencilView(depthTexture.Get(),&targetDepth,&view))) continue;
        if (FAILED(device->CreateRenderTargetView(texture.Get(),nullptr,&target))) continue;
        D3D11_SHADER_RESOURCE_VIEW_DESC sampled{};
        sampled.Format=DXGI_FORMAT_R32_FLOAT;
        sampled.ViewDimension=count==1?D3D11_SRV_DIMENSION_TEXTURE2D:D3D11_SRV_DIMENSION_TEXTURE2DMS;
        if (count==1) sampled.Texture2D.MipLevels=1;
        device->CreateShaderResourceView(depthTexture.Get(),&sampled,&sceneDepth);
        depth=std::move(view);
        multisampleTexture=std::move(texture);
        activeSamples=count;
        if (!vertexShader) createPipeline();
        // Reuse the resolved city while only labels, troop counters or animations change.
        // When this optional cache cannot fit, resolve straight into the back buffer.
        desc.SampleDesc.Count=1;
        desc.BindFlags=D3D11_BIND_SHADER_RESOURCE;
        if (count>1) device->CreateTexture2D(&desc,nullptr,&resolvedBoard);
        effectTargets();
        break;
    }
}

void BoardRenderer::createPipeline() {
    effectShaders();
    check_hresult(device->CreateVertexShader(boardVS,sizeof(boardVS),nullptr,&vertexShader));
    check_hresult(device->CreatePixelShader(boardPS,sizeof(boardPS),nullptr,&pixelShader));
    check_hresult(device->CreatePixelShader(groundPS,sizeof(groundPS),nullptr,&groundShader));
    const D3D11_INPUT_ELEMENT_DESC inputs[]={
        {"POSITION",0,DXGI_FORMAT_R32G32_FLOAT,0,offsetof(Vertex,point),D3D11_INPUT_PER_VERTEX_DATA,0},
        {"LAYER",0,DXGI_FORMAT_R32_UINT,0,offsetof(Vertex,layer),D3D11_INPUT_PER_VERTEX_DATA,0},
        {"IMAGE",0,DXGI_FORMAT_R32_UINT,0,offsetof(Vertex,image),D3D11_INPUT_PER_VERTEX_DATA,0},
        {"EXTRUSION",0,DXGI_FORMAT_R32G32_FLOAT,0,offsetof(Vertex,normal),D3D11_INPUT_PER_VERTEX_DATA,0}
    };
    check_hresult(device->CreateInputLayout(inputs,UINT(std::size(inputs)),boardVS,sizeof(boardVS),&layout));
    D3D11_RASTERIZER_DESC raster{};
    raster.FillMode=D3D11_FILL_SOLID;
    raster.CullMode=D3D11_CULL_NONE;
    raster.DepthClipEnable=TRUE;
    raster.MultisampleEnable=TRUE;
    raster.ScissorEnable=TRUE;
    check_hresult(device->CreateRasterizerState(&raster,&rasterizer));
    D3D11_BLEND_DESC alpha{};
    auto& rt=alpha.RenderTarget[0];
    rt.BlendEnable=TRUE;
    rt.SrcBlend=rt.SrcBlendAlpha=D3D11_BLEND_ONE;
    rt.DestBlend=rt.DestBlendAlpha=D3D11_BLEND_INV_SRC_ALPHA;
    rt.BlendOp=rt.BlendOpAlpha=D3D11_BLEND_OP_ADD;
    rt.RenderTargetWriteMask=D3D11_COLOR_WRITE_ENABLE_ALL;
    check_hresult(device->CreateBlendState(&alpha,&blend));
    D3D11_SAMPLER_DESC sampling{};
    sampling.Filter=D3D11_FILTER_MIN_MAG_MIP_LINEAR;
    sampling.AddressU=sampling.AddressV=sampling.AddressW=D3D11_TEXTURE_ADDRESS_CLAMP;
    sampling.MaxLOD=D3D11_FLOAT32_MAX;
    sampling.ComparisonFunc=D3D11_COMPARISON_NEVER;
    check_hresult(device->CreateSamplerState(&sampling,&sampler));
    D3D11_BUFFER_DESC desc{};
    desc.ByteWidth=sizeof(ShaderData);
    desc.BindFlags=D3D11_BIND_CONSTANT_BUFFER;
    check_hresult(device->CreateBuffer(&desc,nullptr,&constants));
}

void BoardRenderer::updateMesh(const std::vector<MapLayer>& layers) {
    // Ownership, selection colors and animations can change without retessellating the board.
    if (mesh && std::equal(layers.begin(),layers.end(),cachedLayers.begin(),cachedLayers.end(),
            [](const MapLayer& a,const MapLayer& b) {
                return a.shape==b.shape && a.outlines==b.outlines && (a.outlines || a.stroke==b.stroke) && a.image==b.image;
            })) return;
    auto sink=Microsoft::WRL::Make<Triangles>();
    if (!sink) throw std::bad_alloc();
    for (const auto& entry:layers) sink->add(entry,textureArea);
    const auto& vertices=sink->vertices;
    if (vertices.empty() || vertices.size()>std::numeric_limits<UINT>::max()/sizeof(Vertex))
        throw std::runtime_error("Invalid board mesh size");
    D3D11_BUFFER_DESC desc{};
    desc.ByteWidth=UINT(vertices.size()*sizeof(Vertex));
    desc.BindFlags=D3D11_BIND_VERTEX_BUFFER;
    desc.Usage=D3D11_USAGE_IMMUTABLE;
    D3D11_SUBRESOURCE_DATA init{vertices.data(),0,0};
    check_hresult(device->CreateBuffer(&desc,&init,mesh.ReleaseAndGetAddressOf()));
    vertexCount=UINT(vertices.size());
    cachedLayers=layers;
    resolvedValid=false;
}

void BoardRenderer::loadTextures() {
    if (paths[0].empty()) return;
    for (size_t i=0;i<paths.size();++i) {
        if (textures[i]) continue;
        auto source=decodeBitmap(paths[i]);
        D3D11_TEXTURE2D_DESC desc{};
        check_hresult(source->GetSize(&desc.Width,&desc.Height));
        if (!desc.Width || desc.Width>8192 || !desc.Height || desc.Height>8192)
            throw std::runtime_error("Invalid map image dimensions");
        UINT pitch=desc.Width*4;
        std::vector<BYTE> pixels(size_t(pitch)*desc.Height);
        check_hresult(source->CopyPixels(nullptr,pitch,UINT(pixels.size()),pixels.data()));
        desc.ArraySize=desc.SampleDesc.Count=1;
        desc.Format=DXGI_FORMAT_B8G8R8A8_UNORM;
        desc.BindFlags=D3D11_BIND_RENDER_TARGET | D3D11_BIND_SHADER_RESOURCE;
        desc.MiscFlags=D3D11_RESOURCE_MISC_GENERATE_MIPS;
        ComPtr<ID3D11Texture2D> image;
        check_hresult(device->CreateTexture2D(&desc,nullptr,&image));
        context->UpdateSubresource(image.Get(),0,nullptr,pixels.data(),pitch,0);
        check_hresult(device->CreateShaderResourceView(image.Get(),nullptr,&textures[i]));
        context->GenerateMips(textures[i].Get());
    }
}

D3D11_RECT BoardRenderer::animatedArea(const BoardDrawing& board) const {
    auto& m=board.transform;
    float scale=std::hypot(m._11,m._21), dpi=board.dpi/96.f;
    D3D11_RECT area{LONG(width),LONG(height),0,0};
    for (UINT i=0;i<board.city.count;++i) {
        auto& site=board.city.sites[i];
        if (site.model!=2) continue;
        float x=(m._11*site.x+m._21*site.z+m._31)*dpi;
        float y=(m._12*site.x+m._22*site.z+m._32)*dpi;
        float r=buildings.towerReach()*site.scale*scale*dpi+3.f+((options&Reflections)?8.f*dpi:0.f);
        area.left=std::min(area.left,LONG(std::floor(x-r)));
        area.top=std::min(area.top,LONG(std::floor(y-r)));
        area.right=std::max(area.right,LONG(std::ceil(x+r)));
        area.bottom=std::max(area.bottom,LONG(std::ceil(y+r)));
    }
    return {std::max(0L,area.left),std::max(0L,area.top),
            std::min(LONG(width),area.right),std::min(LONG(height),area.bottom)};
}

void BoardRenderer::drawGpu(const BoardDrawing& board, ID3D11Resource* destination) {
    if (!target) throw std::runtime_error("No render target available for the city");
    ShaderData data{};
    if (board.layers.size()>std::size(data.colors)) throw std::runtime_error("Too many map layers");
    updateMesh(board.layers);
    loadTextures();
    const auto& m=board.transform;
    float sx=2.f*board.dpi/(96.f*width), sy=-2.f*board.dpi/(96.f*height);
    data.clip[0]=m._11*sx; data.clip[1]=m._22*sy;
    data.cross[0]=m._21*sx; data.cross[1]=m._12*sy;
    data.clip[2]=m._31*sx-1.f; data.clip[3]=m._32*sy+1.f;
    if (textures[0]) {
        data.uv[0]=1.f/(textureArea.right-textureArea.left);
        data.uv[1]=1.f/(textureArea.bottom-textureArea.top);
        data.uv[2]=-textureArea.left*data.uv[0];
        data.uv[3]=-textureArea.top*data.uv[1];
    }
    for (size_t i=0;i<board.layers.size();++i) {
        const auto& c=board.layers[i].color;
        if (board.layers[i].outlines) data.cross[2]=.5f*board.layers[i].stroke;
        data.colors[i]={c.r*c.a,c.g*c.a,c.b*c.a,c.a};
    }
    UINT flags=board.city.count?options:0;
    if (!waterAvailable() || board.city.tilt<.025f) flags&=~(Reflections|WetStreets);
    if (!finishAvailable()) flags&=~PostProcessing;
    buildings.prepareSites(device,board.city);
    lighting.prepare(device,buildings,board.city,flags);
    if (!lighting.active()) flags&=~GlobalLight;
    data.lighting[0]=flags;
    data.lighting[1]=board.layers.front().image==MapImage::Background?1u:0u;
    data.lighting[2]=data.lighting[1]+board.city.count;
    // First contour follows all district fills and the optional streets.
    data.lighting[3]=data.lighting[2]+data.lighting[1];
    data.atlas[0]=1.f/240;data.atlas[1]=1024.f/(240*lighting.rows);
    data.atlas[2]=.5f/1024;data.atlas[3]=.5f/lighting.rows;
    auto finished=[&](){
        if (flags&PostProcessing) return finalColor.texture.Get();
        return activeSamples==1?multisampleTexture.Get():resolvedBoard.Get();
    };
    D3D11_RECT output{0,0,LONG(width),LONG(height)};
    if (board.mapPixels.right>0) output=board.mapPixels;
    // FinishPS samples out to 7.73 DIPs for bloom. Preserve a wider border
    // in the original viewport for filtering, silhouettes and MSAA.
    const LONG guard=LONG(std::ceil(12.f*board.dpi/96.f))+4;
    D3D11_RECT scene{0,std::max(0L,output.top-guard),std::min(LONG(width),output.right+guard),
                    std::min(LONG(height),output.bottom+guard)};
    D3D11_RECT area=scene;
    bool partial=false,weatherOnly=false;
    if (resolvedValid && EqualRect(&output,&resolvedArea) && std::memcmp(&data,&resolvedData,sizeof(data))==0) {
        auto old=resolvedCity;
        // A change to the ripple/rain clock leaves camera, casters, painted
        // reflection geometry and light transport identical. Keep the water,
        // wet asphalt and finish passes live, including both rain layers.
        old.waterTime=board.city.waterTime;
        weatherOnly=old.waterTime!=resolvedCity.waterTime && !std::memcmp(&board.city,&old,sizeof(CityFrame));
        old.waterTime=resolvedCity.waterTime;
        old.key=board.city.key;
        if (std::memcmp(&board.city,&old,sizeof(CityFrame))==0) {
            bool same=resolvedCity.key==board.city.key;
            if (!same && regionalContext) {
                // Keep all existing samples outside the moving meshes and their shadows.
                auto moved=animatedArea(board);
                same=!IntersectRect(&area,&moved,&scene);
                partial=!same;
            }
            if (same) {
                context->CopyResource(destination,finished());
                return;
            }
        }
    }
    context->UpdateSubresource(constants.Get(),0,nullptr,&data,0,0);
    if (board.city.count && !weatherOnly) buildings.stage(device,board.city,m,sx,sy,flags);
    lighting.beginFrame(device,context,buildings,board.city,flags,width,height,weatherOnly,scene);
    context->PSSetSamplers(2,1,sampler.GetAddressOf());
    auto light=(flags&(GlobalLight|Occlusion))?lighting.texture():nullptr;
    context->VSSetShaderResources(2,1,&light);
    context->PSSetShaderResources(2,1,&light);
    if (board.city.count) {
        context->PSSetShaderResources(3,1,cityArtwork.GetAddressOf());
        auto paving=buildings.streets();
        context->PSSetShaderResources(4,1,&paving);
        context->PSSetSamplers(1,1,paintSampler.GetAddressOf());
    }
    if (flags&(Reflections|PostProcessing)) setScreen(board);
    if (!weatherOnly && (flags&(Reflections|WetStreets))) reflection(board,flags,sx,sy);
    if (flags&WetStreets) context->PSSetShaderResources(6,1,mirror.source.GetAddressOf());
    D3D11_VIEWPORT vp{0,0,float(width),float(height),0,1};
    context->RSSetViewports(1,&vp);
    context->RSSetState(rasterizer.Get());
    context->RSSetScissorRects(1,&area);
    context->OMSetRenderTargets(1,target.GetAddressOf(),nullptr);
    context->OMSetBlendState(blend.Get(),nullptr,0xffffffff);
    const auto& c=board.background;
    const float clear[]={c.r,c.g,c.b,c.a};
    if (partial) regionalContext->ClearView(target.Get(),clear,&area,1);
    else context->ClearRenderTargetView(target.Get(),clear);
    UINT stride=sizeof(Vertex), offset=0;
    auto bindBoard=[&]{
        context->IASetVertexBuffers(0,1,mesh.GetAddressOf(),&stride,&offset);
        context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
        context->IASetInputLayout(layout.Get());
        context->VSSetShader(vertexShader.Get(),nullptr,0);
        context->VSSetConstantBuffers(0,1,constants.GetAddressOf());
        context->PSSetShader(board.city.count?groundShader.Get():pixelShader.Get(),nullptr,0);
        context->PSSetSamplers(0,1,sampler.GetAddressOf());
        context->PSSetConstantBuffers(0,1,constants.GetAddressOf());
        ID3D11ShaderResourceView* images[]={textures[0].Get(),textures[1].Get()};
        context->PSSetShaderResources(0,2,images);
    };
    UINT first=0;
    if (flags&Reflections) {
        // The background, when present, is the first quad in the layer mesh.
        if (data.lighting[1]) {bindBoard();first=6;context->Draw(first,0);}
        screenPass(mirror.source.Get(),waterShader.Get());
    }
    bindBoard();
    context->Draw(vertexCount-first,first);
    if (board.city.count) {
        // FinishPS reads depth for the entire frame. Preserve Z outside the
        // tower update, just as we keep the static colour samples there.
        if (partial) {
            const float farPlane[]={1,0,0,0};
            regionalContext->ClearView(depth.Get(),farPlane,&area,1);
        } else context->ClearDepthStencilView(depth.Get(),D3D11_CLEAR_DEPTH,1,0);
        context->OMSetRenderTargets(1,target.GetAddressOf(),depth.Get());
        context->OMSetDepthStencilState(nullptr,0);
        buildings.draw(context,board.city,m,sx,sy,flags);
    }
    context->OMSetRenderTargets(0,nullptr,nullptr);
    ID3D11Resource* result=resolvedBoard ? resolvedBoard.Get() : destination;
    if (activeSamples>1) context->ResolveSubresource(result,0,multisampleTexture.Get(),0,format);
    if (flags&PostProcessing) {
        context->RSSetScissorRects(1,&output);
        context->OMSetRenderTargets(1,finalColor.target.GetAddressOf(),nullptr);
        context->OMSetBlendState(nullptr,nullptr,0xffffffff);
        context->PSSetShaderResources(activeSamples==1?10:11,1,sceneDepth.GetAddressOf());
        screenPass(sceneSource.Get(),finishShader.Get());
        context->OMSetRenderTargets(0,nullptr,nullptr);
    }
    if (resolvedBoard || activeSamples==1) {
        context->CopyResource(destination,finished());
        resolvedData=data;
        resolvedArea=output;
        resolvedCity=board.city;
        resolvedValid=true;
    }
    lighting.endFrame(context);
    context->ClearState();
}

void BoardRenderer::drawStandard(const BoardDrawing& board, ID2D1DeviceContext* ctx) {
    if (!brush) check_hresult(ctx->CreateSolidColorBrush(board.background,&brush));
    ctx->Clear(board.background);
    ctx->SetTransform(board.transform);
    for (const auto& entry:board.layers) {
        if (entry.image!=MapImage::None) {
            size_t index=size_t(entry.image)-1;
            auto& bitmap=standardImages[index];
            if (!bitmap) bitmap=loadBitmap(ctx,paths[index]);
            ctx->SetPrimitiveBlend(D2D1_PRIMITIVE_BLEND_ADD);
            ctx->DrawBitmap(bitmap.Get(),textureArea,entry.color.a,D2D1_INTERPOLATION_MODE_HIGH_QUALITY_CUBIC);
            ctx->SetPrimitiveBlend(D2D1_PRIMITIVE_BLEND_SOURCE_OVER);
        } else {
            brush->SetColor(entry.color);
            if (entry.stroke>0) ctx->DrawGeometry(entry.shape,brush.Get(),entry.stroke);
            else ctx->FillGeometry(entry.shape,brush.Get());
        }
    }
}
