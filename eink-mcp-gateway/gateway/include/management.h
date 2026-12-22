#pragma once

#include <Arduino.h>
#include <memory>
#include <ArduinoJson.h>

struct ManagementCommand {
    char previousId[65]{};
    char action[16]{}, id[65]{}, address[18]{}, kind[4]{};
    bool enabled = true, preferFlash = true, dynamicPreview = false;
    bool forceTemplate=false;
    uint32_t expectedCanvasCrc=0;
    bool tagClock = false, takeLocal = false, restoreClassic = false;
    bool localOnly = false;  // Ignore VPS frame delivery.
    bool remoteManaged = false;  // Register for telemetry and explicit field subscriptions.
    String clockConfig, clockSnapshot, lineVersion;
    std::shared_ptr<uint8_t> picture; // PSRAM, released after the queued operation
    uint32_t lineCrc=0;
    int pollSeconds = 30;
};

String formerCanvasKey(const String &id,const String &address);
bool readCanvasDraft(const String &key,bool staged,JsonDocument &result);
void startManagement(const String &password);
bool managementQueued();
bool takeManagementCommand(ManagementCommand &command);
void publishManagement(JsonObjectConst state);
void publishClockLines(size_t slot,const char *id,const String &version,const uint8_t *base,const char *layout,unsigned width=0,const uint8_t *weather=nullptr);
constexpr auto LocalFieldFile="/local-fields.json";
void publishFieldResult(const String &id,const String &json);
void managementProgress(const char *message);
void finishManagement(const char *message);
