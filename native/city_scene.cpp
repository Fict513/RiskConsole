#include "city_scene.h"
#include "street_plan.h"
#include "graphics.h"
#include "city_vs.h"
#include "city_ps.h"
#include "plume_vs.h"
#include "plume_ps.h"
#include "unit_vs.h"
#include "unit_ps.h"
#include <winrt/base.h>
#include <cmath>
#include <algorithm>
#include <fstream>
#include <map>
#include <numeric>
#include <stdexcept>

using winrt::check_hresult;
namespace {
struct Params {
    float x[4],y[4],z[4],anchor[4],rotation[4],pivot[4];
    D2D1_COLOR_F tint;
    UINT mode[4];
    float eye[4];
    float orientation[4],stretch[4],craft[4],flare[4];
};
#include "plume.inl"
void readBytes(std::istream& in,void* data,size_t size) {
    if (!in.read(reinterpret_cast<char*>(data),std::streamsize(size))) throw std::runtime_error("Truncated native 3D asset");
}
template<class T> void read(std::istream& in,T& object) {
    readBytes(in,&object,sizeof(object));
}
std::ifstream openAsset(const std::filesystem::path& path,const char* expected) {
    std::ifstream file(path,std::ios::binary);
    char tag[4]{};
    if (!file.read(tag,4) || std::memcmp(tag,expected,4)!=0)
        throw std::runtime_error("Missing or invalid cities/"+path.filename().string());
    return file;
}
void immutable(ID3D11Device* device, UINT size, UINT bind,const void* bytes,ID3D11Buffer** result) {
    D3D11_BUFFER_DESC desc{};
    desc.ByteWidth=size;desc.Usage=D3D11_USAGE_IMMUTABLE;desc.BindFlags=bind;
    D3D11_SUBRESOURCE_DATA data{bytes,0,0};
    check_hresult(device->CreateBuffer(&desc,&data,result));
}
}

// Build scenery once, before uploading the district. Static shadows, reflections,
// the light cache and facility clearance then see exactly the same geometry.
struct CityScene::Streets {
    struct Point {
        float x,y,z;
        Point operator+(Point p) const {return {x+p.x,y+p.y,z+p.z};}
        Point operator-(Point p) const {return {x-p.x,y-p.y,z-p.z};}
        Point operator*(float k) const {return {k*x,k*y,k*z};}
        float length() const {return std::sqrt(x*x+y*y+z*z);}
        Point cross(Point p) const {return {y*p.z-z*p.y,z*p.x-x*p.z,x*p.y-y*p.x};}
        Point at(float h) const {return {x,h,z};}
    };
    std::vector<Vertex> points;
    std::vector<UINT16> indices;
    UINT seed=0;
    std::wstring_view city;
    const StreetPlan& plan;
    Streets(std::wstring_view name,const StreetPlan& p):city(name),plan(p) {}
    enum Surface { Building, Slate, Machinery, Foliage, Timber, Stone, Lantern,
                   Fender, Glass, Enamel, Canvas, Crate, Bumper, FinishCount };

