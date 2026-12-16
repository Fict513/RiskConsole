#pragma once
#include <d2d1.h>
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
    D2D1_POINT_2F center;
    std::vector<std::vector<D2D1_POINT_2F>> contours;
    std::vector<Link> links;
};
struct TradeRoute {
    size_t from, to;
    D2D1_POINT_2F start, end;
};
struct Board {
    std::wstring name;
    bool experimental = false;
    std::wstring art;
    D2D1_RECT_F textureArea{};
    std::vector<Region> regions;
    std::vector<District> districts;
    std::vector<TradeRoute> routes;
    std::vector<std::vector<D2D1_POINT_2F>> blocks, crossings, piers;
    D2D1_RECT_F bounds;
};
std::vector<Board> loadBoards(const std::filesystem::path& path);
