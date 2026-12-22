#pragma once
#ifndef RISK_MOBILE
#include <d2d1.h>
#endif
#include <filesystem>
#include <string>
#include <vector>

struct Region {
    std::wstring name;
    int bonus;
};
struct Link {
    size_t to;
    bool ghost;
};
struct District {
    std::wstring name;
    std::wstring id;
    size_t region;
#ifndef RISK_MOBILE
    D2D1_POINT_2F center;
    std::vector<std::vector<D2D1_POINT_2F>> contours;
#endif
    std::vector<Link> links;
};
#ifndef RISK_MOBILE
struct TradeRoute {
    size_t from, to;
    D2D1_POINT_2F start, end;
};
#endif
struct Board {
    std::wstring name;
    bool experimental = false;
    std::wstring art;
    std::wstring cityKey() const {return !art.empty()?art:name==L"Port Meridian"?L"PortMeridian":name;}
#ifndef RISK_MOBILE
    D2D1_RECT_F textureArea{};
#endif
    std::vector<Region> regions;
    std::vector<District> districts;
#ifndef RISK_MOBILE
    std::vector<TradeRoute> routes;
    std::vector<std::vector<D2D1_POINT_2F>> blocks, crossings, piers;
    D2D1_RECT_F bounds;
#endif
};
std::vector<Board> loadBoards(const std::filesystem::path& path);
