// Read-only migration of pre-P5 files. Never write new pictures to LittleFS.
void pictures(){
    if(!authorize())return;
    PsramJsonAllocator memory;
    JsonDocument data(&memory);
    if(!server.hasArg("slot")){
        auto rows=data["items"].to<JsonArray>();
        for(unsigned i=0;i<gallery::Limit;++i){
            if(!LittleFS.exists(gallery::path(i)))continue;
            gallery::Header h{};
            auto item=rows.add<JsonObject>();item["slot"]=i;
            if(!gallery::read(gallery::path(i),h)){item["error"]=true;continue;}
            item["name"]=String(h.name);item["crc"]=h.crc;
        }
        data["limit"]=gallery::Limit;
        data["free"]=LittleFS.totalBytes()-LittleFS.usedBytes();
        String body;serializeJson(data,body);return reply(200,body);
    }
    const String key=server.arg("slot");
    if(key.length()!=1 || key[0]<'0'||key[0]>='0'+gallery::Limit)return reply(400,R"({"error":"图片编号无效"})");
    const unsigned slot=key[0]-'0';
    const auto path=gallery::path(slot);
    gallery::Header h{};
    {
        auto pixels=gallery::buffer();
        if(!pixels || !gallery::read(path,h,pixels.get()))return reply(404,R"({"error":"图片不存在或已损坏"})");
        server.sendHeader("Cache-Control","no-store");
        server.send_P(200,"application/octet-stream",reinterpret_cast<const char*>(pixels.get()),gallery::Bytes);
        return;
    }
}
