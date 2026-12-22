#include <Arduino.h>
#include <ArduinoJson.h>
#include <SHA2Builder.h>
#include <HTTPClient.h>
#include <LittleFS.h>
#include <NetworkClientSecure.h>
#include <Preferences.h>
#include <WiFi.h>
#include <esp_heap_caps.h>
#include <esp_rom_crc.h>
#include <esp_system.h>
#include <mbedtls/base64.h>
#include <sys/time.h>
#include <memory>
#include <atomic>
#if EINK_S3_WEB
#include <mbedtls/platform.h>
#include <ESPmDNS.h>
#include <esp_ota_ops.h>
#include <esp32-hal-rgb-led.h>
#endif
#include "gateway_config.h"
#include "date_glyphs.h"
#include "panel.h"
#if EINK_S3_WEB
#include "management.h"
#include "gallery.h"
#include "psram_json.h"
#include "local_clock_policy.h"
#include "m3_local.h"
#include "screen_layout.h"
#include "field_layout.h"
#include "qweather.h"
SET_LOOP_TASK_STACK_SIZE(16384);
extern "C" bool verifyRollbackLater() { return true; }
#endif

namespace {
constexpr time_t MinimumTime = 1700000000;
constexpr size_t ImageWidth = 250, ImageHeight = 122;
constexpr size_t ImageStride = (ImageWidth+7)/8, ImagePlane = ImageStride*ImageHeight;
constexpr size_t MaxAssetSize = 45000;
constexpr const char *AssetPath = "/m3-assets.json";
#if EINK_S3_WEB
// Register once before starting network tasks. The IDF TLS allocator also
// uses heap_caps_free, so objects created before setup can still be freed.
constexpr size_t InternalLimit = 256;
std::atomic<uint32_t> tlsPsramAllocs{0};
#if defined(MBEDTLS_PLATFORM_MEMORY) && !defined(MBEDTLS_PLATFORM_CALLOC_MACRO) && !defined(MBEDTLS_PLATFORM_FREE_MACRO)
void *tlsCalloc(size_t count, size_t size) {
    if (count && size > SIZE_MAX / count) return nullptr;
    if (count * size > InternalLimit) {
        void *p = heap_caps_calloc(count, size, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
        if (p) {
            tlsPsramAllocs.fetch_add(1, std::memory_order_relaxed);
            return p;
        }
    }
    return heap_caps_calloc(count, size, MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
}
#endif

void configureMemory() {
    if (!psramFound()) return;
    heap_caps_malloc_extmem_enable(InternalLimit);
#if defined(MBEDTLS_PLATFORM_MEMORY) && !defined(MBEDTLS_PLATFORM_CALLOC_MACRO) && !defined(MBEDTLS_PLATFORM_FREE_MACRO)
    if (mbedtls_platform_set_calloc_free(tlsCalloc, heap_caps_free) != 0)
        Serial.println("TLS allocator unchanged");
#endif
}

PsramJsonAllocator assetMemory;
#endif
Preferences prefs;
#if EINK_S3_WEB
JsonDocument assets(&assetMemory);
#else
JsonDocument assets;
#endif
String ssid, wifiPassword, token, etag;
uint32_t lastPollMs = 0, lastWifiMs = 0;
bool fsReady = false, panelReady = false, pollDue = true;
#if EINK_S3_WEB
struct LocalLines {
#ifdef ARDUINO
    static void *operator new(size_t n,const std::nothrow_t &) noexcept { return ps_malloc(n); }
    static void operator delete(void *ptr) noexcept { free(ptr); }
#endif
    uint32_t before;
    uint8_t original[1728];
    char layout[m3lines::MaxLayout+1];
    int8_t sources[5]={0,1,2,-1,-1};
};
static_assert(sizeof(m3local::Initial)==m3lines::CardSize);
#endif
struct TagClockState {
    TagClockStatus status;
#if EINK_S3_WEB
    String cloudGrant;
    String pendingWeather;
    String localSettings;
    std::unique_ptr<LocalLines> lines;
    uint32_t commitAttempts=0,confirmedCommits=0,commitAt=0,lastConfirmMs=0,countBeforeCommit=0;
    bool lastReconnected=false;
    std::unique_ptr<m3local::Baseline> pinned;
    m3local::Example example = m3local::Example::Unknown;
#endif
    String cache, telemetry;
    time_t lastSync = 0, lastTelemetry = 0;
    uint32_t retryAt = 0;
    unsigned failures = 0;
    bool loaded = false, forceSync = false, inspect = false;
};
#if EINK_S3_WEB
// Immutable, verified pixels can outlive an edit while a heartbeat is in flight.
struct LocalSnapshot {
    char id[65]{};
    unsigned width=0;
    const char *kind=nullptr;
    uint32_t generation=0,crc=0;
    time_t confirmed=0;
    std::atomic<bool> published{false};
    uint8_t *bytes=nullptr;
    size_t length=0;
    ~LocalSnapshot(){free(bytes);}
};
using PreviewPtr=std::shared_ptr<LocalSnapshot>;
#endif

struct DisplayState {
    TagClockState tag;
#if EINK_S3_WEB
    String fieldStatus;
    uint16_t contentMinutes=0;
    time_t lastContent=0;
    const char *lastMode="";
    bool contentDue(time_t now) const {
        return !contentMinutes || lastContent<MinimumTime || now<lastContent ||
               now-lastContent>=contentMinutes*60;
    }
    void applied(Refresh mode) {
        if(mode!=Refresh::Full && mode!=Refresh::Partial)return;
        lastMode=mode==Refresh::Full?"full":"partial_bw";
        lastContent=time(nullptr);
    }
    uint32_t canvasMs=0,boardCommitMs=0;
    uint16_t canvasInterval=0;
    bool canvasRecheck=false;
#if EINK_S3_WEB
    PreviewPtr snapshot;
#endif
    String artLayout;
    screen::TimeUse artTime=screen::TimeUse::None;
    uint32_t artGeneration=0,artCrc=0,artStyle=0,artCard=0;
    String boardLayout;
    uint32_t boardCrc=0;
    int8_t profile42Read=-1;
    uint16_t boardPartials=0;
    bool boardSaved=false,albumHold=false;
    AlbumRequest album;
    uint32_t boardCheckAt=0;
#endif
    uint64_t version = 0;
    uint32_t retryAt = 0;
    uint64_t hardwareFailureVersion = 0;
    uint8_t hardwareFailures = 0;
    time_t lastMinute = 0;
    time_t lastRenderId = 0;
    String pendingAck;
    uint64_t desired = 0;
    time_t nightProcessed = 0;
    BleSignal signal;
    void recordConnection() {
        auto sample=lastPanelSignal();
        if (sample.rssi) signal=sample;
    }
    time_t updated = 0;
    const char *result = "waiting";
    const char *path = "";
#if EINK_S3_WEB
    size_t ackOffset = 0;
    time_t lastPreemptAttempt = 0;
#endif
};

#if EINK_S3_WEB
constexpr size_t MaxDisplays = 16;
struct ManagedDisplay {
    char id[65];
    char address[18];
    char storageId[65];
    uint8_t shareSnapshot=0;
};
// Keep buffers for all slots together and construct Strings and owners normally.
struct DisplayRegistry {
    ManagedDisplay names[MaxDisplays]{};
    DisplayConfig displays[MaxDisplays]{};
    DisplayState states[MaxDisplays];
};
ManagedDisplay *displayNames = nullptr;
DisplayConfig *activeDisplays = nullptr;
DisplayState *displayStates = nullptr;
size_t activeCount = 0;
time_t lastCloudPoll = 0;
JsonDocument discovered(&assetMemory);
SemaphoreHandle_t healthLock;
String healthPayload;
std::array<PreviewPtr,MaxDisplays> healthImages;
bool snapshotProtocol=true;  // Only used by the heartbeat task.
std::atomic<time_t> wakeUntil{0};
std::atomic<time_t> lastHeartbeat{0};
std::atomic<bool> vpsEnabled{false};
bool hourlyNight = true;
uint32_t pollIntervalMs = 30000;
bool allowLed = true;
std::atomic<uint32_t> failedPolls{0};
std::atomic<bool> screenFault{false};
bool xl3Yield = false;
std::atomic<int> ledTestMode{-1};
std::atomic<uint32_t> ledTestAt{0};

bool night(const tm &wall);
bool nightLimited(time_t now) {
    if (!hourlyNight || now < wakeUntil.load() || now < MinimumTime) return false;
    tm local;
    localtime_r(&now, &local);
    return night(local);
}
#else
const auto &activeDisplays = Displays;
constexpr size_t activeCount = DisplayCount;
DisplayState displayStates[DisplayCount];
#endif

String stateKey(const DisplayConfig &display, char field) {
    String identity = String(display.storageName()) + '@' + display.address;
    // A changed native orientation must repaint even if the VPS version stayed the same.
    if (display.kind == PanelKind::Xl3) identity += ":native-flip-y";
    if (display.tagClock) identity += ":standalone-clock";
    char key[12];
    snprintf(key, sizeof(key), "%c%08lx", field,
             static_cast<unsigned long>(frameCrc(reinterpret_cast<const uint8_t *>(identity.c_str()), identity.length())));
    return key;
}

void tagClockStep(const DisplayConfig &display, DisplayState &state);
bool tagClockCloud(const DisplayConfig &display, DisplayState &state, const String &settings = String());

class GatewayTls : public NetworkClientSecure {
public:
    GatewayTls() { mbedtls_ssl_session_init(&session); }
    ~GatewayTls() override { mbedtls_ssl_session_free(&session); }

    int connect(const char *host, uint16_t port, int32_t timeout) override {
        if (strcmp(host, ApiHost) != 0 || port != 443) return 0;
        IPAddress resolved;
        const bool hasAddress = WiFi.hostByName(host, resolved) == 1 &&
                                !(resolved[0] == 198 && (resolved[1] == 18 || resolved[1] == 19));
        if (hasAddress && connectAddress(resolved, host, port, timeout)) return 1;
        IPAddress origin;
        if (origin.fromString(ApiOrigin) && (!hasAddress || resolved != origin) &&
            connectAddress(origin, host, port, timeout)) return 1;
        return 0;
    }

    uint32_t connections = 0;

private:
    mbedtls_ssl_session session;
    uint32_t sessionAge = 0;
    bool hasSession = false;

    bool connectAddress(const IPAddress &ip, const char *host, uint16_t port, int32_t timeout) {
        const uint32_t start = millis();
        stop();
        useBuiltinCACertBundle();
        setHandshakeTimeout(12);
        int result = start_ssl_client(sslclient.get(), ip, port, host, timeout, nullptr, true,
                                      nullptr, nullptr, nullptr, nullptr, false, nullptr, nullptr);
        bool offered = false;
        if (result >= 0) {
            // The session is kept in RAM, bound to the fixed hostname above.
            offered = hasSession && millis() - sessionAge < 4 * 3600000u &&
                      mbedtls_ssl_set_session(&sslclient->ssl_ctx, &session) == 0;
            result = ssl_starttls_handshake(sslclient.get());
        }
        if (result < 0) {
            stop();
            Serial.printf("TLS_FAILED ip=%s code=%d elapsed=%lu heap=%u\n", ip.toString().c_str(), result,
                          static_cast<unsigned long>(millis() - start), unsigned(ESP.getFreeHeap()));
            // If the handshake fails after offering a ticket, the next attempt starts fresh.
            if (offered) hasSession = false;
            return false;
        }
        _connected = true;
        mbedtls_ssl_session_free(&session);
        mbedtls_ssl_session_init(&session);
        hasSession = mbedtls_ssl_get_session(&sslclient->ssl_ctx, &session) == 0;
        sessionAge = millis();
        ++connections;
        Serial.printf("TLS_CONNECTED count=%lu offered_ticket=%d elapsed=%lu ms\n",
                      static_cast<unsigned long>(connections), offered,
                      static_cast<unsigned long>(millis() - start));
        return true;
    }
};

GatewayTls connection;
HTTPClient sharedHttp;

// Incomplete responses close the socket so the next request starts on a clean boundary.
struct Request {
    HTTPClient &http = sharedHttp;
    bool complete = false;
    ~Request() {
        if (!complete) connection.stop();
        http.end();
    }
};

const char *modeName(Refresh refresh) {
    return refresh == Refresh::Full ? "full" : refresh == Refresh::Partial ? "partial_bw" : "";
}

bool beginRequest(HTTPClient &http, const String &path) {
#if EINK_S3_WEB
    if (!vpsEnabled.load()) return false;
#endif
    if (WiFi.status() != WL_CONNECTED || token.isEmpty() || time(nullptr) < MinimumTime ||
        !path.startsWith("/v1/")) return false;
    http.useHTTP10(false);
    http.setConnectTimeout(10000);
    http.setTimeout(11000);
    http.setFollowRedirects(HTTPC_DISABLE_FOLLOW_REDIRECTS);
    if (!http.begin(connection, ApiHost, 443, path, true)) return false;
    http.addHeader("Authorization", "Bearer " + token);
    return true;
}

bool readSmallReply(Request &request, String &body, int limit) {
    if (limit <= 0) return false;
    const int length = request.http.getSize();
    if (length > limit) return false;
    body = "";
    if (length >= 0) {
        if (length > 0 && !body.reserve(size_t(length))) return false;
    }
    struct BoundedStream : Stream {
        String &out;
        size_t cap;
        bool overflow = false;
        BoundedStream(String &s, size_t c) : out(s), cap(c) {}
        int available() override { return 0; }
        int read() override { return -1; }
        int peek() override { return -1; }
        size_t write(uint8_t b) override { return write(&b, 1); }
        size_t write(const uint8_t *buf, size_t n) override {
            if (overflow || n > cap - out.length()) { overflow = true; return 0; }
            if (!n) return 0;
            if (!out.concat(reinterpret_cast<const char *>(buf), n)) { overflow = true; return 0; }
            return n;
        }
    } sink(body, size_t(limit));
    const int written = request.http.writeToStream(&sink);
    request.complete = !sink.overflow && written >= 0 &&
        (length >= 0 ? int(body.length()) == length : written == int(body.length()));
    return request.complete;
}

bool readImageBytes(NetworkClient &stream, uint8_t *data, size_t length) {
    size_t offset = 0;
    uint32_t lastData = millis();
    while (offset < length && millis() - lastData < 15000) {
        const int available = stream.available();
        if (available > 0) {
            const int count = stream.read(data+offset, std::min<size_t>(size_t(available), length-offset));
            if (count > 0) {
                offset += count;
                lastData = millis();
                continue;
            }
        } else if (!stream.connected()) {
            break;
        }
        delay(5);
    }
    if (offset != length) Serial.printf("M3_IMAGE_SHORT bytes=%u/%u\n", unsigned(offset), unsigned(length));
    return offset == length;
}

bool safeToken(const String &value) {
    if (value.length() < 43 || value.length() > 128) return false;
    for (char ch : value)
        if (!isalnum(static_cast<unsigned char>(ch)) && ch != '-' && ch != '_') return false;
    return true;
}

#if EINK_S3_WEB
void loadDisplayState(const DisplayConfig &display, DisplayState &state) {
    state = {};
    state.contentMinutes=prefs.getUShort(stateKey(display,'I').c_str(),0);
    if(display.kind==PanelKind::Xl3 && display.localOnly && fsReady) {
        state.albumHold=prefs.getBool(stateKey(display,'A').c_str(),false);
        auto f=LittleFS.open("/board-"+stateKey(display,'B')+".json","r");
        if(f && f.size() && f.size()<=m3lines::MaxLayout){
            const String saved=f.readString();
            const auto crc=prefs.getULong(stateKey(display,'L').c_str(),0);
            JsonDocument layout(&assetMemory);
            std::unique_ptr<uint8_t,decltype(&free)> pixels(static_cast<uint8_t *>(ps_malloc(30000)),free);
            if(pixels && saved.length()==f.size() && !deserializeJson(layout,saved) &&
                (gallery::isPhoto(saved) ? gallery::loadLast("/board-"+stateKey(display,'B'),pixels.get(),crc) :
                 screen::frame(layout.as<JsonObjectConst>(),pixels.get()) && frameCrc(pixels.get(),30000)==crc)){
                state.boardLayout=saved;
                state.boardSaved=!state.albumHold;
                state.boardCrc=crc;
                state.boardPartials=prefs.getUShort(stateKey(display,'J').c_str(),20);
            }
        }
    }
    state.version = prefs.getULong64(stateKey(display, 'v').c_str(), 0);
    state.pendingAck = prefs.getString(stateKey(display, 'a').c_str());
    if (!state.pendingAck.isEmpty()) {
        JsonDocument ack;
        if (!deserializeJson(ack, state.pendingAck)) {
            state.version = std::max(state.version, ack["applied_version"].as<uint64_t>());
            state.lastRenderId = ack["render_id"].as<time_t>();
        }
    }
}

void bindDisplay(size_t i, const char *id, const char *address, PanelKind kind,
                 bool clock, bool enabled, bool preferFlash, bool tagClock = false, bool localOnly=false, bool remoteManaged=false, const char *storageId="", uint8_t shareSnapshot=0) {
    displayNames[i].shareSnapshot=shareSnapshot;
    strlcpy(displayNames[i].storageId,storageId,sizeof(displayNames[i].storageId));
    strlcpy(displayNames[i].id, id, sizeof(displayNames[i].id));
    strlcpy(displayNames[i].address, address, sizeof(displayNames[i].address));
    activeDisplays[i] = {displayNames[i].id, displayNames[i].address, kind, clock && !tagClock, enabled, preferFlash, tagClock,localOnly,!localOnly || remoteManaged,displayNames[i].storageId};
}

void loadManagementDisplays() {
    JsonDocument saved;
    if (prefs.isKey("displays") && !deserializeJson(saved, prefs.getString("displays")) && saved.is<JsonArray>()) {
        for (JsonObjectConst item : saved.as<JsonArrayConst>()) {
            if (activeCount == MaxDisplays) break;
            bindDisplay(activeCount++, item["id"], item["address"],
                        (item["kind"] | 0) ? PanelKind::Xl3 : PanelKind::M3, item["clock"] | false,
                        item["enabled"] | true, item["flash"] | true, item["tag_clock"] | false,item["local_only"] | false,item["remote_managed"] | false,item["storage_id"] | "",item["share_clock"]==true?2:(item["share_snapshot"]==true?1:0));
        }
    } else {
        for (const auto &display : Displays) {
            if (!safeToken(token) || !strcmp(display.address,"00:00:00:00:00:00")) continue;
            bindDisplay(activeCount++, display.id, display.address, display.kind,
                        display.localClock, display.enabled, display.preferFlash, display.tagClock);
        }
    }
}

bool saveManagementDisplays() {
    JsonDocument doc;
    auto rows = doc.to<JsonArray>();
    for (size_t i = 0; i < activeCount; ++i) {
        auto item = rows.add<JsonObject>();
        const auto &d = activeDisplays[i];
        item["id"] = d.id;
        if(displayNames[i].storageId[0])item["storage_id"]=displayNames[i].storageId;
        if(displayNames[i].shareSnapshot==1)item["share_snapshot"]=true;
        if(displayNames[i].shareSnapshot==2)item["share_clock"]=true;
        item["address"] = d.address;
        item["kind"] = d.kind == PanelKind::Xl3 ? 1 : 0;
        item["clock"] = d.localClock;
        item["tag_clock"] = d.tagClock;
        item["local_only"] = d.localOnly;
        item["remote_managed"] = d.remoteManaged;
        item["enabled"] = d.enabled;
        item["flash"] = d.preferFlash;
    }
    String data;
    if(doc.overflowed() || serializeJson(doc,data)!=measureJson(doc) || !data.length())return false;
    return prefs.putString("displays", data) == data.length();
}

// Persist only an exact, device-scoped grant. A newly observed CRC is never
// sufficient to authorize replacing an arbitrary card with a VPS card.
String clockFingerprint(const DisplayConfig &d, const TagClockStatus &s) {
    if (!s.valid || s.view!=0 || (s.flags & 4)) return String();
    return String("m3:1:")+d.storageName()+"@"+d.address+":"+String(s.width)+":"+String(s.generation)+
           ":"+String(s.activeCardCrc,HEX)+":"+String(s.styleCrc,HEX);
}

bool cloudOwnsClock(const DisplayConfig &d, const TagClockState &tag) {
    return !d.localOnly && !tag.cloudGrant.isEmpty() && tag.cloudGrant==clockFingerprint(d,tag.status);
}

// The OM policy command copies the current card on the tag itself. A
// user-created classic card need not be uploaded or replaced to tune it.
bool omPolicyOnly(const DisplayConfig &d,const TagClockState &tag) {
    return d.localOnly && tag.cloudGrant.isEmpty() && tag.status.valid &&
           tag.status.omProfiles && tag.status.view==0;
}

// A local grant includes a verified base and the exact tag revision. The
// suffix advances after each confirmed write, the unmodified base stays put.
bool localWeatherGrant(const DisplayConfig &d,const TagClockState &tag) {
    if(tag.pinned && tag.pinned->length!=(tag.status.width==212?1264u:1728u))return false;
    if (!tag.cloudGrant.startsWith("wx|") || (!tag.pinned && !tag.cloudGrant.startsWith("wx|initial|"))) return false;
    const String fp=clockFingerprint(d,tag.status);
    return !fp.isEmpty() && tag.cloudGrant.endsWith(String("|")+fp);
}

String nextGrant(const DisplayConfig &d,const TagClockState &tag,const TagClockStatus &s) {
    const String fp=clockFingerprint(d,s);
    if (fp.isEmpty() || !tag.cloudGrant.startsWith("wx|")) return fp;
    return tag.cloudGrant.substring(0,tag.cloudGrant.lastIndexOf('|')+1)+fp;
}

bool saveClockGrant(const DisplayConfig &d, TagClockState &tag, const String &next) {
    if (next.isEmpty()) return false;
    if (tag.cloudGrant==next) return true;
    const String key=stateKey(d,'G');
    if (prefs.putString(key.c_str(),next)!=next.length() || prefs.getString(key.c_str())!=next)
        return false;
    tag.cloudGrant=next;
    return true;
}

m3local::Example identifyExample(const TagClockStatus &status, const m3local::Baseline *pinned=nullptr) {
    using namespace m3local;
    if (status.valid && !status.view && status.width==250 && status.height==122 && !(status.flags&4) &&
        status.styleCrc==frameCrc(screen::Style250,32) && status.activeCardCrc==frameCrc(screen::Initial250,1728))
        return Example::Original;
    if (!status.valid || status.view!=0 || status.width!=212 || (status.flags & 4) ||
        status.styleCrc!=frameCrc(ClassicStyle,sizeof ClassicStyle)) return Example::Unknown;
    if (pinned) return pinned->identify(status.activeCardCrc);
    static const auto original=[] {
        std::unique_ptr<Baseline> base(new(std::nothrow) Baseline);
        if (base) {
            memcpy(base->bytes,Initial,sizeof Initial);
            if (!base->index(frameCrc)) base.reset();
        }
        return base;
    }();
    return original ? original->identify(status.activeCardCrc) : Example::Unknown;
}

bool pinClockBase(const DisplayConfig &d,TagClockState &tag,bool dryRun=false);
bool enableLocalWeather(const DisplayConfig &d,TagClockState &tag);
String lineVersion(const DisplayConfig &d,const TagClockState &tag);
const char *applyClockLines(const DisplayConfig &d,TagClockState &tag,const ManagementCommand &cmd,bool *samePixels=nullptr);
bool confirmedClockCard(const DisplayConfig &d,const TagClockState &tag,uint8_t *card);

bool previousWeatherGrant(const DisplayConfig &d,const TagClockState &tag) {
    const auto &s=tag.status;
    const auto *canvas=screen::classic(s.width,s.height);
    if (!qw::selected(d) || !s.valid || !canvas || !s.generation || s.view ||
        (s.flags&7)!=1 || s.styleCrc!=frameCrc(canvas->style,32)) return false;
    return tag.cloudGrant.startsWith(String("m3:1:")+d.storageName()+"@"+d.address+":"+String(s.width)+":"+String(s.generation-1)+":") &&
        tag.cloudGrant.endsWith(String(":")+String(s.styleCrc,HEX));
}

void writeSignal(JsonObject item,const BleSignal &sample) {
    if (!sample.rssi) {
        item["ble_rssi"]=nullptr;
        item["ble_rssi_at"]=nullptr;
        item["ble_rssi_source"]=nullptr;
        return;
    }
    item["ble_rssi"]=sample.rssi;
    if (sample.at>=MinimumTime) item["ble_rssi_at"]=sample.at;
    else item["ble_rssi_at"]=nullptr;
    item["ble_rssi_source"]=sample.advertisement?"scan":"connection";
}

uint32_t lastSignalScan=0;
void scanSignals(bool discover) {
    lastSignalScan=millis();
    auto sample=[](const char *address,int rssi) {
        for (size_t i=0;i<activeCount;i++) {
            if (activeDisplays[i].enabled && !strcasecmp(address,activeDisplays[i].address)) {
                displayStates[i].signal.update(rssi,true);
                break;
            }
        }
    };
    connection.stop();
    scanEinkDisplays(discover?discovered.to<JsonArray>():JsonArray{},sample,discover);
}

void sampleIdleSignals() {
    if (!panelReady || millis()-lastSignalScan<(lastSignalScan?300000u:10000u)) return;
    const auto now=time(nullptr);
    bool due=false;
    for (size_t i=0;i<activeCount;i++) {
        if (!activeDisplays[i].enabled) continue;
        // Leave time before even the earliest scheduled minute-clock transfer.
        if (activeDisplays[i].localClock && (now<MinimumTime || now%60>=8)) return;
        const auto at=displayStates[i].signal.at;
        if (!at || at>now || now-at>=290) due=true;
    }
    if (due) scanSignals(false);
}

// The tag can report its view and generation, but cannot return the free canvas.
// Save the editable source before writing and verify the exact tag on reconnect.
struct ArtHeader {
    uint32_t generation,card,style,crc,jsonCrc;
};
String artPath(const DisplayConfig &d) {return "/canvas-"+stateKey(d,'T')+".json";}
bool ownCanvas(const DisplayState &s){
    const auto &t=s.tag.status;
    return t.valid && t.view==2 && t.generation==s.artGeneration &&
        t.activeCardCrc==s.artCard && t.styleCrc==s.artStyle && s.artGeneration &&
        (!t.digestAvailable || t.canvasCrc==s.artCrc);
}
bool verifiedCanvas(const DisplayState &s){
    return ownCanvas(s) && !s.artLayout.isEmpty() && (s.tag.status.sensorFlags&32);
}
bool timedCanvas(const DisplayState &s){
    return verifiedCanvas(s) && s.artTime!=screen::TimeUse::None;
}
bool stageArt(const String &path,const ArtHeader &h,const String &json){
    auto f=LittleFS.open(path,"w");
    if(!f || f.write(reinterpret_cast<const uint8_t*>(&h),sizeof h)!=sizeof h ||
       f.print(json)!=json.length())return false;
    f.close();
    f=LittleFS.open(path,"r");
    ArtHeader check{};
    return f && f.read(reinterpret_cast<uint8_t*>(&check),sizeof check)==sizeof check &&
        !memcmp(&check,&h,sizeof h) && f.readString()==json;
}
// A policy-only commit advances generation without changing either plane.
// Journal the expected revision before BLE so even a lost ACK is recoverable.
struct ArtPolicy {
    uint32_t generation,card,style,crc;
    uint16_t revision;
    uint8_t bytes[12];
};
bool stagePolicy(const DisplayConfig &d,const DisplayState &s,const uint8_t *policy){
    const auto &t=s.tag.status;
    ArtPolicy p{t.generation+1,t.activeCardCrc,t.styleCrc,s.artCrc,
        uint16_t(t.policyRevision==65535?1:t.policyRevision+1),{}};
    memcpy(p.bytes,policy,sizeof p.bytes);
    return prefs.putBytes(stateKey(d,'Y').c_str(),&p,sizeof p)==sizeof p;
}
void recoverCanvas(const DisplayConfig &d,DisplayState &s){
    auto &tag=s.tag;
    const auto &t=tag.status;
    if(!t.valid || !fsReady || !tag.cloudGrant.startsWith("wx|") || (t.view!=2 && t.view!=0))return;
    if (t.view==0 && localWeatherGrant(d,tag))return;
    const auto *c=screen::classic(t.width,t.height);
    if(!c)return;
    auto normal=t.style;
    normal[29]=0;
    if(memcmp(normal.data(),c->style,32))return;
    const String path=artPath(d);
    // A failed replacement can modify the single photo slot before a new
    // generation is committed. Never present the previous draft as verified.
    bool replacementPending=false;
    for (int draft=1;draft>=0;--draft){
        String src=path+(draft?".next":"");
        if(!LittleFS.exists(src))continue;
        auto file=LittleFS.open(src,"r");
        ArtHeader h{};
        if(!file || file.size()<=sizeof h || file.size()>sizeof h+m3lines::MaxLayout ||
            file.read(reinterpret_cast<uint8_t*>(&h),sizeof h)!=sizeof h || h.card!=t.activeCardCrc)continue;
        if(draft && t.view==2 && h.generation==t.generation+1)replacementPending=true;
        const bool policy=!draft && !replacementPending && t.view==2 && h.generation+1==t.generation;
        if(policy){
            ArtPolicy p{};
            if(prefs.getBytes(stateKey(d,'Y').c_str(),&p,sizeof p)!=sizeof p ||
               p.generation!=t.generation || p.card!=t.activeCardCrc || p.style!=t.styleCrc ||
               p.crc!=h.crc || p.revision!=t.policyRevision || memcmp(p.bytes,t.policy.data(),12))continue;
            h.generation=t.generation;
        }else if(h.generation!=t.generation-(t.view==0?1u:0u))continue;
        if(t.view==0){
            if(!draft && (t.flags&7)==1 && prefs.getULong(stateKey(d,'R').c_str(),0)==t.generation &&
                saveClockGrant(d,tag,nextGrant(d,tag,t)))prefs.remove(stateKey(d,'R').c_str());
            return;
        }
        if(h.style!=t.styleCrc || (t.digestAvailable && t.canvasCrc!=h.crc))continue;
        s.artGeneration=h.generation;s.artCard=h.card;s.artStyle=h.style;
        s.artLayout="";s.artCrc=0;
        // An interrupted upload leaves .next one generation ahead. A fresh
        // digest of the actual slot, checked above, proves the old pixels
        // survived. Without it, a partial write may have destroyed them.
        if(!(t.sensorFlags&32) || (replacementPending &&
            (!t.digestAvailable || (t.flags&7)!=1)))return;
        const String saved=file.readString();
        file.close();
        JsonDocument doc(&assetMemory);
        std::unique_ptr<uint8_t,decltype(&free)> pixels(static_cast<uint8_t*>(ps_malloc(8144)),free);
        if(frameCrc(reinterpret_cast<const uint8_t*>(saved.c_str()),saved.length())!=h.jsonCrc ||
            !pixels || deserializeJson(doc,saved) || !screen::frame(doc.as<JsonObjectConst>(),pixels.get(),t.width) ||
            frameCrc(pixels.get(),t.width==212?5664:8144)!=h.crc)return;
        if(policy){
            if(!stageArt(path+".next",h,saved) || !LittleFS.rename(path+".next",path))return;
            prefs.remove(stateKey(d,'Y').c_str());
        }
        s.artLayout=saved;s.artCrc=h.crc;
        s.artTime=screen::timeUse(doc.as<JsonObjectConst>());
        if(draft && !LittleFS.rename(src,path))s.artLayout="";
        return;
    }
}
void managementSnapshot();
void saveClockSample(const DisplayConfig &,TagClockState &,const TagClockStatus &,time_t);
// A digest proves a supplied copy matches. Never use it to reconstruct pixels.
// Keep this explicit: identical pixels may carry different field bindings.
// A re-enrolled local tag may still carry the stock classic card under
// its canvas. Require an explicit recovery request, never infer field IDs.
bool stockCanvasBase(const DisplayConfig &d,const DisplayState &s){
    const auto &t=s.tag.status;
    const auto *c=screen::classic(t.width,t.height);
    return d.localOnly && c && s.tag.cloudGrant.isEmpty() && !s.tag.pinned && !s.tag.lines &&
        t.activeCardCrc==frameCrc(c->initial,c->bytes);
}
bool canMatchCanvas(const DisplayConfig &d,const DisplayState &s){
    const auto &tag=s.tag;
    const auto &t=tag.status;
    if(!d.enabled || !d.tagClock || !t.valid || !t.digestAvailable || t.view!=2 ||
       (t.flags&7)!=1 || !(t.sensorFlags&32) || !t.generation || tag.inspect ||
       !tag.pendingWeather.isEmpty() || (!tag.cloudGrant.startsWith("wx|") && !stockCanvasBase(d,s)) ||
       verifiedCanvas(s))return false;
    const auto *c=screen::classic(t.width,t.height);
    auto normal=t.style;
    normal[29]=0;
    return c && !memcmp(normal.data(),c->style,32);
}

const char *matchCanvas(const DisplayConfig &d,DisplayState &s,const ManagementCommand &cmd){
    auto &tag=s.tag;
    const auto &t=tag.status;
    if(!fsReady || !panelReady || !canMatchCanvas(d,s) || strcmp(cmd.address,d.address) ||
       cmd.lineVersion!=lineVersion(d,tag) || cmd.lineCrc!=t.canvasCrc)
        return "标签状态或画布已变化，请重新读取";
    JsonDocument doc(&assetMemory);
    std::unique_ptr<uint8_t,decltype(&free)> pixels(static_cast<uint8_t*>(ps_malloc(8144)),free);
    const auto &json=cmd.clockConfig;
    if(!pixels || json.isEmpty() || json.length()>m3lines::MaxLayout ||
       deserializeJson(doc,json) || !fields::fits(doc.as<JsonObject>()) ||
       !screen::frame(doc.as<JsonObjectConst>(),pixels.get(),t.width) ||
       frameCrc(pixels.get(),t.width==212?5664:8144)!=t.canvasCrc)
        return "导入副本与实屏不一致，请选择导出时的原始 JSON。未写屏";
    TagClockStatus fresh;
    connection.stop();
    const bool read=exchangeTagClock(d.address,{},fresh);
    s.recordConnection();
    if(!read || !fresh.valid || !(fresh.identity()==t.identity()) ||
       (fresh.flags&7)!=1 || !(fresh.sensorFlags&32)){
        tag.inspect=true;
        tag.retryAt=0;
        return "无法再次核对标签，未绑定、未写屏";
    }
    const String path=artPath(d);
    const ArtHeader h{fresh.generation,fresh.activeCardCrc,fresh.styleCrc,fresh.canvasCrc,
        frameCrc(reinterpret_cast<const uint8_t*>(json.c_str()),json.length())};
    if(!stageArt(path+".match",h,json))return "副本保存失败，未写屏";
    if(LittleFS.exists(path+".next") && !LittleFS.remove(path+".next"))
        return "清理上次草稿失败，请重新核对";
    if(stockCanvasBase(d,s) && !saveClockGrant(d,tag,"wx|initial|canvas"))
        return "无法保存本地绑定，未写屏";
    if(!LittleFS.rename(path+".match",path))return "副本保存失败，未写屏";
    tag.status=fresh;
    s.updated=time(nullptr);
    saveClockSample(d,tag,fresh,s.updated);
    recoverCanvas(d,s);
    if(!verifiedCanvas(s))return "副本读回失败，未写屏";
    s.result="tag_clock";
    return "已核对画布并恢复模板绑定，未重刷";
}
const char *manualFull(const DisplayConfig &,DisplayState &);
const char *applyCanvas(const DisplayConfig &d,DisplayState &s,const ManagementCommand &cmd,bool restore){
    auto &tag=s.tag;
    const auto &t=tag.status;
    const auto *c=screen::classic(t.width,t.height);
    const bool own=ownCanvas(s);
    const bool recover=!own && d.localOnly && canMatchCanvas(d,s) &&
        !strcmp(cmd.address,d.address) && (cmd.forceTemplate || (restore && cmd.takeLocal && cmd.lineCrc==t.canvasCrc)) &&
        (stockCanvasBase(d,s) || tag.cloudGrant.startsWith("wx|initial|") || tag.pinned);
    const bool take=!restore && cmd.takeLocal && cloudOwnsClock(d,tag);
    if(t.valid && cmd.lineVersion!=lineVersion(d,tag))return "标签版本已更新，草稿仍保留，请核对后再应用";
    if (!panelReady || !fsReady || !d.enabled || !d.tagClock || !t.valid || !c || tag.inspect ||
        !tag.pendingWeather.isEmpty() ||
        (!recover && !take && !tag.cloudGrant.startsWith("wx|")) || (restore&&!own&&!recover) ||
        (!own && !recover && ((!take && !localWeatherGrant(d,tag)) || t.view || t.styleCrc!=frameCrc(c->style,32))))
        return "请确认本地管理权限并重新读取屏幕";
    if(!t.timeKnown)return "请先校时";

    if((t.sensorFlags&24)!=24)return "该标签固件未上报自由画布能力";
    const auto identity=t.identity();
    TagClockTransfer tx;
    tx.expected=&identity;
    tx.restoreClassic=restore;
    tx.allowPartial=own && !restore && !cmd.forceTemplate;
    const String path=artPath(d);
    std::unique_ptr<uint8_t,decltype(&free)> pixels(nullptr,free);
    if(!restore){
        JsonDocument doc(&assetMemory);
        pixels.reset(static_cast<uint8_t*>(ps_malloc(8144)));
        tx.canvas=pixels.get();tx.canvasBytes=t.width==212?5664:8144;
        if(!tx.canvas || cmd.clockConfig.length()>m3lines::MaxLayout || deserializeJson(doc,cmd.clockConfig) ||
            !screen::frame(doc.as<JsonObjectConst>(),pixels.get(),t.width) ||
            frameCrc(tx.canvas,tx.canvasBytes)!=cmd.lineCrc)return "画布或预览校验失败，请重新试排";
        auto style=t.style;style[29]=2;
        if(!cmd.forceTemplate && verifiedCanvas(s) && (t.flags&7)==1 && s.artCrc==cmd.lineCrc){
            if(s.artLayout!=cmd.clockConfig){
                ArtHeader same{t.generation,t.activeCardCrc,t.styleCrc,s.artCrc,
                    frameCrc(reinterpret_cast<const uint8_t*>(cmd.clockConfig.c_str()),cmd.clockConfig.length())};
                if(!stageArt(path+".next",same,cmd.clockConfig) || !LittleFS.rename(path+".next",path))
                    return "模板保存失败，画面未变";
                s.artLayout=cmd.clockConfig;
                s.artTime=screen::timeUse(doc.as<JsonObjectConst>());
            }
            return "已保存模板，画面相同，跳过传图";
        }
        ArtHeader h{t.generation+1,t.activeCardCrc,frameCrc(style.data(),32),cmd.lineCrc,
            frameCrc(reinterpret_cast<const uint8_t*>(cmd.clockConfig.c_str()),cmd.clockConfig.length())};
        if(!stageArt(path+".next",h,cmd.clockConfig))return "画布保存或读回失败，未写屏";
    }
    if(take){
        // Preserve the last working intervals when moving a managed clock to local templates.
        if(tag.localSettings.isEmpty()){
            JsonDocument cached(&assetMemory),cfg(&assetMemory);
            deserializeJson(cached,tag.cache);
            localclock::describe(cfg.to<JsonObject>(),t.policy.data());
            for(auto key:{"sync_interval_seconds","telemetry_interval_seconds"}){
                unsigned sec=cached["config"][key]|0u;
                if(sec>=60 && sec<=604800)cfg[key]=sec;
            }
            String settings;
            serializeJson(cfg,settings);
            if(settings.isEmpty() || prefs.putString(stateKey(d,'P').c_str(),settings)!=settings.length())
                return "无法保留时钟设置，未写屏";
            tag.localSettings=settings;
        }
        // pinClockBase checks the cloud card against the tag before persisting it.
        if(!pinClockBase(d,tag) ||
           !saveClockGrant(d,tag,String("wx|")+tag.cloudGrant+"|"+clockFingerprint(d,t)))
            return "无法保存经典时钟底图，未写屏";
        tag.lines.reset();
    }
    if(recover && stockCanvasBase(d,s) && !saveClockGrant(d,tag,"wx|initial|canvas"))
        return "无法保存本地绑定，未写屏";
    if(restore && !prefs.putULong(stateKey(d,'R').c_str(),t.generation+1))return "无法记录恢复请求";
    connection.stop();
    s.result="refreshing";
    managementSnapshot();
    bool committed=false;
    tx.commitSent=&committed;
    tx.commitAtMs=&tag.commitAt;
    tx.countBeforeCommit=&tag.countBeforeCommit;
    tx.progress=managementProgress;
    s.canvasInterval=0;tx.interval=&s.canvasInterval;
    managementProgress("正在连接标签，核对原画面");
    const uint32_t start=millis();
    TagClockStatus fresh;
    bool ok=exchangeTagClock(d.address,tx,fresh);
    s.recordConnection();
    tag.retryAt=0;
    const bool recheck=!ok && committed;
    if(recheck){
        managementProgress("回执中断，正在只读重连核对画面");
        auto style=t.style;style[29]=restore?0:2;
        auto target=identity;
        target.style=frameCrc(style.data(),style.size());
        if(target.digestAvailable)target.canvasCrc=restore?0:cmd.lineCrc;
        ++target.generation;
        // The five-row CRC alone does not identify an uploaded image.
        ok=exchangeTagClock(d.address,{},fresh) &&
            confirmedCanvas(fresh,target,tag.countBeforeCommit,restore);
        s.recordConnection();
    }
    s.canvasMs=millis()-start;
    if(committed)++tag.commitAttempts;
    s.canvasRecheck=!ok;
    if(!ok){
        tag.inspect=true;tag.status.valid=false;s.result="clock_syncing";
        s.artLayout="";s.artGeneration=0;
        return "本次操作已结束，请以屏幕卡片的最新核对结果为准";
    }
    ++tag.confirmedCommits;
    tag.lastConfirmMs=millis()-tag.commitAt;
    tag.lastReconnected=recheck;
    tag.status=fresh;
    s.applied(fresh.refreshMode==2?Refresh::Partial:Refresh::Full);
    saveClockSample(d,tag,fresh,time(nullptr));
    s.result="tag_clock";s.updated=time(nullptr);
    if(restore){
        s.artLayout="";s.artGeneration=0;
        if(!saveClockGrant(d,tag,nextGrant(d,tag,fresh)))return "已恢复经典时钟，需重新核对本地授权";
        prefs.remove(stateKey(d,'R').c_str());
        return "已恢复经典时钟和原五行";
    }
    recoverCanvas(d,s);
    return s.artLayout.isEmpty()?"已写屏，未能读取草稿，请保留导出文件":"自由画布已应用，标签继续自主运行";
}
String boardVersion(const DisplayConfig &d,const DisplayState &s) {
    return String(d.id)+"@"+d.address+(s.albumHold?":album":"")+(d.localOnly?":local:":":remote:")+String(s.boardCrc)+":"+
        String(frameCrc(reinterpret_cast<const uint8_t *>(s.boardLayout.c_str()),s.boardLayout.length()));
}
const char *applyBoard(const DisplayConfig &,DisplayState &,const ManagementCommand &);

const char *rendererName(const DisplayConfig &d,const DisplayState &s) {
    return d.tagClock?(ownCanvas(s)||localWeatherGrant(d,s.tag)?"local":
            cloudOwnsClock(d,s.tag)?"vps":"protected"):(d.localOnly?"local":"vps");
}

// Sharing a static raster never opts a device into transmitting clock cards.
enum class PreviewMode : uint8_t { None, Static, Widgets, Classic };
PreviewMode previewMode(const DisplayConfig &d,const DisplayState &s) {
    if(!d.enabled || !d.remoteManaged || s.updated<MinimumTime)return PreviewMode::None;
    if(!d.tagClock)return d.kind==PanelKind::Xl3 && d.localOnly && s.boardSaved &&
        !s.boardLayout.isEmpty() && !strcmp(s.result,"applied") ? PreviewMode::Static : PreviewMode::None;
    const auto &t=s.tag.status;
    if(!t.valid || s.tag.inspect || s.canvasRecheck || (t.flags&7)!=1 ||
       !s.tag.pendingWeather.isEmpty() || strcmp(s.result,"tag_clock"))return PreviewMode::None;
    if(verifiedCanvas(s) && s.artLayout.indexOf("\"widget\":")<0)return PreviewMode::Static;
    if(!t.timeKnown || s.tag.lastTelemetry<MinimumTime)return PreviewMode::None;
    if(verifiedCanvas(s))return PreviewMode::Widgets;
    const auto *c=screen::classic(t.width,t.height);
    return t.view==0 && c && localWeatherGrant(d,s.tag) &&
        t.styleCrc==frameCrc(c->style,32) ? PreviewMode::Classic : PreviewMode::None;
}

void prepareSnapshot(size_t i,PreviewMode mode) {
    const auto &d=activeDisplays[i];
    auto &s=displayStates[i];
    auto &img=s.snapshot;
    const bool dynamic=mode==PreviewMode::Widgets || mode==PreviewMode::Classic;
    if(mode==PreviewMode::None || displayNames[i].shareSnapshot!=(dynamic?2:1)){
        img.reset();
        return;
    }
    const bool classic=mode==PreviewMode::Classic;
    const unsigned width=d.tagClock?s.tag.status.width:400;
    const uint32_t crc=classic?s.tag.status.activeCardCrc:d.tagClock?s.artCrc:s.boardCrc;
    const uint32_t generation=d.tagClock?s.tag.status.generation:0;
    if(img && img->crc==crc && img->width==width && img->generation==generation && !strcmp(img->id,d.id))return;
    img.reset();
    const size_t length=classic?(width==212?1264:1728):width==212?5664:width==250?8144:30000;
    std::unique_ptr<uint8_t,decltype(&free)> raw(static_cast<uint8_t*>(ps_malloc(length)),free);
    if(!raw)return;
    if(classic){
        if(!confirmedClockCard(d,s.tag,raw.get()))return;
    }else if(width==400 && gallery::isPhoto(s.boardLayout)){
        if(!gallery::loadLast("/board-"+stateKey(d,'B'),raw.get(),crc))return;
    }else{
        JsonDocument doc(&assetMemory);
        const auto &layout=d.tagClock?s.artLayout:s.boardLayout;
        if(deserializeJson(doc,layout) || doc.overflowed() ||
           !screen::frame(doc.as<JsonObjectConst>(),raw.get(),width))return;
        if(!dynamic && width!=400)
            for(size_t j=length-144;j<length;++j)if(raw.get()[j])return;
    }
    if(frameCrc(raw.get(),length)!=crc)return;
    PreviewPtr next(new(std::nothrow) LocalSnapshot);
    if(!next)return;
    strlcpy(next->id,d.id,sizeof next->id);
    next->kind=classic?"classic":dynamic?"widgets":nullptr;
    next->confirmed=s.updated;
    next->crc=crc;
    next->width=width;
    next->generation=generation;
    next->bytes=raw.release();
    next->length=length;
    img=std::move(next);
}

void managementSnapshot() {
    JsonDocument data(&assetMemory);
    data["gateway"] = GatewayId;
    data["clock_guard_version"] = 1;
    data["clock_lines_version"] = 1;
    data["layout_version"]=2;
    data["glyphs"]=true;
    data["field_version"]=1;
    auto weatherFields=data["weather_fields"].to<JsonObject>();
    for(auto key:m3lines::weatherKeys)
        if(qw::available(key))weatherFields[key]=qw::field(key);
    const time_t sysNow=time(nullptr);
    if(sysNow>=MinimumTime){
        struct tm sysLocal{};
        localtime_r(&sysNow,&sysLocal);
        data["sys_date"]=astro::field("date.ymd",sysLocal);
        auto sysFields=data["sys_fields"].to<JsonObject>();
        for(auto key:m3lines::sysKeys)
            sysFields[key]=astro::field(key,sysLocal);
    }
    qw::describe(data["qweather"].to<JsonObject>());
    qw::localInfo(data["qweather"].as<JsonObject>());
    data["vps_enabled"]=vpsEnabled.load();
    data["vps_configured"]=safeToken(token);
    if (vpsEnabled.load()) data["template_manager"] = String("https://")+ApiHost+"/manage";
    const auto running = esp_ota_get_running_partition();
    if (running) data["firmware_slot"] = running->label;
    const auto alternate = esp_ota_get_next_update_partition(running);
    esp_ota_img_states_t previousState;
    if (alternate && esp_ota_get_state_partition(alternate, &previousState) == ESP_OK)
        data["alternate_ota_state"] = static_cast<unsigned>(previousState);
#if defined(EINK_ACCEPTANCE_DISPLAYS) && EINK_ACCEPTANCE_DISPLAYS
    data["test_profile"] = true;
#endif
    data["ip"] = WiFi.localIP().toString();
    data["psram"] = ESP.getPsramSize();
    data["heap"] = ESP.getFreeHeap();
    data["min_heap"]=ESP.getMinFreeHeap();
    data["internal_block"]=heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL|MALLOC_CAP_8BIT);
    data["tls_psram_allocs"]=tlsPsramAllocs.load(std::memory_order_relaxed);
    data["min_psram"]=ESP.getMinFreePsram();
    data["psram_free"] = ESP.getFreePsram();
    data["wifi_rssi"] = WiFi.status() == WL_CONNECTED ? WiFi.RSSI() : -150;
    data["last_poll"] = lastCloudPoll;
    data["last_heartbeat"] = lastHeartbeat.load();
    data["wake_until"] = wakeUntil.load();
    data["hourly_night"] = hourlyNight;
    data["poll_seconds"] = pollIntervalMs/1000;
    data["led"] = allowLed;
    data["nearby"] = discovered.as<JsonArrayConst>();
    auto rows = data["displays"].to<JsonArray>();
    bool fault = false;
    for (size_t i = 0; i < activeCount; ++i) {
        const auto &d = activeDisplays[i];
        const auto &s = displayStates[i];
        auto item = rows.add<JsonObject>();
        item["id"] = d.id;
        item["address"] = d.address;
        item["kind"] = d.kind == PanelKind::Xl3 ? "xl3" : "m3";
        item["enabled"] = d.enabled;
        item["prefer_flash"] = d.preferFlash;
        item["tag_clock"] = d.tagClock;
        item["local_only"] = d.localOnly;
        item["remote_managed"] = d.remoteManaged;
        const auto preview=previewMode(d,s);
        const bool dynamic=preview==PreviewMode::Widgets || preview==PreviewMode::Classic;
        prepareSnapshot(i,preview);
        item["snapshot_shared"]=displayNames[i].shareSnapshot!=0;
        item["snapshot_dynamic"]=dynamic;
        item["snapshot_scope"]=displayNames[i].shareSnapshot;
        item["snapshot_ready"]=preview!=PreviewMode::None;
        item["snapshot_mismatch"]=preview!=PreviewMode::None && displayNames[i].shareSnapshot &&
            displayNames[i].shareSnapshot!=(dynamic?2:1);
        item["snapshot_confirmed_at"]=s.snapshot?s.snapshot->confirmed:0;
        item["snapshot_published"]=s.snapshot && s.snapshot->published.load();
        if(d.kind==PanelKind::Xl3 && s.profile42Read>=0){
            item["om_profile_active"]=s.profile42Read;
            item["om42"]=true;
        }
        item["content_minutes"]=s.contentMinutes;
        item["content_at"]=s.lastContent;
        item["content_mode"]=s.lastMode;
        if(s.fieldStatus.length())item["field_status"]=s.fieldStatus;
        bool lineView=false;
        item["size_in"]=d.kind==PanelKind::Xl3?"4.2":"2.13";
        if(d.kind==PanelKind::Xl3 && d.enabled){
            const String version=boardVersion(d,s);
            item["layout_version"]=version;
            item["layout_crc"]=s.boardCrc;
            item["layout_saved"]=s.boardSaved;
            item["picture_active"]=!s.albumHold && gallery::isPhoto(s.boardLayout);
            item["gallery_hold"]=s.albumHold;
            item["gallery_checked"]=s.album.checked;
            item["gallery_capacity"]=s.album.capacity;
            item["gallery_mask"]=s.album.mask;
            item["gallery_minutes"]=s.album.minutes;
            item["gallery_error"]=s.album.lastError;
            if(s.canvasMs)item["canvas_ms"]=s.canvasMs;
            if(s.canvasInterval)item["canvas_interval_ms"]=s.canvasInterval*1.25;
            if(s.boardCommitMs)item["commit_ms"]=s.boardCommitMs;
            item["panel_width"]=400;
            item["panel_height"]=300;
            publishClockLines(i,d.id,version,nullptr,s.boardLayout.length()?s.boardLayout.c_str():"{}",400,nullptr);
            lineView=true;
        }
        item["local_weather"]=qw::selected(d);
        item["renderer"]=rendererName(d,s);
        if(d.tagClock)item["weather_rows"]=qw::classic(d);
        const char *layout=ownCanvas(s)?s.artLayout.c_str():
            d.tagClock && localWeatherGrant(d,s.tag) && s.tag.lines?s.tag.lines->layout:
            d.kind==PanelKind::Xl3 && d.localOnly && !s.albumHold?s.boardLayout.c_str():"";
        if(strstr(layout,"\"field\"") || strstr(layout,"\"cal\"")){
            JsonDocument spec(&assetMemory);
            if(!deserializeJson(spec,layout)){
                auto keys=item["field_ids"].to<JsonArray>();
                fields::visit(spec.as<JsonObject>(),[&](JsonObject,const char *key,unsigned,unsigned,unsigned){
                    for(JsonVariant known:keys)if(known==key)return true;
                    keys.add(String(key));
                    return true;
                });
            }
        }
        if (d.tagClock) {
            JsonDocument cached;
            deserializeJson(cached, s.tag.cache);
            const bool timed=timedCanvas(s);
            const bool classic=s.tag.status.valid && (s.tag.status.view==0 || s.tag.status.view==3);
            item["clock_role"]=classic?"clock":timed?
                (s.artTime==screen::TimeUse::Clock?"clock":"calendar"):
                verifiedCanvas(s)?"none":s.tag.status.valid && s.tag.status.view==1?"calendar":"unknown";
            if (localWeatherGrant(d,s.tag) || timed || omPolicyOnly(d,s.tag)) {
                JsonDocument settings;
                if (deserializeJson(settings,s.tag.localSettings))
                    localclock::describe(settings.to<JsonObject>(),s.tag.status.policy.data());
                item["clock_config"]=settings;
            } else if(cloudOwnsClock(d,s.tag) && cached["config"]["policy"].is<JsonObject>())
                item["clock_config"] = cached["config"];
            else if(s.tag.status.valid)
                localclock::describe(item["clock_config"].to<JsonObject>(),s.tag.status.policy.data());
            item["clock_telemetry"] = cached["telemetry"];
            if(s.tag.status.valid && s.tag.status.omProfiles){
                item["om_profile_active"]=s.tag.status.policy[1]>>3;
                item["om_inv_pass"]=s.tag.status.omInvPass;
                item["om_clock_settings"]=omPolicyOnly(d,s.tag);
                item["clock_config"]["policy"].remove("om_profile");
            }
            if(fsReady)item["draft_key"]=stateKey(d,'T');
            item["clock_width"] = s.tag.status.width;
            item["clock_height"] = s.tag.status.height;
            item["clock_last_sync"] = s.tag.lastSync;
            item["clock_active_crc32"] = s.tag.status.activeCardCrc;
            const auto &status=s.tag.status;
            item["content_partial"]=status.valid && (status.sensorFlags&128);
            item["canvas_capable"] = status.valid && (status.sensorFlags&24)==24;
            item["canvas_local"] = ownCanvas(s);
            item["canvas_digest_supported"]=status.valid && status.digestAvailable;
            if(status.valid && status.view==2){
                item["canvas_external"]=!ownCanvas(s);
                if(status.digestAvailable)item["canvas_tag_crc"]=status.canvasCrc;
                if(canMatchCanvas(d,s)){
                    item["canvas_match_version"]=lineVersion(d,s.tag);
                    item["canvas_restore_available"]=d.localOnly && (stockCanvasBase(d,s) ||
                        s.tag.cloudGrant.startsWith("wx|initial|") || bool(s.tag.pinned));
                }
            }
            if(d.enabled && (ownCanvas(s) || item["canvas_restore_available"]==true) && !s.tag.inspect){
                const String ver=lineVersion(d,s.tag);
                if(ownCanvas(s))item["layout_version"]=ver;
                const bool missing=!ownCanvas(s) || s.artLayout.isEmpty() || !(status.sensorFlags&32);
                item["layout_crc"]=missing?0:s.artCrc;
                if(ownCanvas(s))item["canvas_missing"]=missing;
                const auto *c=screen::classic(status.width,status.height);
                const auto *base=s.tag.lines?s.tag.lines->original:s.tag.pinned?s.tag.pinned->bytes:c?c->initial:nullptr;
                static auto *forecast=static_cast<uint8_t *>(ps_calloc(1,1728));
                const bool live=c && forecast && qw::ready() && qw::merge(d,c->width,frameCrc(c->style,32),forecast,status.activeCardCrc,true);
                publishClockLines(i,d.id,ver,base,missing?"{}":s.artLayout.c_str(),status.width,live?forecast:nullptr);
                lineView=true;
            }
            item["clock_view"] = status.valid ? status.view : 255;
            item["clock_snapshot"] = clockFingerprint(d,status);
            item["clock_cloud"] = cloudOwnsClock(d,s.tag);
            item["weather_local_base"] = localWeatherGrant(d,s.tag);
            const auto *c=screen::classic(status.width,status.height);
            item["weather_classic"] = status.valid && c && status.view==0 && status.styleCrc==frameCrc(c->style,32);
            if(status.valid && c) {
                item["panel_width"]=c->width;
                item["panel_height"]=c->height;
            }
            item["clock_recheck"] = previousWeatherGrant(d,s.tag);
            item["clock_resume"] = status.valid && status.view==0 &&
                s.tag.cloudGrant==String("local:")+clockFingerprint(d,status);
            item["clock_example"] = static_cast<unsigned>(identifyExample(status,s.tag.pinned.get()));
            item["clock_pinned"] = bool(s.tag.pinned);
            item["clock_busy"] = bool(status.flags & 4);
            item["clock_generation"] = status.generation;
            item["clock_commit_attempts"]=s.tag.commitAttempts;
            item["clock_confirming"]=s.canvasRecheck || !s.tag.pendingWeather.isEmpty();
            if(s.canvasMs)item["canvas_ms"]=s.canvasMs;
            if(s.canvasInterval)item["canvas_interval_ms"]=s.canvasInterval*1.25;
            item["clock_painted"]=status.valid && (status.flags&7)==1;
            item["clock_confirmed_commits"]=s.tag.confirmedCommits;
            if (s.tag.confirmedCommits) {
                item["clock_confirm_ms"]=s.tag.lastConfirmMs;
                item["clock_confirm_reconnected"]=s.tag.lastReconnected;
            }
            if (d.enabled && item["weather_classic"].as<bool>() && !s.tag.inspect &&
                (cloudOwnsClock(d,s.tag) || localWeatherGrant(d,s.tag))) {
                const String version=lineVersion(d,s.tag);
                const bool edited=localWeatherGrant(d,s.tag) && s.tag.lines;
                // Main loop only. Keep both scratch rasters off the BLE task stack.
                static auto *card=static_cast<uint8_t *>(ps_calloc(2,1728));
                if (card && c && confirmedClockCard(d,s.tag,card)) {
                    if (c->width==212 && (!edited || !strstr(s.tag.lines->layout,"\"width\""))){
                        item["line_version"]=version;
                        item["line_crc"]=frameCrc(card+m3lines::Offset,m3lines::Bytes);
                    }
                    item["layout_version"]=version;
                    item["layout_crc"]=status.activeCardCrc;
                    item["line_edited"]=edited;
                    const auto *base=edited?s.tag.lines->original:card;
                    auto *forecast=card+1728;
                    const bool live=qw::ready() && qw::merge(d,c->width,status.styleCrc,forecast,status.activeCardCrc,true);
                    publishClockLines(i,d.id,version,base,
                        edited?s.tag.lines->layout:R"({"rows":[null,null]})",c->width,live?forecast:nullptr);
                    lineView=true;
                } else if (edited) item["line_pending"]=true;
            }
        }
        if (!lineView) publishClockLines(i,d.id,"",nullptr,"");
        item["version"] = s.version;
        item["desired"] = s.desired;
        item["updated"] = s.updated;
        item["status"] = s.result;
        item["path"] = s.path;
        writeSignal(item,s.signal);
        fault |= d.enabled && (strcmp(s.result, "refresh_failed") == 0 || strcmp(s.result, "download_failed") == 0);
    }
    for(size_t i=activeCount;i<MaxDisplays;++i) publishClockLines(i,"","",nullptr,"");
    screenFault.store(fault);
    publishManagement(data.as<JsonObjectConst>());
    JsonDocument health(&assetMemory);
    health["uptime_s"] = esp_timer_get_time()/1000000;
    health["heap_free"] = ESP.getFreeHeap();
    health["psram_free"] = ESP.getFreePsram();
    health["wifi_rssi"] = WiFi.status() == WL_CONNECTED ? WiFi.RSSI() : -150;
    const auto reason = esp_reset_reason();
    health["reset_reason"] = reason == ESP_RST_POWERON ? "power_on" : reason == ESP_RST_BROWNOUT ? "brownout" :
                             reason == ESP_RST_PANIC ? "panic" : reason == ESP_RST_TASK_WDT ||
                             reason == ESP_RST_INT_WDT || reason == ESP_RST_WDT ? "watchdog" :
                             reason == ESP_RST_SW ? "software" : "other";
    health["night_mode"] = hourlyNight ? "hourly" : "normal";
    auto members = health["displays"].to<JsonObject>();
    for (size_t i = 0; i < activeCount; ++i) {
        if (!activeDisplays[i].remoteManaged) continue;
        auto item = members[activeDisplays[i].id].to<JsonObject>();
        const auto &d=activeDisplays[i];
        const auto &s=displayStates[i];
        item["renderer"]=rendererName(d,s);
        if(displayNames[i].shareSnapshot && d.enabled){
            if(const auto &image=s.snapshot){
                auto meta=item["snapshot"].to<JsonObject>();
                meta["width"]=image->width;
                meta["crc32"]=image->crc;
                meta["generation"]=image->generation;
                meta["confirmed_at"]=image->confirmed;
                if(image->kind){
                    meta["kind"]=image->kind;
                    meta["local_seconds"]=s.tag.status.localSeconds;
                    meta["sampled_at"]=s.tag.lastTelemetry;
                    const int t=s.tag.status.temperature;
                    if(t>=-40 && t<=85)meta["temperature_c"]=t;
                    else meta["temperature_c"]=nullptr;
                }
            }else item["snapshot"]=nullptr;
        }
        const auto result = displayStates[i].result;
        item["last_error"] = (strcmp(result, "refresh_failed") == 0 || strcmp(result, "download_failed") == 0) ? result : "";
        writeSignal(item,displayStates[i].signal);
    }
    if (healthLock && !health.overflowed()) {
        String next;
        if(serializeJson(health,next)!=measureJson(health))return;
        xSemaphoreTake(healthLock, portMAX_DELAY);
        healthPayload = std::move(next);
        for(size_t i=0;i<MaxDisplays;++i)
            healthImages[i]=i<activeCount?displayStates[i].snapshot:nullptr;
        xSemaphoreGive(healthLock);
    }
}

void indicatorTask(void *) {
#if defined(EINK_RGB_PIN)
    constexpr uint8_t ledPin = EINK_RGB_PIN;
#elif defined(RGB_BUILTIN)
    constexpr uint8_t ledPin = RGB_BUILTIN;
#else
    vTaskDelete(nullptr);
    return;
#endif
#if defined(EINK_RGB_PIN) || defined(RGB_BUILTIN)
    uint32_t lastWifi = millis(), lastVps = lastWifi;
    uint8_t previous = 255;
    for (;;) {
        const uint32_t now = millis();
        const bool wifi = WiFi.status() == WL_CONNECTED;
        if (wifi) lastWifi = now;
        const auto heartbeat = lastHeartbeat.load();
        const auto wall = time(nullptr);
        if (!vpsEnabled.load() || (heartbeat && wall >= heartbeat && wall - heartbeat < 60)) lastVps = now;
        const uint32_t phase = now % 2000;
        uint8_t state = 0;
        const auto testAge = now-ledTestAt.load();
        const auto ledTest = testAge < 20000 ? ledTestMode.load() : -1;
        if (ledTest >= 0) {
            const auto testPhase = testAge % 2000;
            state = ledTest == 0 ? 1 : ledTest == 1 ? (testPhase < 240 ? 1 : 0) :
                    ledTest == 2 ? (testPhase < 240 ? 2 : 0) :
                                   (testPhase < 120 || (testPhase >= 250 && testPhase < 370) ? 3 : 0);
        } else if (!fsReady || !panelReady)
            state = 1;
        else if (!ssid.isEmpty() && !wifi && now-lastWifi >= 30000)
            state = phase < 240 ? 1 : 0;
        else if (wifi && now-lastVps >= 60000)
            state = phase < 240 ? 2 : 0;
        else if (screenFault.load())
            state = phase < 120 || (phase >= 250 && phase < 370) ? 3 : 0;
        if (state != previous) {
            rgbLedWrite(ledPin, state ? 22 : 0, state == 3 ? 8 : 0, state == 2 ? 22 : 0);
            previous = state;
        }
        vTaskDelay(pdMS_TO_TICKS(80));
    }
#endif
}

// Only snapshots advertised by this device can be requested. The heartbeat
// task owns the HTTPS client. The BLE loop never waits for pixel uploads.
void postSnapshots(GatewayTls &client,const std::array<PreviewPtr,MaxDisplays> &images,
                   JsonArrayConst missing) {
    for(const auto &img:images){
        if(!img || !vpsEnabled.load())continue;
        bool wanted=false;
        for(JsonVariantConst name:missing)if(name==img->id){wanted=true;break;}
        if(!wanted){img->published.store(true);continue;}
        img->published.store(false);
        bool current=false;
        xSemaphoreTake(healthLock,portMAX_DELAY);
        for(const auto &live:healthImages)if(live==img){current=true;break;}
        xSemaphoreGive(healthLock);
        if(!current)continue;
        HTTPClient http;
        http.setConnectTimeout(8000);
        http.setTimeout(10000);
        const String path=String("/v1/gateway/displays/")+img->id+"/snapshot";
        if(http.begin(client,ApiHost,443,path,true)){
            http.addHeader("Authorization","Bearer "+token);
            http.addHeader("Content-Type","application/octet-stream");
            if(vpsEnabled.load() && http.POST(img->bytes,img->length)==200){
                JsonDocument reply(&assetMemory);
                if(!deserializeJson(reply,http.getString()) && reply["ok"]==true &&
                   reply["crc32"]==img->crc)img->published.store(true);
            }
            http.end();
        }
    }
}

void heartbeatTask(void *) {
    GatewayTls client;
    uint32_t failures = 0;
    for (;;) {
        if (WiFi.status() != WL_CONNECTED || time(nullptr) < MinimumTime || !vpsEnabled.load()) {
            vTaskDelay(pdMS_TO_TICKS(1000));
            continue;
        }
        String payload;
        std::array<PreviewPtr,MaxDisplays> images;
        xSemaphoreTake(healthLock, portMAX_DELAY);
        payload = healthPayload;
        images = healthImages;
        xSemaphoreGive(healthLock);
        JsonDocument health(&assetMemory),response(&assetMemory);
        bool ok = false;
        if (!payload.isEmpty() && !deserializeJson(health, payload)) {
            health["failed_polls"] = failures + failedPolls.load();
            const bool advertised=snapshotProtocol;
            if(!advertised)
                for(JsonPair row:health["displays"].as<JsonObject>())row.value().remove("snapshot");
            payload = "";
            if(health.overflowed() || serializeJson(health,payload)!=measureJson(health)){
                vTaskDelay(pdMS_TO_TICKS(3000));
                continue;
            }
            HTTPClient http;
            http.setConnectTimeout(8000);
            http.setTimeout(8000);
            if (http.begin(client, ApiHost, 443, "/v1/gateway/heartbeat", true)) {
                http.addHeader("Authorization", "Bearer " + token);
                http.addHeader("Content-Type", "application/json");
                const int code=http.POST(payload);
                if(code==400)snapshotProtocol=false; // retry with legacy heartbeat
                if (code == 200) {
                    if (!deserializeJson(response, http.getString())) {
                        snapshotProtocol=response["need_snapshots"].is<JsonArray>();
                        wakeUntil.store(response["wake_until"].as<time_t>());
                        lastHeartbeat.store(time(nullptr));
                        ok = true;
                    }
                }
                http.end();
            }
            if(ok && advertised && snapshotProtocol)
                postSnapshots(client,images,response["need_snapshots"].as<JsonArrayConst>());
        }
        failures = ok ? 0 : std::min<uint32_t>(failures+1, 100000);
        if (ok) failedPolls.store(0);
        vTaskDelay(pdMS_TO_TICKS(ok ? 30000 : 3000u << std::min<uint32_t>(failures, 3)));
    }
}

const char *sharedLayouts(const ManagementCommand &cmd){
    auto fail=[&](const char *error){
        JsonDocument doc;
        doc["error"]=error;
        String body;
        serializeJson(doc,body);
        publishFieldResult(cmd.id,body);
        return error;
    };
    Request req;
    if(!vpsEnabled.load() || !beginRequest(req.http,"/v1/gateway/shared-layouts"))
        return fail("VPS 未连接，本地模板可继续使用");
    req.http.addHeader("Content-Type","application/json");
    const int code=req.http.POST(cmd.clockConfig);
    if(code==403)return fail("请在 VPS 为此网关开启模板共享");
    if(code==409)return fail("共享版本冲突或校验失败。已保留草稿，可另存新 ID");
    if(code==404)return fail("未找到共享模板或服务尚未升级");
    String body;
    JsonDocument doc(&assetMemory);
    if(code!=200 || !readSmallReply(req,body,28672) || deserializeJson(doc,body) || doc["ok"]!=true)
        return fail("模板交换未完成，请检查 ID、尺寸和 VPS 连接");
    if(doc["source"].is<const char*>()){
        auto source=doc["source"].as<JsonString>();
        if(source.size()>m3lines::MaxLayout)return fail("模板超过本机容量");
        SHA256Builder sha;
        sha.begin();
        sha.add(reinterpret_cast<const uint8_t*>(source.c_str()),source.size());
        sha.calculate();
        if(doc["sha256"]!=sha.toString())return fail("共享模板摘要不一致");
    }
    publishFieldResult(cmd.id,body);
    return "模板交换完成，未写屏";
}

const char *manageFields(const ManagementCommand &cmd){
    String result=R"({"error":"VPS 未连接，本机字段可继续使用"})";
    Request req;
    if(vpsEnabled.load() && beginRequest(req.http,"/v1/gateway/field-admin")){
        req.http.addHeader("Content-Type","application/json");
        const int code=req.http.POST(cmd.clockConfig);
        String body;
        JsonDocument doc(&assetMemory);
        if(code>0 && readSmallReply(req,body,8192) && !deserializeJson(doc,body)){
            if(code==200 && doc["ok"]==true){
                publishFieldResult(cmd.id,body);
                return "已与 VPS 核对全局字段";
            }
            if(code==409 && doc["conflicts"].is<JsonArray>()){
                publishFieldResult(cmd.id,body);
                return "全局字段重名，未覆盖";
            }
            if(code==403)result=R"({"error":"此网关未获全局字段管理权限"})";
            else if(code==409)result=R"({"error":"字段 ID 已存在或约束已变，请读取全局字段后再操作"})";
            else if(code==422)result=R"({"error":"内容超出字段或屏幕上限，请缩短文字并检查字形"})";
            else result=R"({"error":"VPS 拒绝了字段请求，请检查输入"})";
        }
    }
    publishFieldResult(cmd.id,result);
    return "全局字段未同步，请在字段管理中查看原因";
}

extern String fieldWatch;
bool rememberFields(const String &ids);
const char *renameDisplay(const ManagementCommand &cmd) {
    size_t i=0;
    while(i<activeCount && strcmp(activeDisplays[i].id,cmd.previousId))++i;
    if(i==activeCount || strcmp(activeDisplays[i].address,cmd.address))return "原屏幕已变化，请重新打开编辑";
    const auto &d=activeDisplays[i];
    const auto &state=displayStates[i];
    if(!state.pendingAck.isEmpty() || (fsReady && LittleFS.exists("/"+stateKey(d,'q')+".ack")) ||
       !state.tag.pendingWeather.isEmpty() || state.tag.inspect)return "请等上一次屏幕回执完成再改名";
    const auto old=displayNames[i];
    auto &entry=displayNames[i];
    String watch=fieldWatch;
    watch.replace(String("|")+cmd.previousId+"|",String("|")+cmd.id+"|");
    const bool linked=d.remoteManaged || watch!=fieldWatch;
    if(linked && (!safeToken(token) || !vpsEnabled.load()))return "已登记或订阅全局字段，请先恢复 VPS 连接";
    // Keep the original on-disk namespace, including pinned baselines and grants.
    if(!entry.storageId[0])strlcpy(entry.storageId,old.id,sizeof entry.storageId);
    strlcpy(entry.id,cmd.id,sizeof entry.id);
    if(!saveManagementDisplays()){entry=old;return "本机无法保存新 ID，原名称保留";}
    if(linked){
        Request request;
        String body,response;
        JsonDocument payload;
        payload["previous_id"]=cmd.previousId;
        payload["display_id"]=cmd.id;
        payload["field_only"]=!d.remoteManaged;
        serializeJson(payload,body);
        int code=0;
        if(beginRequest(request.http,"/v1/gateway/displays/rename")){
            request.http.addHeader("Content-Type","application/json");
            code=request.http.POST(body);
            readSmallReply(request,response,512);
        }
        if(code!=200){
            entry=old;
            if(!saveManagementDisplays())return "改名未完成，本地记录回退失败，请核对网关和 VPS";
            return code==409?"新 ID 已使用，或原屏幕由 VPS 静态配置锁定":
                code==403?"无权改名": "VPS 未确认改名，本机保留原 ID，请核对后重试";
        }
    }
    pollDue=true;
    if(!rememberFields(watch))return "屏幕已改名，等待重建字段订阅";
    return "屏幕 ID 已更新，原模板和设置保留";
}

const char *manageAlbum(const DisplayConfig &,DisplayState &,const ManagementCommand &,JsonDocument &);
const char *manageDisplay(ManagementCommand &cmd,size_t &firstRead) {
    const String action = cmd.action;
    if(action=="fields")return manageFields(cmd);
    if(action=="shared_layout")return sharedLayouts(cmd);
    if (action=="vps") {
        if (cmd.enabled && !safeToken(token)) return "请先配置 VPS 连接";
        if (!prefs.putBool("vps-paused",!cmd.enabled)) return "设置保存失败";
        vpsEnabled.store(cmd.enabled);
        connection.stop();
        pollDue=cmd.enabled;
        return cmd.enabled?"已启用 VPS 附加服务":"已暂停 VPS 连接，本地天气继续工作";
    }
    if (action=="qw_schedule") {
        JsonDocument cfg;
        if (deserializeJson(cfg,cmd.clockConfig) || !qw::setSchedule(cfg.as<JsonObjectConst>()))
            return "未保存，请检查更新频率和闲时时间";
        return "天气更新频率已保存";
    }
    if (action=="qw_refresh") {
        JsonDocument cfg;
        if(!cmd.clockConfig.isEmpty() && (deserializeJson(cfg,cmd.clockConfig) ||
           !cfg["feed"].is<const char*>() || !strlen(cfg["feed"].as<const char*>())))return "天气类型无效";
        return qw::refresh(cfg["feed"]|"")?"已安排天气更新":"未能安排更新，请查看天气状态";
    }
    if (action=="qweather") {
        JsonDocument cfg;
        if (deserializeJson(cfg,cmd.clockConfig)) return "天气配置无效";
        cfg["gateway"]=GatewayId;
        if (!qw::configure(cfg.as<JsonObjectConst>())) return "未保存，请检查天气参数和凭据";
        qw::localOverride();
        return "本地天气设置已保存";
    }
    if (action == "sync") {
        pollDue = true;
        return "已安排同步";
    }
    if (action == "reload") {
        // An acknowledged frame remains on the panel until its latest version is fetched again.
        size_t index = 0;
        while (index < activeCount && strcmp(activeDisplays[index].id, cmd.id) != 0) ++index;
        if (index == activeCount) return "此屏幕不在网关列表";
        displayStates[index].version = 0;
        displayStates[index].retryAt = 0;
        pollDue = true;
        return "已安排重新获取画面";
    }
    if (action == "led_test") {
        if (cmd.pollSeconds < 0 || cmd.pollSeconds > 3) return "未知灯效";
        ledTestAt.store(millis());
        ledTestMode.store(cmd.pollSeconds);
        return "测试灯效持续 20 秒";
    }
    if (action == "scan") {
        scanSignals(true);
        return discovered.size() ? "已扫描到附近的墨水屏" : "没有扫描到兼容的墨水屏";
    }
    if (action == "settings") {
        if (cmd.pollSeconds < 15 || cmd.pollSeconds > 60) return "轮询间隔需为 15–60 秒";
        JsonDocument settings;
        settings["hourly"] = cmd.enabled;
        settings["poll"] = cmd.pollSeconds;
        settings["led"] = cmd.preferFlash;
        String payload;
        serializeJson(settings, payload);
        if (prefs.putString("settings", payload) != payload.length()) return "设置保存失败";
        hourlyNight = cmd.enabled;
        pollIntervalMs = cmd.pollSeconds*1000;
        allowLed = cmd.preferFlash;
        pollDue = true;
        return "设置已保存并生效";
    }
    size_t index = 0;
    while (index < activeCount && strcmp(activeDisplays[index].id, cmd.id) != 0) ++index;
    const bool exists = index < activeCount;
    if (action != "save" && !exists) return "此屏幕不在网关列表";
    if(action=="share_preview"){
        auto &entry=displayNames[index];
        const auto &d=activeDisplays[index];
        const auto &s=displayStates[index];
        if(strcmp(cmd.address,d.address))return "屏幕绑定已变更，请重新读取";
        const auto mode=previewMode(d,s);
        const bool dynamic=mode==PreviewMode::Classic || mode==PreviewMode::Widgets;
        if(cmd.enabled && (mode==PreviewMode::None || !vpsEnabled.load() || cmd.dynamicPreview!=dynamic))
            return "画布类型或状态已变化，请确认预览类型后重试";
        const auto old=entry.shareSnapshot;
        entry.shareSnapshot=cmd.enabled?(dynamic?2:1):0;
        if(!saveManagementDisplays()){entry.shareSnapshot=old;return "预览设置保存失败";}
        return cmd.enabled?"已开启，等待下次心跳同步已确认画面":"本机共享已关闭，下次成功心跳会清除服务器快照";
    }
    if(action=="om42_read" || (action=="om_profile" && activeDisplays[index].kind==PanelKind::Xl3)){
        const auto &d=activeDisplays[index];
        auto &s=displayStates[index];
        if(!d.enabled || !panelReady || d.kind!=PanelKind::Xl3 || strcmp(cmd.address,d.address))
            return "请检查大屏绑定与启用状态";
        fs::File empty,previous;
        Xl3Transfer tx{empty,previous,0,0,0,0,false,0};
        tx.profileOnly=true;
        if(action=="om_profile"){
            JsonDocument cfg;
            if(s.profile42Read<0 || deserializeJson(cfg,cmd.clockConfig) ||
               !cfg["profile"].is<unsigned>() || cfg["profile"].as<unsigned>()>3)
                return "请先读取智控大屏的刷新策略";
            tx.profileRequest=cfg["profile"].as<unsigned>();
        }
        connection.stop();
        const auto ok=applyXl3(d.address,tx)==Refresh::Unchanged;
        s.recordConnection();
        s.profile42Read=tx.profileRead;
        if(!ok)return "未确认策略，请检查蓝牙连接及标签固件是否支持智控大屏策略";
        return tx.profileRequest<0?"已读取智控大屏策略":"智控大屏策略已回读确认，下次刷新生效";
    }
    if(action=="om_profile"){
        const auto &d=activeDisplays[index];
        auto &s=displayStates[index];
        auto &tag=s.tag;
        auto &t=tag.status;
        if(!d.enabled || !d.tagClock || !panelReady || strcmp(cmd.address,d.address) ||
           !t.valid || !t.omProfiles)return "请先连接对应的智控 OM6626 屏幕";
        if(tag.inspect || tag.pendingWeather.length() || (t.flags&4) || s.canvasRecheck)
            return "屏幕正在确认画面，请稍后再试";
        JsonDocument cfg;
        if(deserializeJson(cfg,cmd.clockConfig) || !cfg["profile"].is<unsigned>() ||
           cfg["profile"].as<unsigned>()>(t.omInvPass?4u:3u))return "此屏不支持该策略";
        auto policy=t.policy;
        policy[1]=(policy[1]&7)|(cfg["profile"].as<unsigned>()<<3);
        if(policy==t.policy)return "标签已使用此策略";
        const bool art=ownCanvas(s);
        if(art && (!verifiedCanvas(s) || !stagePolicy(d,s,policy.data())))
            return "无法保存画布校验记录，策略未修改";
        const bool managed=localWeatherGrant(d,tag)||cloudOwnsClock(d,tag);
        auto target=t.identity();
        TagClockTransfer tx;
        tx.expected=&target;
        tx.policy=policy.data();
        tx.omProfileOnly=true;
        TagClockStatus fresh;
        connection.stop();
        bool ok=exchangeTagClock(d.address,tx,fresh);
        s.recordConnection();
        ++target.generation;
        if(!ok){
            ok=exchangeTagClock(d.address,{},fresh);
            s.recordConnection();
        }
        if(!ok || !fresh.valid || !fresh.omProfiles || !(fresh.identity()==target) ||
           fresh.policy!=policy || fresh.view!=t.view || (fresh.flags&4)){
            tag.inspect=true;
            tag.retryAt=0;
            return "策略未确认，正在重新读取屏幕";
        }
        fresh.cardApplied=t.cardApplied;
        t=fresh;
        saveClockSample(d,tag,t,time(nullptr));
        if(managed && !saveClockGrant(d,tag,nextGrant(d,tag,t)))return "策略已写入，请重新核对管理权限";
        if(art){
            recoverCanvas(d,s);
            if(!verifiedCanvas(s))return "策略已写入，请核对画布副本";
        }
        return "已从标签读回刷新策略，对本屏所有模板生效";
    }
    if(action=="content_period"){
        JsonDocument cfg;
        if(deserializeJson(cfg,cmd.clockConfig) || !cfg["minutes"].is<unsigned>() ||
           cfg["minutes"].as<unsigned>()>1440)return "请输入 0 到 1440 的整数分钟";
        const auto minutes=cfg["minutes"].as<uint16_t>();
        auto &s=displayStates[index];
        if(minutes!=s.contentMinutes && !prefs.putUShort(stateKey(activeDisplays[index],'I').c_str(),minutes))
            return "未能保存刷新间隔";
        s.contentMinutes=minutes;
        return minutes?"已保存此屏的内容刷新间隔":"已恢复随内容变化更新";
    }
    if(action=="picture" || action=="gallery"){
        const auto &d=activeDisplays[index];
        auto &s=displayStates[index];
        if(!fsReady || !panelReady || !d.enabled || d.kind!=PanelKind::Xl3 || !d.localOnly ||
           strcmp(d.address,cmd.address) || cmd.lineVersion!=boardVersion(d,s))
            return "请选择本地管理的 4.2 寸屏幕，并重新核对状态";
        JsonDocument photo;
        if(deserializeJson(photo,cmd.clockConfig))return "无效图片操作";
        if(action=="gallery")return manageAlbum(d,s,cmd,photo);
        cmd.clockConfig=R"({"picture":true})";
        return applyBoard(d,s,cmd);
    }
    if(action=="match_canvas")return matchCanvas(activeDisplays[index],displayStates[index],cmd);
    if(action=="manual_full" && displayStates[index].albumHold)return "请先停止轮播并应用单图或模板";
    if(action=="manual_full")return manualFull(activeDisplays[index],displayStates[index]);
    if(cmd.forceTemplate){
        const auto &d=activeDisplays[index];
        const auto &state=displayStates[index];
        const auto &t=state.tag.status;
        if(strcmp(cmd.address,d.address) || cmd.takeLocal ||
           !(d.kind==PanelKind::Xl3 ? d.localOnly : d.tagClock && t.valid &&
             (ownCanvas(state) || localWeatherGrant(d,state.tag) || (d.localOnly && canMatchCanvas(d,state)))) ||
           (d.tagClock && ((t.view==2 && t.digestAvailable ? t.canvasCrc : 0)!=cmd.expectedCanvasCrc ||
             (cmd.restoreClassic && (t.view==2)!=cmd.restoreClassic))))
            return "目标或原画布已变化，请重新读取模板";
    }
    if((action=="layout" || action=="canvas") && cmd.clockConfig.indexOf("\"field\"")>=0){
        JsonDocument draft(&assetMemory);
        if(deserializeJson(draft,cmd.clockConfig) || !fields::fits(draft.as<JsonObject>()))
            return "字段数量或模板最大容量超限";
    }
    if(action=="canvas" || action=="classic")
        return applyCanvas(activeDisplays[index],displayStates[index],cmd,action=="classic");
    if (action=="clock_lines" || action=="layout") {
        auto &d=activeDisplays[index];
        auto &state=displayStates[index];
        if (action=="layout" && d.kind==PanelKind::Xl3 && panelReady && fsReady && d.enabled){
            const auto *message=applyBoard(d,state,cmd);
            // A remote board has no local baseline. Switch ownership only after
            // the first confirmed full frame and its local copy have been saved.
            if(cmd.takeLocal && !d.localOnly && state.boardSaved && state.boardLayout==cmd.clockConfig){
                d.localOnly=true;
                if(!saveManagementDisplays())return "已上屏，但管理方式未持久保存，请重试";
            }
            return message;
        }
        if (!panelReady || !fsReady || !d.enabled || !d.tagClock) return "请先启用独立时钟";
        auto &tag=state.tag;
        if(action=="layout" && cmd.restoreClassic){
            const auto *c=screen::classic(tag.status.width,tag.status.height);
            const auto *base=tag.lines?tag.lines->original:tag.pinned?tag.pinned->bytes:c?c->initial:nullptr;
            JsonDocument layout(&assetMemory);
            int8_t sources[5];
            std::unique_ptr<uint8_t,decltype(&free)> card(static_cast<uint8_t*>(ps_malloc(1728)),free);
            if(!c || !base || !card || (!ownCanvas(state) && !cmd.forceTemplate) || deserializeJson(layout,cmd.clockConfig) ||
               !screen::clock(*c,layout.as<JsonObjectConst>(),base,card.get(),sources) ||
               frameCrc(card.get(),c->bytes)!=cmd.lineCrc)return "经典模板校验失败，未写屏";
            const auto *message=applyCanvas(d,state,cmd,true);
            if(!localWeatherGrant(d,tag))return message;
            cmd.lineVersion=lineVersion(d,tag);
        }
        bool samePixels=false;
        const auto *result=applyClockLines(d,tag,cmd,&samePixels);
        if(cmd.forceTemplate && !cmd.restoreClassic && samePixels)return manualFull(d,state);
        return result;
    }
    if (action=="clock_weather" || action=="clock_check" || action=="clock_demo" || action=="clock_warn" || action=="clock_restore" ||
        action=="clock_cloud" || action=="clock_local") {
        const auto &d=activeDisplays[index];
        auto &state=displayStates[index];
        auto &tag=state.tag;
        if (!d.tagClock || !d.enabled || !panelReady) return "请先启用独立时钟";
        if (!tag.pendingWeather.isEmpty()) return "正在核对上次提交，请稍后再试";
        if (cmd.clockSnapshot.isEmpty() || cmd.clockSnapshot!=clockFingerprint(d,tag.status))
            return "时钟状态已变化，请重新读取";
        if (action=="clock_weather") {
            if (!enableLocalWeather(d,tag)) return "无法核对完整卡片，请保留原内容并检查当前布局";
            tag.pendingWeather="";
            tag.retryAt=0;
            return "已启用本地模板，可独立设置各区域来源";
        }
        if (action=="clock_check")
            return pinClockBase(d,tag,true) ? "天气副本检查通过，未写标签" : "卡片未匹配或存储校验失败，未写标签";
        if (action=="clock_local") {
            if (!cloudOwnsClock(d,tag)) return "当前没有启用 VPS 整卡下发";
            if (pinClockBase(d,tag)) return "已暂停 VPS 下发，测试前的五行卡片已保存并读回校验";
            return saveClockGrant(d,tag,String("local:")+cmd.clockSnapshot)
                ? "已暂停 VPS 下发，未匹配可保存的完整卡片" : "本地设置保存失败";
        }
        const auto current=identifyExample(tag.status,tag.pinned.get());
        if (action=="clock_cloud" && (d.localOnly || !vpsEnabled.load())) return "请先启用 VPS 并登记屏幕";
        if (action=="clock_cloud" && (current!=m3local::Example::Unknown || localWeatherGrant(d,tag) ||
            tag.cloudGrant==String("local:")+cmd.clockSnapshot ||
            (previousWeatherGrant(d,tag) && pinClockBase(d,tag,true)))) {
            if (!saveClockGrant(d,tag,cmd.clockSnapshot)) return "保存失败";
            tag.pendingWeather="";
            tag.retryAt=0;
            tag.pinned.reset();
            tag.lines.reset();
            return "已授权 VPS 管理整张卡片和策略";
        }
        if (tag.status.width!=212 || current==m3local::Example::Unknown) return "缺少匹配的原卡片，已保护原内容";
        if (cloudOwnsClock(d,tag) || localWeatherGrant(d,tag)) return "自动更新期间无法使用测试图";
        if (time(nullptr)<MinimumTime) return "请等网关校时完成";
        const auto next=action=="clock_demo" ? m3local::Example::Clear :
                        action=="clock_warn" ? m3local::Example::Warning : m3local::Example::Original;
        if (current==next && (tag.status.flags & 3)==1) return "画面相同，已跳过";
        if (!tag.pinned && !saveClockGrant(d,tag,"local")) return "无法保存本地模式，未写入";
        tag.example=next;
        tag.retryAt=0;
        tag.inspect=false;
        tagClockStep(d,state);
        tag.example=m3local::Example::Unknown;
        return tag.status.cardApplied && identifyExample(tag.status,tag.pinned.get())==next
            ? "卡片校验和刷新回执已确认" : "未确认刷新，已停止测试，请读取状态";
    }
    if (action == "clock_sync" || action == "clock_inspect") {
        if (!activeDisplays[index].tagClock) return "此屏幕未启用独立时钟";
        auto &tag = displayStates[index].tag;
        if (!activeDisplays[index].enabled) return "此屏幕已暂停";
        if (action=="clock_sync" && time(nullptr)<MinimumTime) return "请等网关校时完成";
        tag.forceSync = action == "clock_sync";
        tag.inspect = true;
        tag.retryAt = 0;
        return "已安排读取时钟和传感器";
    }
    if(action=="weather_rows"){
        auto &d=activeDisplays[index];
        auto &tag=displayStates[index].tag;
        if(!d.tagClock || !d.enabled || tag.status.view || clockFingerprint(d,tag.status)!=cmd.clockSnapshot ||
           (!localWeatherGrant(d,tag) && !cloudOwnsClock(d,tag)))return "请核对经典时钟和管理权限";
        if(!qw::setClassic(d,cmd.enabled))return "经典天气显示设置未保存";
        displayStates[index].tag.retryAt=0;
        return cmd.enabled?"经典天气区域已启用":"经典天气区域已暂停，网关继续获取天气";
    }
    if (action == "clock_settings") {
        if (!activeDisplays[index].tagClock || cmd.clockConfig.isEmpty()) return "时钟设置无效";
        const auto &d=activeDisplays[index];
        auto &tag=displayStates[index].tag;
        if (tag.inspect || !tag.pendingWeather.isEmpty() || (tag.status.flags&4) ||
            (cmd.lineVersion.length() && cmd.lineVersion!=lineVersion(d,tag)))
            return "屏幕状态已变化，请重新核对时钟设置";
        if (d.enabled && (localWeatherGrant(d,tag) || timedCanvas(displayStates[index]) || omPolicyOnly(d,tag))) {
            JsonDocument cfg;
            uint8_t policy[12];
            if (deserializeJson(cfg,cmd.clockConfig) || !localclock::encode(cfg.as<JsonObjectConst>(),policy))
                return "时钟设置超出范围";
            if (!cfg["policy"]["om_profile"].isNull())
                return "请在屏幕列表修改局刷策略";
            if (prefs.putString(stateKey(d,'P').c_str(),cmd.clockConfig)!=cmd.clockConfig.length())
                return "时钟设置保存失败";
            tag.localSettings=cmd.clockConfig;
            tag.retryAt=0;
            return "策略已在本地保存，网关将通过蓝牙应用";
        }
        if (!activeDisplays[index].enabled || !cloudOwnsClock(activeDisplays[index],displayStates[index].tag))
            return "当前保护原内容，未开启 VPS 策略下发";
        if (!tagClockCloud(activeDisplays[index], displayStates[index], cmd.clockConfig)) return "时钟设置保存失败";
        displayStates[index].tag.retryAt = 0;
        pollDue = true;
        return "时钟设置已保存";
    }
    if (action == "retry") {
        displayStates[index].tag.retryAt = 0;
        displayStates[index].retryAt = 0;
        displayStates[index].hardwareFailures = 0;
        pollDue = true;
        return "已清除退避，下次轮询将重试";
    }
    if (action == "enable") {
        const bool old = activeDisplays[index].enabled;
        activeDisplays[index].enabled = cmd.enabled;
        if (!saveManagementDisplays()) {
            activeDisplays[index].enabled = old;
            return "无法保存屏幕列表";
        }
        pollDue = true;
        return cmd.enabled ? "屏幕已启用" : "屏幕已暂停";
    }
    if (action == "remove") {
        const auto removed = displayNames[index];
        const auto config = activeDisplays[index];
        for (size_t i = index; i+1 < activeCount; ++i) {
            const auto d = activeDisplays[i+1];
            bindDisplay(i, d.id, d.address, d.kind, d.localClock, d.enabled, d.preferFlash, d.tagClock,d.localOnly,d.remoteManaged,displayNames[i+1].storageId,displayNames[i+1].shareSnapshot);
        }
        --activeCount;
        if (!saveManagementDisplays()) {
            for (size_t i = activeCount; i > index; --i) {
                const auto d = activeDisplays[i-1];
                bindDisplay(i, d.id, d.address, d.kind, d.localClock, d.enabled, d.preferFlash, d.tagClock,d.localOnly,d.remoteManaged,displayNames[i-1].storageId,displayNames[i-1].shareSnapshot);
            }
            bindDisplay(index, removed.id, removed.address, config.kind, config.localClock, config.enabled, config.preferFlash, config.tagClock,config.localOnly,config.remoteManaged,removed.storageId,removed.shareSnapshot);
            ++activeCount;
            return "无法保存屏幕列表";
        }
        for (size_t i = index; i < activeCount; ++i) displayStates[i] = std::move(displayStates[i+1]);
        displayStates[activeCount] = {};
        return "已从此网关移出，VPS 历史仍可查阅";
    }
    if (action != "save") return "不支持的操作";
    if (!cmd.id[0] || cmd.id[0] == '-' || strspn(cmd.id, "abcdefghijklmnopqrstuvwxyz0123456789-") != strlen(cmd.id) ||
        strlen(cmd.address) != 17) return "屏幕 ID 或蓝牙地址无效";
    for (unsigned j = 0; j < 17; ++j) {
        if (j%3 == 2 ? cmd.address[j] != ':' : !isxdigit((unsigned char)cmd.address[j])) return "蓝牙地址无效";
        cmd.address[j] = toupper((unsigned char)cmd.address[j]);
    }
    if (!strcmp(cmd.address, "00:00:00:00:00:00")) return "蓝牙地址无效";
    if(cmd.previousId[0] && strcmp(cmd.previousId,cmd.id)){
        if(exists)return "新屏幕 ID 已被使用，请换一个";
        return renameDisplay(cmd);
    }
    if(cmd.previousId[0] && !exists)return "原屏幕已移出，请重新读取";
    for (size_t i = 0; i < activeCount; ++i)
        if (i != index && !strcasecmp(activeDisplays[i].address, cmd.address)) return "蓝牙地址已被使用";
    const String kind = cmd.kind;
    if (kind != "m3" && kind != "xl3") return "未知屏幕尺寸";
    if (cmd.tagClock && kind != "m3") return "此时钟模板需要 2.13 寸固件";
    if (index == MaxDisplays) return "已达到 16 块屏幕的上限";
    JsonDocument payload;
    if (!safeToken(token)) { cmd.localOnly=true; cmd.remoteManaged=false; }
    if (cmd.remoteManaged && !vpsEnabled.load())return "请先恢复 VPS 连接再登记屏幕";
    if (cmd.localOnly && !cmd.tagClock && kind=="m3") return "2.13 寸本地运行需要独立时钟固件";
    if (exists && (activeDisplays[index].kind==PanelKind::Xl3)!=(kind=="xl3"))return "更换屏幕尺寸请使用新的屏幕 ID";
    if (exists && cmd.localOnly && !activeDisplays[index].localOnly) {
        const auto &d=activeDisplays[index];
        if (d.kind==PanelKind::Xl3){
            if(strcmp(d.address,cmd.address) || !displayStates[index].pendingAck.isEmpty())
                return "请先完成远程回执，并保持蓝牙地址不变";
        } else if (!d.tagClock || strcmp(d.address,cmd.address))
            return "请为新的本地时钟使用独立屏幕 ID";
        if (d.tagClock && !localWeatherGrant(d,displayStates[index].tag))
            return "请先在屏幕卡片中启用本地独立运行，核对并保留原内容";
    }
    if (cmd.remoteManaged) {
        Request request;
        if (!beginRequest(request.http, "/v1/gateway/displays")) return "VPS 未连接，独立时钟可以选择仅本地";
        payload["display_id"] = cmd.id;
        payload["kind"] = kind;
        payload["tag_clock"] = cmd.tagClock;
        String body, response;
        serializeJson(payload, body);
        request.http.addHeader("Content-Type", "application/json");
        const int code = request.http.POST(body);
        if (!readSmallReply(request, response, 512) || code != 200 || deserializeJson(payload, response))
            return code == 409 ? "VPS 型号冲突或已达上限" : "VPS 拒绝注册或连接失败";
    }
    const auto old = displayNames[index];
    const auto config = activeDisplays[index];
    bindDisplay(index, cmd.id, cmd.address, kind == "m3" ? PanelKind::M3 : PanelKind::Xl3,
                payload["local_clock"] | false, exists ? config.enabled : true, cmd.preferFlash, cmd.tagClock,cmd.localOnly,cmd.remoteManaged,
                exists && !strcmp(old.address,cmd.address)?old.storageId:"",
                exists && old.shareSnapshot && !strcmp(old.address,cmd.address) && cmd.remoteManaged &&
                config.tagClock==cmd.tagClock && config.localOnly==cmd.localOnly ? old.shareSnapshot : 0);
    if (!exists) ++activeCount;
    if (!saveManagementDisplays()) {
        if (!exists) --activeCount;
        else bindDisplay(index, old.id, old.address, config.kind, config.localClock, config.enabled, config.preferFlash, config.tagClock,config.localOnly,config.remoteManaged,old.storageId,old.shareSnapshot);
        return "网关本地保存失败";
    }
    if (!exists || strcmp(old.address, cmd.address) || config.tagClock != cmd.tagClock ||
        (kind=="xl3" && config.localOnly!=cmd.localOnly))
        loadDisplayState(activeDisplays[index], displayStates[index]);
    if (kind=="xl3" && exists && config.localOnly && !cmd.localOnly){
        displayStates[index].version=0;
        prefs.putULong64(stateKey(activeDisplays[index],'v').c_str(),0);
    }
    pollDue = true;
    if(cmd.tagClock && activeDisplays[index].enabled && !displayStates[index].tag.status.valid)
        firstRead=index;
    return "屏幕已保存";
}
#endif

void provision(Stream &console, String &consoleLine) {
    while (console.available()) {
        const char ch = console.read();
        if (ch == '\r') continue;
        if (ch != '\n') {
            if (consoleLine.length() < 768) consoleLine += ch;
            continue;
        }
        JsonDocument cfg;
        bool tooLong=consoleLine.length()>=768;
        auto error = deserializeJson(cfg, consoleLine);
        if (consoleLine.length()) memset(&consoleLine[0],0,consoleLine.length());
        consoleLine = "";
        if (error || tooLong) continue;
#if EINK_S3_WEB
        if (cfg["op"]=="qw_info") {
            console.printf("QW_V1 %s\n",GatewayId);
            continue;
        }
        if (cfg["op"]=="qw_config") {
            bool ok=qw::configure(cfg.as<JsonObjectConst>());
            if (ok) qw::localOverride();
            console.println(ok?"QW_SAVED":"QW_REJECTED");
            continue;
        }
        if (cfg["op"] == "web_password") {
            const String next = cfg["password"] | String();
            bool ascii = next.length() >= 16 && next.length() <= 64;
            for (size_t i = 0; ascii && i < next.length(); ++i)
                if (uint8_t(next[i]) < 32 || uint8_t(next[i]) > 126) ascii = false;
            if (!ascii || prefs.putString("web-password", next) != next.length()) {
                console.println("CONFIG_INVALID");
                continue;
            }
            console.println("CONFIG_SAVED");
            console.flush();
            ESP.restart();
        }
#endif
        if ((cfg["op"] | String()) != "configure") continue;
        const String name = cfg["ssid"] | String();
        const String password = cfg["password"] | String();
        const String credential = cfg["token"] | String();
        bool local=false;
#if EINK_S3_WEB
        local=cfg["local_only"]==true && credential.isEmpty();
#endif
        if (name.isEmpty() || name.length() > 32 || password.length() > 64 || (!local && !safeToken(credential))) {
            console.println("CONFIG_INVALID");
            continue;
        }
#if EINK_S3_WEB
        String nextWebPassword;
        const bool setWebPassword = cfg["web_password"].is<const char *>();
        if (setWebPassword) {
            nextWebPassword = cfg["web_password"] | String();
            bool ascii = nextWebPassword.length() >= 16 && nextWebPassword.length() <= 64;
            for (size_t i = 0; ascii && i < nextWebPassword.length(); ++i)
                if (uint8_t(nextWebPassword[i]) < 32 || uint8_t(nextWebPassword[i]) > 126) ascii = false;
            if (!ascii) {
                console.println("CONFIG_INVALID");
                continue;
            }
        }
#endif
        JsonDocument stored;
        stored["ssid"] = name;
        stored["password"] = password;
        stored["token"] = local ? token : credential;
        String data;
        serializeJson(stored, data);
        if (prefs.putString("credentials", data) != data.length()
#if EINK_S3_WEB
            || !prefs.putBool("vps-paused",local)
            || (setWebPassword && prefs.putString("web-password", nextWebPassword) != nextWebPassword.length())
#endif
        ) {
            console.println("CONFIG_SAVE_FAILED");
            continue;
        }
        console.println("CONFIG_SAVED");
        console.flush();
        ESP.restart();
    }
}

void loadAssets() {
    if (!fsReady) return;
    auto file = LittleFS.open(AssetPath);
    if (!file || file.size() > MaxAssetSize || deserializeJson(assets, file) || !assets["ok"].as<bool>())
        assets.clear();
}

void fetchAssets() {
    if (!fsReady) return;
    constexpr char StagedAssets[] = "/m3-next.json";
    String nextTag;
    int length = 0;
    {
        Request request;
        auto &http = request.http;
        if (!beginRequest(http, "/v1/gateway/assetpack")) return;
        const char *headers[] = {"ETag"};
        http.collectHeaders(headers, 1);
        if (!etag.isEmpty()) http.addHeader("If-None-Match", etag);
        const int code = http.GET();
        if (code == 304) {
            request.complete = true;
            return;
        }
        length = http.getSize();
        if (code != 200 || length <= 0 || size_t(length) > MaxAssetSize) {
            Serial.printf("ASSET_PACK result=%d bytes=%d\n", code, length);
            return;
        }
        auto file = LittleFS.open(StagedAssets, "w");
        if (!file || http.writeToStream(&file) != length) return;
        request.complete = true;
        nextTag = http.header("ETag");
    }
    auto file = LittleFS.open(StagedAssets, "r");
    JsonDocument structure, filter;
    filter["ok"] = true;
    filter["site"] = true;
    const bool valid = file && !deserializeJson(structure, file, DeserializationOption::Filter(filter)) &&
                       structure["ok"].as<bool>();
    file.close();
    if (valid && LittleFS.rename(StagedAssets, AssetPath)) {
        etag = nextTag;
        Serial.printf("ASSET_PACK bytes=%d\n", length);
    }
}

void sha16(const uint8_t *bytes, size_t size, char out[17]) {
    uint8_t digest[32];
    SHA256Builder sha;
    sha.begin();
    sha.add(bytes, size);
    sha.calculate();
    sha.getBytes(digest);
    for (unsigned i = 0; i < 8; ++i) snprintf(out + 2*i, 3, "%02x", digest[i]);
}

uint32_t tagLocalSeconds() {
    const time_t now = time(nullptr);
    if (now < MinimumTime) return 0;
    tm wall{};
    localtime_r(&now, &wall);
    // Encode the local calendar as seconds since 2000 without applying the UTC offset twice.
    const unsigned year = wall.tm_year+1900;
    uint32_t days = 0;
    for (unsigned y = 2000; y < year; ++y)
        days += y%4 == 0 && (y%100 != 0 || y%400 == 0) ? 366 : 365;
    days += wall.tm_yday;
    return days*86400u + wall.tm_hour*3600u + wall.tm_min*60u + wall.tm_sec;
}

bool decodeClockBytes(const char *text, uint8_t *bytes, size_t capacity, size_t expected) {
    if (!text || strlen(text) > (capacity+2)/3*4) return false;
    size_t actual = 0;
    return !mbedtls_base64_decode(bytes, capacity, &actual,
                                 reinterpret_cast<const uint8_t *>(text), strlen(text)) && actual == expected;
}

bool validClockPolicy(const uint8_t *p) {
    const unsigned full = p[3] | unsigned(p[4]) << 8;
    const unsigned partials = p[5] | unsigned(p[6]) << 8;
    return p[0] == 1 && !(p[1] & ~7) && p[2] >= 1 && p[2] <= 60 && full >= 1 && full <= 1440 &&
           partials <= 1440 && p[7] <= 23 && p[8] <= 23 && p[9] >= 1 && p[9] <= 60 &&
           int8_t(p[10]) >= -40 && int8_t(p[11]) <= 85 && int8_t(p[10]) < int8_t(p[11]);
}

bool decodeClockCard(JsonObjectConst card, uint16_t width, uint8_t *bytes) {
    const size_t size = width == 212 ? 1264 : 1728;
    const char *encoded = card["data_b64"];
    if (!decodeClockBytes(encoded, bytes, size, size) || !card["crc32"].is<uint32_t>()) return false;
    char hash[17]{};
    sha16(bytes, size, hash);
    return frameCrc(bytes, size) == card["crc32"].as<uint32_t>() && String(card["hash"] | "") == hash;
}

String tagClockCachePath(const DisplayConfig &display) { return "/clock-" + stateKey(display, 'C') + ".json"; }

#if EINK_S3_WEB
String pinnedPath(const DisplayConfig &d) { return "/m3-"+stateKey(d,'B')+".bin"; }

String pinnedMarker(const DisplayConfig &d,const m3local::Baseline &base) {
    char hash[17]{};
    sha16(base.bytes,base.length,hash);
    return String("pin:1:")+d.storageName()+"@"+d.address+":"+hash;
}

std::unique_ptr<m3local::Baseline> readPinned(const DisplayConfig &d,const String &path,const String &marker) {
    auto file=LittleFS.open(path,"r");
    std::unique_ptr<m3local::Baseline> copy(new(std::nothrow) m3local::Baseline);
    if (!file || !copy || (file.size()!=1264 && file.size()!=1728)) return nullptr;
    copy->length=file.size();
    if (file.read(copy->bytes,copy->length)!=copy->length ||
        pinnedMarker(d,*copy)!=marker || !copy->index(frameCrc)) return nullptr;
    return copy;
}


String lineVersion(const DisplayConfig &d,const TagClockState &tag) {
    const auto &s=tag.status;
    return String(d.id)+"@"+d.address+":"+String(s.generation)+":"+String(s.activeCardCrc,HEX)+":"+
        String(frameCrc(reinterpret_cast<const uint8_t*>(tag.cloudGrant.c_str()),tag.cloudGrant.length()),HEX);
}

bool mergeSources(const DisplayConfig &d,const TagClockState &tag,uint8_t *card) {
    const auto &s=tag.status;
    if (!localWeatherGrant(d,tag) || !tag.lines)
        return qw::merge(d,s.width,s.styleCrc,card,s.activeCardCrc);
    auto c=screen::classic(s.width,s.height);
    if (!c) return false;
    bool used=false;
    for(auto source:tag.lines->sources)used|=source>=0;
    if(!used)return true;
    if(!qw::ready())return false;
#ifdef ARDUINO
    static auto *rows=static_cast<uint8_t *>(ps_calloc(1,1728));
    if (!rows) return false;
#else
    uint8_t rows[1728]{};
#endif
    if(!qw::merge(d,s.width,s.styleCrc,rows,s.activeCardCrc,true))return false;
    screen::weather(*c,tag.lines->sources,rows,card);
    return true;
}

bool confirmedClockCard(const DisplayConfig &d,const TagClockState &tag,uint8_t *card) {
    const auto &s=tag.status;
    const auto *c=screen::classic(s.width,s.height);
    if (!s.valid || !c || s.view || (s.flags&7)!=1 || s.styleCrc!=frameCrc(c->style,32)) return false;
    if (localWeatherGrant(d,tag)) {
        memcpy(card,tag.pinned?tag.pinned->bytes:c->initial,c->bytes);
    } else {
        JsonDocument cache(&assetMemory);
        if (!cloudOwnsClock(d,tag) || deserializeJson(cache,tag.cache) ||
            !cache["card"]["expires_at"].isNull() ||
            !decodeClockCard(cache["card"].as<JsonObjectConst>(),c->width,card)) return false;
    }
    if (frameCrc(card,c->bytes)==s.activeCardCrc) return true;
    return qw::ready() && mergeSources(d,tag,card) &&
           frameCrc(card,c->bytes)==s.activeCardCrc;
}

String linePath(const DisplayConfig &d,int slot) {
    return "/row-"+stateKey(d,'B')+"-"+String(slot)+".bin";
}

// Keep the previously selected file intact until the new file has been
// re-read and the corresponding grant has been saved to NVS.
bool readClockLines(const DisplayConfig &d,int slot,const String &marker,
                    std::unique_ptr<LocalLines> &lines,std::unique_ptr<m3local::Baseline> &rendered) {
    auto file=LittleFS.open(linePath(d,slot),"r");
    size_t size=file?file.size():0;
    // v1 stored only a 1264 B original. Verify the exact bytes before migrating in RAM.
    const bool legacy=marker.startsWith("rows1-");
    const size_t offset=legacy?sizeof(uint32_t)+1264:offsetof(LocalLines,layout);
    if (size<=offset || size>offset+m3lines::MaxLayout) return false;
    std::unique_ptr<LocalLines> copy(new(std::nothrow) LocalLines{});
    if (!copy || file.read(reinterpret_cast<uint8_t*>(copy.get()),size)!=size) return false;
    char hash[17]{};
    sha16(reinterpret_cast<const uint8_t*>(copy.get()),size,hash);
    if (marker!=String(legacy?"rows1-":"rows2-")+String(slot)+":"+hash) return false;
    if(legacy){
        memmove(copy->layout,reinterpret_cast<uint8_t*>(copy.get())+offset,size-offset);
        copy->layout[size-offset]=0;
    }
    JsonDocument doc(&assetMemory);
    std::unique_ptr<m3local::Baseline> base(new(std::nothrow) m3local::Baseline);
    if (!base || deserializeJson(doc,static_cast<const char*>(copy->layout)))return false;
    if(doc["width"].isNull()){
        if(!m3lines::compose(doc.as<JsonObjectConst>(),copy->original,base->bytes))return false;
    }else{
        auto &c=doc["width"]==250?screen::high:screen::low;
        base->length=c.bytes;
        if(!screen::clock(c,doc.as<JsonObjectConst>(),copy->original,base->bytes,copy->sources))return false;
    }
    if(!base->index(frameCrc))return false;
    rendered=std::move(base);
    lines=std::move(copy);
    return true;
}

const char *applyClockLines(const DisplayConfig &d,TagClockState &tag,const ManagementCommand &cmd,bool *samePixels) {
    const auto &s=tag.status;
    const bool take=cmd.takeLocal && cloudOwnsClock(d,tag);
    if (!take && !localWeatherGrant(d,tag)) return "请先核对本地管理权限，已保留原内容";
    if (tag.inspect || !tag.pendingWeather.isEmpty() || cmd.lineVersion!=lineVersion(d,tag))
        return "时钟状态已变化，请重新读取排版";
    if (time(nullptr)<MinimumTime) return "请等网关校时完成";
    if (cmd.clockConfig.isEmpty() || cmd.clockConfig.length()>m3lines::MaxLayout)
        return "排版数据长度无效";
    std::unique_ptr<LocalLines> record(new(std::nothrow) LocalLines{});
    if (!record || !confirmedClockCard(d,tag,record->original)) return "无法核对原卡片，未写入";
    record->before=s.activeCardCrc;
    const auto &c=s.width==250?screen::high:screen::low;
    strlcpy(record->layout,cmd.clockConfig.c_str(),sizeof record->layout);
    uint8_t card[1728]{};
    JsonDocument layout(&assetMemory);
    if (deserializeJson(layout,cmd.clockConfig)) return "排版格式无效";
    bool classic=layout["width"].isNull();
    if (classic) {
        if (take || c.width!=212 || (tag.lines && strstr(tag.lines->layout,"\"width\"")))
            return "此模板需要新版编辑器，请刷新页面";
        if (tag.lines) memcpy(record->original+360,tag.lines->original+360,900);
        if(!m3lines::compose(layout.as<JsonObjectConst>(),record->original,card))return "排版无效，请检查字形、间隔和像素上限";
    } else {
        if (!take && tag.lines) memcpy(record->original,tag.lines->original,c.bytes);
        if (!screen::clock(c,layout.as<JsonObjectConst>(),record->original,card,record->sources))
            return "区域排版无效，请检查字形、间隔和像素上限";
    }
    if ((classic?frameCrc(card+360,900):frameCrc(card,c.bytes))!=cmd.lineCrc)
        return "预览与网关字形不一致，请刷新网页";
    if (!take && tag.lines && cmd.clockConfig==tag.lines->layout){
        if(samePixels)*samePixels=s.activeCardCrc==cmd.lineCrc;
        return "排版未变化，已跳过写入";
    }
    if (classic && !tag.lines && layout["rows"][0].isNull() && layout["rows"][1].isNull())
        return "两行均保留原样，已跳过写入";
    const int slot=tag.cloudGrant.startsWith("wx|rows1-0:")||tag.cloudGrant.startsWith("wx|rows2-0:")?1:0;
    auto file=LittleFS.open(linePath(d,slot),"w");
    const auto *bytes=reinterpret_cast<const uint8_t*>(record.get());
    size_t length=offsetof(LocalLines,layout)+cmd.clockConfig.length();
    if (!file || file.write(bytes,length)!=length) return "保存排版失败，原内容未动";
    file.close();
    char hash[17]{};
    sha16(bytes,length,hash);
    const String marker=String("rows2-")+String(slot)+":"+hash;
    std::unique_ptr<m3local::Baseline> verified;
    if (!readClockLines(d,slot,marker,record,verified) || memcmp(card,verified->bytes,c.bytes) ||
        !saveClockGrant(d,tag,String("wx|")+marker+"|"+clockFingerprint(d,s)))
        return "排版读回失败，原内容未动";
    tag.lines=std::move(record);
    tag.pinned=std::move(verified);
    tag.retryAt=0;
    if(samePixels)*samePixels=s.activeCardCrc==tag.pinned->original;
    return s.activeCardCrc==tag.pinned->original ? "排版已保存，像素相同，无需刷屏" :
           "排版已保存，等待蓝牙核对并更新";
}

bool pinClockBase(const DisplayConfig &d,TagClockState &tag,bool dryRun) {
    const auto &s=tag.status;
    const auto *c=screen::classic(s.width,s.height);
    if (!fsReady || !c || s.view || (s.flags & 7)!=1 ||
        s.styleCrc!=frameCrc(c->style,32)) return false;
    JsonDocument cache;
    const bool local=localWeatherGrant(d,tag);
    if (!local && deserializeJson(cache,tag.cache)) return false;
    const auto card=cache["card"].as<JsonObjectConst>();
    std::unique_ptr<m3local::Baseline> copy(new(std::nothrow) m3local::Baseline);
    if (!copy) return false;
    copy->length=c->bytes;
    if (local) memcpy(copy->bytes,tag.pinned?tag.pinned->bytes:c->initial,c->bytes);
    else if (!card["expires_at"].isNull() || !decodeClockCard(card,c->width,copy->bytes)) return false;
    if (frameCrc(copy->bytes,c->bytes)!=s.activeCardCrc &&
        (!mergeSources(d,tag,copy->bytes) ||
         frameCrc(copy->bytes,c->bytes)!=s.activeCardCrc)) return false;
    const String path=pinnedPath(d), stage=path+".next", marker=pinnedMarker(d,*copy);
    auto file=LittleFS.open(stage,"w");
    if (!file) return false;
    const auto written=file.write(copy->bytes,c->bytes);
    file.close();
    auto verified=readPinned(d,stage,marker);
    if (written!=c->bytes || !verified || memcmp(verified->bytes,copy->bytes,c->bytes)) {
        LittleFS.remove(stage);
        return false;
    }
    if (dryRun) {
        using namespace m3local;
        if(c->width==250) return LittleFS.remove(stage);
        bool ok=!readPinned(d,stage,marker+"-mismatch");
        for (auto example : {Example::Clear,Example::Warning,Example::Clear,Example::Original}) {
            if (!compose(example,copy->bytes,verified->bytes) ||
                verified->identify(frameCrc(copy->bytes,c->bytes))!=example ||
                memcmp(copy->bytes+WeatherBytes,verified->bytes+WeatherBytes,sizeof Initial-WeatherBytes))
                ok=false;
        }
        return LittleFS.remove(stage) && ok && !memcmp(copy->bytes,verified->bytes,sizeof Initial);
    }
    if (!LittleFS.rename(stage,path) || !saveClockGrant(d,tag,marker)) return false;
    tag.pinned=std::move(verified);
    return true;
}

bool enableLocalWeather(const DisplayConfig &d,TagClockState &tag) {
    const auto &s=tag.status;
    auto fp=clockFingerprint(d,s);
    const auto *c=screen::classic(s.width,s.height);
    if (fp.isEmpty() || !c || s.styleCrc!=frameCrc(c->style,32)) return false;
    if (localWeatherGrant(d,tag)) return true;
    if (identifyExample(s,tag.pinned.get())==m3local::Example::Unknown && !pinClockBase(d,tag)) return false;
    const String source=tag.pinned?pinnedMarker(d,*tag.pinned):String("initial");
    return saveClockGrant(d,tag,String("wx|")+source+"|"+fp);
}
#endif

void saveTagClockCache(const DisplayConfig &display, const TagClockState &tag) {
    if (!fsReady) return;
    const auto path = tagClockCachePath(display);
    JsonDocument data;
    deserializeJson(data, tag.cache);
    data["last_sync"] = tag.lastSync;
    data["last_telemetry"] = tag.lastTelemetry;
    if (!tag.telemetry.isEmpty()) {
        JsonDocument telemetry;
        if (!deserializeJson(telemetry, tag.telemetry)) data["pending_telemetry"] = telemetry;
    }
    String encoded;
    serializeJson(data, encoded);
    auto existing = LittleFS.open(path, "r");
    const bool same = existing && existing.size() == encoded.length() && existing.readString() == encoded;
    existing.close();
    if (same) return;
    const auto stage = path + ".next";
    auto file = LittleFS.open(stage, "w");
    const bool complete = file && file.print(encoded) == encoded.length();
    file.close();
    if (complete) LittleFS.rename(stage, path);
    else LittleFS.remove(stage);
}

void loadTagClockCache(const DisplayConfig &display, TagClockState &tag) {
    if (tag.loaded) return;
    tag.loaded = true;
#if EINK_S3_WEB
    tag.cloudGrant=prefs.getString(stateKey(display,'G').c_str());
    tag.localSettings=prefs.getString(stateKey(display,'P').c_str());
    if (fsReady && tag.cloudGrant.startsWith("pin:"))
        tag.pinned=readPinned(display,pinnedPath(display),tag.cloudGrant);
    if (fsReady && tag.cloudGrant.startsWith("wx|pin:"))
        tag.pinned=readPinned(display,pinnedPath(display),tag.cloudGrant.substring(3,tag.cloudGrant.lastIndexOf('|')));
    if (fsReady && (tag.cloudGrant.startsWith("wx|rows1-") || tag.cloudGrant.startsWith("wx|rows2-"))) {
        const int slot=tag.cloudGrant.startsWith("wx|rows1-1:")||tag.cloudGrant.startsWith("wx|rows2-1:")?1:0;
        readClockLines(display,slot,tag.cloudGrant.substring(3,tag.cloudGrant.lastIndexOf('|')),tag.lines,tag.pinned);
    }
#endif
    if (!fsReady) return;
    auto file = LittleFS.open(tagClockCachePath(display), "r");
    JsonDocument saved;
    if (!file || file.size() > 12000 || deserializeJson(saved, file)) return;
    const int width = saved["width"] | 0, height = saved["height"] | 0;
    if (!((width == 212 && height == 104) || (width == 250 && height == 122))) return;
    tag.status.width = width;
    tag.status.height = height;
    tag.lastSync = saved["last_sync"] | time_t(0);
    tag.lastTelemetry = saved["last_telemetry"] | time_t(0);
    if (saved["pending_telemetry"].is<JsonObject>()) serializeJson(saved["pending_telemetry"], tag.telemetry);
    saved.remove("pending_telemetry");
    saved.remove("last_sync");
    saved.remove("last_telemetry");
    serializeJson(saved, tag.cache);
}

bool tagClockCloud(const DisplayConfig &display, DisplayState &state, const String &settings) {
    auto &tag = state.tag;
    loadTagClockCache(display, tag);
    if (!display.tagClock || !display.enabled || !tag.status.width) return false;
    Request request;
    if (!beginRequest(request.http, "/v1/gateway/clock")) return false;
    JsonDocument payload;
    payload["display_id"] = display.id;
    if (display.localOnly) payload["telemetry_only"]=true;
    payload["width"] = tag.status.width;
    payload["height"] = tag.status.height;
    if (!tag.telemetry.isEmpty()) {
        JsonDocument telemetry;
        if (!deserializeJson(telemetry, tag.telemetry)) payload["telemetry"] = telemetry;
    }
    if (!settings.isEmpty()) {
        JsonDocument config;
        if (deserializeJson(config, settings)) return false;
        payload["config"] = config;
    }
    String body, response;
    serializeJson(payload, body);
    request.http.addHeader("Content-Type", "application/json");
    const int code = request.http.POST(body);
    if (code != 200 || !readSmallReply(request, response, 12000) || deserializeJson(payload, response) ||
        !payload["ok"].as<bool>()) return false;
    if (display.localOnly) {
        if(payload["telemetry_only"]!=true)return false;
        tag.telemetry=String();
        return true;
    }
    uint8_t policy[12], cardBytes[1728];
    const uint32_t sync = payload["config"]["sync_interval_seconds"] | 0u;
    const uint32_t telemetry = payload["config"]["telemetry_interval_seconds"] | 0u;
    if (sync < 60 || sync > 604800 || telemetry < 60 || telemetry > 604800 ||
        !decodeClockBytes(payload["config"]["policy_b64"], policy, sizeof(policy), sizeof(policy)) ||
        !validClockPolicy(policy) || !decodeClockCard(payload["card"], tag.status.width, cardBytes)) return false;
    if (!payload["card"]["expires_at"].isNull() &&
        !decodeClockCard(payload["fallback_card"], tag.status.width, cardBytes)) return false;
    JsonDocument next;
    next["width"] = tag.status.width;
    next["height"] = tag.status.height;
    next["config"] = payload["config"];
    next["card"] = payload["card"];
    if (payload["fallback_card"].is<JsonObject>()) next["fallback_card"] = payload["fallback_card"];
    next["telemetry"] = payload["telemetry"];
    String cache;
    serializeJson(next, cache);
    const bool changed = cache != tag.cache || !tag.telemetry.isEmpty();
    tag.cache = std::move(cache);
    tag.telemetry = String();
    if (changed) saveTagClockCache(display, tag);
    return true;
}

void storeSample(const DisplayConfig &display,TagClockState &tag,const TagClockStatus &status,
                 time_t sampled,JsonDocument &cache) {
    JsonDocument telemetry;
    telemetry["sampled_at"] = sampled;
    telemetry["local_seconds"] = status.localSeconds;
    telemetry["battery_mv"] = status.batteryMv;
    if (status.temperature == -128) telemetry["temperature_c"] = nullptr;
    else telemetry["temperature_c"] = status.temperature;
    telemetry["last_refresh_mode"] = status.refreshMode == 1 ? "full" : status.refreshMode == 2 ? "partial_bw" : "unknown";
    telemetry["partial_count"] = status.partialCount;
    telemetry["successful_refresh_count"] = status.successfulCount;
    telemetry["card_crc32"] = status.activeCardCrc;
    telemetry["policy_revision"] = status.policyRevision;
    telemetry["time_known"] = status.timeKnown;
    tag.telemetry = String();
    serializeJson(telemetry, tag.telemetry);
    cache["width"] = status.width;
    cache["height"] = status.height;
    cache["telemetry"] = telemetry;
    tag.cache = String();
    serializeJson(cache, tag.cache);
    saveTagClockCache(display, tag);
}
#if EINK_S3_WEB
void saveClockSample(const DisplayConfig &d,TagClockState &tag,const TagClockStatus &status,time_t now){
    JsonDocument cache(&assetMemory);
    if(tag.cache.length() && deserializeJson(cache,tag.cache))return;
    tag.lastTelemetry=now;
    storeSample(d,tag,status,now,cache);
}
#endif
void tagClockStep(const DisplayConfig &display, DisplayState &state) {
    if (!display.enabled || !display.tagClock || !panelReady) return;
    auto &tag = state.tag;
    loadTagClockCache(display, tag);
    if (tag.retryAt && int32_t(millis()-tag.retryAt) < 0) return;
    JsonDocument cache;
    deserializeJson(cache, tag.cache);
    const time_t now = time(nullptr);
#if EINK_S3_WEB
    JsonDocument localCfg;
    const bool localSource=localWeatherGrant(display,tag) || ownCanvas(state) || display.localOnly;
    const bool ownPolicy=localSource && !tag.localSettings.isEmpty() && !deserializeJson(localCfg,tag.localSettings);
    const auto settings=localSource?localCfg.as<JsonObjectConst>():cache["config"].as<JsonObjectConst>();
#else
    const auto settings=cache["config"].as<JsonObjectConst>();
#endif
    const auto syncInterval = std::clamp(settings["sync_interval_seconds"] | 21600u, 60u, 604800u);
    const auto telemetryInterval = std::clamp(settings["telemetry_interval_seconds"] | 1800u, 60u, 604800u);
    const bool trusted = now >= MinimumTime;
    bool syncDue = trusted && (tag.forceSync || !tag.lastSync || now < tag.lastSync || now-tag.lastSync >= syncInterval);
    const bool telemetryDue = !tag.status.valid || tag.inspect ||
                              (trusted && (!tag.lastTelemetry || now < tag.lastTelemetry || now-tag.lastTelemetry >= telemetryInterval));
    uint8_t policy[12], cardBytes[1728];
    bool hasPolicy = decodeClockBytes(cache["config"]["policy_b64"], policy, 12, 12) && validClockPolicy(policy);
    auto card = cache["card"].as<JsonObjectConst>();
    const time_t expires = card["expires_at"] | time_t(0);
    if (expires && trusted && now >= expires) card = cache["fallback_card"].as<JsonObjectConst>();
    bool hasCard = !display.localOnly && tag.status.width && !card.isNull() && (!expires || trusted) &&
                         decodeClockCard(card, tag.status.width, cardBytes);
    uint32_t desiredCrc = card["crc32"] | 0u;
#if EINK_S3_WEB
    const auto example=tag.example;
    const bool testing=example!=m3local::Example::Unknown;
    const auto expected=tag.status.identity();
    bool weather=qw::selected(display);
    if(tag.lines && localWeatherGrant(display,tag)){
        weather=false;
        for(auto source:tag.lines->sources)weather|=source>=0;
    }
    // Selecting a fresh, known firmware card is sufficient. A paused grant,
    // custom card or external edit is never silently replaced.
    if ((weather || display.localOnly) && tag.cloudGrant.isEmpty() && !tag.inspect && !testing &&
        identifyExample(tag.status)==m3local::Example::Original)
        enableLocalWeather(display,tag);
    const bool local=localWeatherGrant(display,tag);
    const bool managed=cloudOwnsClock(display,tag) || local;
    bool pendingLines=false;
    if (local) {
        hasPolicy=ownPolicy && localclock::encode(settings,policy);
        if (trusted && !tag.status.timeKnown) syncDue=true;
        // An explicit local edit works without any weather account. Once
        // applied, a disabled provider must never restore an old weather row.
        pendingLines=tag.lines && tag.lines->before==tag.status.activeCardCrc &&
            tag.pinned && tag.pinned->original!=tag.status.activeCardCrc;
        hasCard=(weather && qw::ready()) || pendingLines;
        const auto *c=screen::classic(tag.status.width,tag.status.height);
        if (!c) hasCard=false;
        if (hasCard) memcpy(cardBytes,tag.pinned?tag.pinned->bytes:c->initial,c->bytes);
    } else if (display.localOnly) {
        hasCard=hasPolicy=false;
    }
    if (!managed || tag.inspect || testing) hasCard=hasPolicy=false;
    const bool policyOnly=omPolicyOnly(display,tag) && ownPolicy && !tag.inspect && !testing;
    if(policyOnly)hasPolicy=localclock::encode(settings,policy);
    const bool art=verifiedCanvas(state);
    if(art && !tag.inspect && !testing){
        hasCard=false;
        hasPolicy=timedCanvas(state) && ownPolicy && localclock::encode(settings,policy);
        // Static content needs an initial time after power loss, not recurring
        // clock syncs. Manual sync and sensor sampling remain available.
        if(!tag.status.timeKnown)syncDue=trusted;
        else if(!timedCanvas(state))syncDue=trusted && tag.forceSync;
    }
    if(!pendingLines && !expires && !state.contentDue(now))hasCard=false;
    if (hasCard) {
        if (!local || (weather && qw::ready()))
            hasCard=mergeSources(display,tag,cardBytes);
        if (hasCard && (weather || local)) desiredCrc=frameCrc(cardBytes,tag.status.width==212?1264:1728);
    }
    if (tag.inspect || !tag.status.valid || (tag.status.flags & 4) ||
        (!managed && !policyOnly && !ownCanvas(state) && identifyExample(tag.status,tag.pinned.get())==m3local::Example::Unknown))
        syncDue=trusted && tag.forceSync;
    // Losing time must not permanently hide the recovery controls. This
    // transfer only sets the clock and never supplies a card or policy.
    if(display.localOnly && tag.status.valid && tag.status.view==2 && !tag.status.timeKnown &&
       tag.status.digestAvailable && !(tag.status.flags&4) && !hasCard && !hasPolicy && !testing)
        syncDue=trusted;
    if (testing) {
        if (managed || !trusted || identifyExample(tag.status,tag.pinned.get())==m3local::Example::Unknown ||
            !m3local::compose(example,cardBytes,tag.pinned ? tag.pinned->bytes : m3local::Initial)) return;
        hasCard=true;
        desiredCrc=frameCrc(cardBytes,tag.status.width==212?1264:1728);
    }
#endif
    const bool cardDue = hasCard && trusted && (!tag.status.valid || desiredCrc != tag.status.activeCardCrc || !tag.status.cardApplied);
#if EINK_S3_WEB
    // The label persists its waveform. Ignore legacy cached waveform bits
    // and keep the current selection for both local and VPS clock updates.
    if(hasPolicy && tag.status.omProfiles)
        policy[1]=(policy[1]&7)|(tag.status.policy[1]&0xf8);
#endif
    const bool policyDue = hasPolicy && (!tag.status.valid || memcmp(policy, tag.status.policy.data(), 12));
    if (!syncDue && !telemetryDue && !cardDue && !policyDue) return;
    TagClockTransfer transfer;
#if EINK_S3_WEB
    if (art && hasPolicy) {
        hasPolicy=policyDue && stagePolicy(display,state,policy);
        if(policyDue && !hasPolicy){
            tag.retryAt=millis()+60000;
            state.result="clock_failed";
            return;
        }
        transfer.canvasPolicy=hasPolicy;
    }
    if (hasPolicy || hasCard) transfer.expected=&expected;
    transfer.allowPartial=!testing;
    bool commitSent=false;
    transfer.commitSent=&commitSent;
    transfer.commitAtMs=&tag.commitAt;
    transfer.countBeforeCommit=&tag.countBeforeCommit;
#endif
    transfer.sync = syncDue;
    transfer.localSeconds = tagLocalSeconds;
    transfer.policy = hasPolicy ? policy : nullptr;
    if (hasCard && trusted) {
        transfer.card = cardBytes;
        transfer.cardSize = tag.status.width == 212 ? 1264 : 1728;
        transfer.cardCrc = desiredCrc;
    }
    connection.stop();
    state.result = "clock_syncing";
    TagClockStatus status;
    bool ok = exchangeTagClock(display.address, transfer, status);
#if EINK_S3_WEB
    if (commitSent) ++tag.commitAttempts;
    const bool recovering=!tag.pendingWeather.isEmpty() && !transfer.card && !transfer.policy;
    // A BLE disconnect after COMMIT can lose the final snapshot. Remember only
    // our own expected next frame, then verify it on a read-only connection.
    if (!ok && commitSent && managed && transfer.card && (local || weather) &&
        expected.crc!=transfer.cardCrc) {
        auto target=tag.status;
        target.generation+=policyDue?2:1;
        target.activeCardCrc=transfer.cardCrc;
        tag.pendingWeather=nextGrant(display,tag,target);
        tag.inspect=true;
    }
    if (ok && !transfer.card && !transfer.policy && !tag.pendingWeather.isEmpty() &&
        status.valid && (status.flags&7)==1 && status.view==0) {
        if (status.successfulCount>tag.countBeforeCommit && nextGrant(display,tag,status)==tag.pendingWeather &&
            (weather || tag.cloudGrant.startsWith("wx|")) &&
            (tag.cloudGrant.startsWith("m3:1:") || tag.cloudGrant.startsWith("wx|")) &&
            saveClockGrant(display,tag,tag.pendingWeather))
            status.cardApplied=true;
        tag.pendingWeather="";
    }
    if ((commitSent || recovering) && ok && status.valid && status.cardApplied) {
        state.applied(status.refreshMode==2?Refresh::Partial:Refresh::Full);
        ++tag.confirmedCommits;
        tag.lastConfirmMs=millis()-tag.commitAt;
        tag.lastReconnected=recovering;
    }
    if (status.valid && !transfer.card && tag.status.valid && status.identity()==expected &&
        tag.status.cardApplied && (status.flags & 3)==1) status.cardApplied=true;
    if (ok && managed && (transfer.card || transfer.policy) && status.valid &&
        (!transfer.card || status.cardApplied)) {
        // Advance ownership only after verification, never from a later unrelated read.
        ok=saveClockGrant(display,tag,nextGrant(display,tag,status));
        if (ok) tag.pendingWeather="";
    }
    // Migrate a pre-guard installation only from an exact verified cache hit.
    // The initial desktop card and the local fixtures always require explicit opt-in.
    if (ok && !display.localOnly && !tag.inspect && !tag.status.valid && tag.cloudGrant.isEmpty() &&
        status.valid && status.view==0 && (status.flags & 7)==1 &&
        identifyExample(status)==m3local::Example::Unknown && !card.isNull() &&
        decodeClockCard(card,status.width,cardBytes) && status.activeCardCrc==card["crc32"].as<uint32_t>()) {
        ok=saveClockGrant(display,tag,clockFingerprint(display,status));
    }
    if (!ok) {
        status.cardApplied=false;
        if (!status.valid) {
            tag.status.valid=false;
            tag.status.cardApplied=false;
        }
    }
#endif
    state.recordConnection();
    if (status.valid) {
        tag.status = status;
        const time_t sampled = time(nullptr);
        if (status.synced) { tag.lastSync = sampled; tag.forceSync = false; }
        tag.lastTelemetry = sampled;
#if EINK_S3_WEB
        if (!status.timeKnown) tag.lastSync=0;
        if(!ownCanvas(state) && (status.view==2 || (status.view==0 && !localWeatherGrant(display,tag))))
            recoverCanvas(display,state);
        if(ok)state.canvasRecheck=false;
        tag.inspect = state.canvasRecheck || !tag.pendingWeather.isEmpty();
        if(ok && display.localOnly && !tag.inspect && tag.cloudGrant.isEmpty() &&
           identifyExample(status)==m3local::Example::Original)
            enableLocalWeather(display,tag);
#else
        tag.inspect = false;
#endif
        storeSample(display,tag,status,sampled,cache);
    }
    if (ok) {
        tag.failures = 0;
        tag.retryAt = 0;
        state.result = "tag_clock";
        state.path = "tag_clock";
        state.updated = time(nullptr);
    } else {
        tag.failures = std::min(tag.failures+1, 6u);
        const uint32_t sensorBackoff = std::min<uint32_t>(status.retrySeconds, 3600u)*1000u;
        tag.retryAt = millis() + std::max<uint32_t>(5000u << tag.failures, sensorBackoff);
        state.result = "clock_failed";
#if EINK_S3_WEB
        if (status.protectedCard) state.result="clock_protected";
#endif
    }
}

bool fetchImage(const char *displayId, const String &path, const String &expected, Frame &frame) {
    if (!path.startsWith(String("/v1/images/") + displayId + "/") || expected.length() != 16) return false;
    Request request;
    auto &http = request.http;
    if (!beginRequest(http, path)) return false;
    const char *headers[] = {"X-Image-Hash"};
    http.collectHeaders(headers, 1);
    const int code = http.GET();
    size_t width=ImageWidth,height=ImageHeight,stride=ImageStride;
#if EINK_S3_WEB
    // Native low-resolution image or legacy high-resolution source.
    if (http.getSize()==2*27*104) {width=212;height=104;stride=27;}
#endif
    const size_t plane=stride*height;
    if (code != 200 || http.getSize() != int(2 * plane) || http.header("X-Image-Hash") != expected) {
        Serial.printf("M3_IMAGE_HTTP result=%d bytes=%d\n", code, http.getSize());
        return false;
    }
    std::unique_ptr<uint8_t[]> data(new (std::nothrow) uint8_t[2 * plane]);
    if (!data || !readImageBytes(http.getStream(), data.get(), 2 * plane)) return false;
    request.complete = true;
    char actual[17]{};
    sha16(data.get(), 2 * plane, actual);
    if (expected != actual) {
        Serial.println("M3_IMAGE_HASH_MISMATCH");
        return false;
    }
    for (int y = 0; y < CanvasHeight; ++y) for (int x = 0; x < CanvasWidth; ++x) {
        const auto sx = x * width / CanvasWidth, sy = y * height / CanvasHeight;
        const uint8_t mask = 0x80u >> (sx % 8);
        const size_t index = sy * stride + sx/8;
        if (!(data[plane + index] & mask)) frame.pixel(x, y, true);
        else if (!(data[index] & mask)) frame.pixel(x, y, false);
    }
    return true;
}

constexpr size_t Xl3PlaneBytes = 15000;
constexpr size_t Xl3ImageBytes = 2 * Xl3PlaneBytes;

bool xl3Checksums(fs::File &file, const String &expected, uint32_t &bw, uint32_t &red) {
    if (!file || file.size() != Xl3ImageBytes) return false;
    uint8_t black[256], mask[256], digest[32]{};
    if (!expected.isEmpty()) {
        SHA256Builder sha;
        sha.begin();
        for (size_t offset = 0; offset < Xl3ImageBytes; offset += sizeof(black)) {
            const size_t length = std::min(sizeof(black), Xl3ImageBytes - offset);
            if (file.read(black, length) != length) return false;
            sha.add(black, length);
        }
        sha.calculate();
        sha.getBytes(digest);
        char actual[17]{};
        for (unsigned i = 0; i < 8; ++i) snprintf(actual+2*i, 3, "%02x", digest[i]);
        if (expected != actual) return false;
    }
    bw = red = 0;
    for (size_t offset = 0; offset < Xl3PlaneBytes; offset += sizeof(black)) {
        const size_t length = std::min(sizeof(black), Xl3PlaneBytes - offset);
        if (!readXl3Native(file, offset, black, mask, length)) return false;
        bw = esp_rom_crc32_le(bw, black, length);
        red = esp_rom_crc32_le(red, mask, length);
    }
    return true;
}

bool stageXl3(const char *displayId, const String &path, const String &hash, const String &filePath) {
    if (!fsReady || !path.startsWith(String("/v1/images/") + displayId + "/") || hash.length() != 16)
        return false;
    const String metaPath = filePath + ".id";
    auto meta = LittleFS.open(metaPath, "r");
    const String identity = path + "#" + hash;
    const bool sameFrame = meta && meta.readString() == identity;
    meta.close();
    if (!sameFrame) {
        LittleFS.remove(filePath);
        meta = LittleFS.open(metaPath, "w");
        if (!meta || meta.print(identity) != identity.length()) return false;
        meta.close();
    }
    auto partialFile = LittleFS.open(filePath, "r");
    size_t offset = partialFile ? partialFile.size() : 0;
    partialFile.close();
    if (offset > Xl3ImageBytes) {
        if (!LittleFS.remove(filePath)) return false;
        offset = 0;
    }
    if (offset == Xl3ImageBytes) return true;

    Request request;
    auto &http = request.http;
    if (!beginRequest(http, path)) return false;
    const char *headers[] = {"X-Image-Hash", "Content-Range"};
    http.collectHeaders(headers, 2);
    if (offset) http.addHeader("Range", "bytes=" + String(offset) + "-");
    const int code = http.GET();
    if (http.header("X-Image-Hash") != hash) return false;
    // A server can ignore Range and return a complete 200. Restart the staging file in that case.
    if (code == 200) offset = 0;
    else if (code != 206 || !offset ||
             http.header("Content-Range") != "bytes " + String(offset) + "-29999/30000") return false;
    const size_t remaining = Xl3ImageBytes - offset;
    if (http.getSize() != int(remaining)) return false;
    auto file = LittleFS.open(filePath, offset ? "a" : "w");
    if (!file) return false;
    const int written = http.writeToStream(&file);
    file.close();
    if (written != int(remaining)) {
        Serial.printf("XL3_DOWNLOAD_INCOMPLETE offset=%u status=%d\n", unsigned(offset), written);
        return false;
    }
    request.complete = true;
    Serial.printf("XL3_DOWNLOAD bytes=%u resumed_at=%u\n", unsigned(remaining), unsigned(offset));
    return true;
}

void publishAck(const DisplayConfig &display, DisplayState &state) {
#if EINK_S3_WEB
    if (fsReady) {
        const auto queuePath = "/" + stateKey(display, 'q') + ".ack";
        auto queue = LittleFS.open(queuePath, "r");
        if (queue) {
            if (!queue.seek(state.ackOffset)) return;
            // Allow the other displays and the local clock to run between replay batches.
            for (unsigned sent = 0; sent < 4 && queue.available(); ++sent) {
                const String message = queue.readStringUntil('\n');
                if (message.isEmpty()) continue;
                Request request;
                auto &http = request.http;
                if (!beginRequest(http, "/v1/gateway/ack")) return;
                http.addHeader("Content-Type", "application/json");
                const int code = http.POST(message);
                String body;
                readSmallReply(request, body, 1024);
                if (code != 200 && code != 400 && code != 404) {
                    Serial.printf("ACK_QUEUE_WAIT display=%s status=%d\n", display.id, code);
                    return;
                }
                if (code != 200) Serial.printf("ACK_QUEUE_REJECTED display=%s status=%d\n", display.id, code);
                state.ackOffset = queue.position();
            }
            const bool finished = !queue.available();
            queue.close();
            if (!finished) return;
            if (LittleFS.remove(queuePath)) state.ackOffset = 0;
            else return;
        }
    }
#endif
    if (state.pendingAck.isEmpty()) return;
    Request request;
    auto &http = request.http;
    if (!beginRequest(http, "/v1/gateway/ack")) return;
    http.addHeader("Content-Type", "application/json");
    const int code = http.POST(state.pendingAck);
    String body;
    readSmallReply(request, body, 1024);
    if (code == 200 || code == 400 || code == 404) {
        if (code != 200) Serial.printf("ACK rejected display=%s status=%d\n", display.id, code);
        state.pendingAck = "";
        const String key = stateKey(display, 'a');
        if (prefs.isKey(key.c_str())) prefs.remove(key.c_str());
    }
}

void queueAck(const DisplayConfig &display, DisplayState &state, Refresh refresh, bool localFrame,
              const String &hash, bool durable = false, uint16_t xl3PartialCount = 0, bool usedFlash = false) {
    const auto key = stateKey(display, 'a');
#if !EINK_S3_WEB
    if (localFrame && !durable && prefs.isKey(key.c_str())) return;
#endif
    state.lastRenderId = std::max(time(nullptr), state.lastRenderId + 1);
    JsonDocument ack;
    ack["gateway_id"] = GatewayId;
    ack["display_id"] = display.id;
    ack["applied_version"] = state.version;
    ack["applied_hash"] = hash;
    ack["refresh_mode_used"] = modeName(refresh);
    ack["render_id"] = state.lastRenderId;
    ack["local_frame"] = localFrame;
    if (display.kind == PanelKind::Xl3) {
        ack["partial_count_since_full"] = xl3PartialCount;
        ack["transfer_path"] = usedFlash ? "tag_flash" : "panel_ram";
        ack["battery_mv"] = nullptr;
        ack["battery_pct"] = nullptr;
    }
#if EINK_S3_WEB
    if (fsReady && state.pendingAck.isEmpty()) {
        const auto queuePath = "/" + stateKey(display, 'q') + ".ack";
        String line;
        serializeJson(ack, line);
        line += '\n';
        auto queue = LittleFS.open(queuePath, "a");
        if (queue && queue.print(line) == line.length()) {
            queue.close();
            if (!xl3Yield) publishAck(display, state);
            return;
        }
        Serial.printf("ACK_QUEUE_WRITE_FAILED display=%s\n", display.id);
    }
#endif
    state.pendingAck = "";
    serializeJson(ack, state.pendingAck);
    if (!localFrame || durable) prefs.putString(key.c_str(), state.pendingAck);
#if EINK_S3_WEB
    if (xl3Yield) return;
#endif
    publishAck(display, state);
}

void clockStep(const DisplayConfig &display, DisplayState &state, time_t now);

#if EINK_S3_WEB
void serviceClockDuringXL3() {
    xl3Yield = true;
    for (size_t i = 0; i < activeCount; ++i)
        if (activeDisplays[i].localClock) clockStep(activeDisplays[i], displayStates[i], time(nullptr));
    xl3Yield = false;
}

// Redraw only an authenticated current frame. Do not create a cloud version.
const char *manualFull(const DisplayConfig &d,DisplayState &s){
    if(!panelReady || !d.enabled)return "请先启用屏幕";
    auto &tag=s.tag;
    if(s.pendingAck.length() || tag.pendingWeather.length() ||
       (s.retryAt && int32_t(millis()-s.retryAt)<0))return "请等待本次提交确认或冷却完成";
    if(d.tagClock && (!tag.status.valid || tag.inspect || !tag.status.timeKnown))
        return "请先读取标签并完成校时";
    connection.stop();
    s.result="refreshing";
    managementSnapshot();
    bool ok=false;
    if(d.tagClock){
        TagClockTransfer tx;
        const auto id=tag.status.identity();
        tx.expected=&id;
        tx.repaintCurrent=true;
        bool accepted=false;
        uint32_t before=0;
        tx.commitSent=&accepted;
        tx.countBeforeCommit=&before;
        TagClockStatus fresh;
        ok=exchangeTagClock(d.address,tx,fresh);
        s.recordConnection();
        if(!ok && accepted){
            // Confirm by reading only. Never start another hardware refresh on a lost reply.
            ok=exchangeTagClock(d.address,TagClockTransfer{},fresh) &&
               fresh.identity()==id && fresh.fullSince(before);
            s.recordConnection();
        }
        if(ok){
            fresh.cardApplied=tag.status.cardApplied;
            tag.status=fresh;
            saveClockSample(d,tag,fresh,time(nullptr));
        }else tag.inspect=true;
    }else if(d.kind==PanelKind::Xl3){
        const String path=d.localOnly?"/board-"+stateKey(d,'B'):"/xl3-"+stateKey(d,'F');
        auto frame=LittleFS.open(path+".last","r");
        fs::File previous;
        Xl3Transfer tx{frame,previous,0,0,0,0,true,0};
        if(frame && frame.size()==30000 && xl3Checksums(frame,"",tx.bwCrc,tx.redCrc)){
            tx.repaintCurrent=true;
            tx.preferFlash=d.preferFlash;
            tx.betweenBlocks=serviceClockDuringXL3;
            ok=applyXl3(d.address,tx)==Refresh::Full;
            s.recordConnection();
            if(tx.hardwareTimeout)s.retryAt=millis()+120000;
            if(ok && d.localOnly){
                s.boardPartials=0;
                prefs.putUShort(stateKey(d,'J').c_str(),0);
            }
        }
    }else{
        ok=repaintLegacy(d.address)==Refresh::Full;
        s.recordConnection();
    }
    s.result=ok?(d.tagClock?"tag_clock":"applied"):"refresh_failed";
    if(!ok)return "全刷未确认，请检查连接及当前画面缓存是否匹配";
    s.updated=time(nullptr);
    s.lastMode="full";
    return "已全刷当前画面，内容未修改";
}

const char *manageAlbum(const DisplayConfig &d,DisplayState &s,const ManagementCommand &cmd,JsonDocument &cfg){
    AlbumRequest a;

    if(cfg["op"]=="info")a.op=AlbumRequest::Info;
    else if(cfg["op"]=="stop")a.op=AlbumRequest::Stop;
    else if(cfg["op"]=="play"){
        if(!cfg["minutes"].is<unsigned>() || !cfg["minutes"].as<unsigned>() ||
           cfg["minutes"].as<unsigned>()>1440)return "轮播间隔为 1 到 1440 分钟";
        a.minutesWanted=cfg["minutes"].as<unsigned>();a.op=AlbumRequest::Play;
    }else if(cfg["op"]=="push" || cfg["op"]=="delete"){
        if(!cfg["slot"].is<unsigned>() || cfg["slot"].as<unsigned>()>=s.album.capacity || !s.album.checked)return "图片编号无效";
        a.slot=cfg["slot"].as<unsigned>();
        a.op=cfg["op"]=="push"?AlbumRequest::Push:AlbumRequest::Delete;
    }else return "未知相册操作";
    if(a.op==AlbumRequest::Push){
        if(!gallery::valid(cmd.picture.get(),cmd.lineCrc))return "临时点阵校验失败";
        a.pixels=cmd.picture.get();
        // Match readXl3Native, swapping rows in PSRAM. Logical ink never overlaps.
        for(unsigned plane=0;plane<30000;plane+=15000)
            for(unsigned y=0;y<150;y++)for(unsigned x=0;x<50;x++)
                std::swap(a.pixels[plane+y*50+x],a.pixels[plane+(299-y)*50+x]);
        for(unsigned i=15000;i<30000;i++)a.pixels[i]^=255;
    }
    if(a.op==AlbumRequest::Push || a.op==AlbumRequest::Delete || a.op==AlbumRequest::Play){
        if(!cfg["mask"].is<unsigned>() || cfg["mask"].as<unsigned>()!=s.album.mask)return "相册已变更，请重新读取";
        a.expectedMask=s.album.mask;
    }
    if(!s.pendingAck.isEmpty())return "请先完成上次远程刷新回执";
    const auto key=stateKey(d,'A');
    if(a.op==AlbumRequest::Play){
        if(!s.album.checked || !s.album.capacity || !(s.album.mask&(s.album.mask-1)))
            return "请先读取标签相册并同步至少两张图";
        // Do not let a lost PLAY reply re-enable the old weather/template.
        if(!s.albumHold && !prefs.putBool(key.c_str(),true))return "未能保存轮播状态";
        s.albumHold=true;
        s.boardSaved=false;
        s.snapshot.reset();
    }
    fs::File empty,previous;
    Xl3Transfer tx{empty,previous,0,0,0,0,false,0};
    tx.interval=&s.canvasInterval;tx.progress=managementProgress;
    tx.betweenBlocks=serviceClockDuringXL3;tx.album=&a;
    managementProgress("正在连接大屏，读取标签相册");
    connection.stop();
    const bool ok=applyXl3(d.address,tx)!=Refresh::Failed;
    s.recordConnection();
    if(a.checked){
        a.pixels=nullptr;
        s.album=a;
        if(a.minutes && !s.albumHold){
            s.albumHold=true;s.boardSaved=false;s.snapshot.reset();
            if(!prefs.putBool(key.c_str(),true))return "标签正在轮播，本机未能保存状态";
        }
    }
    if(s.albumHold){s.result="slideshow";s.updated=time(nullptr);}
    if(!ok)return a.checked && !a.capacity?"此固件只支持单图":
        a.minutes?"标签正在轮播，请先停止":a.uploading?"写入未完成，请等 30 秒后重新读取":
        "操作未确认，请重新读取相册";
    if(!a.capacity)return "此标签支持单图，没有可用的离线相册";
    if(a.op==AlbumRequest::Push)return "标签已校验并保存图片";
    if(a.op==AlbumRequest::Play)return "已启动，标签将独立轮播";
    if(a.op==AlbumRequest::Stop)return "已停止，保留屏上画面。应用模板或单图即可切换";
    if(a.op==AlbumRequest::Delete)return "已从屏幕相册删除";
    return "已读取标签相册";
}

// Manual local templates use separate files and never acknowledge a VPS version.
const char *applyBoard(const DisplayConfig &d,DisplayState &s,const ManagementCommand &cmd) {
    if (!s.pendingAck.isEmpty()) return "请先完成上次远程刷新回执";
    if ((!d.localOnly && !cmd.takeLocal) || cmd.lineVersion!=boardVersion(d,s))return "请先选择本地模板并重新打开编辑器";
    if(s.album.minutes)return "请先在图片管理中停止标签轮播";
    if (cmd.clockConfig.length()>m3lines::MaxLayout) return "模板超过本机存储限制";
    if (s.retryAt && int32_t(millis()-s.retryAt)<0) return "请等待上次刷新冷却";
    JsonDocument layout(&assetMemory);
    std::unique_ptr<uint8_t,decltype(&free)> pixels(static_cast<uint8_t *>(ps_malloc(30000)),free);
    if (!pixels || deserializeJson(layout,cmd.clockConfig))return "无法读取画布";
    if(!strcmp(cmd.action,"picture")){
        if(!gallery::valid(cmd.picture.get(),cmd.lineCrc))return "临时点阵校验失败";
        memcpy(pixels.get(),cmd.picture.get(),gallery::Bytes);
    }else if(!layout["picture"].isNull() || !screen::frame(layout.as<JsonObjectConst>(),pixels.get()) ||
             frameCrc(pixels.get(),30000)!=cmd.lineCrc)return "请核对画布尺寸、内容和预览";
    const String path="/board-"+stateKey(d,'B');
    auto file=LittleFS.open(path+".next","w");
    if (!file || file.write(pixels.get(),30000)!=30000)return "画面暂存失败，未写屏";
    file.close();
    file=LittleFS.open(path+".draft","w");
    if (!file || file.print(cmd.clockConfig)!=cmd.clockConfig.length())return "模板暂存失败，未写屏";
    file.close();
    file=LittleFS.open(path+".next","r");
    if (!file || file.size()!=30000 || file.read(pixels.get(),30000)!=30000 ||
        frameCrc(pixels.get(),30000)!=cmd.lineCrc)return "画面读回失败，未写屏";
    auto previous=LittleFS.open(path+".last","r");
    Xl3Transfer tx{file,previous,0,0,0,0,false,0};
    tx.preferFlash=d.preferFlash;
    tx.betweenBlocks=serviceClockDuringXL3;
    if(!xl3Checksums(file,"",tx.bwCrc,tx.redCrc))return "画面校验失败";
    tx.forceFull=cmd.forceTemplate || !s.boardSaved || !xl3Checksums(previous,"",tx.previousBwCrc,tx.previousRedCrc)
        || tx.redCrc!=tx.previousRedCrc || s.boardPartials>=20;
    tx.refreshIdentical=cmd.forceTemplate;
    connection.stop();
    s.result="refreshing";
    managementSnapshot();
    const uint32_t started=millis();
    s.canvasInterval=0;
    tx.interval=&s.canvasInterval;
    tx.progress=managementProgress;
    if(tx.progress) tx.progress("正在连接大屏，核对原画面");
    const auto mode=applyXl3(d.address,tx);
    s.canvasMs=millis()-started;
    s.boardCommitMs=tx.commitMs;
    s.recordConnection();
    file.close();
    previous.close();
    if (mode==Refresh::Failed) {
        s.result="refresh_failed";
        s.retryAt=millis()+(tx.hardwareTimeout?120000:30000);
        return "标签未确认，保留上次模板，稍后可重试";
    }
    s.result="applied";
    s.updated=time(nullptr);
    s.retryAt=0;
    s.applied(mode);
    if(mode!=Refresh::Unchanged)s.path=tx.usedFlash?"tag_flash":"panel_ram";
    if (!LittleFS.rename(path+".next",path+".last") || !LittleFS.rename(path+".draft",path+".json"))
        return "标签已确认，本机存档失败，请重新保存";
    if(s.albumHold && !prefs.putBool(stateKey(d,'A').c_str(),false))return "画面已上屏，但未能退出相册模式，请重试";
    s.albumHold=false;
    s.boardLayout=cmd.clockConfig;
    s.boardSaved=true;
    s.boardCrc=cmd.lineCrc;
    s.boardPartials=tx.partialCount;
    if(!prefs.putULong(stateKey(d,'L').c_str(),s.boardCrc) ||
       !prefs.putUShort(stateKey(d,'J').c_str(),s.boardPartials))return "标签已确认，统计保存失败";
    if(gallery::isPhoto(s.boardLayout))return mode==Refresh::Full?"图片已全刷":mode==Refresh::Partial?"图片已黑白局刷":"屏上已经是这张图";
    return mode==Refresh::Full?"整幅模板已全刷":mode==Refresh::Partial?"整幅模板已黑白局刷":"标签像素一致，已保存模板";
}
#endif

void handleUpdate(const DisplayConfig &display, DisplayState &state, JsonObjectConst update) {
    // The dedicated clock display composes the lower text from the asset pack.
    if (display.localOnly || !display.enabled || display.tagClock || (display.localClock && strcmp(update["binding_id"] | "m3_clock", "m3_clock") == 0))
        return;
    const auto version = update["version"].as<uint64_t>();
    const auto expires = update["expires_at"].as<time_t>();
    if (expires && time(nullptr) >= expires) return;
    state.desired = version;
    if (version <= state.version || !state.pendingAck.isEmpty() || int32_t(millis() - state.retryAt) < 0 ||
        (version == state.hardwareFailureVersion && state.hardwareFailures >= 2)) return;
#if EINK_S3_WEB
    const String why=update["refresh_reason"] | "";
    if(!state.contentDue(time(nullptr)) && !expires && !why.endsWith("urgent") &&
       why!="template_switch" && (update["led_blink"] | 0)!=3)return;
#endif
    const String hash = update["hash"] | String();
    const String path = update["image_url"] | String();
    const bool forceFull = (update["refresh_mode"] | String()) == "full";
    const time_t target = update["target_at"].as<time_t>();
    if (display.kind == PanelKind::Xl3 && target && time(nullptr) < target - (forceFull ? 60 : 30)) {
        const auto waitMs = uint32_t(target - (forceFull ? 60 : 30) - time(nullptr)) * 1000;
        if (waitMs < 30000) lastPollMs = millis() - (30000 - waitMs);
        return;
    }
    Refresh refresh = Refresh::Failed;
    uint32_t elapsed = 0;
    uint16_t xl3PartialCount = 0;
    bool usedFlash = false;
    state.retryAt = millis() + 30000;
    state.result = "downloading";
#if EINK_S3_WEB
    managementSnapshot();
#endif
    if (display.kind == PanelKind::M3) {
        std::unique_ptr<Frame> frame(new (std::nothrow) Frame());
        if (!frame || !fetchImage(display.id, path, hash, *frame)) {
            state.result = "download_failed";
            return;
        }
        connection.stop();
        state.result = "refreshing";
        refresh = applyFrame(display.address, *frame, forceFull, elapsed);
        state.recordConnection();
    } else {
        const String stem = "/xl3-" + stateKey(display, 'F');
        const String stage = stem + ".next", baseline = stem + ".last";
        if (!stageXl3(display.id, path, hash, stage)) {
            state.result = "download_failed";
            return;
        }
        auto file = LittleFS.open(stage, "r");
        auto previous = LittleFS.open(baseline, "r");
        uint8_t blink = update["led_blink"] | uint8_t(0);
#if EINK_S3_WEB
        if (!allowLed) blink = 0;
#endif
        Xl3Transfer transfer{file, previous, 0, 0, 0, 0, forceFull, blink};
        transfer.target = target;
        transfer.expires = expires;
        transfer.preferFlash = display.preferFlash;
        const char *reason = update["refresh_reason"] | "";
        transfer.refreshIdentical = strcmp(reason, "red_changed") && strcmp(reason, "red_changed_urgent");
#if EINK_S3_WEB
        transfer.betweenBlocks = serviceClockDuringXL3;
#endif
        if (!xl3Checksums(file, hash, transfer.bwCrc, transfer.redCrc)) {
            file.close();
            LittleFS.remove(stage);
            Serial.println("XL3_IMAGE_HASH_MISMATCH");
            state.result = "download_failed";
            return;
        }
        if (!forceFull && !xl3Checksums(previous, "", transfer.previousBwCrc, transfer.previousRedCrc))
            previous.close();
        connection.stop();
        state.result = "refreshing";
#if EINK_S3_WEB
        managementSnapshot();
#endif
        const auto started = millis();
        refresh = applyXl3(display.address, transfer);
        state.recordConnection();
        xl3PartialCount = transfer.partialCount;
        usedFlash = transfer.usedFlash;
        elapsed = millis() - started;
        file.close();
        previous.close();
        if (transfer.hardwareTimeout) {
            if (state.hardwareFailureVersion != version) {
                state.hardwareFailureVersion = version;
                state.hardwareFailures = 0;
            }
            ++state.hardwareFailures;
            state.retryAt = millis() + 120000;
            Serial.printf("XL3_HARDWARE_BACKOFF display=%s version=%llu failures=%u next=%s\n",
                          display.id, version, state.hardwareFailures,
                          state.hardwareFailures >= 2 ? "new_version_or_gateway_restart" : "after_120s");
        }
        if (refresh != Refresh::Failed) {
            if (!LittleFS.rename(stage, baseline))
                Serial.println("XL3_BASELINE_SAVE_FAILED");
            LittleFS.remove(stage + ".id");
        }
    }
    if (refresh == Refresh::Failed) {
        state.result = "refresh_failed";
        Serial.printf("REMOTE_FRAME_FAILED display=%s\n", display.id);
        return;
    }
#if EINK_S3_WEB
    state.applied(refresh);
#endif
    state.version = version;
    state.retryAt = 0;
    state.hardwareFailures = 0;
    state.result = "applied";
    state.updated = time(nullptr);
    state.path = display.kind == PanelKind::Xl3 ? (usedFlash ? "tag_flash" : "panel_ram") : "panel_ram";
    prefs.putULong64(stateKey(display, 'v').c_str(), state.version);
    queueAck(display, state, refresh, false, hash, false, xl3PartialCount, usedFlash);
    Serial.printf("REMOTE_FRAME display=%s version=%llu mode=%s elapsed=%lu ms\n",
                  display.id, version, modeName(refresh), static_cast<unsigned long>(elapsed));
}

#if EINK_S3_WEB
// Only explicitly subscribed layouts participate. The small registry permits
// unsubscription after removal, offline edits or a reboot. It contains IDs only.
String fieldWatch;
bool fieldExchange(const String &id,unsigned width,JsonDocument &payload) {
    payload["display_id"]=id;
    payload["width"]=width;
    if(payload.overflowed())return false;
    String body,reply;
    serializeJson(payload,body);
    if(body.length()!=measureJson(payload))return false;
    Request req;
    if(!beginRequest(req.http,"/v1/gateway/fields"))return false;
    req.http.addHeader("Content-Type","application/json");
    const int code=req.http.POST(body);
    payload.clear();
    if(code!=200 || !readSmallReply(req,reply,24576) || deserializeJson(payload,reply)){
        payload.clear();payload["error"]=code==200?-200:code;
        return false;
    }
    return payload["ok"]==true && payload["values"].is<JsonObject>();
}
bool rememberFields(const String &ids){
    if(ids==fieldWatch)return true;
    if(prefs.putString("field-watch",ids)!=ids.length() || prefs.getString("field-watch")!=ids)return false;
    fieldWatch=ids;
    return true;
}
void unsubscribeFields(const String &id) {
    JsonDocument empty(&assetMemory);
    empty["slots"].to<JsonArray>();
    empty["field_only"]=true;
    if(fieldExchange(id,212,empty)){
        String next=fieldWatch;
        next.replace("|"+id+"|","|");
        rememberFields(next);
    }
}

void updateFields(const DisplayConfig &d,DisplayState &s,bool online) {
    if(!d.enabled || !fsReady || !panelReady || s.albumHold)return;
    auto &tag=s.tag;
    const bool art=d.tagClock && ownCanvas(s);
    const bool clock=d.tagClock && localWeatherGrant(d,tag);
    const bool board=d.kind==PanelKind::Xl3 && d.localOnly;
    if(d.tagClock && (!tag.status.valid || tag.inspect || !tag.pendingWeather.isEmpty() ||
       (tag.status.flags&7)!=1 || (art && (s.artLayout.isEmpty() || !(tag.status.sensorFlags&32)))))return;
    const char *source=art?s.artLayout.c_str():board?s.boardLayout.c_str():
        clock && tag.lines?tag.lines->layout:"";
    const String id=d.id;
    const bool watching=fieldWatch.indexOf("|"+id+"|")>=0;
    const unsigned width=board?400:tag.status.width;
    JsonDocument layout(&assetMemory),msg(&assetMemory);
    auto slots=msg["slots"].to<JsonArray>();
    bool bound=fields::hasLocalDynamic(source);
    if(bound && (deserializeJson(layout,source) || !fields::fits(layout.as<JsonObject>()) ||
        !fields::describe(layout.as<JsonObject>(),slots,sha16) || msg.overflowed()))return;
    const bool remote=slots.size()>0;
    if(!remote && watching && online){
        if(board && !s.boardSaved)return;
        // Keep the subscription during a failed read. A verified external
        // replacement, however, must stop limiting other screens' fields.
        if(d.tagClock && tag.status.view==2 && !art &&
           (!tag.status.digestAvailable || !(tag.status.sensorFlags&32)))return;
        unsubscribeFields(id);
    }
    s.fieldStatus="";
    if(!bound)return;
    if(clock && (!tag.pinned || !screen::classic(width,tag.status.height)))return;
    // Only acknowledge a classic layout after a matching physical baseline.
    if(clock){
        std::unique_ptr<uint8_t,decltype(&free)> check(static_cast<uint8_t*>(ps_malloc(1728)),free);
        if(!check || !confirmedClockCard(d,tag,check.get())){s.fieldStatus="等待卡片确认";return;}
    }
    if(remote){
        if(!d.remoteManaged)msg["field_only"]=true;
        if(!online)s.fieldStatus="远程暂停，沿用本机值";
        else if(!watching && !rememberFields(fieldWatch+id+"|"))s.fieldStatus="订阅记录未保存";
        else if(fieldExchange(id,width,msg))s.fieldStatus="已同步";
        else{
            const int code=msg["error"]|0;
            s.fieldStatus=code==404?"请核对全局字段 ID 和登记状态":code==422?"字段值超出槽位限制":"同步失败，沿用本机值";
            msg.clear();
        }
    }
    bool missing=false,changed=false,weatherFailed=false;
    JsonDocument local(&assetMemory);
    if(strstr(source,"\"local.") && LittleFS.exists(LocalFieldFile)){
        auto f=LittleFS.open(LocalFieldFile,"r");
        if(!f || deserializeJson(local,f))local.clear();
    }
    const auto directory=local.as<JsonObjectConst>();
    const time_t sysNow=time(nullptr);
    const bool sysOk=sysNow>=MinimumTime;
    struct tm sysLocal{};
    if(sysOk)localtime_r(&sysNow,&sysLocal);
    if(!fields::fill(layout.as<JsonObject>(),msg["values"].as<JsonObjectConst>(),
       [&](const char *key){
           const bool ok=m3lines::sysField(key)?sysOk:
               m3lines::namedLocal(key)?directory[key]["value"].is<const char*>():qw::available(key);
           missing|=!ok;return ok;
       },
       [&](const char *key){return m3lines::sysField(key)?astro::field(key,sysLocal):
           m3lines::namedLocal(key)?std::string(directory[key]["value"].as<const char*>()):
           std::string(qw::field(key).c_str());},changed,weatherFailed) ||
       layout.overflowed()){s.fieldStatus="字段处理失败";return;}
    if(weatherFailed)s.fieldStatus="本机字段或天气超限、缺字，保留上次值";
    if(missing)s.fieldStatus="本机字段或天气未就绪，沿用上次值";
    if(!changed)return;
    if(!s.contentDue(time(nullptr))){s.fieldStatus="内容有变化，等待此屏刷新间隔";return;}
    const String warning=weatherFailed?s.fieldStatus:String();
    ManagementCommand cmd;
    cmd.lineVersion=board?boardVersion(d,s):lineVersion(d,tag);
    serializeJson(layout,cmd.clockConfig);
    if(cmd.clockConfig.length()!=measureJson(layout) || cmd.clockConfig.length()>m3lines::MaxLayout){
        s.fieldStatus="更新超出本机容量";return;
    }
    std::unique_ptr<uint8_t,decltype(&free)> buf(static_cast<uint8_t*>(ps_malloc(board?30000:8144)),free);
    if(!buf)return;
    auto cfg=layout.as<JsonObjectConst>();
    if(clock){
        int8_t sources[5];
        const auto &c=width==212?screen::low:screen::high;
        if(!screen::clock(c,cfg,tag.lines->original,buf.get(),sources)){s.fieldStatus="文字校验失败";return;}
        cmd.lineCrc=frameCrc(buf.get(),c.bytes);
        s.fieldStatus=applyClockLines(d,tag,cmd);
    }else{
        if(!screen::frame(cfg,buf.get(),width)){s.fieldStatus="画布校验失败";return;}
        cmd.lineCrc=frameCrc(buf.get(),board?30000:width==212?5664:8144);
        s.fieldStatus=board?applyBoard(d,s,cmd):applyCanvas(d,s,cmd,false);
    }
    if(warning.length())s.fieldStatus+=" · "+warning;
}
// After a gateway reboot a saved local layout alone does not prove that
// the tag still shows it. Compare both native planes without issuing BEGIN.
void confirmSavedBoard(size_t index) {
    auto &s=displayStates[index];
    const auto &d=activeDisplays[index];
    if(!d.enabled || !d.localOnly || d.kind!=PanelKind::Xl3 || !s.boardSaved ||
       !d.remoteManaged || displayNames[index].shareSnapshot!=1 ||
       s.updated || strcmp(s.result,"waiting") || time(nullptr)<MinimumTime ||
       !panelReady || !fsReady || !s.pendingAck.isEmpty() ||
       (s.boardCheckAt && millis()-s.boardCheckAt<300000))return;
    s.boardCheckAt=millis();
    auto last=LittleFS.open("/board-"+stateKey(d,'B')+".last","r");
    std::unique_ptr<uint8_t,decltype(&free)> raw(static_cast<uint8_t*>(ps_malloc(30000)),free);
    if(!raw || !last || last.size()!=30000 || last.read(raw.get(),30000)!=30000 ||
       frameCrc(raw.get(),30000)!=s.boardCrc)return;
    raw.reset();
    fs::File previous;
    Xl3Transfer tx{last,previous,0,0,0,0,false,0};
    if(!xl3Checksums(last,"",tx.bwCrc,tx.redCrc))return;
    tx.verifyOnly=true;
    connection.stop();
    const auto matched=applyXl3(d.address,tx)==Refresh::Unchanged;
    s.recordConnection();
    if(matched){
        s.updated=time(nullptr);
        s.result="applied";
        s.boardPartials=tx.partialCount;
    }
}

void fieldStep(){
    static uint32_t last=0;
    if(time(nullptr)<MinimumTime || (last && millis()-last<pollIntervalMs))return;
    last=millis();
    const bool online=vpsEnabled.load() && WiFi.status()==WL_CONNECTED;
    if(online && fieldWatch.length()>1){
        const String ids=fieldWatch;
        for(int p=1,q;(q=ids.indexOf('|',p))>p;p=q+1){
            const String id=ids.substring(p,q);
            bool exists=false;
            for(size_t i=0;i<activeCount;++i)if(id==activeDisplays[i].id)exists=true;
            if(!exists)unsubscribeFields(id);
        }
    }
    for(size_t i=0;i<activeCount;++i){
        if(managementQueued()){last=0;return;}
        updateFields(activeDisplays[i],displayStates[i],online);
        if(online && !managementQueued())confirmSavedBoard(i);
    }
}

void weatherManagement() {
    static uint32_t previous=0;
    if (previous && millis()-previous<30000) return;
    previous=millis();
    JsonDocument doc;
    qw::report(doc.to<JsonObject>());
    if (!doc.size() || doc.overflowed()) return;
    String body,reply;
    serializeJson(doc,body);
    Request request;
    if (!beginRequest(request.http,"/v1/gateway/qweather")) return;
    request.http.addHeader("Content-Type","application/json");
    if (request.http.POST(body)!=200 || !readSmallReply(request,reply,4096) || deserializeJson(doc,reply)) return;
    qw::receive(doc.as<JsonObjectConst>());
    if (doc["settings"].is<JsonObject>() || doc["schedule"].is<JsonObject>() || doc["refresh"]) previous=0;
}
#endif

void poll() {
    JsonDocument response;
    {
        Request request;
        auto &http = request.http;
        if (!beginRequest(http, "/v1/gateway/poll")) return;
        JsonDocument payload;
        payload["gateway_id"] = GatewayId;
        auto versions = payload["known_versions"].to<JsonObject>();
        for (size_t i = 0; i < activeCount; ++i) {
            const auto &display = activeDisplays[i];
            if (display.localOnly) continue;
            versions[display.id] = displayStates[i].version;
            if (display.localClock || display.tagClock) payload["asset_only_displays"].add(display.id);
        }
#if EINK_S3_WEB
        auto selected = payload["selected_displays"].to<JsonArray>();
        for (size_t i = 0; i < activeCount; ++i)
            if (activeDisplays[i].enabled && !activeDisplays[i].localOnly) selected.add(activeDisplays[i].id);
#endif
        String body;
        serializeJson(payload, body);
        http.addHeader("Content-Type", "application/json");
        const uint32_t started = millis(), before = connection.connections;
        const int result = http.POST(body);
        String reply;
        if (result != 200 || !readSmallReply(request, reply, 32000) || deserializeJson(response, reply)) {
#if EINK_S3_WEB
            ++failedPolls;
#endif
            Serial.printf("POLL result=%d\n", result);
            return;
        }
        Serial.printf("POLL_HTTP reused=%d elapsed=%lu ms\n", before == connection.connections,
                      static_cast<unsigned long>(millis() - started));
    }
#if EINK_S3_WEB
    lastCloudPoll = time(nullptr);
#endif
    const time_t remote = response["server_time"].as<time_t>();
    if (remote >= MinimumTime && llabs(remote - time(nullptr)) > 2) {
        const timeval tv{remote, 0};
        settimeofday(&tv, nullptr);
    }
    Serial.printf("POLL_OK updates=%u heap=%u max_block=%u min_heap=%u\n",
                  unsigned(response["updates"].as<JsonArray>().size()), unsigned(ESP.getFreeHeap()),
                  unsigned(heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL|MALLOC_CAP_8BIT)), unsigned(ESP.getMinFreeHeap()));
    if (!panelReady) return;
    for (size_t i = 0; i < activeCount; ++i) clockStep(activeDisplays[i], displayStates[i], time(nullptr));
    static size_t cursor = 0;
    for (size_t step = 0; step < activeCount; ++step) {
        const size_t i = (cursor + step) % activeCount;
        for (JsonObjectConst update : response["updates"].as<JsonArrayConst>()) {
            if (strcmp(update["display_id"] | "", activeDisplays[i].id) == 0) {
#if EINK_S3_WEB
                const auto now = time(nullptr);
                const auto hour = now-now%3600;
                displayStates[i].desired = update["version"].as<uint64_t>();
                if (nightLimited(now) && (now-hour > 75 || displayStates[i].nightProcessed == hour))
                    break;
#endif
                const auto previousRetry = displayStates[i].retryAt;
                const auto previousVersion = displayStates[i].version;
                handleUpdate(activeDisplays[i], displayStates[i], update);
                if (previousRetry != displayStates[i].retryAt || previousVersion != displayStates[i].version) {
#if EINK_S3_WEB
                    if (nightLimited(now)) displayStates[i].nightProcessed = hour;
#endif
                    cursor = (i+1) % activeCount;
                    return;
                }
                break;
            }
        }
    }
}

void drawStrip(Frame &frame, JsonObjectConst source, int x, int y) {
    const char *base64 = source["data_b64"];
    const int w = source["w"] | 0, h = source["h"] | 0;
    if (!base64 || w < 1 || w > CanvasWidth || h < 1 || h > 32) return;
    const size_t stride = (w+7)/8, expected = stride*h;
    uint8_t bytes[(CanvasWidth+7)/8*32];
    size_t decoded = 0;
    if (mbedtls_base64_decode(bytes, sizeof(bytes), &decoded, reinterpret_cast<const uint8_t *>(base64),
                              strlen(base64)) || decoded != expected) return;
    for (int yy = 0; yy < h; ++yy) for (int xx = 0; xx < w; ++xx)
        if (!(bytes[yy*stride+xx/8] & (0x80u >> (xx%8)))) frame.pixel(x+xx, y+yy, false);
}

void strip(Frame &frame, const String &name, int x, int y) {
    drawStrip(frame, assets["strips"][name].as<JsonObjectConst>(), x, y);
}

void rect(Frame &frame, int x, int y, int w, int h, bool red) {
    for (int row = 0; row < h; ++row) for (int col = 0; col < w; ++col)
        frame.pixel(x+col, y+row, red);
}

void digit(Frame &frame, int value, int x, int y, int scale, bool red) {
    constexpr uint8_t segments[] = {0x3f,0x06,0x5b,0x4f,0x66,0x6d,0x7d,0x07,0x7f,0x6f};
    if (value < 0 || value > 9) return;
    constexpr uint8_t rects[7][4] = {{2,0,8,2},{10,2,2,7},{10,11,2,7},{2,18,8,2},
                                     {0,11,2,7},{0,2,2,7},{2,9,8,2}};
    for (int i = 0; i < 7; ++i) if (segments[value] & (1u << i))
        rect(frame, x+rects[i][0]*scale, y+rects[i][1]*scale, rects[i][2]*scale, rects[i][3]*scale, red);
}

unsigned hhmm(const char *text) {
    if (!text || strlen(text) != 5) return 9999;
    return (text[0]-'0')*600 + (text[1]-'0')*60 + (text[3]-'0')*10 + (text[4]-'0');
}

void offlineDate(Frame &frame, const tm &local) {
    int x = 6;
    const auto drawGlyph = [&](unsigned index) {
        for (unsigned y = 0; y < DateGlyphHeight; ++y)
            for (unsigned col = 0; col < DateGlyphWidth; ++col)
                if (DateGlyphs[index][y] & (1u << (DateGlyphWidth-1-col))) frame.pixel(x+col, 2+y, false);
        x += index < 10 ? 9 : DateGlyphWidth;
    };
    const auto drawNumber = [&](int number, int place) {
        for (; place; place /= 10) drawGlyph(number/place%10);
    };
    drawNumber(local.tm_year+1900, 1000);
    drawGlyph(10); // 年
    drawNumber(local.tm_mon+1, local.tm_mon >= 9 ? 10 : 1);
    drawGlyph(11); // 月
    drawNumber(local.tm_mday, local.tm_mday >= 10 ? 10 : 1);
    drawGlyph(12); // 日
    x += 4;
    drawGlyph(13); // 星
    drawGlyph(14); // 期
    drawGlyph(local.tm_wday ? 14+local.tm_wday : 12);
}

void compose(Frame &frame, const tm &local, JsonArrayConst noticeRows, JsonObjectConst slots) {
    char date[11];
    strftime(date, sizeof(date), "%Y-%m-%d", &local);
    const String day = date;
    const String dateKey = String("date:") + day;
    if (slots["date_line"].is<JsonObjectConst>()) drawStrip(frame, slots["date_line"], 6, 2);
    else if (assets["strips"][dateKey]["h"] == DateGlyphHeight) strip(frame, dateKey, 6, 2);
    else offlineDate(frame, local);
    digit(frame, local.tm_hour/10, 7, 19, 2, true);
    digit(frame, local.tm_hour%10, 35, 19, 2, true);
    rect(frame, 65, 29, 4, 4, false);
    rect(frame, 65, 45, 4, 4, false);
    digit(frame, local.tm_min/10, 74, 19, 2, false);
    digit(frame, local.tm_min%10, 102, 19, 2, false);
    if (day == (assets["weather_date"] | "")) {
        if (slots["weather_condition"].is<JsonObjectConst>()) drawStrip(frame, slots["weather_condition"], 144, 16);
        else strip(frame, "weather_condition", 144, 16);
        if (slots["temp_range"].is<JsonObjectConst>()) drawStrip(frame, slots["temp_range"], 144, 31);
        else strip(frame, "weather_temp", 144, 31);
        if (slots["weather_extra"].is<JsonObjectConst>()) drawStrip(frame, slots["weather_extra"], 144, 48);
        else strip(frame, "weather_extra", 144, 48);
    }
    rect(frame, 6, 62, 200, 2, true);
    if (noticeRows.size() >= 2) drawStrip(frame, noticeRows[1].as<JsonObjectConst>(), 6, 86);
    else if (slots["task_line"].is<JsonObjectConst>()) drawStrip(frame, slots["task_line"], 6, 86);
    else strip(frame, String("task:") + day, 6, 86);
    if (!noticeRows.isNull() && noticeRows.size() > 0) {
        drawStrip(frame, noticeRows[0].as<JsonObjectConst>(), 6, 67);
        return;
    }
    if (slots["next_line"].is<JsonObjectConst>()) {
        drawStrip(frame, slots["next_line"], 6, 67);
        return;
    }
    const unsigned minute = local.tm_hour*60 + local.tm_min;
    JsonObjectConst selected;
    unsigned earliest = 9999;
    bool running = false;
    const JsonArrayConst schedule = assets["schedules"][day].as<JsonArrayConst>();
    for (JsonObjectConst row : schedule) {
        const auto start = hhmm(row["start"]), end = hhmm(row["end"]);
        if (row["done"].as<bool>() || minute >= end) continue;
        if (start <= minute) {
            selected = row;
            running = true;
            break;
        }
        if (start < earliest) {
            selected = row;
            earliest = start;
        }
    }
    if (selected.isNull()) return;
    strip(frame, String("label:") + (selected["label"] | ""), 6, 67);
    const auto at = hhmm(selected[running ? "end" : "start"]);
    if (at >= 1440) return;
    digit(frame, at/600, 148, 64, 1, false);
    digit(frame, (at/60)%10, 161, 64, 1, false);
    rect(frame, 174, 70, 2, 2, false);
    rect(frame, 174, 77, 2, 2, false);
    digit(frame, (at%60)/10, 178, 64, 1, false);
    digit(frame, at%10, 191, 64, 1, false);
}

bool night(const tm &wall) { return wall.tm_hour >= 23 || wall.tm_hour < 7; }

void clockStep(const DisplayConfig &display, DisplayState &state, time_t now) {
    if (!display.enabled || display.tagClock || !display.localClock || !panelReady || now < MinimumTime || !safeToken(token)) return;
    auto boundary = now - now%60 + 60;
    tm local;
    localtime_r(&boundary, &local);
    const bool hourly = local.tm_min == 0;
#if EINK_S3_WEB
    if (nightLimited(boundary) && !hourly) return;
#else
    if (night(local) && (FreezeAtNight || !hourly)) return;
#endif
    const unsigned lead = hourly ? FullLeadSeconds : PartialLeadSeconds;
#if EINK_S3_WEB
    if (xl3Yield && (hourly || state.lastPreemptAttempt == boundary)) return;
#endif
    if (boundary == state.lastMinute || boundary - now > lead) return;
    std::unique_ptr<Frame> frame(new (std::nothrow) Frame());
    if (!frame) return;
    loadAssets();
    bool staticLayout = false;
    for (const char *ident : assets["m3_static_displays"].as<JsonArrayConst>())
        if (ident && !strcmp(ident, display.id)) staticLayout = true;
    if (staticLayout) {
        assets.clear();
        return;
    }
    const auto notice = assets["m3_notices"][display.id].as<JsonObjectConst>();
    const auto expires = notice["expires_at"].as<time_t>();
    const auto noticeVersion = notice["version"].as<uint64_t>();
    const bool noticeActive = noticeVersion && noticeVersion >= state.version && (!expires || boundary < expires);
    const auto version = noticeActive ? noticeVersion : assets["m3_clock_versions"][display.id].as<uint64_t>();
    const String noticeHash = noticeActive ? (notice["hash"] | String()) : String();
    compose(*frame, local, noticeActive ? notice["rows"].as<JsonArrayConst>() : JsonArrayConst{},
            assets["m3_slot_strips"][display.id].as<JsonObjectConst>());
    assets.clear();
    bool preempting = false;
#if EINK_S3_WEB
    preempting = xl3Yield;
    if (preempting) state.lastPreemptAttempt = boundary;
#endif
    if (!preempting) state.lastMinute = boundary;
    uint32_t elapsed = 0;
    connection.stop();
    const auto refresh = applyFrame(display.address, *frame, hourly, elapsed, boundary, preempting);
    state.recordConnection();
    if (refresh == Refresh::Failed) {
        state.result = "refresh_failed";
        Serial.println("CLOCK_FRAME_FAILED");
#if EINK_S3_WEB && ARDUINO_USB_CDC_ON_BOOT
        if (preempting) Serial0.printf("M3_PREEMPT_FAILED elapsed_ms=%lu\n", (unsigned long)elapsed);
#endif
        return;
    }
    state.lastMinute = boundary;
    state.result = "clock";
    state.updated = time(nullptr);
    const auto bw = frameCrc(frame->bw.data(), PlaneSize), red = frameCrc(frame->red.data(), PlaneSize);
    char checksum[17];
    snprintf(checksum, sizeof(checksum), "%08lx%08lx", static_cast<unsigned long>(bw), static_cast<unsigned long>(red));
    const bool newVersion = version > state.version;
    if (newVersion) {
        state.version = version;
        prefs.putULong64(stateKey(display, 'v').c_str(), state.version);
    }
    if (refresh != Refresh::Unchanged || newVersion)
        queueAck(display, state, refresh, true, noticeActive ? noticeHash : String(checksum), newVersion);
#if EINK_S3_WEB
    if (xl3Yield) {
        const auto drift = time(nullptr) - boundary;
        Serial.printf("M3_PREEMPT %s drift_s=%ld\n", modeName(refresh), (long)drift);
#if ARDUINO_USB_CDC_ON_BOOT
        Serial0.printf("M3_PREEMPT %s drift_s=%ld\n", modeName(refresh), (long)drift);
#endif
    }
#endif
    Serial.printf("CLOCK_FRAME %02d:%02d mode=%s elapsed=%lu ms\n", local.tm_hour, local.tm_min, modeName(refresh),
                  static_cast<unsigned long>(elapsed));
}
}

