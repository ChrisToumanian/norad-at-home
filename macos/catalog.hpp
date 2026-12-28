#pragma once
#include <array>
#include <cstring>
#include <cstdint>
#include <algorithm>

// The bundled station tiles are XPRESS-Huffman blocks (MS-XCA). Read the
// original catalog directly so the Mac and Windows builds share one atlas.
namespace mac {
inline bool unpack(const uint8_t* p,size_t size,char* out,size_t length){
    const auto end=p+size;
    if(size<28 || p[7]!=4 || p[4]!=24)return false;
    p+=24;
    uint32_t bytes=0;
    std::memcpy(&bytes,p,4);
    p+=4;
    if(bytes!=size-28)return false;
    if(bytes==length){std::memcpy(out,p,length);return true;}
    size_t written=0;
    while(written<length){
        if(end-p<260)return false;
        // The first 256 bytes give a four-bit code length per symbol.
        unsigned count[16]{},first[16]{},begin[16]{};
        unsigned symbols[512]{};
        auto bits=[&](int i){return (p[i/2]>>(4*(i%2)))&15;};
        for(int i=0;i<512;++i)if(bits(i))++count[bits(i)];
        int index=0;
        for(int n=1;n<=15;++n){
            first[n]=(first[n-1]+count[n-1])*2;
            begin[n]=index;
            for(int i=0;i<512;++i)if(bits(i)==n)symbols[index++]=i;
        }
        p+=256;
        // Bit order is most significant first within little-endian words.
        uint32_t window=0;
        int available=0;
        auto refill=[&]{
            if(end-p<2)return false;
            window|=uint32_t(p[0]|(p[1]<<8))<<(16-available);
            p+=2;available+=16;
            return true;
        };
        if(!refill() || !refill())return false;
        auto consume=[&](int n){
            window<<=n;
            available-=n;
            return available>=16 || refill();
        };
        const size_t stop=std::min(length,written+65536);
        while(written<stop){
            int n=1;
            unsigned code=0;
            for(;n<=15;++n){
                code=(window>>(32-n))-first[n];
                if(code<count[n])break;
            }
            if(n>15 || !consume(n))return false;
            auto symbol=symbols[begin[n]+code];
            if(symbol<256){out[written++]=char(symbol);continue;}
            unsigned extra=(symbol-256)>>4;
            unsigned distance=(1u<<extra)+(extra?window>>(32-extra):0);
            unsigned len=symbol&15;
            if(len==15){
                if(p==end)return false;
                len+=*p++;
                if(len==270){
                    if(end-p<2)return false;
                    len=p[0]|(p[1]<<8);
                    p+=2;
                }
            }
            len+=3;
            if(!consume(extra) || distance>written || len>length-written)return false;
            while(len--){out[written]=out[written-distance];++written;}
        }
    }
    return written==length;
}
}
