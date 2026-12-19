#pragma once
#include <charconv>
#include <stdexcept>
#include <string>
#include <string_view>
#ifndef RISK_MOBILE
#include <winrt/base.h>
#endif

// The run record and view hash use a fixed field order, UTF-8 and
// locale-independent numbers. Only the host parser accepts external JSON.
namespace seat {
inline std::string quotedText(std::string_view value) {
    constexpr char hex[]="0123456789abcdef";
    std::string out;
    out.reserve(value.size()+2);
    out+='"';
    for(unsigned char c:value){
        if(c<32){out+="\\u00";out+=hex[c>>4];out+=hex[c&15];}
        else {if(c=='\\' || c=='"')out+='\\';out+=char(c);}
    }
    out+='"';
    return out;
}
#ifdef RISK_MOBILE
// JSON uses UTF-16 escapes. wchar_t is 32 bits in WebAssembly and 16 on Windows.
inline std::string quotedText(std::wstring_view value) {
    constexpr char hex[]="0123456789abcdef";
    std::string out="\"";
    auto escape=[&](unsigned unit) {
        out+="\\u";
        for(int shift=12;shift>=0;shift-=4)out+=hex[(unit>>shift)&15];
    };
    for(unsigned c:value) {
        if(c>=32 && c<127) {
            if(c=='\\' || c=='"')out+='\\';
            out+=char(c);
        } else if(c<=0xffff)escape(c);
        else {
            c-=0x10000;
            escape(0xd800+(c>>10));
            escape(0xdc00+(c&1023));
        }
    }
    out+='"';
    return out;
}
#else
inline std::string quotedText(std::wstring_view value){return quotedText(winrt::to_string(value));}
#endif
inline std::string number(double value) {
    char buffer[64];
    auto result=std::to_chars(buffer,buffer+sizeof(buffer),value);
    if(result.ec!=std::errc{})throw std::runtime_error("Invalid numeric result");
    return {buffer,result.ptr};
}
struct Object {
    std::string data="{";
    Object& raw(std::string_view key,std::string_view encoded){
        if(data.size()>1)data+=',';
        data+=quotedText(key);data+=':';data+=encoded;return *this;
    }
    Object& text(std::string_view key,std::wstring_view value){return raw(key,quotedText(value));}
    Object& text(std::string_view key,std::string_view value){return raw(key,quotedText(value));}
    template<class N> Object& num(std::string_view key,N value){
        if constexpr(std::is_integral_v<N>)return raw(key,std::to_string(value));
        else return raw(key,number(value));
    }
    Object& flag(std::string_view key,bool value){return raw(key,value?"true":"false");}
    std::string str() const {return data+"}";}
};
struct Array {
    std::string data="[";
    void push(std::string_view encoded){if(data.size()>1)data+=',';data+=encoded;}
    std::string str() const {return data+"]";}
};
inline std::string digest(std::string_view content){
    std::uint64_t n=14695981039346656037ull;
    for(unsigned char c:content){n^=c;n*=1099511628211ull;}
    std::string hex(16,'0');
    for(int i=15;i>=0;--i){hex[i]="0123456789abcdef"[n&15];n>>=4;}
    return hex;
}
}