    // District meshes have no authored UVs. Pack physical dimensions in 1/16
    // units alongside face coordinates and material for CityVS to unpack.
    static float pack(UINT code,float extent,float uv) {
        return code*1024.f+std::clamp(std::round(extent*16.f),1.f,1023.f)+.9f*uv;
    }
    static UINT lotHash(Point center) {
        // Stable variation from board coordinates, independent of game RNG.
        UINT hash=UINT(std::lround(center.x*128))*0x85ebca6bu ^ UINT(std::lround(center.z*128))*0xc2b2ae35u;
        return hash^(hash>>16);
    }
    // Build the standing positions once, against the actual remeshed lots.
    // A scanline mask handles both concave outlines and separate islands.
    // These coordinates never enter the order history or the light cache.
    static void positions(DistrictMesh& mesh,const District& district,const StreetPlan& streetMap) {
        constexpr float unit=.28f;
        float left=120,top=120,right=-120,bottom=-120;
        for (const auto& loop:district.contours) for (auto p:loop) {
            left=std::min(left,p.x);right=std::max(right,p.x);
            top=std::min(top,p.y);bottom=std::max(bottom,p.y);
        }
        const int cols=int((right-left)/unit)+3,rows=int((bottom-top)/unit)+3;
        if (cols<3 || rows<3 || cols>1024 || rows>1024)
            throw std::runtime_error("Invalid street grid bounds");
        std::vector<BYTE> mask(cols*rows);
        std::vector<float> cuts;
        for (int z=1;z<rows-1;++z) {
            float y=top+(z-1)*unit;
            cuts.clear();
            for (const auto& loop:district.contours) {
                auto a=loop.back();
                for (auto b:loop) {
                    if ((a.y>y)!=(b.y>y)) cuts.push_back(a.x+(y-a.y)*(b.x-a.x)/(b.y-a.y));
                    a=b;
                }
            }
            std::sort(cuts.begin(),cuts.end());
            for (size_t i=1;i<cuts.size();i+=2) {
                int l=std::max(1,1+int(std::ceil((cuts[i-1]-left)/unit)));
                int r=std::min(cols-2,1+int((cuts[i]-left)/unit));
                for (int x=l;x<=r;++x) mask[z*cols+x]=1;
            }
        }
        const auto origin=mesh.anchor;
        for (const auto& part:mesh.pieces) {
            auto vertex=[&](size_t k) {
                auto p=part.points[part.triangles[k]].position;
                return Point{p[0]+part.pivot[0],p[1]+part.pivot[1],p[2]+part.pivot[2]};
            };
            for (size_t t=0;t<part.triangles.size();t+=3) {
                Point a=vertex(t),b=vertex(t+1),c=vertex(t+2);
                // Conservatively clear each triangle footprint, including
                // tree crowns, parked cars and the eaves above a sidewalk.
                int x0=std::max(1,1+int(std::ceil((std::min({a.x,b.x,c.x})-left-.19f)/unit)));
                int x1=std::min(cols-2,1+int((std::max({a.x,b.x,c.x})-left+.19f)/unit));
                int z0=std::max(1,1+int(std::ceil((std::min({a.z,b.z,c.z})-top-.19f)/unit)));
                int z1=std::min(rows-2,1+int((std::max({a.z,b.z,c.z})-top+.19f)/unit));
                for (int z=z0;z<=z1;++z) for (int x=x0;x<=x1;++x) mask[z*cols+x]|=2;
                const auto& v=part.points[part.triangles[t]];
                if (v.uv[0]<=0 || v.uv[0]>=1024 || v.normal[1]<.99f ||
                    t+5>=part.triangles.size() || part.triangles[t+3]!=part.triangles[t+2] ||
                    part.triangles[t+4]!=part.triangles[t+1] || (a-b).length()<.38f || (a-c).length()<.38f) continue;
                // Use the middle of a horizontal roof panel, clear of the
                // corner vent. Pitched roofs, equipment and props are skipped.
                Point center=(a+b+c+vertex(t+5))*.25f;
                mesh.roofSpots.push_back({center.x,center.y,center.z});
            }
        }
        auto proximity=[origin](const std::array<float,3>& p) {
            return std::hypot(p[0]-origin.x,p[2]-origin.z)-.42f*p[1];
        };
        std::stable_sort(mesh.roofSpots.begin(),mesh.roofSpots.end(),
                         [&](const auto& a,const auto& b){return proximity(a)<proximity(b);});

        struct Site {float priority;int id;};
        std::vector<Site> sites;
        for (int z=1;z<rows-1;++z) for (int x=1;x<cols-1;++x) {
            int id=z*cols+x;
            if (mask[id]!=1 || !(mask[id-1]&mask[id+1]&mask[id-cols]&mask[id+cols]&1)) continue;
            Point p{left+(x-1)*unit,0,top+(z-1)*unit};
            auto cell=streetMap.sample(p.x,p.z);
            float dist=std::hypot(p.x-origin.x,p.z-origin.z);
            // Gather in small groups along several roads around the badge.
            // Keep the centre for overflow in the smallest districts.
            float cost=std::clamp(cell.curb()+.12f,0.f,1.7f)*2.7f;
            if (cell.plaza()<0) cost=std::min(cost,.4f);
            float mix=(lotHash(p)%101)*.016f;
            sites.push_back({dist+cost+mix+(dist<1.85f?100:0),id});
        }
        std::sort(sites.begin(),sites.end(),[](Site a,Site b){
            return a.priority==b.priority?a.id<b.id:a.priority<b.priority;
        });
        for (int step:{3,2}) for (auto candidate:sites) {
            if (mesh.streetSpots.size()>=384) return;
            int x=candidate.id%cols,z=candidate.id/cols;
            bool available=true;
            for (int dz=1-step;dz<step && available;++dz) for (int dx=1-step;dx<step;++dx) {
                int i=x+dx,j=z+dz;
                if (i>=0 && j>=0 && i<cols && j<rows && (mask[j*cols+i]&4)) {available=false;break;}
            }
            if (available) {
                mask[candidate.id]|=4;
                mesh.streetSpots.push_back({left+(x-1)*unit,top+(z-1)*unit});
            }
        }
    }
    void face(Surface tag,Point a,Point b,Point c,Point d,bool triangle=false) {
        Point u=b-a,v=c-a;
        Point normal=u.cross(v);
        normal=normal*(1/std::max(normal.length(),.000001f));
        UINT base=UINT(points.size());
        float width=u.length(),height=v.length();
        auto emit=[&](Point p,float x,float y) {
            points.push_back({{p.x,p.y,p.z},{normal.x,normal.y,normal.z},
                              {pack(tag,width,x),pack(seed,height,y)}});
            indices.push_back(UINT16(points.size()-1));
        };
        emit(a,0,0);emit(b,1,0);emit(c,triangle?.5f:0.f,1);
        if (!triangle) {
            indices.push_back(UINT16(base+2));indices.push_back(UINT16(base+1));
            emit(d,1,1);
        }
    }
    bool warehouse(const Vertex* v,const UINT16* tri) {
        // Port Meridian has six-sided pier lots, two curved ends and a
        // radial centreline. Use the existing midpoint of each end as a ridge.
        for (int j=0;j<6;++j) {
            int a=7+4*j;
            const int bay[]={0,1+(j+1)%6,1+j,a,a+1,a+2,a,a+2,a+3};
            for (int k=0;k<9;++k) if (tri[j*9+k]!=tri[0]+bay[k]) return false;
        }
        UINT hash=lotHash({v->position[0],0,v->position[2]});
        seed=hash%4==0?((hash>>8)%10):10+((hash>>8)%6);
        float h=v->position[1]*.78f;
        bool pitched=hash%5<3;
        float eave=pitched?h-std::min(.82f,.41f*h):h;
        Point p[6]{};
        for (int j=0;j<6;++j) {
            auto a=v[j+1].position;
            p[j]={.77f*a[0]+.23f*v->position[0],eave,.77f*a[2]+.23f*v->position[2]};
        }
        // Keep a few wharves open as tree-lined yards. All sit within the
        // old radial parcel, even on the narrowest ring.
        float breadth=(p[0]-p[2]).length(),depth=(p[1]-p[4]).length();
        if (publicLot(p,6,(p[1]+p[4])*.5f,hash,std::min(breadth,depth))) return true;
        if (hash%9==1 && std::min(breadth,depth)>1.25f) {
            float r=.28f*std::min(breadth,depth);
            Point mid=(p[1]+p[4])*.5f;
            Point along=(p[4]-p[1])*.18f;
            elm(mid-along,r,r*2.9f);
            fir(mid+along,r*.92f,r*3.6f);
            return true;
        }
        for (int j=0;j<6;++j) {
            Point a=p[(j+1)%6],b=p[j];
            face(Building,a.at(0),b.at(0),a,b);
        }
        if (pitched) for (int j:{1,4}) {
            Point tip=p[j].at(h);
            face(Building,p[j+1],p[j],tip,{},true);
            face(Building,p[j],p[j-1],tip,{},true);
        }
        face(pitched?Slate:Building,p[0],p[5],p[1].at(h),p[4].at(h));
        face(pitched?Slate:Building,p[3],p[2],p[4].at(h),p[1].at(h));
        if (breadth>1.6f && depth>2.f && hash%5<3) {
            const float r=std::min(.43f,breadth*.12f);
            stack(p[1],(p[4]-p[1])*(r/depth),(p[2]-p[0])*(r/breadth),
                  eave,h+r*(pitched?2.6f:.78f));
        }
        return true;
    }
    void post(Point center,float radius,float height,Surface type=Timber) {
        Point x{radius,0,0},z{0,0,radius};
        Point foot[]={center-x-z,center-x+z,center+x+z,center+x-z};
        for (int j=0;j<4;++j) {
            Point a=foot[j],b=foot[(j+1)%4];
            face(type,a.at(0),b.at(0),a.at(height),b.at(height));
        }
    }
    void fir(Point center,float radius,float height) {
        post(center,.108f*radius,height*.66f);
        constexpr Point ring[]={{1,0,0},{.309f,0,-.951f},{-.809f,0,-.588f},
                                 {-.809f,0,.588f},{.309f,0,.951f}};
        for (int tier=0;tier<3;++tier) {
            float r=radius*(tier==0?1.f:tier==1?-.79f:.55f);
            Point tip=center.at(height*(.66f+.17f*tier));
            Point base=center.at(height*(.15f+.21f*tier));
            for (int j=0;j<5;++j)
                face(Foliage,base+ring[j]*r,base+ring[(j+1)%5]*r,tip,{},true);
        }
    }
    // A spreading, irregular crown with a lit upper surface and shaded
    // underskirt. Each layer is opaque geometry in both lighting paths.
    void crown(Point center,float r,float h,float turn) {
        Point outer[7]{},upper[7]{};
        for (int j=0;j<7;++j) {
            float a=turn+j*.897598f;
            Point d={std::cos(a)*r,0,std::sin(a)*r};
            outer[j]=center.at(h-.95f*r+(j%3)*.11f*r)+d*(j%2?.84f:1.f);
            upper[j]=center.at(h-(j%2?.31f:.18f)*r)+d*(j%3?.69f:.55f);
        }
        for (int j=0;j<7;++j) {
            int k=(j+1)%7;
            face(Foliage,outer[k],outer[j],upper[k],upper[j]);
            face(Foliage,upper[k],upper[j],center.at(h),{},true);
            face(Foliage,outer[j],outer[k],center.at(h-r*1.45f),{},true);
        }
    }
    void elm(Point center,float radius,float height) {
        post(center,.107f*radius,height-.57f*radius);
        float a=.82f*seed;
        crown(center,radius,height,a);
        for(int j=0;j<(seed%3==0?1:2);++j) {
            float b=a+2.63f*j;
            Point limb={std::cos(b)*.63f*radius,0,std::sin(b)*.63f*radius};
            crown(center+limb,radius*(j?.58f:.74f),height-(j?.66f:.37f)*radius,b+.71f);
        }
    }
    void tree(Point p,float r,UINT hash) {
        seed=(hash>>15)&15;
        float h=r*(2.26f+.10f*(hash%6));
        if (hash%5==1) fir(p,r*.85f,h*1.23f);
        else elm(p,r,h);
    }
    void lamp(Point p,float scale) {
        float h=.73f*scale,w=.059f*scale;
        post(p,.026f*scale,h,Stone);
        Point x{w,0,0},z{0,0,w};
        Point rim[]={p-x-z,p-x+z,p+x+z,p+x-z};
        for(int j=0;j<4;++j) {
            Point a=rim[j],b=rim[(j+1)%4];
            face(Lantern,a.at(h),b.at(h),a.at(h+2*w),b.at(h+2*w));
            face(Stone,a.at(h+2*w),b.at(h+2*w),p.at(h+3.1f*w),{},true);
        }
    }
    void bench(Point p,Point u,Point v,float scale) {
        u=u*(.31f*scale);v=v*(.087f*scale);
        Point base=p.at(.105f*scale);
        Point a=base-u-v,b=base+u-v,c=base-u+v,d=base+u+v;
        face(Timber,a,b,c,d);
        face(Timber,c,d,c.at(.26f*scale),d.at(.26f*scale));
        for (float sign:{-.76f,.76f}) {
            Point end=base+u*sign;
            face(Stone,(end-v).at(0),(end+v).at(0),end-v,end+v);
        }
    }
    // Group all prop faces into the ordinary district batch. Shared columns
    // let the same facility clearance pass remove a complete prop in one go.
    void shell(Point p,Point u,Point v,float bottom,float top,float taper,
               Surface side,Surface end,Surface lid) {
        Point ring[]={p-u-v,p-u+v,p+u+v,p+u-v},cap[4];
        for (int j=0;j<4;++j) cap[j]=(p+(ring[j]-p)*taper).at(top);
        for (int j=0;j<4;++j) {
            int k=(j+1)%4;
            face(j%2?side:end,ring[j].at(bottom),ring[k].at(bottom),cap[j],cap[k]);
        }
        face(lid,cap[0],cap[1],cap[3],cap[2]);
    }
    // A short wheelbase, inset windscreen and a printed body. The centre
    // of the nearest curb gives a consistent heading even on curved roads.
    void parked(Point p,Point u,Point v,float s,UINT hash) {
        bool van=(hash>>10)%4==0;
        seed=(hash>>7)&15;
        if (!van && hash%4==0) seed=city==L"NewYork"?0:city==L"London"?1:seed;
        u=u*(.54f*s);v=v*(.224f*s);
        Point rim[]={p-u-v,p-u+v,p+u+v,p+u-v};
        Point roof[4];
        float h=(van?.40f:.316f)*s;
        for (int j=0;j<4;++j) {
            float end=j<2?-1.f:1.f;
            float extent=van?(j<2?.88f:.64f):.58f;
            roof[j]=(p+u*(end*extent)+v*(j==1 || j==2?.86f:-.86f)).at(h);
        }
        for (int j=0;j<4;++j) {
            int k=(j+1)%4;
            Point a=rim[j].at(.192f*s),b=rim[k].at(.192f*s);
            face(j%2?Fender:Bumper,rim[j].at(0),rim[k].at(0),a,b);
            face(Glass,a,b,roof[j],roof[k]);
        }
        face(Enamel,roof[0],roof[1],roof[3],roof[2]);
    }
    void market(Point p,Point u,Point v,float s,UINT hash) {
        seed=(hash>>9)&15;
        u=u*(.37f*s);v=v*(.255f*s);
        shell(p,u,v,0,.30f*s,1,Enamel,Enamel,Timber);
        shell(p,u,v,.30f*s,.62f*s,1,Glass,Glass,Stone);
        // Both canopy halves run down to the shop corners. Keep the
        // ridge and trim as separate lit planes in the dusk pass.
        Point l=(p-u).at(.80f*s),r=(p+u).at(.80f*s);
        for (float side:{-1.f,1.f}) {
            Point a=(p-u+v*side).at(.62f*s),b=(p+u+v*side).at(.62f*s);
            if (side>0) face(Canvas,a,b,l,r);
            else face(Canvas,b,a,r,l);
            face(Canvas,a.at(.535f*s),b.at(.535f*s),a,b);
        }
        for (float side:{-1.f,1.f}) {
            Point end=p+u*side;
            face(Enamel,(end-v*side).at(.62f*s),(end+v*side).at(.62f*s),end.at(.80f*s),{},true);
        }
    }
    void streetFurniture(Point center,const Point* corners,float size,float scale,UINT hash) {
        auto edge=[&](float dx,float dz){return plan.sample(center.x+dx,center.z+dz).curb();};
        Point v{edge(.19f,0)-edge(-.19f,0),0,edge(0,.19f)-edge(0,-.19f)};
        if (v.length()<.10f) v=(corners[1]-corners[0]).at(0);
        v=v*(1/std::max(.001f,v.length()));
        Point u{v.z,0,-v.x};
        float s=std::clamp(size*.96f,.68f*scale,1.16f*scale);
        seed=(hash>>9)&15;
        UINT style=(hash>>15)%12;
        if (size<.49f*scale) {
            if (hash%3==1) lamp(center,scale);
        } else if (city==L"PortMeridian" && style<3) {
            shell(center,u*(.36f*s),v*(.212f*s),0,.42f*s,1,Crate,Crate,Enamel);
        } else if (style<6) {
            parked(center,u,v,s,hash);
        } else if (style<8) {
            market(center,u,v,s,hash);
        } else if (style==8) {
            shell(center,u*(.22f*s),v*(.22f*s),0,.42f*s,1,Crate,Crate,Enamel);
        } else if (style==9) {
            lamp(center,scale);
        } else if (style==10) {
            bench(center,u,v,scale);
        }
    }
    // Reserve full lots that meet an avenue, a park or an intersection.
    // A tree can overhang the walk, but its trunk must remain off the road.
    bool publicLot(const Point* p,int n,Point center,UINT hash,float size) {
        auto ground=plan.sample(center.x,center.z);
        float scale=city==L"PortMeridian"?1.62f:1.f;
        float walk=.30f*scale;
        auto reserved=[&](Point q) {
            auto site=plan.sample(q.x,q.z);
            return site.curb()<walk || site.plaza()<.02f || site.green()<.03f;
        };
        bool open=reserved(center);
        float reach=city==L"PortMeridian"?1.f:.84f;
        for (int j=0;j<n && !open;++j) {
            Point a=p[j],b=p[(j+1)%n];
            int steps=1+int((b-a).length()*2.4f);
            for (int t=0;t<steps && !open;++t)
                open=reserved(center+((a-center)+(b-a)*(float(t)/steps))*reach);
        }
        if (!open) {
            // A few whole building parcels become café stands, deliveries
            // and parking bays, leaving the arterial roads free for movement.
            if ((hash>>5)%7!=1) return false;
            streetFurniture(center,p,size,scale,hash);
            return true;
        }
        float r=std::clamp(size*.65f,.36f*scale,.60f*scale);
        float green=ground.green(),plaza=ground.plaza();
        if (ground.curb()<walk+.10f || plaza<-.26f*scale) {
            if (ground.curb()>.063f*scale && plaza>-.14f && hash%6==1)
                lamp(center,scale);
            return true;
        }
        if (green<.38f && green>-.98f*scale && hash%4!=0) {
            tree(center,r,hash);
        } else if (green<-.98f*scale) {
            if (hash%9==2) tree(center,r,hash);
        } else if (plaza<.46f && hash%3==1) {
            auto u=(p[1]-p[0]).at(0);
            u=u*(1/std::max(.01f,u.length()));
            bench(center,u,{-u.z,0,u.x},scale);
        } else if (ground.curb()<1.18f*scale && hash%10<4) {
            tree(center,r*.86f,hash);
        } else if (ground.curb()>.44f*scale && plaza>.22f && hash%10!=9) {
            streetFurniture(center,p,size,scale,hash);
        } else if (hash%4==1) {
            lamp(center,scale);
        }
        return true;
    }
    // A stack or roof vent starts on a corner already in the mesh. Keeping
    // that shared column lets the clearance pass remove the entire building.
    void stack(Point corner,Point u,Point w,float bottom,float top) {
        Point p[]={corner,corner+u,corner+u+w,corner+w};
        for (int j=0;j<4;++j) {
            Point a=p[j],b=p[(j+1)%4];
            face(Machinery,a.at(bottom),b.at(bottom),a.at(top),b.at(top));
        }
        face(Machinery,p[0].at(top),p[1].at(top),p[3].at(top),p[2].at(top));
    }
    // Corner shops have clipped lots with a fan on top and one quad for
    // each wall. Only accept a complete, convex, ground-based extrusion.
    size_t cornerLot(const Vertex* v,size_t vertices,const UINT16* tri,size_t remaining) {
        size_t n=0;
        float h=v->position[1];
        // The ordinary Manhattan lots use the same fan and wall topology
        // as the lower houses, but rise up to 4.8 city units.
        if (h<.24f || h>(city==L"NewYork"?4.81f:3.99f)) return 0;
        while (n<vertices && n<=6 && v[n].normal[1]>.99f && std::abs(v[n].position[1]-h)<.01f) ++n;
        if (n<3 || n>6 || vertices<5*n || remaining<9*n-6) return 0;
        Point p[6]{},center{};
        for (size_t j=0;j<n;++j) {
            size_t id=j==0?0:j==n-1?1:j+1;
            const auto& a=v[id].position;
            p[j]={a[0],h,a[2]};
            center=center+p[j];
            if (j>=2) {
                auto t=tri+3*(j-2);
                // Four-corner lots can use a cyclic permutation on the
                // second triangle. In either order the diagonal is 1 to 2.
                bool alternate=j==3 && n==4 && t[0]==tri[0]+3 && t[1]==tri[0]+1 && t[2]==tri[0]+2;
                if (!alternate && (t[0]!=tri[0]+(j==2?0:j-1) || t[1]!=tri[0]+j || t[2]!=tri[0]+1)) return 0;
            }
            constexpr int quad[]={0,2,1,3,1,2};
            for (int k=0;k<6;++k)
                if (tri[3*(n-2)+6*j+k]!=tri[0]+n+4*j+quad[k]) return 0;
            // Both base-first and eave-first vertex order occur in the
            // supplied maps. Require the same bottom and top in both cases.
            bool baseFirst=v[n+4*j].position[1]<.1f;
            for (int k=0;k<4;++k) {
                auto& wall=v[n+4*j+k];
                if (std::abs(wall.normal[1])>.05f ||
                    std::abs(wall.position[1]-((k<2)==baseFirst?0:h))>.09f) return 0;
            }
        }
        center=center*(1.f/float(n));
        for (size_t j=0;j<n;++j) {
            Point a=p[j],b=p[(j+1)%n],c=p[(j+2)%n];
            if ((b-a).cross(c-b).y<=.0001f) return 0;
        }
        UINT hash=lotHash(center);
        if (publicLot(p,int(n),center,hash,.74f)) return 9*n-6;
        seed=(hash>>10)&15;
        float area=0,perimeter=0;
        for(size_t j=0;j<n;++j) {
            Point u=p[j]-center,w=p[(j+1)%n]-center;
            area+=u.cross(w).y;
            perimeter+=(w-u).length();
        }
        if (area<.25f*perimeter && n<=4) {
            if (hash%3) tree(center,.34f,hash);
            return 9*n-6;
        }
        bool tower=h>4.f;
        h=std::min(h*(.61f+.043f*(seed%4)),(tower?7.2f:4.7f)*area/perimeter);
        float eave=h-std::min(.24f,h*.26f);
        for (size_t j=0;j<n;++j) {
            Point a=(center+(p[j]-center)*.745f).at(eave);
            Point b=(center+(p[(j+1)%n]-center)*.745f).at(eave);
            face(Building,a.at(0),b.at(0),a,b);
            face(Slate,a,b,center.at(h),{},true);
        }
        return 9*n-6;
    }
    bool parcel(const Vertex* v,const UINT16* tri) {
        // Only replace complete extrusions (one roof and four independent
        // walls). Leave clipped corners to cornerLot and retain landmarks.
        for (int k=0;k<5;++k) {
            constexpr int quad[]={0,2,1,3,1,2};
            for (int j=0;j<6;++j) if (tri[6*k+j]!=tri[0]+4*k+quad[j]) return false;
        }
        float h=v[0].position[1];
        if (!(h>.4f && h<(city==L"NewYork"?4.81f:4.f))) return false;
        Point p[4]{};
        constexpr int order[]={0,2,3,1};
        for (int j=0;j<4;++j) {
            auto a=v[order[j]].position;
            if (v[j].normal[1]<.99f || std::abs(a[1]-h)>.01f) return false;
            p[j]={a[0],h,a[2]};
        }
        for (int j=4;j<20;++j) {
            float y=v[j].position[1];
            if (std::abs(v[j].normal[1])>.05f || std::min(std::abs(y),std::abs(y-h))>.08f) return false;
        }
        Point u=p[1]-p[0],w=p[3]-p[0];
        float width=std::min(u.length(),w.length());
        if (!(width>.24f && u.cross(w).y>.94f*u.length()*w.length() &&
              (p[2]-p[3]-u).length()<.32f*width)) return false;
        if (u.length()<w.length()) std::rotate(p,p+1,p+4);
        Point center=(p[0]+p[1]+p[2]+p[3])*.25f;
        UINT hash=lotHash(center);
        if (publicLot(p,4,center,hash,width)) return true;
        // Different cities favour different trades and rooflines. Keep some
        // exceptions on every street and keep the same lot through replays.
        bool industrial=city==L"NewYork" || city==L"Hamburg";
        bool mansards=city==L"Paris";
        seed=(hash>>8)&15;
        if ((hash>>16)%10<4) {
            UINT group=mansards || city==L"Shanghai"?5:industrial?10:0;
            seed=group+(hash>>20)%5;
        }
        int style=hash%100;
        if (width<.40f || (style<18 && width>.47f && h<2.5f)) {
            tree(center,std::clamp(width*.59f,.33f,.57f),hash);
            return true;
        }
        // Leave a lane between the old lots, and expose the ground floor
        // through gaps between lower houses. Authored landmarks stay intact.
        float setback=.64f+.021f*(seed%5);
        if (h>4.f) h=std::min(h*(.64f+.042f*((hash>>12)%6)),width*3.55f);
        else h=std::min(h*(.51f+.043f*((hash>>12)%6)),width*2.45f);
        center.y=h;
        for (auto& a:p) a=center+(a-center).at(0)*setback;
        width*=setback;
        bool pitch=style<(industrial?43:58) && h<2.28f;
        bool hip=!pitch && (mansards?style<89:style<74);
        bool terrace=!pitch && !hip && h>1.8f && style>89;
        float eave=h-std::min(h*.36f,width*(pitch?.46f:hip?.41f:terrace?.36f:0));
        for (auto& a:p) a.y=eave;
        for (int j=0;j<4;++j) {
            Point a=p[j],b=p[(j+1)%4];
            face(Building,a.at(0),b.at(0),a,b);
        }
        if (pitch) {
            Point left=((p[0]+p[3])*.5f).at(h),right=((p[1]+p[2])*.5f).at(h);
            face(Slate,p[0],p[1],left,right);
            face(Slate,p[2],p[3],right,left);
            face(Building,p[1],p[2],right,{},true);
            face(Building,p[3],p[0],left,{},true);
            if (width>.45f && seed%3!=1)
                stack(left,(p[1]-p[0])*.13f,(p[3]-p[0])*.19f,eave,h+width*.28f);
        } else if (hip) {
            Point cap[4]{};
            for (int j=0;j<4;++j)
                cap[j]=center+(p[j]-center).at(0)*(mansards?.72f:.60f);
            for (int j=0;j<4;++j) {
                int k=(j+1)%4;
                face(Slate,p[j],p[k],cap[j],cap[k]);
            }
            face(Building,cap[0],cap[1],cap[3],cap[2]);
        } else if (terrace) {
            Point box[4]{};
            for (int j=0;j<4;++j) box[j]=center+(p[j]-center).at(0)*.57f;
            for (int j=0;j<4;++j) {
                int k=(j+1)%4;
                Point a=box[j].at(eave),b=box[k].at(eave);
                face(Building,p[j],p[k],a,b);
                face(Machinery,a,b,box[j],box[k]);
            }
            face(Machinery,box[0],box[1],box[3],box[2]);
        } else {
            face(Building,p[0],p[1],p[3],p[2]);
            if (width>.48f && seed%3)
                stack(p[0],(p[1]-p[0])*.32f,(p[3]-p[0])*.33f,h,h+.19f*width);
        }
        return true;
    }
    // The expedition generator uses five quads per storey. Rebase each
    // district before consulting the road grid, keep complete stepped roof
    // stacks together and give every wall the same packed materials as
    // legacy cities. Reserve a few parcels for street furniture.
    void skyline(std::vector<Vertex>& src,std::vector<UINT16>& triangles,float* pivot) {
        size_t levels=city==L"Oslo"?2:city==L"Tokyo"?3:4;
        if (src.size()%(20*levels) || 2*triangles.size()!=src.size()*3)
            throw std::runtime_error("Incomplete skyline block");
        auto point=[&](size_t id) {
            auto v=src[id].position;
            return Point{v[0]+pivot[0],v[1]+pivot[1],v[2]+pivot[2]};
        };
        for (size_t base=0;base<src.size();base+=20*levels) {
            Point p[]={point(base),point(base+1),point(base+2),point(base+3)};
            auto center=((p[0]+p[2])*.5f).at(0);
            UINT hash=lotHash(center);
            if (publicLot(p,4,center,hash,(p[0]-p[1]).length())) continue;
            seed=(hash>>8)&15;
            for (size_t level=0;level<levels;++level) {
                size_t start=base+level*20;
                auto roof=level==0 && levels>2?Slate:level>1?Machinery:Building;
                face(roof,point(start),point(start+1),point(start+3),point(start+2));
                for (size_t wall=0;wall<4;wall++) {
                    size_t first=start+4+4*wall;
                    auto tag=!level?Building:(levels==2 || level==1)?Slate:Machinery;
                    face(tag,point(first),point(first+1),point(first+3),point(first+2));
                }
            }
        }
        if (points.empty() || points.size()>UINT16_MAX) throw std::runtime_error("Invalid skyline district");
        std::fill_n(pivot,3,0.f);
        src.swap(points);triangles.swap(indices);
    }
    void finish(std::vector<Vertex>& src,std::vector<UINT16>& triangles) {
        std::vector<UINT16> mapped(src.size(),UINT16_MAX);
        points.reserve(src.size()*5/4);
        indices.reserve(triangles.size()*5/4);
        for (size_t t=0;t<triangles.size();) {
            size_t base=triangles[t];
            if (t+30<=triangles.size() && base+20<=src.size() && parcel(&src[base],&triangles[t])) {
                t+=30;
            } else if (t+54<=triangles.size() && base+31<=src.size() && warehouse(&src[base],&triangles[t])) {
                t+=54;
            } else if (auto consumed=cornerLot(&src[base],src.size()-base,&triangles[t],triangles.size()-t)) {
                t+=consumed;
            } else for (int j=0;j<3;++j) {
                UINT16 i=triangles[t++];
                if (mapped[i]==UINT16_MAX) {
                    mapped[i]=UINT16(points.size());
                    points.push_back(src[i]);
                }
                indices.push_back(mapped[i]);
            }
            if (points.size()>UINT16_MAX) return; // keep original 16-bit mesh
        }
        src.swap(points);
        triangles.swap(indices);
    }
};

