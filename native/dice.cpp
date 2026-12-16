#include "play.h"
#include <DirectXMath.h>
#include <winrt/base.h>
#include <algorithm>
#include <cmath>

using namespace DirectX;

void Play::drawDice(ID2D1DeviceContext* ctx, ID2D1SolidColorBrush* brush,float width,float height) {
    if (!game || !diceStart) return;
    float elapsed=float(GetTickCount64()-diceStart);
    float alpha=std::clamp((1650-elapsed)/280.f,0.f,1.f);
    float frame=std::min(20.f,elapsed*.03f*(aiTurn()?2.65f:1.f));
    int k=std::min(19,int(frame));
    float fraction=frame-k;
    float x=width*.5f,y=height-75;
    auto ink=[&](unsigned color,float opacity=1.f){
        brush->SetColor(D2D1::ColorF(color,alpha*opacity));return brush;
    };
    ctx->FillRoundedRectangle(D2D1::RoundedRect({x-137,y-34,x+137,y+27},8,8),ink(0x091920,.94f));
    ctx->DrawLine({x+21,y-22},{x+21,y+16},ink(0x5f8389),1.4f);
    ComPtr<ID2D1Factory> factory;
    ctx->GetFactory(&factory);
    // These local face normals correspond to the six landing quaternions in GameShared.
    const XMFLOAT3 normals[]={{0,0,-1},{1,0,0},{0,1,0},{0,-1,0},{-1,0,0},{0,0,1}};
    for (int side=0;side<2;++side) {
        const auto& values=side==0 ? game->rolledAttack : game->rolledDefense;
        int count=int(std::count_if(values.begin(),values.end(),[](int v){return v>0;}));
        for (int i=0;i<count;++i) {
            const auto& track=tracks[values[i]-1];
            const auto& a=track[k];const auto& b=track[k+1];
            auto mix=[&](float u,float v){return u+(v-u)*fraction;};
            auto q=XMQuaternionSlerp(XMVectorSet(a.qx,a.qy,a.qz,a.qw),XMVectorSet(b.qx,b.qy,b.qz,b.qw),fraction);
            auto transform=XMMatrixScaling(mix(a.sx,b.sx),mix(a.sy,b.sy),mix(a.sz,b.sz))*XMMatrixRotationQuaternion(q);
            float resting=x+(side?77.f:-56.f)+44*(float(i)-float(count-1)*.5f);
            float cx=resting+.235f*mix(a.x,b.x),cy=y-3.f-1.22f*(mix(a.y,b.y)-1.35f)+mix(a.z,b.z);
            ctx->FillEllipse(D2D1::Ellipse({cx,y+10},17,7),ink(0x020b10,.7f));
            for (int face=0;face<6;++face) {
                auto n=XMLoadFloat3(&normals[face]);
                float facing=XMVectorGetY(XMVector3Rotate(n,q));
                if (facing<=.001f) continue;
                auto u=XMVectorSet(0,1,0,0);
                if (normals[face].y!=0) u=XMVectorSet(1,0,0,0);
                auto v=XMVector3Cross(n,u);
                auto project=[&](float s,float t){
                    auto world=XMVector3TransformNormal(XMVectorAdd(n,XMVectorAdd(XMVectorScale(u,s),XMVectorScale(v,t))),transform);
                    return D2D1::Point2F(cx+XMVectorGetX(world)*11.5f,cy+XMVectorGetZ(world)*11.5f);
                };
                ComPtr<ID2D1PathGeometry> shape;
                ComPtr<ID2D1GeometrySink> sink;
                winrt::check_hresult(factory->CreatePathGeometry(&shape));
                winrt::check_hresult(shape->Open(&sink));
                sink->BeginFigure(project(-1,-1),D2D1_FIGURE_BEGIN_FILLED);
                sink->AddLine(project(1,-1));sink->AddLine(project(1,1));sink->AddLine(project(-1,1));
                sink->EndFigure(D2D1_FIGURE_END_CLOSED);
                winrt::check_hresult(sink->Close());
                float light=.53f+.47f*facing;
                brush->SetColor(side ? D2D1::ColorF(.33f*light,.67f*light,.92f*light,alpha) :
                                       D2D1::ColorF(.99f*light,.60f*light,.35f*light,alpha));
                ctx->FillGeometry(shape.Get(),brush);
                ctx->DrawGeometry(shape.Get(),ink(0xfff2d9,.8f),.75f);
                auto dot=[&](float l,float m) {
                    auto center=project(l*.55f,m*.55f);
                    ctx->FillEllipse(D2D1::Ellipse(center,2.25f*std::sqrt(facing),2.25f*std::sqrt(facing)),ink(0x0c1922));
                };
                int number=face+1;
                if (number%2) dot(0,0);
                if (number>=2) {dot(-1,-1);dot(1,1);}
                if (number>=4) {dot(1,-1);dot(-1,1);}
                if (number==6) {dot(1,0);dot(-1,0);}
            }
        }
    }
}
