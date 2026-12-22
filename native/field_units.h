#pragma once
#include <d3d11.h>
#include <wrl/client.h>
#include <array>
#include <vector>

struct FieldUnits {
    template<class T> using Ptr=Microsoft::WRL::ComPtr<T>;
    struct V3 {
        float x=0,y=0,z=0;
        V3 operator+(V3 b) const {return {x+b.x,y+b.y,z+b.z};}
        V3 operator-(V3 b) const {return {x-b.x,y-b.y,z-b.z};}
        V3 operator*(float v) const {return {x*v,y*v,z*v};}
    };
    struct UnitVertex {V3 p,n;float r,g,b,team,joint;};
    struct Instance {V3 origin;float scale,sn,cs,kind,aspect,r,g,b,alpha,legs,arms,fall,seed;};
    struct Camera {float x[4],y[4],z[4],right[4],up[4];};
    struct Metrics {
        int people=0,lookouts=0,armor=0,running=0,falls=0,stains=0,shots[2]{};
        int helicopters=0,missiles=0,craters=0,wrecks=0;
        std::array<int,64> standing{};
        int defending=-1;
    };
    enum Model { Scout, Infantry, Support, Runner, Slugger, Small, Vehicle, Helicopter, Rotor, Missile, Wreck, Rubble, Ground, Glint, Count };
    struct Batch {
        UINT first=0,count=0;
        std::vector<Instance> instances;
    };
    std::array<Batch,Count> batches;
    // The same indexed triangles drive both rasterization and inline ray queries.
    // Each joint gets an immutable mesh shared by every figure with that model.
    std::array<std::vector<V3>,Ground*4> joints;
    std::vector<V3> animated;
    struct Flash {V3 position;float energy;};
    std::array<Flash,8> flashes{};
    UINT flashCount=0;
    void flash(V3 position,float energy) {
        if (flashCount<flashes.size() && (energy>.002f || energy<-.002f))
            flashes[flashCount++]={position,energy};
    }
    Camera view{};
    Ptr<ID3D11VertexShader> vs;
    Ptr<ID3D11PixelShader> ps;
    Ptr<ID3D11Buffer> vertex,indices,instance,constants;
    Ptr<ID3D11InputLayout> layout;
    UINT capacity=0;
    bool uploadNeeded=true;
    Metrics metrics;
    void init(ID3D11Device* device);
    void submit(ID3D11DeviceContext* ctx,ID3D11DepthStencilState* readOnly,const Camera& camera);
};