std::vector<CityScene::Part> CityScene::parts(ID3D11Device* device,std::istream& file,Mesh type,
                                             std::wstring_view city,const StreetPlan* plan) {
    UINT count;
    read(file,count);
    if (!count || count>64) throw std::runtime_error("Invalid city mesh group");
    std::vector<Part> parts(count);
    for (auto& part:parts) {
        UINT vertices=0;
        read(file,vertices);read(file,part.count);read(file,part.pivot);
        if (!vertices || vertices>65535 || !part.count || part.count>1000000 || part.count%3)
            throw std::runtime_error("Invalid city vertex count");
        std::vector<Vertex> points(vertices);
        std::vector<UINT16> indices(part.count);
        readBytes(file,points.data(),vertices*sizeof(Vertex));
        // Bound every yaw and dish angle, including the projected shadow. Only
        // moving pieces of the tower (after the static base) need this bound.
        if (type==Mesh::Tower && &part!=parts.data()) for (const auto& point:points) {
            float radius=std::hypot(point.position[0],point.position[2])+std::hypot(part.pivot[0],part.pivot[2]);
            dishReach=std::max(dishReach,radius+std::abs(point.position[1]+part.pivot[1]));
        }
        readBytes(file,indices.data(),part.count*sizeof(UINT16));
        if (*std::max_element(indices.begin(),indices.end())>=vertices)
            throw std::runtime_error("Invalid city triangle index");
        if (type==Mesh::District) {
            if (!plan) throw std::runtime_error("Missing street plan");
            Streets streets{city,*plan};
            if (city==L"Tokyo" || city==L"Dubai" || city==L"Oslo") streets.skyline(points,indices,part.pivot);
            else streets.finish(points,indices);
            vertices=UINT(points.size());
            part.count=UINT(indices.size());
        }
        immutable(device,UINT(vertices*sizeof(Vertex)),D3D11_BIND_VERTEX_BUFFER,points.data(),&part.vertices);
        immutable(device,UINT(part.count*sizeof(UINT16)),D3D11_BIND_INDEX_BUFFER,indices.data(),&part.indices);
        part.points=std::move(points);
        part.triangles=std::move(indices);
    }
    return parts;
}

