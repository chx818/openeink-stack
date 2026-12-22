#pragma once

#include <Arduino.h>
#include <FS.h>
#include <array>
#if EINK_S3_WEB
#include <ArduinoJson.h>
#endif

constexpr int NativeWidth = 104;
constexpr int NativeHeight = 212;
constexpr size_t PlaneSize = NativeWidth / 8 * NativeHeight;
constexpr int CanvasWidth = NativeHeight;
constexpr int CanvasHeight = NativeWidth;

struct Frame {
    std::array<uint8_t, PlaneSize> bw, red;
    Frame() { bw.fill(0xff); red.fill(0); }
    void pixel(int x, int y, bool redInk);
};

enum class Refresh { Failed, Unchanged, Partial, Full };
uint32_t frameCrc(const uint8_t *data, size_t size);
bool initPanel();
struct BleSignal {
    int16_t rssi = 0;
    time_t at = 0;
    bool advertisement = false;
    void update(int value, bool scan=false) {
        if (value < -127 || value >= 0) return;
        rssi=value;
        at=time(nullptr);
        advertisement=scan;
    }
};
BleSignal lastPanelSignal();
Refresh applyFrame(const char *address, const Frame &frame, bool forceFull, uint32_t &elapsedMs,
                   time_t target = 0, bool partialOnly = false);
#if EINK_S3_WEB
struct AlbumRequest {
    enum Op : uint8_t {Stop,Play,Delete,Info,Push} op=Info;
    uint8_t slot=0,mask=0,expectedMask=0,capacity=0,error=0,lastError=0;
    uint16_t minutesWanted=0,minutes=0;
    bool checked=false,uploading=false;
    uint8_t *pixels=nullptr;
};
#endif
struct Xl3Transfer {
    fs::File &image;
    fs::File &previous;
    uint32_t bwCrc, redCrc, previousBwCrc, previousRedCrc;
    bool forceFull;
    uint8_t blink;
    uint16_t partialCount = 0;
    time_t target = 0;
    time_t expires = 0;
    bool hardwareTimeout = false;
    bool preferFlash = true;
    bool usedFlash = false;
    bool refreshIdentical = true;
    bool repaintCurrent = false;
#if EINK_S3_WEB
    void (*betweenBlocks)() = nullptr;
    void (*progress)(const char *) = nullptr;
    uint16_t *interval = nullptr;
    uint32_t commitMs = 0;
    bool verifyOnly = false;
    AlbumRequest *album = nullptr;
    bool profileOnly = false;
    int8_t profileRequest = -1, profileRead = -1;
#endif
};
bool readXl3Native(fs::File &file, size_t offset, uint8_t *bw, uint8_t *red, size_t count);
Refresh applyXl3(const char *address, Xl3Transfer &transfer);
#if EINK_S3_WEB
struct ClockIdentity {
    uint32_t width, generation, crc, style;
    bool digestAvailable=false;
    uint32_t canvasCrc=0;
    bool operator==(const ClockIdentity &other) const {
        return width==other.width && generation==other.generation && crc==other.crc && style==other.style &&
               digestAvailable==other.digestAvailable && (!digestAvailable || canvasCrc==other.canvasCrc);
    }
};
#endif
struct TagClockStatus {
    bool omProfiles = false, omInvPass = false;
    uint16_t width = 0, height = 0;
    bool known = false, timeKnown = false, synced = false, cardApplied = false, valid = false;
    uint32_t localSeconds = 0, generation = 0, displayedMinute = 0;
    uint16_t batteryMv = 0, partialCount = 0, policyRevision = 0;
    int8_t temperature = -128;
    uint8_t sensorFlags = 0, failures = 0, refreshMode = 0, flags = 0;
    uint32_t retrySeconds = 0, successfulCount = 0, activeCardCrc = 0;
    std::array<uint8_t, 12> policy{};
#if EINK_S3_WEB
    std::array<uint8_t,32> style{};
    uint8_t view = 255;
    uint32_t styleCrc = 0;
    bool protectedCard = false, digestAvailable=false;
    uint32_t canvasCrc=0;
    bool fullSince(uint32_t before) const {
        // A minute tick may finish before the BLE status read. Subtract all
        // consecutive partials to locate the last successful full refresh.
        return valid && timeKnown && (flags&7)==1 && successfulCount>before &&
               partialCount<successfulCount-before && partialCount!=0xffff &&
               (partialCount ? refreshMode==2 : refreshMode==1);
    }
    ClockIdentity identity() const { return {width,generation,activeCardCrc,styleCrc,digestAvailable,canvasCrc}; }
#endif
};
#if EINK_S3_WEB
inline bool confirmedCanvas(const TagClockStatus &fresh,const ClockIdentity &target,uint32_t before,bool restore){
    return fresh.valid && fresh.identity()==target && fresh.view==(restore?0:2) &&
        (fresh.flags&7)==1 && fresh.successfulCount>before && (restore || (fresh.sensorFlags&32));
}
#endif
struct TagClockTransfer {
#if EINK_S3_WEB
    const ClockIdentity *expected = nullptr;
    const uint8_t *canvas = nullptr;
    size_t canvasBytes=0;
    bool omProfileOnly=false, canvasPolicy=false, restoreClassic=false, repaintCurrent=false, allowPartial=false;
    void (*progress)(const char *)=nullptr;
    uint16_t *interval=nullptr;
    bool *commitSent = nullptr;
    uint32_t *commitAtMs = nullptr;
    uint32_t *countBeforeCommit = nullptr;
#endif
    bool sync = false;
    const uint8_t *policy = nullptr, *card = nullptr;
    size_t cardSize = 0;
    uint32_t cardCrc = 0;
    uint32_t (*localSeconds)() = nullptr;
};
bool exchangeTagClock(const char *address, const TagClockTransfer &transfer, TagClockStatus &status);
#if EINK_S3_WEB
Refresh repaintLegacy(const char *address);
void scanEinkDisplays(JsonArray results, void (*sample)(const char*,int), bool active);
#endif
