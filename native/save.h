#pragma once
#include "match.h"
#include <memory>

std::filesystem::path defaultSaveSlot();
std::array<std::filesystem::path,3> autoSlots(const std::filesystem::path& slot);
void writeCheckpoint(const std::filesystem::path& slot,const Match& match);
std::unique_ptr<Match> recoverCheckpoint(const std::filesystem::path& slot,const std::vector<Board>& boards,
                                         const GameRules& rules,int& skipped);
void saveMatch(const std::filesystem::path& path, const Match& match);
std::unique_ptr<Match> loadMatch(const std::filesystem::path& path, const std::vector<Board>& boards,
                                 const GameRules& rules);