void CityScene::loadModels(ID3D11Device* device,ID3D11DeviceContext* context,const std::filesystem::path& folder) {
    check_hresult(device->CreateVertexShader(cityVS,sizeof(cityVS),nullptr,&vs));
    check_hresult(device->CreatePixelShader(cityPS,sizeof(cityPS),nullptr,&ps));
    const D3D11_INPUT_ELEMENT_DESC inputs[]={
        {"POSITION",0,DXGI_FORMAT_R32G32B32_FLOAT,0,0,D3D11_INPUT_PER_VERTEX_DATA,0},
        {"NORMAL",0,DXGI_FORMAT_R32G32B32_FLOAT,0,12,D3D11_INPUT_PER_VERTEX_DATA,0},
        {"TEXCOORD",0,DXGI_FORMAT_R32G32_FLOAT,0,24,D3D11_INPUT_PER_VERTEX_DATA,0}
    };
    check_hresult(device->CreateInputLayout(inputs,UINT(std::size(inputs)),cityVS,sizeof(cityVS),&layout));
    D3D11_BUFFER_DESC buffer{};
    buffer.ByteWidth=sizeof(Params);buffer.BindFlags=D3D11_BIND_CONSTANT_BUFFER;
    buffer.Usage=D3D11_USAGE_DYNAMIC;buffer.CPUAccessFlags=D3D11_CPU_ACCESS_WRITE;
    check_hresult(device->CreateBuffer(&buffer,nullptr,&constants));
    check_hresult(device->CreateVertexShader(plumeVS,sizeof(plumeVS),nullptr,&cloudVS));
    check_hresult(device->CreatePixelShader(plumePS,sizeof(plumePS),nullptr,&cloudPS));
    buffer.ByteWidth=sizeof(Plume);
    check_hresult(device->CreateBuffer(&buffer,nullptr,&cloudParams));
    D3D11_DEPTH_STENCIL_DESC depth{};
    depth.DepthEnable=TRUE;
    depth.DepthWriteMask=D3D11_DEPTH_WRITE_MASK_ZERO;
    depth.DepthFunc=D3D11_COMPARISON_LESS_EQUAL;
    check_hresult(device->CreateDepthStencilState(&depth,&readDepth));
    std::array<BYTE,32*32*32> tile{};
    UINT seed=127;
    for (auto& v:tile) {
        seed=1664525u*seed+1013904223u;
        v=BYTE(seed>>24);
    }
    D3D11_TEXTURE3D_DESC volume{32,32,32,1,DXGI_FORMAT_R8_UNORM,D3D11_USAGE_IMMUTABLE,D3D11_BIND_SHADER_RESOURCE};
    D3D11_SUBRESOURCE_DATA bytes{tile.data(),32,32*32};
    Ptr<ID3D11Texture3D> texture;
    check_hresult(device->CreateTexture3D(&volume,&bytes,&texture));
    check_hresult(device->CreateShaderResourceView(texture.Get(),nullptr,&noise));
    D3D11_SAMPLER_DESC desc{};
    desc.Filter=D3D11_FILTER_ANISOTROPIC;desc.MaxAnisotropy=8;
    desc.AddressU=desc.AddressV=desc.AddressW=D3D11_TEXTURE_ADDRESS_WRAP;
    desc.ComparisonFunc=D3D11_COMPARISON_NEVER;desc.MaxLOD=D3D11_FLOAT32_MAX;
    check_hresult(device->CreateSamplerState(&desc,&filter));
    desc.Filter=D3D11_FILTER_MIN_MAG_MIP_LINEAR;
    check_hresult(device->CreateSamplerState(&desc,&linearWrap));
    assetRoot=folder;
    const wchar_t* names[]={L"MilitaryBase.png",L"BroadcastTower.png",L"MissileBase.png",L"TownHall.png"};
    auto in=openAsset(folder/L"facilities.bin","FAC1");
    for (size_t i=0;i<models.size();++i) {
        auto& model=models[i];
        read(in,model.size);
        if (!(model.size.radius>0 && model.size.radius<32 && model.size.height>0 && model.size.height<32))
            throw std::runtime_error("Invalid facility bounds");
        model.pieces=parts(device,in,i==1?Mesh::Tower:Mesh::Model);
        model.image=material(device,context,names[i],1024,1024);
        if (i==1) {
            if (model.pieces.size()!=3) throw std::runtime_error("Missing broadcast tower parts");
            read(in,rotation);
        }
    }
}

