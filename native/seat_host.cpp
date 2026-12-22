#include "seat_host.h"
#include "seat_json.h"
#include <algorithm>
#include <cmath>
#include <limits>

namespace seat {
namespace {
constexpr size_t maxReason=256,maxNotes=1024;
using winrt::to_hstring;
using winrt::to_string;
using winrt::Windows::Data::Json::JsonValueType;

[[noreturn]] void fail(std::string code,std::string_view field,std::string_view hint) {
    throw BadRequest{std::move(code),Object{}.text("field",field).text("hint",hint).str()};
}
// Reject unexpected properties instead of silently ignoring a typo, forged
// seat, or an extra amount on an order which has no quantity.
void fields(const JsonObject& in,std::initializer_list<const char*> allowed) {
    for(auto pair:in){
        auto key=to_string(pair.Key());
        if(std::none_of(allowed.begin(),allowed.end(),[&](auto v){return v && key==v;})){
            Object value;
            value.flag("untrusted",true).text("text",key.size()<=96?key:"(long field name)");
            throw BadRequest{"UNEXPECTED_FIELD",Object{}.raw("field",value.str())
                .text("hint","Use only the fields listed for this operation.").str()};
        }
    }
}
bool has(const JsonObject& in,const char* key){return in.HasKey(to_hstring(key));}
JsonObject object(const JsonObject& in,const char* key) {
    if(!has(in,key) || in.GetNamedValue(to_hstring(key)).ValueType()!=JsonValueType::Object)
        fail("BAD_FIELD",key,"Expected an object.");
    return in.GetNamedObject(to_hstring(key));
}
std::string text(const JsonObject& in,const char* key,size_t limit=128) {
    if(!has(in,key) || in.GetNamedValue(to_hstring(key)).ValueType()!=JsonValueType::String)
        fail("BAD_FIELD",key,"Expected a string.");
    auto value=to_string(in.GetNamedString(to_hstring(key)));
    if(value.size()>limit)throw BadRequest{"TEXT_LIMIT",Object{}.text("field",key)
        .num("bytes",value.size()).num("max_bytes",limit).str()};
    return value;
}
long long integer(const JsonObject& in,const char* key,long long lo=INT_MIN,long long hi=INT_MAX) {
    if(!has(in,key) || in.GetNamedValue(to_hstring(key)).ValueType()!=JsonValueType::Number)
        fail("BAD_FIELD",key,"Expected an integer.");
    double v=in.GetNamedNumber(to_hstring(key));
    if(!std::isfinite(v) || std::floor(v)!=v || v<double(lo) || v>double(hi))
        throw BadRequest{"BAD_INTEGER",Object{}.text("field",key).num("min",lo).num("max",hi)
            .num("value",v).str()};
    return static_cast<long long>(v);
}
bool flag(const JsonObject& in,const char* key) {
    if(!has(in,key))return false;
    if(in.GetNamedValue(to_hstring(key)).ValueType()!=JsonValueType::Boolean)
        fail("BAD_FIELD",key,"Expected true or false.");
    return in.GetNamedBoolean(to_hstring(key));
}
std::string untrusted(std::string_view value) {
    return Object{}.flag("untrusted",true).text("text",value).str();
}
int district(const Board& board,const JsonObject& order,const char* field) {
    auto value=text(order,field);
    auto name=to_hstring(value);
    for(int i=0;i<int(board.districts.size());++i)if(board.districts[i].id==name)return i;
    throw BadRequest{"BAD_DISTRICT",Object{}.text("field",field).raw("value",untrusted(value))
        .text("hint","Use the district IDs from query map.").str()};
}
std::string failure(const BadRequest& error){
    return Object{}.text("code",error.code).raw("detail",error.detail).str();
}
size_t countProperties(const JsonObject& input) {
    size_t count=input.Size();
    for(auto pair:input){
        auto value=pair.Value();
        if(value.ValueType()==JsonValueType::Object)count+=countProperties(value.GetObject());
        if(value.ValueType()==JsonValueType::Array){
            for(auto item:value.GetArray())if(item.ValueType()==JsonValueType::Object)
                count+=countProperties(item.GetObject());
        }
    }
    return count;
}
}

JsonObject parseObject(const std::string& line) {
    if(line.size()>16384)fail("REQUEST_TOO_LARGE","line","Limit each JSON object to 16384 UTF-8 bytes.");
    // Windows.Data.Json silently overwrites duplicate keys. Count the actual
    // properties before parsing, including escaped spellings of the same key.
    size_t properties=0;
    int depth=0;
    bool quoted=false,escaped=false;
    for(char c:line){
        if(escaped){escaped=false;continue;}
        if(quoted && c=='\\'){escaped=true;continue;}
        if(c=='"')quoted=!quoted;
        if(quoted)continue;
        if(c==':')++properties;
        if(c=='{' || c=='[')++depth;
        if(c=='}' || c==']')--depth;
        if(depth>12)fail("INVALID_JSON","line","Limit nesting to twelve levels.");
    }
    if(!line.empty() && !MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,line.data(),int(line.size()),nullptr,0))
        fail("INVALID_JSON","line","Send UTF-8 JSON.");
    JsonObject in{nullptr};
    if(!JsonObject::TryParse(to_hstring(line),in))fail("INVALID_JSON","line","Send one JSON object per line.");
    if(countProperties(in)!=properties)fail("INVALID_JSON","line","Use each property once.");
    return in;
}

