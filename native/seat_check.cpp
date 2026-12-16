#include "seat_host.h"
#include "seat_json.h"
#include <algorithm>
#include <array>
#include <ostream>
#include <set>
#include <stdexcept>

namespace seat {
namespace {
void require(bool condition,const char* what){
    if(!condition)throw std::runtime_error(what);
}
bool same(Command a,Command b) {
    return a.order==b.order && a.from==b.from && a.to==b.to && a.amount==b.amount;
}
bool listed(const std::vector<OrderChoice>& choices,Command command) {
    for(auto& choice:choices){
        Command sample=choice.command;
        if(command.amount<sample.amount || command.amount>choice.maximum || command.amount==choice.except)continue;
        sample.amount=command.amount;
        if(same(sample,command))return true;
    }
    return false;
}
void checkBoards(const std::vector<Board>& boards,std::ostream& log){
    size_t sites=0,edges=0;
    for(auto& board:boards){
        std::set<std::wstring> ids;
        const auto& cells=board.districts;
        std::vector<bool> reached(cells.size());
        std::vector<size_t> todo{0};reached[0]=true;
        for(size_t i=0;i<todo.size();++i){
            auto& d=cells[todo[i]];
            require(!d.id.empty() && ids.insert(d.id).second,"Duplicate or missing district ID");
            std::set<size_t> neighbors;
            for(auto edge:d.links)if(!edge.ghost){
                require(edge.to!=todo[i] && neighbors.insert(edge.to).second,"Self link or repeated legal link");
                auto& reverse=cells.at(edge.to).links;
                require(std::any_of(reverse.begin(),reverse.end(),[&](auto r){return !r.ghost && r.to==todo[i];}),
                        "A legal link has no return route");
                if(!reached[edge.to]){reached[edge.to]=true;todo.push_back(edge.to);}
                ++edges;
            }
        }
        require(ids.size()==cells.size(),"A district is unreachable");
        sites+=ids.size();
    }
    log<<boards.size()<<" maps, "<<sites<<" unique city-local district IDs and "<<edges/2
       <<" bidirectional legal links. Every site is reachable without ghost links.\n";
}
void checkRejections(const Board& b,const GameRules& rules,std::ostream& log){
    using R=Rejection;
    Settings s{};s.seats=2;s.seed=843121;s.diplomacy=true;
    Match g(b,rules,s);
    g.pendingRegion=-1;
    int a=0,t=int(b.districts[0].links.front().to);
    int other=1;
    while(g.linked(a,other) || b.districts[a].region==b.districts[other].region)++other;
    g.cells[a].owner=g.cells[other].owner=0;g.cells[t].owner=1;
    g.cells[a].troops=4;g.players[0].commander=a;g.players[0].stars=0;
    std::set<R> covered;
    auto reject=[&](Command c,R code,int player=0){
        auto before=g.fingerprint();
        auto check=g.validate(player,c);
        require(check.error==code && !check.explanation().empty(),"Unexpected rejection code");
        auto p=preview(g,player,c);
        require(p==submit(g,player,c) && g.fingerprint()==before && g.orders().empty(),"Rejection changed the match");
        require(parseObject(p).GetNamedString(L"code")==winrt::to_hstring(check.code()),"Bad rejection payload");
        covered.insert(code);
    };
    reject({Order::EndPhase},R::WrongSeat,1);
    reject({Order(-1)},R::UnknownOrder);
    reject({Order::EndPhase,0},R::UnexpectedField);
    reject({Order::Deploy,-1,INT_MAX,1},R::BadDistrict);
    reject({Order::Deploy,-1,t,1},R::WrongOwner);
    reject({Order::Deploy,-1,a,INT_MIN},R::BadAmount);
    reject({Order::EndPhase},R::UnspentDraft);
    reject({Order::Trade,-1,-1,1},R::NeedsStars);
    reject({Order::Build,-1,a,INT_MAX},R::FacilityLocked);
    reject({Order::Recruit,-1,a},R::CommanderPresent);
    reject({Order::Roll,a,t,2},R::WrongPhase);
    g.cells[a].hall=true;
    reject({Order::Build,-1,a,1},R::SiteOccupied);
    g.pendingRegion=int(b.districts[a].region);
    reject({Order::Deploy,-1,a,1},R::HallRequired);
    reject({Order::PlaceHall,-1,other},R::WrongRegion);
    g.pendingRegion=-1;g.phase=Phase::Neutral;
    reject({Order::AddNeutral,-1,a,1},R::CannotAddNeutral);
    g.phase=Phase::Attack;g.armed=true;
    reject({Order::ArmPower},R::PowerUnavailable);
    reject({Order::Fire,a,t},R::CannotFire);
    reject({Order::Airlift,a,other,1},R::CannotAirlift);
    reject({Order::Occupy,a,t,3},R::NoCapture);
    g.cells[a].troops=1;
    reject({Order::Roll,a,t,1},R::NeedsTroops);
    g.cells[a].troops=4;g.phase=Phase::Fortify;
    reject({Order::Move,a,other,1},R::NoRoute);
    g.fortified=true;
    reject({Order::Move,a,other,1},R::AlreadyFortified);
    reject({Order::Offer,2,0,1},R::BadOpponent);
    reject({Order::Offer,4,1,1},R::BadTerm);
    g.players[0].stars=2;g.offered=true;
    reject({Order::Offer,2,1,1},R::CannotOffer);
    g.winner=0;g.phase=Phase::Finished;
    reject({Order::EndPhase},R::Finished);
    require(covered.size()==size_t(R::CannotAddNeutral),"Missing rejection fixture");
    log<<covered.size()<<" rule rejections left the complete state and order log unchanged. Preview and submit matched.\n";
}

void checkPrivacy(const std::vector<Board>& boards,const GameRules& rules,std::ostream& log) {
    int views=0,forecasts=0;
    for(int card=0;card<10;++card){
        const auto& b=boards[card%boards.size()];
        Settings options{};options.seed=8331+card;
        options.newLeader=card>=5;options.humanFaction=card%5;
        options.seats=card%2?2:5;options.neutrals=card%2?3:0;
        options.humans=card%3?1:options.seats;options.spectator=card%4==0;
        Match a(b,rules,options);
        ++options.seed;
        Match hidden(b,rules,options);
        // Identical public positions with independently initialized dice streams.
        int target=int(b.districts.front().links.front().to);
        a.phase=Phase::Attack;a.draft=0;a.pendingRegion=-1;
        a.cells[0]={0,6};a.cells[target]={1,4};a.cells[0].facility=Facility::Missile;
        a.players[0].commander=0;a.players[0].stars=3;a.armed=true;
        a.players[1].commander=target;
        hidden.players=a.players;hidden.cells=a.cells;hidden.phase=a.phase;hidden.draft=0;
        hidden.pendingRegion=-1;hidden.armed=true;hidden.neutralSide=a.neutralSide;
        require(a.fingerprint()!=hidden.fingerprint(),"Missing hidden difference");
        for(int side=0;side<options.seats;++side){
            auto left=view(a,side),right=view(hidden,side);
            require(left==right && digest(left)==digest(right) && legal(a,side)==legal(hidden,side),
                    "Hidden state leaked to a seat");
            require(left.find("seed")==std::string::npos && left.find("history")==std::string::npos,
                    "Private key in observation");
            for(Command command:{Command{Order::Roll,0,target,3},Command{Order::Fire,0,target}}){
                require(preview(a,side,command)==preview(hidden,side,command),"Hidden state leaked through a preview");
                ++forecasts;
            }
            ++views;
        }
        for(int level=0;level<4;++level)require(same(a.decideFor(level),hidden.decideFor(level)),"Hidden state changed strategy");
    }
    log<<views<<" paired seat views, action lists and hashes and "<<forecasts
       <<" paired previews were byte-identical with different private dice. All ten commanders and four AI levels passed.\n";
}
}

void verify(const std::vector<Board>& boards,const GameRules& rules,std::ostream& log){
    checkBoards(boards,log);
    checkRejections(boards.at(1),rules,log);
    checkPrivacy(boards,rules,log);
    std::array<int,18> counts{};
    int completed=0,exact=0,stochastic=0,decisions=0;
    for(unsigned run=0;run<20;++run){
        std::mt19937 pick(819700+run);
        unsigned episode=0;
        for(int remaining=1000;remaining>0;){
            const Board& board=boards[(run+episode)%boards.size()];
            Settings s{};
            s.seed=871000+run*1000+episode++;
            s.seats=2+int(run%4);s.hallsToWin=s.seats;
            s.humanFaction=int(run%5);s.newLeader=run%3!=0;s.difficulty=int(run/2%4);
            s.diplomacy=true;s.manual=s.seats>=3 && run%3!=0;s.neutrals=s.seats==2?1+int(run%3):0;
            s.connectedFortify=run%2==0;s.finalRound=10;
            Match g(board,rules,s),wire(board,rules,s);
            while(remaining && g.winner<0){
                auto choices=g.legalOrders(g.current);
                require(!choices.empty(),"Random legal player got stuck");
                if(remaining%13==0){
                    require(listed(choices,g.decide()),"An AI decision was missing from the legal list");
                    ++decisions;
                }
                auto choice=choices[pick()%choices.size()];
                auto c=choice.command;
                if(choice.maximum>c.amount){
                    int value=c.amount+int(pick()%unsigned(choice.maximum-c.amount+1));
                    if(value!=choice.except)c.amount=value;
                }
                require(bool(g.validate(g.current,c)),"An advertised legal order was rejected");
                auto encoded=encodeOrder(board,c);
                auto received=decodeOrder(board,parseObject(encoded));
                require(same(c,received),"Order fields did not survive the wire format");
                auto before=g.fingerprint();
                auto predicted=preview(g,g.current,c);
                require(g.fingerprint()==before && g.orders().size()==wire.orders().size(),"Dry run advanced real match");
                auto event=submit(g,g.current,c);
                require(event==submit(wire,wire.current,received),"Wire event diverged");
                if(c.order==Order::Roll || c.order==Order::Fire){
                    require(parseObject(predicted).GetNamedString(L"kind")==L"distribution","Missing probabilistic preview");
                    ++stochastic;
                }else{
                    require(predicted==Object{}.text("kind","exact").raw("event",event).str(),"Exact preview diverged");
                    ++exact;
                }
                ++counts[size_t(c.order)];
                --remaining;
            }
            require(g.fingerprint()==wire.fingerprint(),"Replay dice or final state differed");
            if(g.winner>=0){
                ++completed;
                require(g.legalOrders(g.current).empty(),"Finished match offered a legal order");
            }
        }
    }
    log<<"20 independent random-legal streams x 1000 orders, "<<completed<<" completed episodes. "
       <<exact<<" exact previews, "<<stochastic<<" distribution previews, "<<decisions<<" native decisions checked.\n";
    for(int i=0;i<int(counts.size());++i)log<<orderSpec(Order(i))->type<<" "<<counts[i]<<"\n";
    require(std::all_of(counts.begin(),counts.end(),[](int n){return n>0;}),"Some order types were not exercised");
    log<<"All 20000 events and all final fingerprints matched after JSON order round trips. No stuck state.\n";
}
}