CityScene::Ptr<ID3D11ShaderResourceView> CityScene::material(ID3D11Device* device,ID3D11DeviceContext* context,
                                                            const wchar_t* file,UINT width,UINT height) {
        auto bitmap=decodeBitmap(assetRoot/file);
        UINT w=0,h=0;
        check_hresult(bitmap->GetSize(&w,&h));
        if (w!=width || h!=height) throw std::runtime_error("Invalid city texture size");
        std::vector<BYTE> pixels(size_t(w)*h*4);
        check_hresult(bitmap->CopyPixels(nullptr,w*4,UINT(pixels.size()),pixels.data()));
        D3D11_TEXTURE2D_DESC tex{};
        tex.Width=w;tex.Height=h;tex.ArraySize=tex.SampleDesc.Count=1;
        tex.Format=DXGI_FORMAT_B8G8R8A8_UNORM;
        tex.BindFlags=D3D11_BIND_RENDER_TARGET|D3D11_BIND_SHADER_RESOURCE;
        tex.MiscFlags=D3D11_RESOURCE_MISC_GENERATE_MIPS;
        Ptr<ID3D11Texture2D> texture;
        check_hresult(device->CreateTexture2D(&tex,nullptr,&texture));
        context->UpdateSubresource(texture.Get(),0,nullptr,pixels.data(),w*4,0);
        Ptr<ID3D11ShaderResourceView> image;
        check_hresult(device->CreateShaderResourceView(texture.Get(),nullptr,&image));
        context->GenerateMips(image.Get());
        return image;
}

void CityScene::loadMotion(ID3D11Device* device,ID3D11DeviceContext* context,CityFrame::Actor type) {
    struct Entry {const wchar_t* file;const char* tag;const wchar_t* image;UINT count,w,h;};
    constexpr Entry table[]={
        {L"landing.bin","LND1",L"Dropship.png",12,1024,1024},
        {L"relay.bin","RLY1",L"Relay.png",10,1024,1024},
        {L"flyover.bin","FLY1",L"Flyover.png",2,1024,1024},
        {L"walker.bin","ACT1",L"Walker.png",61,2048,1024},
        {L"cover.bin","ACT1",L"Cover.png",41,1024,1024},
        {L"orbital.bin","ACT1",L"Orbital.png",5,2048,2048}
    };
    static_assert(std::size(table)==CityFrame::ActorCount);
    const auto& e=table[type];
    auto input=openAsset(assetRoot/e.file,e.tag);
    Motion motion;
    motion.model.pieces=parts(device,input);
    UINT samples=0,rate=0;
    read(input,samples);read(input,rate);
    if (samples!=CityFrame::frames[type] || rate!=30 || motion.model.pieces.size()!=e.count)
        throw std::runtime_error("Unexpected actor animation");
    motion.poses.resize(samples*e.count);
    readBytes(input,motion.poses.data(),motion.poses.size()*sizeof(Pose));
    if (type>=CityFrame::Walker) {
        motion.surfaces.resize(e.count);
        readBytes(input,motion.surfaces.data(),e.count);
        const wchar_t* fx[]={L"Impact.png",L"Field.png",L"Pulse.png",L"Beam.png"};
        const UINT size[]={128,512,256,16};
        for (auto tag:motion.surfaces) {
            if (tag>=8) throw std::runtime_error("Invalid scene material");
            if (tag>=4 && !effects[tag-4]) effects[tag-4]=material(device,context,fx[tag-4],size[tag-4],size[tag-4]);
        }
    }
    if (input.peek()!=std::char_traits<char>::eof()) throw std::runtime_error("Invalid animation stream length");
    for (const auto& key:motion.poses) {
        float norm=0;
        for (float q:key.rotation) norm+=q*q;
        if (!(std::abs(norm-1)<.001f)) throw std::runtime_error("Invalid actor rotation");
        for (int j=0;j<3;++j) if (!(std::abs(key.position[j])<80 && key.scale[j]>=-.001f && key.scale[j]<4 &&
                                   ((type==CityFrame::Relay || type>=CityFrame::Walker) || key.scale[j]>0)))
            throw std::runtime_error("Invalid actor transform");
    }
    motion.model.image=material(device,context,e.image,e.w,e.h);
    // Keep local space vertices so moving opaque pieces can cast DXR shadows.
    animations[type]=std::move(motion);
}

