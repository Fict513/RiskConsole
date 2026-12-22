#pragma once
#include "boards.h"
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

// One city-space distance field drives lot clearance and the ground shader.
// The district polygons clip it at the shoreline. No road geometry becomes
// part of the game graph and no placement consumes simulation randomness.
class StreetPlan {
public:
    static constexpr int side=2048;
    static constexpr float unit=240.f/side;
    struct Cell {
        uint8_t road=255,paint=0,lawn=255,square=255;
        float curb() const {return (int(road)-96)/80.f;}
        float green() const {return (int(lawn)-128)/48.f;}
        float plaza() const {return (int(square)-128)/48.f;}
    };
    std::vector<Cell> grid;
    unsigned avenues=0,lanes=0,parks=0,squares=0;
    Cell sample(float x,float z) const {
        int i=int((x+120.f)/unit),j=int((z+120.f)/unit);
        if (i<0 || i>=side || j<0 || j>=side) return {};
        return grid[j*side+i];
    }
    explicit StreetPlan(const Board& board):grid(side*side) {
        if (board.name==L"Port Meridian") harbor();
        else quarters(board);
    }
private:
    struct P {
        float x,z;
        P operator+(P b)const{return {x+b.x,z+b.z};}
        P operator-(P b)const{return {x-b.x,z-b.z};}
        P operator*(float k)const{return {x*k,z*k};}
        float dot(P b)const{return x*b.x+z*b.z;}
        float length()const{return std::sqrt(dot(*this));}
        P normal()const{return {-z,x};}
    };
    static P world(D2D1_POINT_2F v) { return {v.x,v.y}; }
    static constexpr float pi=3.14159265f;
    static P polar(float a,float r) { return {std::cos(a)*r,std::sin(a)*r}; }
    static uint8_t byte(float a) {return uint8_t(std::clamp(a+.5f,0.f,255.f));}
    template<class F> void stamp(P a,P b,float margin,F f) {
        auto index=[](float p){return std::clamp(int((p+120.f)/unit),0,side-1);};
        int left=index(std::min(a.x,b.x)-margin),right=index(std::max(a.x,b.x)+margin);
        int top=index(std::min(a.z,b.z)-margin),bottom=index(std::max(a.z,b.z)+margin);
        for (int z=top;z<=bottom;++z) for(int x=left;x<=right;++x)
            f(grid[z*side+x],P{(x+.5f)*unit-120.f,(z+.5f)*unit-120.f});
    }
    // A narrow band around each edge suffices for building setbacks, paving
    // seams and the paint lines. At junctions use the union of both strokes.
    void line(P a,P b,float r,float& run,bool main) {
        P d=b-a;
        float len=d.length();
        if (len<.0001f) return;
        d=d*(1/len);
        stamp(a,b,r+2.f,[&](Cell& c,P p){
            float t=std::clamp((p-a).dot(d),0.f,len);
            float edge=(p-a-d*t).length()-r;
            uint8_t dist=byte(96+edge*80);
            if (dist<c.road) {
                c.road=dist;
                float q=(run+t)/(r*1.84f);
                c.paint=main?byte(128+252*std::abs(q-std::floor(q)-.5f)):0;
            }
        });
        run+=len;
    }
    struct Curve {
        P a,control,b;
        P at(float t) const {return a*((1-t)*(1-t))+control*(2*t*(1-t))+b*(t*t);}
    };
    void street(const Curve& path,float r,bool main) {
        if (main) ++avenues; else ++lanes;
        float run=0;
        int steps=std::max(5,int((path.a-path.b).length()*.92f));
        P a=path.a;
        for (int i=1;i<=steps;++i) {
            P b=path.at(float(i)/steps);
            line(a,b,r,run,main);a=b;
        }
    }
    void openSpace(P origin,float r,float aspect,float angle,bool green) {
        if (green) ++parks;else ++squares;
        P u=polar(angle,1);
        float reach=r*std::max(1.f,aspect)+2.7f;
        stamp(origin,origin,reach,[&](Cell& c,P p){
            P q=p-origin;
            float x=std::abs(q.dot(u))/aspect,z=std::abs(q.dot(u.normal()));
            float dist=green?std::sqrt(x*x+z*z)-r:std::max(std::max(x,z),.75f*(x+z))-r;
            auto& value=green?c.lawn:c.square;
            value=std::min(value,byte(128+dist*48));
        });
    }
    static float room(const District& district,P p) {
        float radius=10;
        for (auto& ring:district.contours) {
            P a=world(ring.back());
            for(auto v:ring) {
                P b=world(v),d=b-a;
                float t=std::clamp((p-a).dot(d)/std::max(.00001f,d.dot(d)),0.f,1.f);
                radius=std::min(radius,(p-a-d*t).length());
                a=b;
            }
        }
        return radius;
    }
    void quarters(const Board& board) {
        const auto& ds=board.districts;
        bool gridCity=board.art==L"NewYork" || board.name==L"Tokyo";
        // Match the distance origin in paving.hlsli. The lane centre has
        // the most negative distance, with the pavement just above zero.
        constexpr float width=.71f;
        std::vector<std::vector<Curve>> exits(ds.size());
        for (size_t i=0;i<ds.size();++i) for(auto edge:ds[i].links) {
            if (edge.ghost || edge.to<=i) continue;
            P a=world(ds[i].center),b=world(ds[edge.to].center);
            unsigned code=unsigned(i*71+edge.to*107);
            float bow=(int(code%11)-5)*(gridCity?.006f:board.art==L"Paris"?.019f:.041f);
            P c=(a+b)*.5f+(b-a).normal()*bow;
            exits[i].push_back({a,c,b});exits[edge.to].push_back({b,c,a});
            street({a,c,b},width,true);
        }
        for (size_t i=0;i<ds.size();++i) {
            auto& d=ds[i];
            P origin=world(d.center);
            float radius=room(d,origin);
            float bearing=float(i)*2.399963f;
            bool garden=d.name.find(L"PARK")!=std::wstring::npos ||
                        d.name.find(L"GARDEN")!=std::wstring::npos;
            // Keep space for a civic forecourt around the same district
            // anchor that the game uses for its town hall.
            float forecourt=std::min(radius*.62f,1.82f+.32f*((i*11)%4));
            openSpace(origin,forecourt,1.02f+.12f*(i%3),bearing,false);
            auto& spokes=exits[i];
            std::sort(spokes.begin(),spokes.end(),[](const Curve& a,const Curve& b){
                P u=a.control-a.a,v=b.control-b.a;
                return std::atan2(u.z,u.x)<std::atan2(v.z,v.x);
            });
            // Curved service lanes connect pairs of avenues at T junctions.
            // Leave the widest sector open for an off-centre common.
            float widest=0;
            for(size_t j=0;j<spokes.size();++j) {
                auto& a=spokes[j];auto& b=spokes[(j+1)%spokes.size()];
                P u=a.control-origin,v=b.control-origin;
                float first=std::atan2(u.z,u.x),gap=std::atan2(v.z,v.x)-first;
                if (gap<=0) gap+=2*pi;
                if (gap>widest) {widest=gap;bearing=first+.5f*gap;}
                if (gap<1.16f || gap>2.58f || radius<3.45f || (i+j)%7==3) continue;
                float reach=radius*(.97f+.10f*((i+j)%3));
                P l=a.at(std::min(.44f,reach/(a.b-origin).length()));
                P r=b.at(std::min(.44f,reach/(b.b-origin).length()));
                P bend=origin+polar(first+gap*.5f,reach*1.42f);
                street({l,bend,r},width*.64f,false);
            }
            P park=origin+polar(bearing,radius*.58f);
            if (garden || radius>3.1f)
                openSpace(park,radius*(garden?.62f:.40f),1.32f,bearing+pi*.5f,true);
        }
        quays(board);
    }
    void quays(const Board& board) {
        // Each coast has water on one side. Shared district edges instead
        // have land on both sides and must keep their through streets.
        std::vector<uint8_t> land(side*side);
        std::vector<float> cuts;
        for (auto& district:board.districts) for (auto& ring:district.contours) {
            float bottom=120,top=-120;
            for(auto p:ring) {bottom=std::min(bottom,p.y);top=std::max(top,p.y);}
            for (int row=std::max(0,int((bottom+120)/unit));row<side;++row) {
                float y=(row+.5f)*unit-120;
                if (y>top) break;
                cuts.clear();
                auto a=ring.back();
                for (auto b:ring) {
                    if ((a.y>y)!=(b.y>y)) cuts.push_back(a.x+(y-a.y)*(b.x-a.x)/(b.y-a.y));
                    a=b;
                }
                std::sort(cuts.begin(),cuts.end());
                for(size_t j=1;j<cuts.size();j+=2) {
                    int from=std::max(0,int((cuts[j-1]+120)/unit+.5f));
                    int to=std::min(side,int((cuts[j]+120)/unit+.5f));
                    for(int x=from;x<to;++x) land[row*side+x]=1;
                }
            }
        }
        auto dry=[&](P p){
            int x=int((p.x+120)/unit),z=int((p.z+120)/unit);
            return x>=0 && x<side && z>=0 && z<side && land[z*side+x];
        };
        for (auto& district:board.districts) for (auto& ring:district.contours) {
            P a=world(ring.back());
            for (auto pt:ring) {
                P b=world(pt),d=b-a;
                P normal=d.normal()*(.44f/std::max(.001f,d.length())),mid=(a+b)*.5f;
                if (dry(mid+normal)!=dry(mid-normal)) {
                    stamp(a,b,1.32f,[=](Cell& cell,P p){
                        float t=std::clamp((p-a).dot(d)/std::max(.00001f,d.dot(d)),0.f,1.f);
                        float distance=(p-a-d*t).length();
                        if (cell.curb()<.6f) cell.square=std::min(cell.square,byte(128+48*(distance-.66f)));
                    });
                }
                a=b;
            }
        }
    }
    void harbor() {
        // Trace the concentric service lanes and align the radial streets
        // with the bridge axes of Port Meridian's five working wharves.
        for (float radius:{13.f,18.86f,24.13f,30.f,35.f,41.8f,48.f,54.2f,61.f,
                          66.f,74.3f,82.f,89.7f,98.f}) {
            bool main=radius==48 || radius==82;
            if (main) ++avenues;else ++lanes;
            float run=0;
            P a=polar(0,radius);
            for(int i=1;i<=256;++i) {
                P b=polar(i*pi/128,radius);
                line(a,b,main?1.17f:.71f,run,main);a=b;
            }
        }
        for (int i=0;i<5;++i) {
            float left=-pi*.7f+i*.4f*pi;
            for (int j=1;j<16;++j) {
                float a=left+j*.025f*pi;
                bool bridge=j==4 || j==12;
                if (bridge || j%2==0) {
                    P p=polar(a,bridge?13.f:66.f),q=polar(a,98.f);
                    street({p,(p+q)*.5f,q},bridge?1.17f:.67f,bridge);
                }
                if (bridge) {
                    openSpace(polar(a,48),2.7f,1.65f,a,false);
                    openSpace(polar(a,82),3.f,1.65f,a,false);
                    openSpace(polar(a+.058f,70),3.3f,1.17f,a,true);
                    openSpace(polar(a-.075f,56),2.9f,1.28f,a,true);
                }
            }
            openSpace(polar(left+.2f*pi,21.5f),2.35f,1.52f,left+.7f*pi,true);
        }
    }
};
