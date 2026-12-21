#include "boards.h"
#include "match.h"
#include <winrt/Windows.Data.Json.h>
#include <winrt/Windows.Foundation.Collections.h>
#include <algorithm>
#include <cmath>
#include <fstream>
#include <iterator>
#include <limits>
#include <stdexcept>

using namespace winrt::Windows::Data::Json;

static D2D1_POINT_2F point(const JsonArray& a) {
    if (a.Size() != 2) throw std::runtime_error("Invalid map coordinate");
    D2D1_POINT_2F p{static_cast<float>(a.GetNumberAt(0)), static_cast<float>(a.GetNumberAt(1))};
    if (!std::isfinite(p.x) || !std::isfinite(p.y)) throw std::runtime_error("Nonfinite map coordinate");
    return p;
}

static size_t indexOf(double n, size_t limit) {
    if (!(n >= 0 && n < static_cast<double>(limit) && std::floor(n) == n))
        throw std::runtime_error("Out-of-range map index");
    return static_cast<size_t>(n);
}

std::vector<Board> loadBoards(const std::filesystem::path& path) {
    std::ifstream input(path, std::ios::binary);
    if (!input) throw std::runtime_error("Cannot open boards/boards.json next to the executable");
    std::string bytes{std::istreambuf_iterator<char>(input), {}};
    auto all = JsonArray::Parse(winrt::to_hstring(bytes));
    std::vector<Board> boards;
    for (const auto& entry : all) {
        auto obj = entry.GetObject();
        if (obj.GetNamedNumber(L"format") != 1) throw std::runtime_error("Unsupported board format");
        Board board{};
        board.name = obj.GetNamedString(L"city");
        board.experimental = obj.GetNamedBoolean(L"experimental", false) && board.name!=L"Port Meridian";
        if (obj.HasKey(L"art")) {
            board.art = obj.GetNamedString(L"art");
            if (board.art.find_first_not_of(L"abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ") != std::wstring::npos)
                throw std::runtime_error("Invalid city artwork name");
            auto area=obj.GetNamedArray(L"textureArea");
            float x=float(area.GetNumberAt(0)), y=float(area.GetNumberAt(1));
            board.textureArea={x,y,x+float(area.GetNumberAt(2)),y+float(area.GetNumberAt(3))};
        }
        float max = std::numeric_limits<float>::max();
        board.bounds = {max, max, -max, -max};
        for (auto item : obj.GetNamedArray(L"regions")) {
            auto r = item.GetObject();
            board.regions.push_back({std::wstring(r.GetNamedString(L"name")), static_cast<int>(r.GetNamedNumber(L"bonus"))});
        }
        auto districts = obj.GetNamedArray(L"districts");
        for (auto item : districts) {
            auto d = item.GetObject();
            District district{};
            district.name = d.GetNamedString(L"name");
            district.id = d.GetNamedString(L"id");
            district.region = indexOf(d.GetNamedNumber(L"region"), board.regions.size());
            district.center = point(d.GetNamedArray(L"center"));
            for (auto line : d.GetNamedArray(L"contours")) {
                auto& ring = district.contours.emplace_back();
                for (auto v : line.GetArray()) {
                    auto p = point(v.GetArray());
                    ring.push_back(p);
                    board.bounds.left = std::min(board.bounds.left, p.x);
                    board.bounds.top = std::min(board.bounds.top, p.y);
                    board.bounds.right = std::max(board.bounds.right, p.x);
                    board.bounds.bottom = std::max(board.bounds.bottom, p.y);
                }
                if (ring.size() < 3) throw std::runtime_error("Empty district outline");
            }
            if (district.contours.empty()) throw std::runtime_error("Missing district geometry");
            for (auto connection : d.GetNamedArray(L"links")) {
                auto link = connection.GetObject();
                district.links.push_back({indexOf(link.GetNamedNumber(L"to"), districts.Size()), link.GetNamedBoolean(L"ghost")});
            }
            board.districts.push_back(std::move(district));
        }
        for (auto item : obj.GetNamedArray(L"trade_routes")) {
            auto r = item.GetObject();
            board.routes.push_back({indexOf(r.GetNamedNumber(L"from"), districts.Size()),
                                    indexOf(r.GetNamedNumber(L"to"), districts.Size()),
                                    point(r.GetNamedArray(L"start")), point(r.GetNamedArray(L"end"))});
        }
        if (obj.HasKey(L"harbor")) {
            auto harbor=obj.GetNamedObject(L"harbor");
            auto readPaths=[&](const wchar_t* key, auto& paths, size_t minimum) {
                for (auto item:harbor.GetNamedArray(key)) {
                    auto& path=paths.emplace_back();
                    for (auto v:item.GetArray()) path.push_back(point(v.GetArray()));
                    if(path.size()<minimum) throw std::runtime_error("Invalid harbor geometry");
                }
            };
            readPaths(L"blocks",board.blocks,3); readPaths(L"crossings",board.crossings,2); readPaths(L"piers",board.piers,2);
        }
        if (board.bounds.right <= board.bounds.left || board.bounds.bottom <= board.bounds.top)
            throw std::runtime_error("Empty board dimensions");
        boards.push_back(std::move(board));
    }
    if (boards.empty()) throw std::runtime_error("No city boards were imported");
    return boards;
}

GameRules loadRules(const std::filesystem::path& path) {
    std::ifstream file(path, std::ios::binary);
    if (!file) throw std::runtime_error("Cannot open the imported game rules");
    std::string bytes{std::istreambuf_iterator<char>(file), {}};
    auto root = JsonObject::Parse(winrt::to_hstring(bytes));
    GameRules rules{};
    auto trades = root.GetNamedArray(L"starTrades");
    auto costs = root.GetNamedArray(L"facilityCosts");
    auto profiles = root.GetNamedArray(L"profiles");
    if (trades.Size() != rules.starTrades.size() || profiles.Size() != rules.profiles.size() || costs.Size()!=rules.facilityCosts.size())
        throw std::runtime_error("Incomplete imported game rules");
    for (UINT i = 0; i < trades.Size(); ++i) rules.starTrades[i] = int(trades.GetNumberAt(i));
    for (UINT i=0;i<costs.Size();++i) rules.facilityCosts[i]=int(costs.GetNumberAt(i));
    for (UINT i = 0; i < profiles.Size(); ++i) {
        auto o = profiles.GetObjectAt(i);
        rules.profiles[i] = {int(o.GetNamedNumber(L"pathLength")), o.GetNamedNumber(L"expansion"),
                             o.GetNamedNumber(L"hallSafety"), o.GetNamedNumber(L"income"), o.GetNamedNumber(L"reserve")};
    }
    rules.actionDelayMs = std::clamp(int(root.GetNamedNumber(L"normalActionMs")), 80, 2500);
    return rules;
}