void CityScene::setCity(ID3D11Device* device,ID3D11DeviceContext* context,
                        const std::filesystem::path& folder,const Board& board) {
    const auto name=board.cityKey();
    if (!vs) loadModels(device,context,folder);
    if (loaded==name) return;
    auto in=openAsset(folder/(name+L".bin"),"CTY1");
    UINT count=0;read(in,count);
    if (!count || count>64 || count!=board.districts.size()) throw std::runtime_error("Invalid city site count");
    StreetPlan plan(board);
    std::vector<DistrictMesh> groups(count);
    for (size_t i=0;i<groups.size();++i) {
        auto& group=groups[i];
        read(in,group.anchor);
        if (!(group.anchor.radius>0 && group.anchor.radius<120)) throw std::runtime_error("Invalid anchor");
        group.pieces=parts(device,in,Mesh::District,name,&plan);
        Streets::positions(group,board.districts[i],plan);
        // Bound the actual finished mesh, including props beyond the district
        // outline. Facility clearance only removes vertices from this box.
        for (const auto& p:group.pieces) for (const auto& v:p.points) {
            group.roof=std::max(group.roof,v.position[1]+p.pivot[1]);
            const float center[]={group.anchor.x,0,group.anchor.z};
            for (int j=0;j<3;++j) group.extent[j]=std::max(group.extent[j],
                std::abs(v.position[j]+p.pivot[j]-center[j]));
        }
    }
    // One immutable copy for the ground. Distance bands are sampled at
    // their original resolution, even during a close orbit.
    D3D11_TEXTURE2D_DESC desc{};
    desc.Width=desc.Height=StreetPlan::side;
    desc.Format=DXGI_FORMAT_R8G8B8A8_UNORM;
    desc.ArraySize=desc.SampleDesc.Count=desc.MipLevels=1;
    desc.Usage=D3D11_USAGE_IMMUTABLE;
    desc.BindFlags=D3D11_BIND_SHADER_RESOURCE;
    static_assert(sizeof(StreetPlan::Cell)==4);
    D3D11_SUBRESOURCE_DATA pixels{plan.grid.data(),4*StreetPlan::side,0};
    Ptr<ID3D11Texture2D> field;
    check_hresult(device->CreateTexture2D(&desc,&pixels,&field));
    Ptr<ID3D11ShaderResourceView> view;
    check_hresult(device->CreateShaderResourceView(field.Get(),nullptr,&view));
    paving=std::move(view);
    layoutCounts={plan.avenues,plan.lanes,plan.parks,plan.squares};
    blocks=std::move(groups);
    loaded=name;
}

float CityScene::fitScale(size_t i,UINT model) const {
    return std::min(1.f,.8f*anchor(i).radius/dimensions(model).radius);
}

std::vector<CityScene::Part> CityScene::aroundSite(ID3D11Device* device,size_t i,UINT model) const {
    // Decorative buildings share a district buffer. Weld coincident columns to
    // keep roofs, walls and UV seams together, then remove whole structures
    // touching the facility circle. This also preserves disconnected islands.
    const auto& group=blocks.at(i);
    auto center=group.anchor;
    float radius=dimensions(model).radius*fitScale(i,model)+std::min(.24f,.1f*center.radius);
    std::vector<Part> result;
    for (const auto& part:group.pieces) {
        std::vector<size_t> parent(part.points.size());
        std::iota(parent.begin(),parent.end(),size_t(0));
        auto root=[&](size_t n) {
            while (parent[n]!=n) {parent[n]=parent[parent[n]];n=parent[n];}
            return n;
        };
        std::map<std::pair<long,long>,size_t> corners;
        for (size_t v=0;v<part.points.size();++v) {
            const auto& p=part.points[v].position;
            auto key=std::make_pair(std::lround(p[0]*1000),std::lround(p[2]*1000));
            auto entry=corners.emplace(key,v);
            parent[v]=entry.first->second;
        }
        auto& idx=part.triangles;
        for (size_t t=0;t<idx.size();t+=3) {
            size_t a=root(idx[t]);
            parent[root(idx[t+1])]=a;
            parent[root(idx[t+2])]=a;
        }
        struct Box {float l=1e8f,r=-1e8f,t=1e8f,b=-1e8f;};
        std::vector<Box> bounds(parent.size());
        for (size_t v=0;v<part.points.size();++v) {
            auto& box=bounds[root(v)];
            const auto& p=part.points[v].position;
            float x=p[0]+part.pivot[0]-center.x,z=p[2]+part.pivot[2]-center.z;
            box.l=std::min(box.l,x);box.r=std::max(box.r,x);
            box.t=std::min(box.t,z);box.b=std::max(box.b,z);
        }
        Part kept{};
        std::copy_n(part.pivot,3,kept.pivot);
        std::vector<UINT16> remap(parent.size(),UINT16_MAX);
        for (size_t t=0;t<idx.size();t+=3) {
            auto box=bounds[root(idx[t])];
            float x=std::clamp(0.f,box.l,box.r),z=std::clamp(0.f,box.t,box.b);
            if (x*x+z*z<=radius*radius) continue;
            for (unsigned j=0;j<3;++j) {
                UINT16 vertex=idx[t+j];
                if (remap[vertex]==UINT16_MAX) {
                    remap[vertex]=UINT16(kept.points.size());
                    kept.points.push_back(part.points[vertex]);
                }
                kept.triangles.push_back(remap[vertex]);
            }
        }
        if (kept.triangles.empty()) continue;
        kept.count=UINT(kept.triangles.size());
        if (device) {
            immutable(device,UINT(kept.points.size()*sizeof(Vertex)),D3D11_BIND_VERTEX_BUFFER,kept.points.data(),&kept.vertices);
            immutable(device,UINT(kept.count*sizeof(UINT16)),D3D11_BIND_INDEX_BUFFER,kept.triangles.data(),&kept.indices);
        }
        result.push_back(std::move(kept));
    }
    return result;
}

void CityScene::prepareSites(ID3D11Device* device,const CityFrame& frame) {
    if (frame.landingSite>=0 && !frame.nuclearPreview && animations.at(frame.actor).poses.empty()) {
        Ptr<ID3D11DeviceContext> context;
        device->GetImmediateContext(&context);
        loadMotion(device,context.Get(),frame.actor);
    }
    for (size_t i=0;i<frame.count;++i) {
        auto& group=blocks.at(i);
        const auto& site=frame.sites[i];
        if (site.blocks!=CitySite::Fit || group.fitted==site.model) continue;
        group.around=aroundSite(device,i,site.model);
        group.fitted=site.model;
    }
}

void CityScene::checkSites(std::ostream& log) const {
    // The shader decodes size and material before interpolation. A triangle
    // with mismatched integer fields would change finish at a camera edge.
    std::array<size_t,Streets::FinishCount> finishes{};
    for (const auto& district:blocks) for (const auto& part:district.pieces) {
        for (size_t t=0;t<part.count;t+=3) {
            auto uv=part.points.at(part.triangles[t]).uv;
            for (int k=0;k<3;++k) {
                const auto& v=part.points.at(part.triangles[t+k]);
                if (!(v.uv[0]>=0 && v.uv[0]<1024*Streets::FinishCount && v.uv[1]>=0 && v.uv[1]<16384 &&
                      std::floor(uv[0])==std::floor(v.uv[0]) && std::floor(uv[1])==std::floor(v.uv[1])))
                    throw std::runtime_error("Inconsistent city material");
            }
            if (uv[0]>0) ++finishes[UINT(uv[0]/1024)];
        }
    }
    if (!paving || !layoutCounts[0] || !layoutCounts[1] || !layoutCounts[2] || !layoutCounts[3] ||
        !finishes[Streets::Foliage] || !finishes[Streets::Timber])
        throw std::runtime_error("Incomplete city landscaping");
    log<<winrt::to_string(loaded)<<" street plan: "<<layoutCounts[0]<<" avenues, "<<layoutCounts[1]
       <<" lanes, "<<layoutCounts[2]<<" greens, "<<layoutCounts[3]<<" squares.\n";
    if (!finishes[Streets::Building] || !finishes[Streets::Slate])
        throw std::runtime_error("Missing city surface details");
    log<<winrt::to_string(loaded)<<" mapped triangles: "<<finishes[Streets::Building]<<" building, "
       <<finishes[Streets::Slate]<<" pitched roof, "<<finishes[Streets::Machinery]<<" plant, "
       <<finishes[Streets::Foliage]<<" foliage.\n";
    size_t standing=0,roofs=0,roofless=0,smallest=384;
    for (const auto& district:blocks) {
        smallest=std::min(smallest,district.streetSpots.size());
        standing+=district.streetSpots.size();
        roofs+=district.roofSpots.size();
        roofless+=district.roofSpots.empty();
    }
    if (!smallest || !(finishes[Streets::Fender]+finishes[Streets::Canvas]+finishes[Streets::Crate]))
        throw std::runtime_error("Incomplete street scene");
    log<<winrt::to_string(loaded)<<" roadside props: "<<finishes[Streets::Fender]/4<<" parked vehicles, "
       <<finishes[Streets::Canvas]/8<<" market stalls, "<<finishes[Streets::Crate]/8<<" crates. "
       <<standing<<" ground spots (minimum "<<smallest<<"), "<<roofs<<" rooftops, "
       <<roofless<<(roofless==1?" district":" districts")<<" with ground only.\n";
    size_t retained=0,original=0;
    for (size_t i=0;i<count();++i) for (UINT model=1;model<=models.size();++model) {
        auto center=anchor(i);
        float r=dimensions(model).radius*fitScale(i,model);
        if (!(r>0 && r<=.81f*center.radius)) throw std::runtime_error("Facility outside district");
        for (auto& part:blocks[i].pieces) original+=part.count/3;
        for (auto& part:aroundSite(nullptr,i,model)) {
            retained+=part.count/3;
            for (size_t t=0;t<part.count;t+=3) {
                float x0=1e8f,x1=-1e8f,z0=1e8f,z1=-1e8f;
                for (int k=0;k<3;++k) {
                    auto& p=part.points.at(part.triangles[t+k]).position;
                    float x=p[0]+part.pivot[0],z=p[2]+part.pivot[2];
                    x0=std::min(x0,x);x1=std::max(x1,x);
                    z0=std::min(z0,z);z1=std::max(z1,z);
                }
                if (std::hypot(std::clamp(center.x,x0,x1)-center.x,std::clamp(center.z,z0,z1)-center.z)<r)
                    throw std::runtime_error("Scenery inside facility footprint");
            }
        }
    }
    if (!retained || retained>=original) throw std::runtime_error("No selective building clearance");
    log<<winrt::to_string(loaded)<<" facility fits "<<count()*models.size()<<": "<<retained<<"/"<<original
       <<" decorative triangles retained, zero footprint overlaps.\n";
}

