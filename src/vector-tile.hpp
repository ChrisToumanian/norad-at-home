#pragma once
#include "instruments.hpp"

// Minimal protobuf reader shared by AIS and protected-area vector tiles.
namespace hud::mvt {
inline bool varint(string_view& data,uint64_t& value){
    value=0;
    for(int i=0;i<64 && !data.empty();i+=7){
        auto b=static_cast<unsigned char>(data.front());data.remove_prefix(1);
        if(i==63 && b>1)return false;
        value|=uint64_t(b&127)<<i;
        if(!(b&128))return true;
    }
    return false;
}
template<class F> bool fields(string_view data,F consume){
    while(!data.empty()){
        uint64_t tag=0,n=0;
        if(!varint(data,tag) || tag<8 || tag>UINT32_MAX)return false;
        if((tag&7)==0){
            if(!varint(data,n))return false;
            consume(unsigned(tag),n,string_view{});
        }else{
            switch(tag&7){
            case 1:n=8;break;
            case 2:if(!varint(data,n))return false;break;
            case 5:n=4;break;
            default:return false;
            }
            if(n>data.size())return false;
            consume(unsigned(tag),0,data.substr(0,size_t(n)));
            data.remove_prefix(size_t(n));
        }
    }
    return true;
}
} // namespace hud::mvt
