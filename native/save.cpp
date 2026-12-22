#include "save.h"
#include "transfer.h"
#include <shlobj.h>
#include <winrt/base.h>
#include <algorithm>
#include <fstream>
#include <iomanip>
#include <sstream>
#include <stdexcept>

namespace fs = std::filesystem;
namespace {
std::uint64_t checksum(const Match& match) {
    std::uint64_t hash = 14695981039346656037ull;
    for (unsigned char c : match.fingerprint()) { hash ^= c; hash *= 1099511628211ull; }
    return hash;
}
}

fs::path defaultSaveSlot() {
    PWSTR raw = nullptr;
    winrt::check_hresult(SHGetKnownFolderPath(FOLDERID_LocalAppData, KF_FLAG_DEFAULT, nullptr, &raw));
    fs::path root(raw);
    CoTaskMemFree(raw);
    return root / L"RiskConsole" / L"match.sav";
}

void saveMatch(const fs::path& path, const Match& match) {
    if (!path.parent_path().empty()) fs::create_directories(path.parent_path());
    GUID id{};
    winrt::check_hresult(CoCreateGuid(&id));
    wchar_t unique[40]{};
    StringFromGUID2(id, unique, int(std::size(unique)));
    fs::path temp = path;
    temp += std::wstring(unique) + L".tmp";
    try {
        std::ofstream out(temp, std::ios::binary);
        out.exceptions(std::ios::badbit | std::ios::failbit);
        const auto& s = match.settings;
        if(s.portable) out<<portableSave(match);
        else {
        // Normal matches still open in the earlier Windows build.
        out << "RISK-URBAN-SAVE " << (s.extended()?3:s.difficulty==1?1:2) << '\n' << std::quoted(winrt::to_string(match.board.name)) << '\n'
            << s.seats << ' ' << s.humanFaction << ' ' << s.hallsToWin << ' ' << s.forcedStyle << ' '
            << s.newLeader << ' ' << s.spectator << ' ' << s.connectedFortify << ' ' << s.seed;
        if (s.extended() || s.difficulty!=1) out << ' ' << s.difficulty;
        if (s.extended()) out << ' ' << s.mission << ' ' << s.humans << ' ' << s.neutrals << ' ' << s.finalRound
                              << ' ' << s.manual << ' ' << s.diplomacy << ' ' << s.conquest;
        for (int i=1;i<s.humans;++i) out << ' ' << s.guests[i-1];
        out << '\n' << match.orders().size() << '\n';
        for (const auto& c : match.orders())
            out << int(c.order) << ' ' << c.from << ' ' << c.to << ' ' << c.amount << '\n';
        out << "END " << checksum(match) << '\n';
        }
        out.close();
        if (!MoveFileExW(temp.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH))
            throw std::runtime_error("Windows could not replace the saved match. Close any program using it or save under a new name. Error " + std::to_string(GetLastError()));
    } catch (...) {
        std::error_code ignored;
        fs::remove(temp, ignored);
        throw;
    }
}

std::unique_ptr<Match> loadMatch(const fs::path& path, const std::vector<Board>& boards, const GameRules& rules) {
    std::ifstream in(path, std::ios::binary);
    if (!in) throw std::runtime_error("Could not open the saved match.");
    const auto length = fs::file_size(path);
    if(in.peek()=='R' && in.get()=='R') {
        bool portable=in.peek()=='C';
        in.seekg(0);
        if(portable) {
            if(length>800000) throw std::runtime_error("Transfer file too large");
            std::string line{std::istreambuf_iterator<char>(in),{}};
            while(!line.empty() && (line.back()=='\n' || line.back()=='\r')) line.pop_back();
            return portableLoad(line,boards,rules);
        }
    }
    std::string signature, city;
    int version = 0;
    Settings s{};
    size_t count = 0;
    if (!(in >> signature >> version) || signature != "RISK-URBAN-SAVE" || (version<1 || version>3))
        throw std::runtime_error("Unrecognized match save version.");
    if (!(in >> std::quoted(city) >> s.seats >> s.humanFaction >> s.hallsToWin >> s.forcedStyle
             >> s.newLeader >> s.spectator >> s.connectedFortify >> s.seed) ||
        (version>=2 && !(in>>s.difficulty)) ||
        (version==3 && (!(in>>s.mission>>s.humans>>s.neutrals>>s.finalRound>>s.manual>>s.diplomacy>>s.conquest) || !s.extended())) ||
        s.humans<1 || s.humans>5)
        throw std::runtime_error("Incomplete match settings or order list.");
    for (int i=1;i<s.humans;++i) if (!(in>>s.guests[i-1])) throw std::runtime_error("Missing local commander.");
    if (!(in>>count) || count>length/8) throw std::runtime_error("Invalid order count.");
    auto board = std::find_if(boards.begin(), boards.end(), [&](const auto& b) { return winrt::to_string(b.name) == city; });
    if (board == boards.end()) throw std::runtime_error("The city in this save is unavailable.");
    auto game = std::make_unique<Match>(*board, rules, s);
    for (size_t i = 0; i < count; ++i) {
        int kind;
        Command c{};
        if (!(in >> kind >> c.from >> c.to >> c.amount)) throw std::runtime_error("Incomplete saved order.");
        c.order = static_cast<Order>(kind);
        if (!game->apply(c)) throw std::runtime_error("An order in the save is invalid for this board.");
    }
    std::string end;
    std::uint64_t expected = 0;
    if (!(in >> end >> expected) || end != "END" || expected != checksum(*game))
        throw std::runtime_error("The saved match state did not pass verification.");
    in >> std::ws;
    if (!in.eof()) throw std::runtime_error("Unexpected data after the saved match.");
    return game;
}

// Keep each checkpoint independent. Only the oldest file is replaced, atomically,
// after the new one is complete. Quick saves and named files have separate paths.
std::array<fs::path,3> autoSlots(const fs::path& slot) {
    auto root=slot.parent_path()/(slot.stem().wstring()+L"-autosaves");
    return {root/L"Turn 1.sav",root/L"Turn 2.sav",root/L"Turn 3.sav"};
}
namespace {
using Stamp=std::pair<fs::file_time_type,fs::path>;
std::array<Stamp,3> checkpoints(const fs::path& slot) {
    std::array<Stamp,3> files;
    size_t i=0;
    for (auto& path:autoSlots(slot)) {
        std::error_code ec;
        auto date=fs::last_write_time(path,ec);
        files[i++]={ec ? fs::file_time_type::min():date,path};
    }
    std::sort(files.rbegin(),files.rend());
    return files;
}
}
void writeCheckpoint(const fs::path& slot,const Match& match) {
    auto sorted=checkpoints(slot);
    const auto& target=sorted.back().second;
    saveMatch(target,match);
    // Very fast successive writes can share a timestamp.
    if (fs::last_write_time(target)<=sorted.front().first)
        fs::last_write_time(target,sorted.front().first+std::chrono::milliseconds(1));
}
std::unique_ptr<Match> recoverCheckpoint(const fs::path& slot,const std::vector<Board>& boards,
                                         const GameRules& rules,int& skipped) {
    skipped=0;
    for (auto& [date,file]:checkpoints(slot)) {
        if (date==fs::file_time_type::min()) continue;
        try {return loadMatch(file,boards,rules);}
        catch (const std::exception&) {++skipped;}
    }
    throw std::runtime_error(skipped?"None of the automatic saves passed verification.":"No automatic save is available yet.");
}