Command decodeOrder(const Board& board,const JsonObject& in) {
    auto name=text(in,"type");
    for(int i=0;i<=int(Order::PlaceCommander);++i){
        Command c{Order(i)};
        const auto& spec=*orderSpec(c.order);
        if(name!=spec.type)continue;
        fields(in,{"type",spec.from,spec.to,spec.amount});
        if(spec.from)c.from=c.order==Order::Offer?int(integer(in,spec.from)):district(board,in,spec.from);
        if(spec.to)c.to=c.order==Order::Offer || c.order==Order::Outlaw?
            int(integer(in,spec.to,INT_MIN+1,INT_MAX))-1:district(board,in,spec.to);
        if(spec.amount)c.amount=int(integer(in,spec.amount));
        return c;
    }
    throw BadRequest{"UNKNOWN_ORDER",Object{}.text("field","type").raw("value",untrusted(name))
        .text("hint","Choose an order from query legal.").str()};
}

Host::Host(const std::vector<Board>& boards,const GameRules& rules,const std::string& config) {
    auto in=parseObject(config);
    auto option=[&](const char* key,int fallback,int lo,int hi){
        return has(in,key)?int(integer(in,key,lo,hi)):fallback;
    };
    unsigned seed=has(in,"seed")?unsigned(integer(in,"seed",0,UINT_MAX)):std::random_device{}();
    int level=option("difficulty",1,0,3);
    maxOrders=size_t(option("order_limit",int(maxOrders),1,int(maxOrders)));
    std::wstring city;
    Settings s{};
    if(has(in,"mission")){
        fields(in,{"seed","difficulty","mission","commander","order_limit"});
        int m=option("mission",1,1,missionCount)-1;
        auto& spec=missions[m];
        int faction=option("commander",spec.factions[0]+1,1,5)-1;
        s=missionSettings(m,faction,level,seed);
        city=spec.city;
    }else{
        fields(in,{"seed","difficulty","city","seats","seat","commander","style","halls","manual",
                   "neutrals","diplomacy","conquest","final_round","connected_fortify","order_limit"});
        city=has(in,"city")?std::wstring(to_hstring(text(in,"city"))):L"London";
        s.seed=seed;s.difficulty=level;
        s.seats=option("seats",3,2,5);bound=option("seat",1,1,s.seats)-1;
        s.hallsToWin=option("halls",3,2,5);s.forcedStyle=option("style",-1,-1,4);
        s.neutrals=option("neutrals",0,0,3);s.finalRound=option("final_round",0,0,20);
        s.manual=flag(in,"manual");s.diplomacy=flag(in,"diplomacy");
        s.connectedFortify=flag(in,"connected_fortify");s.conquest=flag(in,"conquest");
        // Reuse the custom match's seat assignment and commander swap logic.
        // The host dispatches all other seats through the native policy.
        s.resizeLocal(bound+1);
        if(has(in,"commander"))s.chooseLocal(bound,option("commander",1,1,15)-1);
    }
    auto found=std::find_if(boards.begin(),boards.end(),[&](auto& b){return b.name==city;});
    if(found==boards.end())fail("BAD_CONFIG","city","Choose a supported city by name.");
    try{game=std::make_unique<Match>(*found,rules,s);}
    catch(const std::runtime_error& e){fail("BAD_CONFIG","settings",e.what());}
    if(game->isCampaign())bound=game->hero;
    // The seed belongs only in a host-owned journal, including when generated.
    in.SetNamedValue(L"seed",winrt::Windows::Data::Json::JsonValue::CreateNumberValue(seed));
    const auto setup=to_string(in.Stringify());
    journal.push_back(Object{}.num("format",1).raw("config",setup)
        .text("start_hash",digest(setup+game->fingerprint())).str());
}

