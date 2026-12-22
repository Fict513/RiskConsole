#pragma once
#include <d2d1_1.h>
#include <d3d11_1.h>
#include <wrl/client.h>
#include <array>
#include <filesystem>
#include <vector>
#include "lighting.h"

using Microsoft::WRL::ComPtr;

enum class MapImage : UINT { None, Background, Streets };

struct MapLayer {
    ID2D1Geometry* shape;
    D2D1_COLOR_F color;
    float stroke = 0;
    MapImage image = MapImage::None;
    const std::vector<std::vector<D2D1_POINT_2F>>* outlines = nullptr;
};

struct BoardDrawing {
    D2D1_COLOR_F background;
    D2D1_MATRIX_3X2_F transform;
    float dpi;
    std::vector<MapLayer> layers;
    CityFrame city{};
    D3D11_RECT mapPixels{};
};

// Direct3D 11-on-12 shares the game's D3D12 device, queue and swap chain.
class BoardRenderer {
public:
    void initialize(ID3D11Device* device, ID3D11DeviceContext* context, DXGI_FORMAT format);
    void setMap(const std::filesystem::path& artStem, D2D1_RECT_F area);
    void resize(UINT width, UINT height);
    void setSamples(UINT requested);
    UINT samples() const { return activeSamples; }
    bool supports(UINT count) const;
    void drawGpu(const BoardDrawing& board, ID3D11Resource* destination);
    void drawStandard(const BoardDrawing& board, ID2D1DeviceContext* context);
    void loadCity(const std::filesystem::path& folder,const Board& board);
    const CityScene& city() const {return buildings;}
    bool supportsRegionalClear() const {return regionalContext.Get()!=nullptr;}
    CityLighting lighting;
    UINT effects() const {return options;}
    void effects(UINT flags) {options=flags;resolvedValid=false;}
    bool waterAvailable() const {return bool(mirror.target);}
    bool finishAvailable() const {return finalColor.target && sceneSource;}

private:
    // Matches the Board constant buffer in board.hlsl.
    struct ShaderData {
        float clip[4];
        float cross[4];
        float uv[4];
        D2D1_COLOR_F colors[256];
        UINT lighting[4];
        float atlas[4];
    };
    UINT options=0;
    struct Image {
        ComPtr<ID3D11Texture2D> texture;
        ComPtr<ID3D11RenderTargetView> target;
        ComPtr<ID3D11ShaderResourceView> source;
    };
    struct ScreenData {float screen[4],plane[4],offset[4],weather[4],sky[4],sun[4];};
    Image mirror,finalColor;
    ComPtr<ID3D11DepthStencilView> mirrorDepth;
    ComPtr<ID3D11ShaderResourceView> sceneSource,sceneDepth;
    ComPtr<ID3D11VertexShader> screenShader;
    ComPtr<ID3D11PixelShader> waterShader,finishShader;
    ComPtr<ID3D11Buffer> screenConstants;
    void effectShaders();
    void effectTargets();
    void reflection(const BoardDrawing& board,UINT flags,float sx,float sy);
    void screenPass(ID3D11ShaderResourceView* image,ID3D11PixelShader* shader);
    void setScreen(const BoardDrawing& board);
    void configureTarget();
    void createPipeline();
    void updateMesh(const std::vector<MapLayer>& layers);
    void loadTextures();
    void loadCityArtwork();
    D3D11_RECT animatedArea(const BoardDrawing& board) const;
    ID3D11Device* device = nullptr;
    ID3D11DeviceContext* context = nullptr;
    ComPtr<ID3D11DeviceContext1> regionalContext;
    DXGI_FORMAT format = DXGI_FORMAT_UNKNOWN;
    UINT width = 0, height = 0;
    UINT requestedSamples = 8, activeSamples = 1;
    ComPtr<ID3D11Texture2D> multisampleTexture;
    ComPtr<ID3D11Texture2D> resolvedBoard;
    ShaderData resolvedData{};
    D3D11_RECT resolvedArea{};
    CityFrame resolvedCity{};
    CityScene buildings;
    bool resolvedValid = false;
    ComPtr<ID3D11RenderTargetView> target;
    ComPtr<ID3D11DepthStencilView> depth;
    ComPtr<ID3D11VertexShader> vertexShader;
    ComPtr<ID3D11PixelShader> pixelShader, groundShader;
    ComPtr<ID3D11InputLayout> layout;
    ComPtr<ID3D11RasterizerState> rasterizer;
    ComPtr<ID3D11BlendState> blend;
    ComPtr<ID3D11SamplerState> sampler;
    ComPtr<ID3D11Buffer> constants, mesh;
    UINT vertexCount = 0;
    std::vector<MapLayer> cachedLayers;
    D2D1_RECT_F textureArea{};
    std::array<std::filesystem::path, 2> paths;
    std::array<ComPtr<ID3D11ShaderResourceView>, 2> textures;
    ComPtr<ID3D11ShaderResourceView> cityArtwork;
    ComPtr<ID3D11SamplerState> paintSampler;
    std::array<ComPtr<ID2D1Bitmap1>, 2> standardImages;
    ComPtr<ID2D1SolidColorBrush> brush;
};
