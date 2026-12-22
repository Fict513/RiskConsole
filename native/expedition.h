#pragma once
#include "transfer.h"
#include <ctime>
#include <optional>
#include <mutex>

class LocalTable {
    struct Server;
    std::shared_ptr<Server> server;
public:
    struct Proposal {size_t tick;Command action;};
    bool live() const {return bool(server);}
    void stop() {server.reset();}
    std::wstring open();
    std::optional<Proposal> sync(const Match& g);
};
inline unsigned operationWeek() {return unsigned((std::time(nullptr)/86400+3)/7);}
inline const wchar_t* operationTitle(int kind) {
    return kind==1?L"Majority  /  Control more than half of all districts.":
           kind==2?L"Treasury  /  Hold two halls with five stars in reserve.":
                   L"Foothold  /  Hold two halls and eight districts.";
}
