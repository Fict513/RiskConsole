#pragma once
#include "seat.h"
#include <memory>
#include <string_view>
#include <winrt/Windows.Data.Json.h>
#include <winrt/Windows.Foundation.Collections.h>

namespace seat {
using winrt::Windows::Data::Json::JsonObject;
struct BadRequest {
    std::string code,detail;
};
JsonObject parseObject(const std::string& line);
Command decodeOrder(const Board& board,const JsonObject& order);

// One host process owns one match and binds its caller to one seat. Paths,
// opponents, seed and the controlled seat are never part of an order.
class Host {
public:
    Host(const std::vector<Board>& boards,const GameRules& rules,const std::string& config);
    std::string execute(const std::string& request);
    void advanceOpponents();
    void replay(const std::string& record);
    const Match& match() const {return *game;}
    const std::vector<std::string>& records() const {return journal;}
    int player() const {return bound;}
    std::string summary() const;
private:
    std::unique_ptr<Match> game;
    int bound=0;
    size_t maxOrders=50000;
    std::string notes;
    std::vector<std::string> events,journal;
    std::string commit(Command command,std::string_view reason,std::string_view memory);
    std::string query(const JsonObject& request) const;
};
}