#if EINK_S3_WEB
// Resolve the former ID against the currently bound BLE address only.
String formerCanvasKey(const String &id,const String &address){
    if(!id.length() || id.length()>64 || id[0]=='-' || address.length()!=17 ||
       strspn(id.c_str(),"abcdefghijklmnopqrstuvwxyz0123456789-")!=id.length())return {};
    DisplayConfig prior{id.c_str(),address.c_str(),PanelKind::M3,false};
    prior.tagClock=true;
    return stateKey(prior,'T');
}
// Read-only recovery. A valid source is not permission to resume field updates.
bool readCanvasDraft(const String &key,bool staged,JsonDocument &result) {
    if(key.length()!=9 || key[0]!='T' || strspn(key.c_str()+1,"0123456789abcdef")!=8)return false;
    const String path="/canvas-"+key+".json"+(staged?".next":"");
    if(!LittleFS.exists(path))return false;
    auto f=LittleFS.open(path,"r");
    ArtHeader h{};
    if(!f || f.size()<=sizeof h || f.size()>sizeof h+m3lines::MaxLayout ||
       f.read(reinterpret_cast<uint8_t*>(&h),sizeof h)!=sizeof h)return false;
    const String source=f.readString();
    if(frameCrc(reinterpret_cast<const uint8_t*>(source.c_str()),source.length())!=h.jsonCrc)return false;
    PsramJsonAllocator mem;
    JsonDocument doc(&mem);
    if(deserializeJson(doc,source) || !doc["elements"].is<JsonArray>())return false;
    const unsigned width=doc["width"]|0u;
    if(!screen::classic(width,doc["height"]|0u))return false;
    result["config"]=doc.as<JsonObjectConst>();
    result["generation"]=h.generation;
    result["crc"]=h.crc;
    return !result.overflowed();
}
#endif

