#pragma once
#include <Arduino.h>
#include <LittleFS.h>
#include <memory>
#include "panel.h"

// Files are addressed only by slot, never by a user-provided filename.
namespace gallery {
constexpr size_t Bytes=30000;
constexpr unsigned Limit=8;
struct Header {uint32_t magic,crc; char name[64];};
constexpr uint32_t Magic=0x31434950;
using Buffer=std::unique_ptr<uint8_t,decltype(&free)>;
inline Buffer buffer(){return Buffer(static_cast<uint8_t*>(ps_malloc(Bytes)),free);}
inline String path(unsigned slot){return "/gallery-"+String(slot)+".pic";}
inline bool valid(const uint8_t *p,uint32_t crc){
    if(!p || frameCrc(p,Bytes)!=crc)return false;
    for(size_t i=0;i<Bytes/2;i++)if((p[i]|p[i+Bytes/2])!=255)return false;
    return true;
}
inline bool read(const String &file,Header &h,uint8_t *pixels=nullptr){
    auto f=LittleFS.open(file,"r");
    return f && f.size()==sizeof(h)+Bytes && f.read(reinterpret_cast<uint8_t*>(&h),sizeof h)==sizeof h &&
        h.magic==Magic && !h.name[63] && h.name[0] && (!pixels || (f.read(pixels,Bytes)==Bytes && valid(pixels,h.crc)));
}
inline bool isPhoto(const String &layout){return layout.startsWith("{\"picture\":");}
inline bool loadLast(const String &prefix,uint8_t *pixels,uint32_t crc){
    auto f=LittleFS.open(prefix+".last","r");
    return f && f.size()==Bytes && f.read(pixels,Bytes)==Bytes && valid(pixels,crc);
}
}