LightMesh CityScene::lightMesh(const CityFrame& frame) const {
    LightMesh out;
    auto append=[&](const std::vector<Part>& pieces,const CitySite& site,bool facility) {
        float cs=facility?std::cos(site.yaw):1, sn=facility?std::sin(site.yaw):0;
        float scale=facility?site.scale:1;
        for (size_t j=0;j<pieces.size();++j) {
            auto& part=pieces[j];
            UINT base=UINT(out.points.size());
            // Indirect lighting uses the first pose of moving dishes.
            Spin r{1,0};
            if (facility && site.model==2 && j) r=rotation.at(j-1)[0];
            for (const auto& v:part.points) {
                auto p=v.position,n=v.normal;
                float x=p[0]*r.cosine+p[2]*r.sine+part.pivot[0];
                float z=p[2]*r.cosine-p[0]*r.sine+part.pivot[2];
                float nx=n[0]*r.cosine+n[2]*r.sine,nz=n[2]*r.cosine-n[0]*r.sine;
                out.points.push_back({(x*cs+z*sn)*scale+(facility?site.x:0),
                    (p[1]+part.pivot[1])*scale,(z*cs-x*sn)*scale+(facility?site.z:0),
                    nx*cs+nz*sn,n[1],nz*cs-nx*sn,facility?0xb7b7b2u:site.material});
            }
            // Moving dishes are submitted with the current animation pose.
            // Keep their vertex slots for the indexed indirect light cache.
            if (!(facility && site.model==2 && j))
                for (auto index:part.triangles) out.indices.push_back(base+index);
        }
    };
    for (size_t i=0;i<blocks.size();++i) {
        auto& site=frame.sites[i];
        if (site.blocks) append(blocks[i].visible(site),site,false);
        if (site.model) append(models.at(site.model-1).pieces,site,true);
    }
    return out;
}

// The roof socket is shared by masonry, scouts and the rubble emitters.
// The material deforms in the city pass (including its mirror and planar
// shadow) while the world-space indirect bake stays immutable in combat.
std::array<float,4> CityScene::scorch(const CityFrame& frame,int id) const {
    const auto& district=blocks[id];
    const auto& field=frame.field;
    auto p=district.anchor;
    float extent=std::clamp(p.radius*.81f,1.45f,3.4f);
    for (const auto& spot:district.roofSpots) {
        const auto& site=frame.sites[id];
        if (site.model && std::hypot(spot[0]-site.x,spot[2]-site.z)<dimensions(site.model).radius*site.scale+1.f) continue;
        p.x=spot[0];p.z=spot[2];break;
    }
    float strikes=float(field.ruin.sites[id].strikes);
    auto& fight=field.action;
    int side=fight.district[0]==id?0:fight.district[1]==id?1:-1;
    if (side>=0 && fight.lost[side] && !fight.blocked) {
        float t=std::clamp((field.time-.92f)/.46f,0.f,1.f);
        strikes=std::max(0.f,strikes-(side && (fight.base || fight.orbital)?2.f:1.f)*(1-t*t*(3-2*t)));
    }
    return {p.x,p.z,extent,std::min(.95f,strikes*.36f)};
}
#include "field_units.inl"
void CityScene::stage(ID3D11Device* device,const CityFrame& frame,D2D1_MATRIX_3X2_F m,float sx,float sy,UINT flags) {
    if (!units.vs) units.init(device);
    units.animated.clear();
    // Evaluate the camera, field and articulated casters before any raster pass.
    draw(nullptr,frame,m,sx,sy,flags);
}

