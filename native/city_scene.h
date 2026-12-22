#pragma once
#include <d2d1_1.h>
#include <d3d11.h>
#include <wrl/client.h>
#include <array>
#include <filesystem>
#include <vector>
#include <iosfwd>
#include <string_view>
#include "field_battle.h"
#include "field_units.h"
struct Board;
class StreetPlan;

struct CitySite {
    enum Blocks : UINT { Clear, Keep, Fit };
    float x=0, z=0, scale=1, yaw=0;
    UINT model=0, blocks=Keep;
    D2D1_COLOR_F tint{};
    UINT material=0;
};
struct LightPoint {
    float x,y,z,nx,ny,nz;
    UINT albedo;
};
struct LightMesh {
    std::vector<LightPoint> points;
    std::vector<UINT> indices;
};
struct CityFrame {
    UINT count=0, key=0;
    float tilt=0, heading=0;
    int landingSite=-1;
    float landingKey=0;
    UINT nuclearPreview=0; // CityFrame also serves as a bytewise render cache key.
    enum Actor : UINT { Dropship, Relay, Flyover, Walker, Cover, Orbital, ActorCount } actor=Dropship;
    static constexpr UINT frames[ActorCount]={393,153,242,702,87,122};
    float waterTime=0,rain=0;
    UINT climate=0,dayCycle=0;
    std::array<CitySite,64> sites{};
    FieldFrame field;
};
struct CityAnchor {float x,z,radius;};
struct ModelSize {float radius,height;};

class CityScene {
    friend class Play; // Cached facility diagrams use the same vertices as the map.
    template<class T> using Ptr=Microsoft::WRL::ComPtr<T>;
    struct Vertex {float position[3],normal[3],uv[2];};
    struct Part {
        Ptr<ID3D11Buffer> vertices,indices;
        std::vector<Vertex> points;
        std::vector<UINT16> triangles;
        float pivot[3]{};
        UINT count=0;
    };
    struct Model {
        ModelSize size{};
        std::vector<Part> pieces;
        Ptr<ID3D11ShaderResourceView> image;
    };
    struct DistrictMesh {
        CityAnchor anchor{};
        float roof=0;
        float extent[3]{};
        std::vector<D2D1_POINT_2F> streetSpots;
        std::vector<std::array<float,3>> roofSpots;
        std::vector<Part> pieces;
        std::vector<Part> around;
        UINT fitted=0;
        const std::vector<Part>& visible(const CitySite& site) const {
            return site.blocks==CitySite::Fit?around:pieces;
        }
    };
    struct Pose {float position[4],rotation[4],scale[4];};
    struct Motion {
        Model model;
        std::vector<Pose> poses;
        std::vector<BYTE> surfaces;
    };
    struct Spin {float cosine,sine;};
public:
    void setCity(ID3D11Device* device,ID3D11DeviceContext* context,
                 const std::filesystem::path& folder,const Board& board);
    ID3D11ShaderResourceView* streets() const {return paving.Get();}
    void draw(ID3D11DeviceContext* context, const CityFrame& frame, D2D1_MATRIX_3X2_F transform,
              float sx,float sy,UINT flags,bool mirrored=false);
    LightMesh lightMesh(const CityFrame& frame) const;
    void prepareSites(ID3D11Device* device,const CityFrame& frame);
    void checkSites(std::ostream& log) const;
    float fitScale(size_t i,UINT model) const;
    size_t count() const {return blocks.size();}
    CityAnchor anchor(size_t index) const {return blocks.at(index).anchor;}
    ModelSize dimensions(UINT id) const {return models.at(id-1).size;}
    float towerReach() const {return dishReach;}
    const FieldUnits::Metrics& population() const {return units.metrics;}
    const FieldUnits& figures() const {return units;}
    void stage(ID3D11Device* device,const CityFrame& frame,D2D1_MATRIX_3X2_F transform,float sx,float sy,UINT flags);
private:
    FieldUnits units;
    std::array<float,4> scorch(const CityFrame& frame,int id) const;
    void stageField(const CityFrame& frame,const FieldUnits::Camera& camera,float scale);
    void loadModels(ID3D11Device* device,ID3D11DeviceContext* context,const std::filesystem::path& folder);
    void loadMotion(ID3D11Device* device,ID3D11DeviceContext* context,CityFrame::Actor type);
    Ptr<ID3D11ShaderResourceView> material(ID3D11Device* device,ID3D11DeviceContext* context,
                                          const wchar_t* file,UINT width,UINT height);
    struct Streets;
    enum class Mesh { Model, Tower, District };
    std::vector<Part> parts(ID3D11Device* device,std::istream& stream,Mesh type=Mesh::Model,
                            std::wstring_view city={},const StreetPlan* plan=nullptr);
    std::vector<Part> aroundSite(ID3D11Device* device,size_t i,UINT model) const;
    std::vector<DistrictMesh> blocks;
    std::array<Model,4> models{};
    std::filesystem::path assetRoot;
    std::array<Motion,CityFrame::ActorCount> animations;
    std::array<Ptr<ID3D11ShaderResourceView>,4> effects;
    std::array<std::array<Spin,301>,2> rotation{};
    float dishReach=0;
    Ptr<ID3D11VertexShader> vs;
    Ptr<ID3D11PixelShader> ps;
    Ptr<ID3D11InputLayout> layout;
    Ptr<ID3D11Buffer> constants;
    Ptr<ID3D11DepthStencilState> readDepth;
    Ptr<ID3D11VertexShader> cloudVS;
    Ptr<ID3D11PixelShader> cloudPS;
    Ptr<ID3D11Buffer> cloudParams;
    Ptr<ID3D11ShaderResourceView> noise;
    Ptr<ID3D11SamplerState> linearWrap;
    Ptr<ID3D11SamplerState> filter;
    Ptr<ID3D11ShaderResourceView> paving;
    std::array<unsigned,4> layoutCounts{};
    std::wstring loaded;
};
