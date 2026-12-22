#include <winsock2.h>
#include <ws2tcpip.h>
#include "expedition.h"
#include <thread>
#include <atomic>
#pragma comment(lib, "ws2_32.lib")

namespace {
bool localAddress(unsigned long bits) {
    unsigned n=ntohl(bits);
    return n>>24==10 || n>>24==127 || n>>20==0xac1 || n>>16==0xc0a8;
}
struct Socket {
    SOCKET value=INVALID_SOCKET;
    ~Socket(){if(value!=INVALID_SOCKET) closesocket(value);}
};
struct Network {
    WSADATA info{};
    Network(){if(WSAStartup(MAKEWORD(2,2),&info)) throw std::runtime_error("Network unavailable");}
    ~Network(){WSACleanup();}
};
}
// Only the UI thread may read or mutate a Match. The network thread has one
// bounded mailbox and a read-only snapshot. A tick is consumed at most once.
struct LocalTable::Server {
    Network network;
    Socket listener;
    std::string code=std::to_string(100000+std::random_device{}()%900000);
    std::atomic<bool> quitting{false};
    std::mutex mutex;
    std::string snapshot;
    size_t tick=SIZE_MAX;
    std::optional<Proposal> pending;
    std::thread worker;
    Server(){
        listener.value=socket(AF_INET,SOCK_STREAM,IPPROTO_TCP);
        sockaddr_in addr{};
        addr.sin_family=AF_INET; addr.sin_port=htons(39175);
        if(bind(listener.value,reinterpret_cast<sockaddr*>(&addr),sizeof(addr)) || listen(listener.value,3))
            throw std::runtime_error("Cannot host on TCP port 39175.");
        worker=std::thread([this]{serve();});
    }
    ~Server(){quitting=true;worker.join();}
    std::string answer(const std::string& line) {
        std::istringstream in(line);
        std::string pin;
        long long index;
        if(!(in>>pin>>index) || pin!=code) return "DENIED";
        std::lock_guard<std::mutex> lock(mutex);
        if(snapshot.empty()) return "WAIT";
        if(index<0 || size_t(index)!=tick) return snapshot;
        int kind;
        Command c{};
        if(in>>kind>>c.from>>c.to>>c.amount) {
            if(!pending && kind>=0 && kind<=int(Order::PlaceCommander)) {
                c.order=Order(kind);
                pending=Proposal{tick,c};
            }
        }
        return "WAIT";
    }
    void serve() {
        while(!quitting) {
            fd_set readSet{};FD_SET(listener.value,&readSet);
            timeval delay{0,150000};
            if(select(0,&readSet,nullptr,nullptr,&delay)<=0) continue;
            sockaddr_in address{};int size=sizeof(address);
            Socket client{accept(listener.value,reinterpret_cast<sockaddr*>(&address),&size)};
            if(client.value==INVALID_SOCKET || !localAddress(address.sin_addr.s_addr)) continue;
            DWORD timeout=1200;
            for(int opt:{SO_RCVTIMEO,SO_SNDTIMEO})
                setsockopt(client.value,SOL_SOCKET,opt,reinterpret_cast<char*>(&timeout),sizeof(timeout));
            char buf[160];int used=0;
            while(!quitting && used<int(sizeof(buf))) {
                int n=recv(client.value,buf+used,int(sizeof(buf))-used,0);
                if(n<=0) break;
                used+=n;
                if(buf[used-1]=='\n') break;
            }
            if(!used || buf[used-1]!='\n') continue;
            auto data=answer(std::string(buf,used));
            for(int at=0;!quitting && at<int(data.size());) {
                int sent=send(client.value,data.data()+at,int(data.size())-at,0);
                if(sent<=0) break;
                at+=sent;
            }
            shutdown(client.value,SD_SEND);
        }
    }
};
std::wstring LocalTable::open() {
    if(!server) server=std::make_shared<Server>();
    std::wstring description=L"On mobile open Play more > Join LAN table. Use a trusted private network.\n\nCode  "+
        std::wstring(server->code.begin(),server->code.end())+L"\n";
    char host[256]{};
    addrinfo hints{},*list=nullptr;
    hints.ai_family=AF_INET; hints.ai_socktype=SOCK_STREAM;
    if(!gethostname(host,256) && !getaddrinfo(host,nullptr,&hints,&list)){
        for(auto i=list;i;i=i->ai_next) {
            auto addr=reinterpret_cast<sockaddr_in*>(i->ai_addr)->sin_addr;
            wchar_t value[INET_ADDRSTRLEN];
            if(localAddress(addr.s_addr) && InetNtopW(AF_INET,&addr,value,INET_ADDRSTRLEN))
                description+=std::wstring(L"IP  ")+value+L"\n";
        }
        freeaddrinfo(list);
    }
    return description+L"\nSeat 1 plays on Windows. Seat 2 plays on mobile. Leaving the match closes the table.";
}
std::optional<LocalTable::Proposal> LocalTable::sync(const Match& game) {
    if(!server) return {};
    std::lock_guard<std::mutex> lock(server->mutex);
    if(server->tick!=game.orders().size()) {
        server->snapshot=portableSave(game);
        server->tick=game.orders().size();
    }
    auto result=server->pending;
    server->pending.reset();
    return result;
}