void CityScene::draw(ID3D11DeviceContext* context,const CityFrame& frame,D2D1_MATRIX_3X2_F m,float sx,float sy,
                     UINT flags,bool mirrored) {
    if (frame.count!=blocks.size()) throw std::runtime_error("City mesh and district counts disagree");
    float h=std::hypot(m._11,m._21)*std::sin(frame.tilt);
    float depth=-std::sin(frame.tilt)/512.f;
    Params data{{m._11*sx,0,m._21*sx,m._31*sx-1},
                {m._12*sy,-h*sy,m._22*sy,m._32*sy+1},
                {depth*std::sin(frame.heading),-std::cos(frame.tilt)/512.f,depth*std::cos(frame.heading),.5f},
                {},{},{},{},{0,flags,mirrored?1u:0u,0},
                {std::sin(frame.heading)*std::sin(frame.tilt),std::cos(frame.tilt),
                 std::cos(frame.heading)*std::sin(frame.tilt),frame.rain},{},{},{},{}};
    bool relay=frame.actor==CityFrame::Relay,flyover=frame.actor==CityFrame::Flyover;
    auto& motion=animations.at(frame.actor);
    auto& track=motion.poses;
    auto& actor=motion.model;
    UINT frames=CityFrame::frames[frame.actor];
    float key=std::clamp(frame.landingKey,0.f,float(frames-1));
    UINT k=std::min(UINT(key),frames-2);
    float t=key-k;
    bool flying=frame.landingSite>=0 && size_t(frame.landingSite)<blocks.size();
    const float age=frame.nuclearPreview?key/121.f:(key-45.f)/76.f;
    const bool blast=flying && frame.actor==CityFrame::Orbital && age>=0 && age<1 && !mirrored;
    // Monotone cubic interpolation keeps translations on the authored path.
    // Flat holds and reversals have zero tangent. Discrete visibility changes
    // in the scale tracks retain their exact timing.
    auto position=[&](UINT offset,int axis) {
        auto p=[&](UINT n) {return track[offset+n].position[axis];};
        auto slope=[](float a,float b) {return a*b>0?2*a*b/(a+b):0.f;};
        float a=p(k),b=p(k+1),d=b-a;
        float m0=k?slope(a-p(k-1),d):d;
        float m1=k+2<frames?slope(d,p(k+2)-b):d;
        return a+t*(d+(1-t)*((1-t)*(m0-d)+t*(d-m1)));
    };
    float landX=0,landZ=0,roof=0,craftScale=1;
    if (flying) {
        const auto& district=blocks[frame.landingSite];
        const auto& site=frame.sites[frame.landingSite];
        landX=site.model?site.x:district.anchor.x;
        landZ=site.model?site.z:district.anchor.z;
        craftScale=flyover?std::clamp(district.anchor.radius*.13f,.68f,1.04f):relay?std::clamp(district.anchor.radius*.13f,.50f,.93f):std::clamp(district.anchor.radius*.24f,1.03f,1.55f);
        if (frame.actor>=CityFrame::Walker) {
            craftScale=std::clamp(district.anchor.radius*.081f,.52f,.76f);
            if (frame.actor==CityFrame::Walker) {landX+=9*craftScale;landZ-=10*craftScale;}
            if (frame.actor==CityFrame::Cover) landZ-=12*craftScale;
        }
        roof=site.blocks?district.roof:0;
        if (site.model) roof=std::max(roof,dimensions(site.model).height*site.scale);
        roof+=flyover?10.f*craftScale:relay?.12f-1.7f*craftScale:.38f;
        float base[]={landX,roof,landZ};
        if (!frame.nuclearPreview) {
            for (int i=0;i<3;++i) data.craft[i]=base[i]+craftScale*position(0,i);
        }
        data.craft[3]=frame.actor==CityFrame::Cover || frame.nuclearPreview?0:craftScale;
        if (blast) {
            data.flare[0]=landX;data.flare[1]=roof+4;data.flare[2]=landZ;
            data.flare[3]=2.9f*std::exp(-age*19)+.83f*std::max(0.f,1-age*1.9f);
        }
    }
    if (context) {
        context->IASetInputLayout(layout.Get());
        context->VSSetShader(vs.Get(),nullptr,0);
        context->PSSetShader(ps.Get(),nullptr,0);
        context->VSSetConstantBuffers(0,1,constants.GetAddressOf());
        context->PSSetConstantBuffers(0,1,constants.GetAddressOf());
        context->PSSetSamplers(0,1,filter.GetAddressOf());
    }
    auto drawPiece=[&](const Part& part) {
        if (!context) {
            using P=FieldUnits::V3;
            const float* q=data.orientation;
            const bool actorPart=data.anchor[3]>=5;
            P axis{q[0],q[1],q[2]};
            auto cross=[](P a,P b){return P{a.y*b.z-a.z*b.y,a.z*b.x-a.x*b.z,a.x*b.y-a.y*b.x};};
            auto turn=[](P v,const float* cs){return P{v.x*cs[0]+v.z*cs[1],v.y,v.z*cs[0]-v.x*cs[1]};};
            for (auto index:part.triangles) {
                const auto& v=part.points[index].position;
                P p{v[0],v[1],v[2]};
                if (actorPart) {
                    p={p.x*data.stretch[0],p.y*data.stretch[1],p.z*data.stretch[2]};
                    p=p+cross(axis,cross(axis,p)+p*q[3])*2;
                }
                p=turn(p,data.rotation+2)+P{data.pivot[0],data.pivot[1],data.pivot[2]};
                p=turn(p,data.rotation)*data.anchor[2]+P{data.anchor[0],actorPart?data.tint.a:0.f,data.anchor[1]};
                units.animated.push_back(p);
            }
            return;
        }
        D3D11_MAPPED_SUBRESOURCE mapped{};
        check_hresult(context->Map(constants.Get(),0,D3D11_MAP_WRITE_DISCARD,0,&mapped));
        std::memcpy(mapped.pData,&data,sizeof(data));
        context->Unmap(constants.Get(),0);
        UINT stride=sizeof(Vertex),offset=0;
        context->IASetVertexBuffers(0,1,part.vertices.GetAddressOf(),&stride,&offset);
        context->IASetIndexBuffer(part.indices.Get(),DXGI_FORMAT_R16_UINT,0);
        context->DrawIndexed(part.count,0,0);
    };
    auto drawGroup=[&](const std::vector<Part>& pieces, const CitySite& site, bool facility) {
        data.tint=site.tint;
        data.mode[3]=site.material;
        // One orthographic scale applies to the whole scene. Fade out sub-pixel windows
        // without relying on derivatives from occluded helper pixels at rooftop edges.
        data.tint.a=std::hypot(m._11,m._21);
        data.anchor[0]=facility?site.x:0;data.anchor[1]=facility?site.z:0;
        data.anchor[2]=facility?site.scale:1;data.anchor[3]=facility?float(site.model):0;
        data.rotation[0]=facility?std::cos(site.yaw):1;
        data.rotation[1]=facility?std::sin(site.yaw):0;
        if (context && facility) context->PSSetShaderResources(0,1,models.at(site.model-1).image.GetAddressOf());
        for (size_t j=0;j<pieces.size();++j) {
            if (!context && !j) continue;
            const auto& part=pieces[j];
            Spin spin{1,0};
            if (facility && site.model==2 && j) spin=rotation[j-1][frame.key%301];
            data.rotation[2]=spin.cosine;data.rotation[3]=spin.sine;
            std::copy_n(part.pivot,3,data.pivot);
            drawPiece(part);
            data.mode[0]+=UINT(part.points.size());
        }
    };
    auto drawLanding=[&](int pass) {
        if (!flying || frame.nuclearPreview) return;
        const auto& site=frame.sites[frame.landingSite];
        data.anchor[0]=landX;
        data.anchor[1]=landZ;
        data.anchor[2]=craftScale;
        data.anchor[3]=5.f+float(frame.actor);
        data.tint=site.tint;
        data.tint.a=roof;
        data.mode[1]=flags&~3u;
        data.rotation[0]=1;data.rotation[1]=0;data.rotation[2]=1;data.rotation[3]=0;
        if (context) context->PSSetShaderResources(0,1,actor.image.GetAddressOf());
        constexpr UINT transportOrder[]={0,10,11,2,3,4,5,6,7,8,9,1};
        const bool layered=!motion.surfaces.empty();
        for (int layer=0;layer<2;++layer) for (UINT index=0;index<actor.pieces.size();++index) {
            UINT j=frame.actor==CityFrame::Dropship?transportOrder[index]:index;
            UINT surface=layered?motion.surfaces[j]:j;
            bool translucent=layered?surface!=0:relay?j>=3:(j>=1 && j<=9);
            if (translucent!=bool(layer) || ((pass || mirrored) && translucent)) continue;
            if (frame.actor==CityFrame::Orbital && (surface==5 || surface==6)) continue;
            const auto& a=track[frames*j+k];
            const auto& b=track[frames*j+k+1];
            data.mode[3]=surface;
            float cosine=std::inner_product(a.rotation,a.rotation+4,b.rotation,0.f);
            float left=1-t,right=t;
            if (std::abs(cosine)<.9995f) {
                float angle=std::acos(std::abs(cosine)),inv=1/std::sin(angle);
                left=std::sin(left*angle)*inv;right=std::sin(right*angle)*inv;
            }
            if (cosine<0) right=-right;
            for (int i=0;i<4;++i) {
                data.orientation[i]=left*a.rotation[i]+right*b.rotation[i];
                data.stretch[i]=a.scale[i]+(b.scale[i]-a.scale[i])*t;
                if (i<3) data.pivot[i]=position(frames*j,i);
            }
            data.stretch[3]=key;
            if ((relay || layered) && std::max({data.stretch[0],data.stretch[1],data.stretch[2]})<(layered?.011f:.0001f)) continue;
            if (layered && context) {
                if (surface==7 && data.stretch[2]<.01f) continue;
                auto image=surface>=4?effects[surface-4].Get():actor.image.Get();
                context->PSSetShaderResources(0,1,&image);
            }
            if (translucent) context->OMSetDepthStencilState(readDepth.Get(),0);
            drawPiece(actor.pieces[j]);
        }
        if (!pass && !mirrored) context->OMSetDepthStencilState(nullptr,0);
        data.mode[1]=flags;
    };
    if (!context) {
        float cs=std::cos(frame.heading),sn=std::sin(frame.heading),ct=std::cos(frame.tilt);
        FieldUnits::Camera camera{{},{},{},{cs,0,-sn,0},{-sn*ct,std::sin(frame.tilt),-cs*ct,0}};
        std::copy_n(data.x,4,camera.x);std::copy_n(data.y,4,camera.y);std::copy_n(data.z,4,camera.z);
        stageField(frame,camera,std::hypot(m._11,m._21));
        // Negative power denotes the broader, elevated orbital light.
        if (blast) units.flash({landX,std::min(roof,2.6f)+2.4f+age*6.f,landZ},
                              -(.92f*data.flare[3]+.48f*std::max(0.f,1-age*1.42f)));
        if (flags&(SoftShadows|CinematicLight|WetStreets|GlobalLight)) {
            for (UINT i=0;i<frame.count;i++) if (frame.sites[i].model==2)
                drawGroup(models[1].pieces,frame.sites[i],true);
            drawLanding(1);
        }
        return;
    }
    // Exclude strictly off-screen raster batches only. Mirrored vertices
    // are inside the same symmetric Y bounds. Keep projected and DXR shadows
    // from outside the view, and preserve the indirect-light vertex offsets.
    auto outside=[&](const DistrictMesh& mesh,const float* axis) {
        float mid=axis[0]*mesh.anchor.x+axis[2]*mesh.anchor.z+axis[3];
        float span=0;
        for (int k=0;k<3;++k) span+=std::abs(axis[k])*mesh.extent[k];
        return std::abs(mid)>1.002f+span;
    };
    for (int pass:{1,0}) {
        if (mirrored && pass) continue;
        if (pass && (flags&SoftShadows)) continue;
        data.mode[0]=0;
        data.pivot[3]=float(pass);
        for (size_t i=0;i<blocks.size();++i) {
            const auto& site=frame.sites[i];
            if (site.blocks) {
                const auto& mesh=blocks[i];
                const auto& sections=mesh.visible(site);
                if (!pass && (outside(mesh,data.x) || outside(mesh,data.y))) {
                    for (const auto& part:sections) data.mode[0]+=UINT(part.points.size());
                } else {
                    const auto hit=scorch(frame,int(i));
                    std::copy(hit.begin(),hit.end(),data.orientation);
                    drawGroup(sections,site,false);
                }
            }
            if (site.model) drawGroup(models.at(site.model-1).pieces,site,true);
        }
        drawLanding(pass);
    }
    if (!mirrored) units.submit(context,readDepth.Get(),units.view);
    else if (flags&(WetStreets|Reflections)) {
        auto reflected=units.view;
        reflected.y[1]*=-1;reflected.z[1]*=-1;
        reflected.right[3]=1;
        units.submit(context,readDepth.Get(),reflected);
    }
    if (blast) {
        Plume plume{};
        UINT count=samplePlume(plume,data,frame,landX,std::min(roof,2.6f),landZ,age);
        D3D11_MAPPED_SUBRESOURCE mapped{};
        check_hresult(context->Map(cloudParams.Get(),0,D3D11_MAP_WRITE_DISCARD,0,&mapped));
        std::memcpy(mapped.pData,&plume,sizeof(plume));
        context->Unmap(cloudParams.Get(),0);
        context->IASetInputLayout(nullptr);
        context->VSSetShader(cloudVS.Get(),nullptr,0);
        context->PSSetShader(cloudPS.Get(),nullptr,0);
        context->VSSetConstantBuffers(0,1,cloudParams.GetAddressOf());
        context->PSSetSamplers(0,1,linearWrap.GetAddressOf());
        context->PSSetShaderResources(0,1,noise.GetAddressOf());
        context->OMSetDepthStencilState(readDepth.Get(),0);
        context->DrawInstanced(6,count,0,0);
        context->OMSetDepthStencilState(nullptr,0);
    }
}
