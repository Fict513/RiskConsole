#include "board_render.h"
#include "screen_vs.h"
#include "water_ps.h"
#include "finish_ps.h"
#include <winrt/base.h>
#include <cmath>
#include <algorithm>

using winrt::check_hresult;

void BoardRenderer::effectShaders() {
    check_hresult(device->CreateVertexShader(screenVS,sizeof(screenVS),nullptr,&screenShader));
    check_hresult(device->CreatePixelShader(waterPS,sizeof(waterPS),nullptr,&waterShader));
    check_hresult(device->CreatePixelShader(finishPS,sizeof(finishPS),nullptr,&finishShader));
    D3D11_BUFFER_DESC desc{};
    desc.ByteWidth=sizeof(ScreenData);desc.BindFlags=D3D11_BIND_CONSTANT_BUFFER;
    check_hresult(device->CreateBuffer(&desc,nullptr,&screenConstants));
}

void BoardRenderer::effectTargets() {
    // Optional buffers are allocated after the MSAA and depth surfaces. A low
    // memory device can omit a pass without losing the playable board.
    auto allocate=[&](Image& image,UINT w,UINT h,bool sample) {
        Image next;
        D3D11_TEXTURE2D_DESC desc{};
        desc.Width=w;desc.Height=h;desc.MipLevels=desc.ArraySize=desc.SampleDesc.Count=1;
        desc.Format=format;
        desc.BindFlags=D3D11_BIND_RENDER_TARGET|(sample?D3D11_BIND_SHADER_RESOURCE:0);
        if (FAILED(device->CreateTexture2D(&desc,nullptr,&next.texture)) ||
            FAILED(device->CreateRenderTargetView(next.texture.Get(),nullptr,&next.target)) ||
            (sample && FAILED(device->CreateShaderResourceView(next.texture.Get(),nullptr,&next.source)))) return false;
        image=std::move(next);
        return true;
    };
    auto color=activeSamples==1?multisampleTexture.Get():resolvedBoard.Get();
    if (color && SUCCEEDED(device->CreateShaderResourceView(color,nullptr,&sceneSource)))
        allocate(finalColor,width,height,false);
    UINT w=(width+1)/2,h=(height+1)/2;
    if (allocate(mirror,w,h,true)) {
        D3D11_TEXTURE2D_DESC z{};
        z.Width=w;z.Height=h;z.MipLevels=z.ArraySize=z.SampleDesc.Count=1;
        z.Format=DXGI_FORMAT_D32_FLOAT;z.BindFlags=D3D11_BIND_DEPTH_STENCIL;
        ComPtr<ID3D11Texture2D> image;
        if (FAILED(device->CreateTexture2D(&z,nullptr,&image)) ||
            FAILED(device->CreateDepthStencilView(image.Get(),nullptr,&mirrorDepth))) mirror={};
    }
}

void BoardRenderer::setScreen(const BoardDrawing& board) {
    auto& m=board.transform;
    float dpi=board.dpi/96.f;
    D2D1::Matrix3x2F inverse(m._11,m._12,m._21,m._22,m._31,m._32);
    if (!inverse.Invert()) winrt::throw_hresult(E_INVALIDARG);
    const auto& city=board.city;
    float daylight=city.dayCycle==2?-1.f:city.dayCycle==3?std::cos(city.waterTime*.034906585f):1.f;
    float night=std::clamp(-daylight*1.28f,0.f,1.f);
    float twilight=city.dayCycle==3?1.f-std::min(1.f,std::abs(daylight)*2.1f):0.f;
    ScreenData data{{1.f/width,1.f/height,std::hypot(m._11,m._21)*dpi,std::sin(board.city.tilt)},
                    {inverse._11/dpi,inverse._12/dpi,inverse._21/dpi,inverse._22/dpi},
                    {inverse._31,inverse._32,dpi,(options&Dusk)?1.f:0.f},
                    {city.waterTime,city.rain,float(city.climate),float(city.dayCycle)},
                    {std::sin(city.heading),std::cos(city.heading),std::cos(city.tilt),
                     sceneDepth?float(activeSamples):0.f},
                    {night,twilight,(options&Occlusion)?1.f:0.f,(options&CinematicLight)?1.f:0.f}};
    context->UpdateSubresource(screenConstants.Get(),0,nullptr,&data,0,0);
}

void BoardRenderer::reflection(const BoardDrawing& board,UINT flags,float sx,float sy) {
    const float none[4]{};
    context->ClearRenderTargetView(mirror.target.Get(),none);
    context->ClearDepthStencilView(mirrorDepth.Get(),D3D11_CLEAR_DEPTH,1,0);
    D3D11_VIEWPORT view{0,0,float((width+1)/2),float((height+1)/2),0,1};
    D3D11_RECT all{0,0,LONG(view.Width),LONG(view.Height)};
    // No visible water or street sample reads under the solid panels.
    // Keep bloom's filter support and a further 32 pixels for distortion.
    if (board.mapPixels.right>0) {
        const LONG guard=LONG(std::ceil(12.f*board.dpi/96.f))+36;
        all.top=std::max(0L,(board.mapPixels.top-guard)/2);
        all.right=std::min(all.right,(board.mapPixels.right+guard+1)/2);
        all.bottom=std::min(all.bottom,(board.mapPixels.bottom+guard+1)/2);
    }
    context->RSSetViewports(1,&view);
    context->RSSetState(rasterizer.Get());
    context->RSSetScissorRects(1,&all);
    context->OMSetDepthStencilState(nullptr,0);
    context->OMSetRenderTargets(1,mirror.target.GetAddressOf(),mirrorDepth.Get());
    context->OMSetBlendState(nullptr,nullptr,0xffffffff);
    context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    buildings.draw(context,board.city,board.transform,sx,sy,flags,true);
    context->OMSetRenderTargets(0,nullptr,nullptr);
}

void BoardRenderer::screenPass(ID3D11ShaderResourceView* image,ID3D11PixelShader* shader) {
    context->IASetInputLayout(nullptr);
    context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    context->VSSetShader(screenShader.Get(),nullptr,0);
    context->PSSetShader(shader,nullptr,0);
    context->PSSetSamplers(0,1,sampler.GetAddressOf());
    context->PSSetConstantBuffers(0,1,screenConstants.GetAddressOf());
    context->PSSetShaderResources(0,1,&image);
    context->Draw(3,0);
    ID3D11ShaderResourceView* off=nullptr;
    context->PSSetShaderResources(0,1,&off);
}
