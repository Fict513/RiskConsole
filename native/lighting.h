#pragma once
#include "city_scene.h"
#include <d3d12.h>
#include <string>
#include <memory>

enum LightOption : UINT {
    GlobalLight=1, Occlusion=2, Reflections=4, PostProcessing=8, Dusk=16,
    SoftShadows=32, BlastLight=64, WetStreets=128, CinematicLight=256
};

class CityLighting {
    template<class T> using Ptr=Microsoft::WRL::ComPtr<T>;
public:
    void initialize(ID3D12Device* device,ID3D12CommandQueue* queue,bool nvidia);
    void invalidate() {map.Reset();}
    void prepare(ID3D11Device* raster,const CityScene& city,const CityFrame& frame,UINT options);
    ID3D11ShaderResourceView* texture() const {return map.Get();}
    bool supported() const {return rayDevice && failure.empty();}
    bool automatic() const {return supported() && geforce;}
    bool active() const {return map && traced;}
    void beginFrame(ID3D11Device* raster,ID3D11DeviceContext* context,const CityScene& city,const CityFrame& frame,
                    UINT& flags,UINT width,UINT height,bool weatherOnly,const D3D11_RECT& scene);
    void endFrame(ID3D11DeviceContext* context);
    bool shadowsActive() const {return usingShadows;}
    UINT shadowActors=0,rayDispatches=0;
    std::string shadowFailure;
    bool disabled=false;
    UINT tier=0, generation=0, triangleCount=0, bouncePixels=0, occludedPixels=0;
    UINT rows=1024;
    std::string failure;
private:
    Ptr<ID3D12Device5> rayDevice;
    Ptr<ID3D12CommandQueue> queue;
    Ptr<ID3D12RootSignature> signature;
    Ptr<ID3D12PipelineState> pipeline;
    struct Dynamic;
    std::shared_ptr<Dynamic> dynamic;
    Ptr<ID3D12Resource> cityBLAS;
    Ptr<ID3D11Buffer> directParams;
    bool usingShadows=false;
    Ptr<ID3D11ShaderResourceView> map;
    CityFrame cached{};
    bool traced=false,geforce=false,evening=false;
    void setup();
    void trace(const LightMesh& mesh,std::vector<UINT>& pixels,bool dusk);
    void contact(const LightMesh& mesh,std::vector<UINT>& pixels);
};