void setup() {
    Serial.setRxBufferSize(1024);
#if EINK_S3_WEB && ARDUINO_USB_CDC_ON_BOOT
    Serial0.setRxBufferSize(1024);
#endif
    Serial.begin(115200);
#if EINK_S3_WEB && ARDUINO_USB_CDC_ON_BOOT
    Serial0.begin(115200);
#endif
#if EINK_S3_WEB
    configureMemory();
    // Lifetime is the entire boot. Never read or modify bindings if allocation fails.
    static std::unique_ptr<DisplayRegistry> registry(new(std::nothrow) DisplayRegistry);
    if (!registry) {
        Serial.println("BOOT_FAILED display registry");
        esp_ota_img_states_t state;
        auto running = esp_ota_get_running_partition();
        if (running && esp_ota_get_state_partition(running, &state) == ESP_OK &&
            (state == ESP_OTA_IMG_PENDING_VERIFY || state == ESP_OTA_IMG_NEW))
            esp_ota_mark_app_invalid_rollback_and_reboot();
        for (;;) delay(1000);
    }
    displayNames = registry->names;
    activeDisplays = registry->displays;
    displayStates = registry->states;
#endif
    prefs.begin(PreferencesNamespace);
#if EINK_S3_WEB
    fieldWatch=prefs.getString("field-watch","|");
#endif
    JsonDocument stored;
    deserializeJson(stored, prefs.getString("credentials"));
    ssid = stored["ssid"] | String(EINK_WIFI_SSID);
    wifiPassword = stored["password"] | String(EINK_WIFI_PASSWORD);
    token = stored["token"] | String(EINK_GATEWAY_TOKEN);
#if EINK_S3_WEB
    vpsEnabled.store(safeToken(token) && !prefs.getBool("vps-paused",false));
    // Never repair a mount failure by erasing a previously provisioned gateway.
    // Only a fresh USB install (no persisted Wi-Fi configuration) can autoformat.
    fsReady = LittleFS.begin(!prefs.isKey("credentials") && !prefs.isKey("displays"));
    loadManagementDisplays();
    qw::begin(prefs,assetMemory);
    for (size_t i = 0; i < activeCount; ++i) loadDisplayState(activeDisplays[i], displayStates[i]);
    JsonDocument settings;
    if (!deserializeJson(settings, prefs.getString("settings"))) {
        hourlyNight = settings["hourly"] | true;
        const int period = settings["poll"] | 30;
        pollIntervalMs = std::clamp(period, 15, 60)*1000;
        allowLed = settings["led"] | true;
    }
#if defined(EINK_ACCEPTANCE_DISPLAYS) && EINK_ACCEPTANCE_DISPLAYS
    activeCount = 0;
    for (const auto &display : Displays)
        bindDisplay(activeCount++, display.id, display.address, display.kind,
                    display.localClock, display.enabled, display.preferFlash, display.tagClock);
    for (size_t i = 0; i < activeCount; ++i) loadDisplayState(activeDisplays[i], displayStates[i]);
    hourlyNight = false;
#endif
#else
    for (size_t i = 0; i < activeCount; ++i) {
        const auto &display = activeDisplays[i];
        auto &state = displayStates[i];
        const auto versionKey = stateKey(display, 'v');
        const bool legacyM3 = strcmp(display.id, "stellar-m3") == 0 && !prefs.isKey(versionKey.c_str());
        state.version = prefs.getULong64(versionKey.c_str(),
            legacyM3 ? prefs.getULong64("version", 0) : 0);
        state.pendingAck = prefs.getString(stateKey(display, 'a').c_str(), legacyM3 ? prefs.getString("pending") : "");
        if (legacyM3) {
            if (state.version) prefs.putULong64(versionKey.c_str(), state.version);
            if (!state.pendingAck.isEmpty()) prefs.putString(stateKey(display, 'a').c_str(), state.pendingAck);
            if (prefs.isKey("version")) prefs.remove("version");
            if (prefs.isKey("expires")) prefs.remove("expires");
            if (prefs.isKey("pending")) prefs.remove("pending");
        }
        if (!state.pendingAck.isEmpty()) {
            JsonDocument ack;
            if (!deserializeJson(ack, state.pendingAck)) {
                state.version = std::max(state.version, ack["applied_version"].as<uint64_t>());
                state.lastRenderId = ack["render_id"].as<time_t>();
            }
        }
    }
#endif
    WiFi.mode(WIFI_STA);
    WiFi.persistent(false);
    WiFi.setAutoReconnect(true);
    WiFi.onEvent([](arduino_event_id_t event, arduino_event_info_t info) {
        if (event == ARDUINO_EVENT_WIFI_STA_GOT_IP) {
            Serial.printf("WIFI_CONNECTED ip=%s\n", WiFi.localIP().toString().c_str());
        } else if (event == ARDUINO_EVENT_WIFI_STA_DISCONNECTED) {
            Serial.printf("WIFI_DISCONNECTED reason=%u\n", info.wifi_sta_disconnected.reason);
        }
    });
    if (!ssid.isEmpty()) WiFi.begin(ssid.c_str(), wifiPassword.c_str());
    configTzTime(SiteTimezone, "time.cloudflare.com", "pool.ntp.org");
#if !EINK_S3_WEB
    fsReady = LittleFS.begin(true);
#endif
    panelReady = initPanel();
#if EINK_S3_WEB
    const auto running = esp_ota_get_running_partition();
    esp_ota_img_states_t otaState;
    if (running && esp_ota_get_state_partition(running, &otaState) == ESP_OK &&
        (otaState == ESP_OTA_IMG_PENDING_VERIFY || otaState == ESP_OTA_IMG_NEW)) {
#if defined(EINK_OTA_TEST_FAIL)
        Serial.println("OTA_SELFTEST_FAIL injected");
#if ARDUINO_USB_CDC_ON_BOOT
        Serial0.println("OTA_SELFTEST_FAIL injected");
        Serial0.flush();
#endif
        delay(300);
        esp_ota_mark_app_invalid_rollback_and_reboot();
#else
        if (!panelReady || !fsReady || ESP.getPsramSize() == 0) {
            Serial.println("OTA_SELFTEST_FAIL peripherals");
            delay(300);
            esp_ota_mark_app_invalid_rollback_and_reboot();
        } else {
            const auto result = esp_ota_mark_app_valid_cancel_rollback();
            Serial.printf("OTA_SELFTEST result=%s slot=%s\n", esp_err_to_name(result), running->label);
        }
#endif
    }
    if (running) Serial.printf("OTA_BOOT slot=%s\n", running->label);
#endif
    const char *configStatus=safeToken(token) ? "ready" : "missing";
#if EINK_S3_WEB
    if (!ssid.isEmpty() && !vpsEnabled.load()) configStatus="local";
#endif
    Serial.printf("EINK_GATEWAY ESP32 config=%s panel=%s cache=%s\n", configStatus,
                  panelReady ? "ready" : "failed", fsReady ? "ready" : "unavailable");
#if EINK_S3_WEB
    healthLock = xSemaphoreCreateMutex();
    auto webPassword = prefs.getString("web-password");
    if (webPassword.length() < 16) {
        char generated[25];
        snprintf(generated, sizeof(generated), "%08lx%08lx%08lx", (unsigned long)esp_random(),
                 (unsigned long)esp_random(), (unsigned long)esp_random());
        if (prefs.putString("web-password", generated) == strlen(generated)) webPassword = generated;
        Serial.printf("WEB_PASSWORD %s\n", webPassword.c_str());
    }
    startManagement(webPassword);
    managementSnapshot();
    if (healthLock) xTaskCreatePinnedToCore(heartbeatTask, "eink-heartbeat", 10240, nullptr, 1, nullptr, 0);
    xTaskCreate(indicatorTask, "eink-error-led", 3072, nullptr, 1, nullptr);
    Serial.printf("EINK_S3_READY flash=%lu psram=%lu displays=%u\n", (unsigned long)ESP.getFlashChipSize(),
                  (unsigned long)ESP.getPsramSize(), unsigned(activeCount));
#endif
}

