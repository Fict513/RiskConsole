#include "seat_host.h"
#include "seat_json.h"
#include <algorithm>
#include <filesystem>
#include <fstream>
#include <stdexcept>

namespace seat {
namespace {
using Path=std::filesystem::path;
void lineOut(HANDLE file,std::string line) {
    line+='\n';
    for(size_t at=0;at<line.size();){
        DWORD sent=0;
        if(!WriteFile(file,line.data()+at,DWORD(line.size()-at),&sent,nullptr) || !sent)
            throw std::runtime_error("Could not write a seat response or journal");
        at+=sent;
    }
}
std::string readConfig(const Path& path){
    if(std::filesystem::file_size(path)>16384)throw std::runtime_error("Configuration exceeds 16384 bytes");
    std::ifstream file(path,std::ios::binary);
    if(!file)throw std::runtime_error("Could not open seat configuration");
    std::string data{std::istreambuf_iterator<char>(file),{}};
    if(data.compare(0,3,"\xef\xbb\xbf")==0)data.erase(0,3);
    return data;
}
std::unique_ptr<Host> restore(const Path& path,const std::vector<Board>& boards,const GameRules& rules){
    if(std::filesystem::file_size(path)>256ull*1024*1024)throw std::runtime_error("Journal exceeds 256 MiB");
    std::ifstream file(path,std::ios::binary);
    std::string line;
    if(!std::getline(file,line))throw std::runtime_error("Missing journal header");
    if(!line.empty() && line.back()=='\r')line.pop_back();
    auto header=parseObject(line);
    if(header.GetNamedNumber(L"format")!=1 || !header.GetNamedObject(L"config").HasKey(L"seed"))
        throw std::runtime_error("Invalid journal header");
    auto host=std::make_unique<Host>(boards,rules,winrt::to_string(header.GetNamedObject(L"config").Stringify()));
    if(host->records().front()!=line)throw std::runtime_error("Journal setup or initial state differs");
    while(std::getline(file,line)){
        if(!line.empty() && line.back()=='\r')line.pop_back();
        host->replay(line);
    }
    if(file.bad())throw std::runtime_error("Journal read failed");
    return host;
}
}

Recording readRecording(const Path& path,const std::vector<Board>& boards,const GameRules& rules){
    try{
        auto host=restore(path,boards,rules);
        Recording result;
        result.match=std::make_unique<Match>(host->match());
        for(size_t i=1;i<host->records().size();++i){
            auto entry=parseObject(host->records()[i]);
            std::wstring line;
            if(entry.HasKey(L"reason"))line=entry.GetNamedObject(L"reason").GetNamedString(L"text");
            // Reasons are display-only, even when supplied by a local script.
            for(auto& ch:line)if(ch<32 || (ch>=0x7f && ch<=0x9f) ||
                (ch>=0x2028 && ch<=0x202e) || (ch>=0x2066 && ch<=0x2069))ch=L' ';
            result.untrustedReasons.push_back(std::move(line));
        }
        return result;
    }catch(const BadRequest&){throw std::runtime_error("Invalid journal record");}
    catch(const winrt::hresult_error&){throw std::runtime_error("Invalid journal format");}
}

// The desktop binary uses the Windows subsystem. Use inherited pipe handles
// directly, without opening a console, creating a window or touching a profile.
int serve(const std::vector<Board>& boards,const GameRules& rules,const std::vector<std::wstring>& args) {
    HANDLE output=GetStdHandle(STD_OUTPUT_HANDLE);
    if(!output || output==INVALID_HANDLE_VALUE)return 1;
    try{
        const bool replay=args[1]==L"--seat-replay",resume=args[1]==L"--seat-resume";
        if((replay && args.size()!=3) || (resume && args.size()<3) || args.size()>4)
            throw std::runtime_error("Use --seat [CONFIG [NEW_LOG]], --seat-resume LOG [NEW_LOG] or --seat-replay LOG");
        auto host=resume || replay?restore(args[2],boards,rules):
            std::make_unique<Host>(boards,rules,args.size()>2?readConfig(args[2]):"{}");
        if(replay){
            lineOut(output,Object{}.text("status","verified").raw("session",host->summary()).str());
            return 0;
        }
        winrt::handle log;
        if(args.size()==4){
            auto file=CreateFileW(args[3].c_str(),GENERIC_WRITE,FILE_SHARE_READ,nullptr,CREATE_NEW,FILE_ATTRIBUTE_NORMAL,nullptr);
            if(file==INVALID_HANDLE_VALUE)throw std::runtime_error("Choose a new journal path in a writable folder");
            log.attach(file);
        }
        size_t written=0;
        auto flush=[&]{
            if(log)while(written<host->records().size())lineOut(log.get(),host->records()[written++]);
        };
        host->advanceOpponents();
        flush();
        HANDLE input=GetStdHandle(STD_INPUT_HANDLE);
        if(!input || input==INVALID_HANDLE_VALUE)throw std::runtime_error("Seat mode needs redirected standard input");
        std::string line;
        auto dispatch=[&]{
            if(!line.empty() && line.back()=='\r')line.pop_back();
            auto response=host->execute(line);
            flush();
            lineOut(output,std::move(response));
            line.clear();
        };
        char chunk[4096];DWORD bytes=0;
        for(;;){
            if(!ReadFile(input,chunk,sizeof(chunk),&bytes,nullptr)){
                if(GetLastError()==ERROR_BROKEN_PIPE)break;
                throw std::runtime_error("Seat input failed");
            }
            if(!bytes)break;
            for(DWORD i=0;i<bytes;++i){
                if(chunk[i]=='\n')dispatch();
                else if(line.size()<=16384)line+=chunk[i]; // Drain any oversized request through its newline.
            }
        }
        if(!line.empty())dispatch();
        return 0;
    }catch(...){
        try{
            Object error;
            error.text("status","error");
            try{throw;}
            catch(const BadRequest& e){error.text("code",e.code).raw("detail",e.detail);}
            catch(const std::exception& e){error.text("code","SESSION_ERROR").text("detail",e.what());}
            catch(...){error.text("code","SESSION_ERROR").text("detail","Invalid session data");}
            lineOut(output,error.str());
        }catch(...){/* Caller closed its output pipe. */}
        return 1;
    }
}
}
