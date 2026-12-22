#pragma once
#if EINK_S3_WEB
#include <ArduinoJson.h>
#include <Preferences.h>
#include "gateway_config.h"

namespace qw {
void begin(Preferences &store,ArduinoJson::Allocator &ram);
bool configure(JsonObjectConst request);
void describe(JsonObject out);
void report(JsonObject out);
void receive(JsonObjectConst reply);
void localInfo(JsonObject out);
void localOverride();
bool setSchedule(JsonObjectConst input);
bool refresh(const char *target=nullptr);
bool classic(const DisplayConfig &screen);
bool setClassic(const DisplayConfig &screen,bool on);
bool selected(const DisplayConfig &screen);
bool ready();
bool available(const char *id);
String field(const char *id);
bool merge(const DisplayConfig &screen,uint16_t width,uint32_t style,uint8_t *bytes,uint32_t activeCrc,bool explicitRows=false);
bool due(time_t now);
void step(time_t now);
}
#endif
