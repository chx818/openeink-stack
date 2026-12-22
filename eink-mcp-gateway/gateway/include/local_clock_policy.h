#pragma once
#include <ArduinoJson.h>
#include <cstdint>

namespace localclock {
inline bool encode(JsonObjectConst cfg,uint8_t *out) {
    for (auto k:{"sync_interval_seconds","telemetry_interval_seconds"})
        if (!cfg[k].is<int>() || cfg[k].as<int>()<60 || cfg[k].as<int>()>604800) return false;
    auto p=cfg["policy"].as<JsonObjectConst>();
    for (auto k:{"autonomous_enabled","night_enabled","temp_guard"}) if (!p[k].is<bool>()) return false;
    auto valid=[&](const char *k,int lo,int hi) {
        return p[k].is<int>() && p[k].as<int>()>=lo && p[k].as<int>()<=hi;
    };
    if (!valid("interval_minutes",1,60) || !valid("full_interval_minutes",1,1440) ||
        !valid("max_partials",0,1440) || !valid("night_start_hour",0,23) ||
        !valid("night_end_hour",0,23) || !valid("night_interval_minutes",1,60) ||
        !valid("min_temp",-40,84) || !valid("max_temp",-39,85) ||
        p["min_temp"].as<int>()>=p["max_temp"].as<int>()) return false;
    out[0]=1;
    out[1]=(p["autonomous_enabled"]?1:0)|(p["night_enabled"]?2:0)|(p["temp_guard"]?4:0);
    if (!p["om_profile"].isNull()) {
        if (!valid("om_profile",0,4)) return false;
        out[1]|=p["om_profile"].as<int>()<<3;
    }
    out[2]=p["interval_minutes"].as<int>();
    const int full=p["full_interval_minutes"],partial=p["max_partials"];
    out[3]=full&255; out[4]=full>>8; out[5]=partial&255; out[6]=partial>>8;
    out[7]=p["night_start_hour"].as<int>(); out[8]=p["night_end_hour"].as<int>();
    out[9]=p["night_interval_minutes"].as<int>();
    out[10]=p["min_temp"].as<int>(); out[11]=p["max_temp"].as<int>();
    return true;
}
inline void describe(JsonObject cfg,const uint8_t *p) {
    cfg["sync_interval_seconds"]=21600;
    cfg["telemetry_interval_seconds"]=1800;
    auto policy=cfg["policy"].to<JsonObject>();
    policy["autonomous_enabled"]=bool(p[1]&1);
    policy["night_enabled"]=bool(p[1]&2);
    policy["temp_guard"]=bool(p[1]&4);
    if (p[1]>>3) policy["om_profile"]=p[1]>>3;
    policy["interval_minutes"]=p[2];
    policy["full_interval_minutes"]=p[3]+256*p[4];
    policy["max_partials"]=p[5]+256*p[6];
    policy["night_start_hour"]=p[7]; policy["night_end_hour"]=p[8];
    policy["night_interval_minutes"]=p[9];
    policy["min_temp"]=int8_t(p[10]); policy["max_temp"]=int8_t(p[11]);
}
}