void loop() {
    static String nativeLine;
    provision(Serial, nativeLine);
#if EINK_S3_WEB && ARDUINO_USB_CDC_ON_BOOT
    static String uartLine;
    provision(Serial0, uartLine);
#endif
#if EINK_S3_WEB
    static bool mdnsStarted = false;
    if (!mdnsStarted && WiFi.status() == WL_CONNECTED && MDNS.begin("eink-gateway")) {
        MDNS.addService("http", "tcp", 80);
        mdnsStarted = true;
    }
    ManagementCommand action;
    if (takeManagementCommand(action)) {
        size_t firstRead=MaxDisplays;
        const auto result=manageDisplay(action,firstRead);
        managementSnapshot();
        finishManagement(result);
        // Publish the pending entry first. Read a newly added tag before
        // weather/field HTTP calls and publish its role before the next poll.
        if (firstRead<activeCount) {
            tagClockStep(activeDisplays[firstRead],displayStates[firstRead]);
            managementSnapshot();
        }
    }
#endif
    const time_t now = time(nullptr);
    for (size_t i = 0; i < activeCount; ++i) clockStep(activeDisplays[i], displayStates[i], time(nullptr));
#if EINK_S3_WEB
    if(managementQueued())return;
    if (WiFi.status()==WL_CONNECTED && qw::due(now)) {
        connection.stop();
        qw::step(now);
    }
#endif
#if EINK_S3_WEB
    // Optional weather feeds arrive in separate requests after boot. Avoid
    // publishing an intermediate "--" for AQI/rain, then sending a second frame.
    if(WiFi.status()!=WL_CONNECTED || !qw::due(time(nullptr)))fieldStep();
    if(managementQueued())return;
#endif
    for (size_t i = 0; i < activeCount; ++i) tagClockStep(activeDisplays[i], displayStates[i]);
    static unsigned reconnectAttempts = 0;
    if (WiFi.status() == WL_CONNECTED) reconnectAttempts = 0;
    const uint32_t reconnectDelay = 15000u << std::min(reconnectAttempts, 3u);
    if (WiFi.status() != WL_CONNECTED && !ssid.isEmpty() && millis() - lastWifiMs > reconnectDelay) {
        lastWifiMs = millis();
        WiFi.reconnect();
        if (reconnectAttempts < 3) ++reconnectAttempts;
    }
    const uint32_t interval =
#if EINK_S3_WEB
        pollIntervalMs;
#else
        30000;
#endif
    if (WiFi.status() == WL_CONNECTED && now >= MinimumTime &&
#if EINK_S3_WEB
        vpsEnabled.load() &&
#endif
        (pollDue || millis() - lastPollMs >= interval)) {
        pollDue = false;
        lastPollMs = millis();
#if EINK_S3_WEB
        weatherManagement();
#endif
        for (size_t i = 0; i < activeCount; ++i)
            if (!activeDisplays[i].localOnly) publishAck(activeDisplays[i], displayStates[i]);
        for (size_t i = 0; i < activeCount; ++i) clockStep(activeDisplays[i], displayStates[i], time(nullptr));
        for (size_t i = 0; i < activeCount; ++i) {
            const auto &display = activeDisplays[i];
            auto &state = displayStates[i];
            if (!display.tagClock || !display.enabled) continue;
            if (display.localOnly) {
                if (display.remoteManaged && !state.tag.telemetry.isEmpty()) tagClockCloud(display,state);
                continue;
            }
            tagClockCloud(display, state);
            tagClockStep(display, state);
            if (!state.tag.telemetry.isEmpty()) tagClockCloud(display, state);
        }
        poll();
        fetchAssets();
    }
#if EINK_S3_WEB
    if(managementQueued())return;
    sampleIdleSignals();
    static uint32_t lastSnapshot;
    if (millis() - lastSnapshot > 1000) {
        lastSnapshot = millis();
        managementSnapshot();
    }
#endif
    delay(80);
}
