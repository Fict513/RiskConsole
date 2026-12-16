#pragma once
#include "save.h"
#include <array>

// Orders are the authoritative timeline. Checkpoints only accelerate seeking.
struct ReplayTape {
    struct Totals {int captures=0,rolls=0,deployed=0,builds=0;};
    struct Point {
        std::unique_ptr<Match> state;
        std::array<Totals,5> totals{};
    };
    std::vector<Command> log;
    std::vector<std::uint8_t> actors;
    std::vector<std::wstring> untrustedReasons;
    std::vector<size_t> turns;
    std::vector<Point> points;
    std::array<Totals,5> stats{};
    explicit ReplayTape(const Match& saved);
    void seek(std::unique_ptr<Match>& view,size_t index);
    size_t turn(size_t index,bool forward) const;
private:
    void step(Match& view);
};
std::filesystem::path historyPath(const std::filesystem::path& slot);
void archiveMatch(const std::filesystem::path& slot,const Match& g);
void verifyTimeline(const Match& g);
