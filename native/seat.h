#pragma once
#include "match.h"
#include <iosfwd>
#include <memory>

// Local, turn-based binding. Neither observations nor previews serialize a
// Match, its seed, private run record or random engine.
namespace seat {
std::string view(const Match& game,int seat);
std::string mapInfo(const Match& game);
std::string rejection(const Match& game,int seat,Command command,OrderCheck check);
std::string legal(const Match& game,int seat);
std::string encodeOrder(const Board& board,Command command);
std::string preview(const Match& game,int seat,Command command);
std::string submit(Match& game,int seat,Command command);
struct Recording {
    std::unique_ptr<Match> match;
    std::vector<std::wstring> untrustedReasons;
};
Recording readRecording(const std::filesystem::path& path,const std::vector<Board>& boards,const GameRules& rules);
int serve(const std::vector<Board>& boards,const GameRules& rules,const std::vector<std::wstring>& args);
void verify(const std::vector<Board>& boards,const GameRules& rules,std::ostream& log);
}