std::string Host::commit(Command command,std::string_view reason,std::string_view memory) {
    auto& g=*game;
    if(g.orders().size()>=maxOrders)fail("ORDER_LIMIT","tick","The configured order limit was reached.");
    int actor=g.current;
    if(!g.validate(actor,command))throw std::logic_error("Cannot record an invalid order");
    auto event=submit(g,actor,command);
    Object entry;
    entry.raw("event",event);
    if(!reason.empty())entry.raw("reason",untrusted(reason));
    if(memory!=notes){entry.raw("notes",untrusted(memory));notes=memory;}
    events.push_back(event);
    // This private checksum covers the entire state, including the future
    // dice stream, and the annotations. Only the public event goes to a seat.
    auto hash=digest(g.fingerprint()+entry.str());
    entry.text("state_hash",hash);
    journal.push_back(entry.str());
    return event;
}

void Host::advanceOpponents() {
    while(game->winner<0 && game->current!=bound && events.size()<maxOrders){
        Command command=game->decide();
        if(!game->validate(game->current,command))throw std::logic_error("Illegal native opponent order");
        commit(command,"Native opponent",notes);
    }
}

void Host::replay(const std::string& record) {
    auto entry=parseObject(record);
    auto event=object(entry,"event");
    auto command=decodeOrder(game->board,object(event,"order"));
    if(!game->validate(game->current,command))throw std::runtime_error("Illegal recorded order");
    auto reason=has(entry,"reason")?text(object(entry,"reason"),"text",maxReason):std::string{};
    auto memory=has(entry,"notes")?text(object(entry,"notes"),"text",maxNotes):notes;
    commit(command,reason,memory);
    // Compare every event, including dice, turn handoffs, payments and text.
    if(journal.back()!=record)throw std::runtime_error("Recorded event differs at tick "+std::to_string(events.size()));
}

std::string Host::summary() const {
    auto& g=*game;
    return Object{}.num("version",1).num("seat",bound+1).num("tick",events.size()).num("round",g.round)
        .text("phase",phaseName(g.phase)).flag("finished",g.winner>=0)
        .num("order_limit",maxOrders).flag("truncated",g.winner<0 && events.size()>=maxOrders)
        .text("view_hash",digest(view(g,bound))).str();
}

std::string Host::query(const JsonObject& in) const {
    auto topic=text(in,"topic");
    const auto& g=*game;
    if(topic=="events"){
        fields(in,{"op","topic","since","limit"});
        auto start=has(in,"since")?size_t(integer(in,"since",0,events.size())):0;
        auto count=has(in,"limit")?size_t(integer(in,"limit",1,64)):16;
        size_t end=std::min(events.size(),start+count);
        Array page;
        for(size_t i=start;i<end;++i)page.push(events[i]);
        return Object{}.raw("events",page.str()).num("next",end).flag("more",end<events.size()).str();
    }
    fields(in,{"op","topic"});
    if(topic=="view")return view(g,bound);
    if(topic=="map")return mapInfo(g);
    if(topic=="legal")return events.size()>=maxOrders?"[]":legal(g,bound);
    if(topic=="notes")return untrusted(notes);
    if(topic=="advice"){
        if(g.winner>=0 || g.current!=bound || events.size()>=maxOrders)return "null";
        auto c=g.decideFor(2);
        if(!g.validate(bound,c))throw std::logic_error("Illegal tactical recommendation");
        return encodeOrder(g.board,c);
    }
    fail("BAD_TOPIC","topic","Choose view, map, legal, events, notes or advice.");
}

std::string Host::execute(const std::string& request) {
    auto& g=*game;
    auto reply=[&](const char* status,std::string_view data){
        auto header=summary();
        header.pop_back();
        return header+",\"status\":"+quotedText(status)+",\"result\":"+std::string(data)+"}";
    };
    try{
        auto in=parseObject(request);
        auto op=text(in,"op");
        if(op=="query")return reply("ok",query(in));
        if(op=="observe"){
            fields(in,{"op"});
            Object info;
            info.text("city",g.board.name).num("draft",g.draft).num("stars",g.players[bound].stars)
                .raw("active",g.winner>=0?"null":std::to_string(g.current+1))
                .raw("last_event",events.empty()?"null":events.back()).raw("deadline_ms","null");
            if(g.winner<0 && g.current==bound && events.size()<maxOrders)
                info.raw("advice",encodeOrder(g.board,g.decideFor(2)));
            return reply("ok",info.str());
        }
        if(op!="preview" && op!="submit" && op!="end_tick" && op!="auto")
            fail("BAD_OPERATION","op","Choose observe, query, preview, submit, end_tick or auto.");
        if(g.winner<0 && events.size()>=maxOrders)fail("ORDER_LIMIT","tick","The configured order limit was reached.");
        fields(in,{"op","tick","view_hash",op=="submit" || op=="preview"?"order":nullptr,
                   op=="preview"?nullptr:"reason",op=="preview"?nullptr:"notes",op=="auto"?"limit":nullptr});
        auto tick=integer(in,"tick",0,INT_MAX);
        if(size_t(tick)!=events.size() || (has(in,"view_hash") && text(in,"view_hash")!=digest(view(g,bound))))
            throw BadRequest{"STALE_VIEW",Object{}.num("sent",tick).num("expected",events.size())
                .text("hint","Observe the current position before retrying.").str()};
        int limit=op=="auto" && has(in,"limit")?int(integer(in,"limit",1,64)):1;
        Command c{Order::EndPhase};
        if(op=="submit" || op=="preview")c=decodeOrder(g.board,object(in,"order"));
        if(op=="auto" && g.winner<0 && g.current==bound)c=g.decide();
        auto valid=g.validate(bound,c);
        if(!valid)return reply("rejected",rejection(g,bound,c,valid));
        if(op=="preview")return reply("preview",preview(g,bound,c));
        auto reason=has(in,"reason")?text(in,"reason",maxReason):std::string{};
        auto memory=has(in,"notes")?text(in,"notes",maxNotes):notes;
        if(reason.empty() && op=="auto")reason="Automatic order";
        auto start=events.size();
        auto event=commit(c,reason,memory);
        // Standing orders are bounded and stop at the first handoff or result.
        while(events.size()-start<size_t(limit) && events.size()<maxOrders && g.winner<0 && g.current==bound){
            c=g.decide();
            if(!g.validate(bound,c))throw std::logic_error("Illegal automatic order");
            commit(c,reason,notes);
        }
        auto own=events.size()-start;
        bool handoff=g.current!=bound;
        advanceOpponents();
        const char* stop=g.winner>=0?"finished":events.size()>=maxOrders?"order_limit":handoff?"handoff":"requested";
        return reply("accepted",Object{}.raw("event",event).num("own_orders",own)
            .num("opponent_orders",events.size()-start-own).num("since",start).text("stop",stop).str());
    }catch(const BadRequest& error){return reply("rejected",failure(error));}
    catch(const winrt::hresult_error&){return reply("rejected",failure({"INVALID_JSON",R"({"field":"line","hint":"Send UTF-8 JSON."})"}));}
}
}
