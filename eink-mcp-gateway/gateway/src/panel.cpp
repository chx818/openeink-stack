#include "panel.h"
#include "gateway_config.h"
#include <BLE.h>
#include <atomic>
#include <esp_rom_crc.h>
#include <freertos/queue.h>

namespace {
constexpr uint8_t Caps = 0x30, Status = 0x31, Begin = 0x32, Data = 0x33, Commit = 0x34, Abort = 0x35;
constexpr uint8_t Led = 0x37;
const BLEUUID Service("f000fff0-0451-4000-b000-000000000000");
const BLEUUID Characteristic("f000fff1-0451-4000-b000-000000000000");
BTAddress targetAddress;
const char *wantedAddress = nullptr;
char baselineAddress[18]{};
std::atomic<bool> found{false};
struct Reply { uint8_t size; uint8_t bytes[20]; };
QueueHandle_t replies;
#if EINK_S3_WEB
Frame *baseline = nullptr;
#else
Frame internalBaseline;
Frame *const baseline = &internalBaseline;
#endif
bool known = false;
BleSignal signalSample;
uint32_t revision = 0;

void panelMessage(const char *message) {
    Serial.println(message);
#if defined(EINK_ACCEPTANCE_DISPLAYS) && EINK_ACCEPTANCE_DISPLAYS && ARDUINO_USB_CDC_ON_BOOT
    Serial0.println(message);
#endif
}
struct Xl3Commit {
    char address[18]{};
    uint32_t bw = 0, red = 0, revision = 0;
    uint16_t tx = 0;
    bool partial = false;
    bool flash = false;
} pendingXl3Commit;

uint16_t read16(const uint8_t *p) { return p[0] | uint16_t(p[1]) << 8; }
uint32_t read32(const uint8_t *p) { return read16(p) | uint32_t(read16(p+2)) << 16; }
void write16(uint8_t *p, uint16_t value) { p[0] = value; p[1] = value >> 8; }
void write32(uint8_t *p, uint32_t value) { write16(p, value); write16(p+2, value >> 16); }

void onFound(BLEAdvertisedDevice device) {
    if (device.getAddress().toString().equalsIgnoreCase(wantedAddress)) {
        targetAddress = device.getAddress();
        found.store(true);
        BLE.getScan().stop();
    }
}

void onReply(BLERemoteCharacteristic &, const uint8_t *data, size_t size, BLESubscription) {
    if (size < 2 || size > 20) return;
    Reply reply{};
    reply.size = size;
    memcpy(reply.bytes, data, size);
    xQueueSend(replies, &reply, 0);
}

bool exchange(BLERemoteCharacteristic &chr, const uint8_t *packet, size_t size, Reply &reply, unsigned timeout = 1350) {
    if (!chr.writeValue(packet, size, false)) return false;
    const uint32_t start = millis();
    for (uint32_t elapsed = millis() - start; elapsed < timeout; elapsed = millis() - start) {
        const auto pending = timeout - elapsed;
        if (xQueueReceive(replies, &reply, pdMS_TO_TICKS(pending)) != pdTRUE) return false;
        if (reply.bytes[0] == packet[0]) return true;
    }
    return false;
}

bool command(BLERemoteCharacteristic &chr, const uint8_t *packet, size_t size, Reply &reply, unsigned timeout = 1350) {
    return exchange(chr, packet, size, reply, timeout) && reply.bytes[1] == 0;
}

bool safePartial(const Frame &old, const Frame &next) {
    if (old.red != next.red) return false;
    for (size_t i = 0; i < PlaneSize; ++i)
        if ((old.bw[i] ^ next.bw[i]) & next.red[i]) return false;
    return true;
}

void blinkXl3(BLEClient &client, BLERemoteCharacteristic &chr, uint8_t count) {
    Reply reply{};
    const uint8_t on[]{Led, 1}, off[]{Led, 0};
    for (unsigned i = 0; i < count && client.isConnected(); ++i) {
        if (!command(chr, on, sizeof(on), reply) || reply.size != 3 || reply.bytes[2] != 1) {
            Serial.println("XL3_LED_FAILED");
            return;
        }
        if (i+1 == count) return;
        delay(3000);
        command(chr, off, sizeof(off), reply);
        delay(1000);
    }
}

#if EINK_S3_WEB
// Negotiate only after discovery and subscription. A peer can decline the
// shorter interval and still complete the transaction at its original speed.
void negotiateTransfer(BLEClient &client, uint16_t *observed) {
    client.updateConnParams({6,6,0,600});
    for(unsigned i=0;i<16 && client.isConnected();++i){
        delay(60);
        const auto info=client.getConnInfo();
        const unsigned interval=info.getInterval();
        if(observed)*observed=interval;
        if(interval && interval<=8 && !info.getLatency())break;
        if(i==8)client.updateConnParams({6,8,0,600});
    }
}
#endif

bool sendFrame(BLEClient &client, BLERemoteCharacteristic &chr, const Reply &caps, Reply &status,
               uint32_t bw, uint32_t red, bool partial, size_t planeSize, time_t target,
               const Frame *frame, Xl3Transfer *xl3) {
    Reply reply{};
    const auto panelRevision = read32(status.bytes+4);
    const int chunk = std::min<int>(std::min<int>(caps.bytes[10], 64),
                                    (std::min<int>(client.getMTU() - 3, 251) - 6) / (partial ? 3 : 2));
    if (chunk <= 0) return false;
    uint16_t tx = 0;
    while (!tx || tx == read16(status.bytes+18)) tx = uint16_t(esp_random());
    bool flash = xl3 && xl3->preferFlash && (caps.bytes[5] & 8);
    uint8_t begin[16]{Begin, uint8_t(partial | (flash ? 2 : 0))};
    write16(begin+2, tx);
    write32(begin+4, panelRevision);
    write32(begin+8, bw);
    write32(begin+12, red);
    uint8_t shortPacket[]{Abort, uint8_t(tx), uint8_t(tx >> 8)};
    bool began = exchange(chr, begin, sizeof(begin), reply, flash ? 8000 : 2500);
    if (flash && began && reply.size >= 2 && (reply.bytes[1] == 2 || reply.bytes[1] == 8)) {
        Serial.printf("XL3_FLASH_BEGIN_REJECTED status=%u fallback=panel_ram\n", reply.bytes[1]);
        flash = false;
        begin[1] = uint8_t(partial);
        reply = {};
        began = exchange(chr, begin, sizeof(begin), reply, 2500);
    }
    if (!began || reply.bytes[1] || reply.size != 8 || read16(reply.bytes+2) != tx) {
        if (xl3) Serial.printf("XL3_BEGIN_FAILED status=%u len=%u\n", reply.bytes[1], reply.size);
        command(chr, shortPacket, sizeof(shortPacket), reply);
        return false;
    }
    if (xl3) {
        xl3->usedFlash = flash;
        Serial.printf("XL3_TRANSFER path=%s mode=%s\n", flash ? "tag_flash" : "panel_ram",
                      partial ? "partial_bw" : "full");
    }
    for (size_t offset = 0; offset < planeSize;) {
        const size_t n = std::min<size_t>(chunk, planeSize - offset);
        if (xl3 && offset+n == planeSize && target) {
            // Keep the final DATA/COMMIT gap within the tag's transaction timeout.
            while (time(nullptr) < target-20 && client.isConnected()) delay(30);
        }
        uint8_t packet[6 + 3*64]{Data, uint8_t(tx), uint8_t(tx >> 8), uint8_t(offset), uint8_t(offset >> 8), uint8_t(n)};
        size_t pos = 6;
        if (partial) {
            if (xl3) {
                uint8_t oldRed[64];
                if (!readXl3Native(xl3->previous, offset, packet+pos, oldRed, n)) {
                    command(chr, shortPacket, sizeof(shortPacket), reply);
                    return false;
                }
            } else {
                memcpy(packet+pos, baseline->bw.data()+offset, n);
            }
            pos += n;
        }
        if (xl3) {
            if (!readXl3Native(xl3->image, offset, packet+pos, packet+pos+n, n)) {
                command(chr, shortPacket, sizeof(shortPacket), reply);
                return false;
            }
        } else {
            memcpy(packet+pos, frame->bw.data()+offset, n);
            memcpy(packet+pos+n, frame->red.data()+offset, n);
        }
        const auto expected = offset + n;
        bool ok = command(chr, packet, pos+2*n, reply) &&
                  reply.size == 8 && read16(reply.bytes+2) == tx && read16(reply.bytes+4) == expected;
        if (!ok)
            ok = command(chr, packet, pos+2*n, reply) &&
                 reply.size == 8 && read16(reply.bytes+2) == tx && read16(reply.bytes+4) == expected;
        if (!ok) {
            if (xl3) Serial.printf("XL3_DATA_FAILED offset=%u status=%u len=%u\n", unsigned(offset), reply.bytes[1], reply.size);
            command(chr, shortPacket, sizeof(shortPacket), reply);
            return false;
        }
        offset = expected;
#if EINK_S3_WEB
        if (xl3 && xl3->progress && (offset-n)*10/planeSize != offset*10/planeSize) {
            char message[64];
            snprintf(message,sizeof message,"蓝牙传图 %u%%",unsigned(offset*10/planeSize)*10);
            xl3->progress(message);
        }
        if (xl3 && xl3->betweenBlocks && offset < planeSize) {
            // Only yield after a matching DATA ACK. The XL3 transaction keeps its connection and offset.
            const auto savedAddress = wantedAddress;
            const auto savedRssi = signalSample;
            const auto start = millis();
            xl3->betweenBlocks();
            wantedAddress = savedAddress;
            signalSample = savedRssi;
            if (millis()-start > 1000) {
                Serial.printf("XL3_RESUME offset=%u pause_ms=%lu\n", unsigned(offset), (unsigned long)(millis()-start));
#if ARDUINO_USB_CDC_ON_BOOT
                Serial0.printf("XL3_RESUME offset=%u pause_ms=%lu\n", unsigned(offset), (unsigned long)(millis()-start));
#endif
                if (!client.isConnected() || millis()-start >= 27500) {
                    if (client.isConnected()) command(chr, shortPacket, sizeof(shortPacket), reply);
                    return false;
                }
                // Refresh the tag's inactivity deadline using the identical last acknowledged packet.
                if (!command(chr, packet, pos+2*n, reply) || reply.size != 8 ||
                    read16(reply.bytes+2) != tx || read16(reply.bytes+4) != expected) {
                    command(chr, shortPacket, sizeof(shortPacket), reply);
                    return false;
                }
            }
        }
#endif
    }
    // XL3 changes at the boundary. M3 starts its waveform before the minute.
    const time_t deadline = target ? target - (xl3 ? 0 : partial ? 2 : 19) : 0;
    while (time(nullptr) < deadline && client.isConnected()) delay(30);
    if (xl3 && xl3->expires && time(nullptr) >= xl3->expires) {
        command(chr, shortPacket, sizeof(shortPacket), reply);
        panelMessage("XL3_EXPIRED_BEFORE_COMMIT");
        return false;
    }
    shortPacket[0] = Commit;
    if (xl3) {
        pendingXl3Commit = {{}, bw, red, panelRevision+1, tx, partial, flash};
        strlcpy(pendingXl3Commit.address, wantedAddress, sizeof(pendingXl3Commit.address));
        const time_t stamp = time(nullptr);
        struct tm local{};
        char timestamp[32]{};
        localtime_r(&stamp, &local);
        strftime(timestamp, sizeof(timestamp), "%Y-%m-%d %H:%M:%S %z", &local);
        Serial.printf("XL3_COMMIT_START time=%s tx=%u mode=%s\n", timestamp, tx, partial ? "partial_bw" : "full");
    }
#if EINK_S3_WEB
    if (xl3 && xl3->progress) xl3->progress(partial?"等待大屏局刷回执":"等待大屏全刷回执");
#endif
    const uint32_t commitStarted = millis();
    reply = {};
    // XL3N full refresh can spend 60 s on BUSY, then up to 3 s on power-off.
    const uint32_t commitTimeout = xl3 && !partial ? (flash ? 85000 : 75000) : (flash ? 45000 : 35000);
    bool committed = command(chr, shortPacket, sizeof(shortPacket), reply, commitTimeout) &&
                     reply.size == 6 && read32(reply.bytes+2) == panelRevision+1;
    if (!committed && command(chr, &Status, 1, status) && status.size == 20)
        committed = read16(status.bytes+18) == tx && read32(status.bytes+4) == panelRevision+1;
    if (committed && xl3) {
        // STATUS after COMMIT verifies the tag's measured count, revision and red baseline.
        if (command(chr, &Status, 1, status) && status.size == 20 && read32(status.bytes+4) == panelRevision+1)
            xl3->partialCount = read16(status.bytes+14);
        else
            xl3->partialCount = partial ? uint16_t(std::min<unsigned>(xl3->partialCount + 1u, 65535)) : 0;
    }
    if (xl3) {
        xl3->hardwareTimeout = !committed && reply.size >= 2 && reply.bytes[0] == Commit && reply.bytes[1] == 8;
        Serial.printf("XL3_COMMIT ok=%d status=%u revision=%lu millis=%lu\n", committed, reply.bytes[1],
                      static_cast<unsigned long>(panelRevision+1), static_cast<unsigned long>(millis()-commitStarted));
#if EINK_S3_WEB
        xl3->commitMs=millis()-commitStarted;
#endif
        if (committed) pendingXl3Commit = {};
    }
    return committed;
}

Refresh transfer(BLEClient &client, BLERemoteCharacteristic &chr, const Frame *frame, Xl3Transfer *xl3,
                 uint32_t bw, uint32_t red, bool forceFull, time_t target, bool partialOnly) {
    Reply caps{}, status{};
    if (!command(chr, &Caps, 1, caps) || caps.size != 20 || caps.bytes[2] != 1 ||
        caps.bytes[4] != (xl3 ? 2 : 1) ||
        read16(caps.bytes+6) != (xl3 ? 400 : NativeWidth) ||
        read16(caps.bytes+8) != (xl3 ? 300 : NativeHeight) ||
        !command(chr, &Status, 1, status) || status.size != 20) return Refresh::Failed;
    const auto panelRevision = read32(status.bytes+4);
    if (status.bytes[2] || read32(caps.bytes+12) != panelRevision) return Refresh::Failed;
    const bool valid = caps.bytes[5] & 4;
    const bool identical = valid && read32(status.bytes+8) == red && read32(caps.bytes+16) == bw;
    if (xl3) {
        xl3->partialCount = read16(status.bytes+14);
#if EINK_S3_WEB
        // Boot-time confirmation is always read-only, including after tag power loss.
        if (xl3->verifyOnly) return identical ? Refresh::Unchanged : Refresh::Failed;
#endif
        if (xl3->repaintCurrent && !identical) return Refresh::Failed;
        if (!xl3->repaintCurrent && identical && !strcmp(pendingXl3Commit.address, wantedAddress) && pendingXl3Commit.bw == bw &&
                pendingXl3Commit.red == red && pendingXl3Commit.revision == panelRevision &&
                pendingXl3Commit.tx == read16(status.bytes+18)) {
            const bool partial = pendingXl3Commit.partial;
            xl3->usedFlash = pendingXl3Commit.flash;
            pendingXl3Commit = {};
            Serial.println("XL3_COMMIT_RECOVERED");
            return partial ? Refresh::Partial : Refresh::Full;
        }
        if (identical && (!forceFull || !xl3->refreshIdentical)) return Refresh::Unchanged;
        const bool partial = !forceFull && valid && (caps.bytes[5] & 1) && xl3->previous &&
                             xl3->previousBwCrc == read32(caps.bytes+16) &&
                             xl3->previousRedCrc == red && red == read32(status.bytes+8);
        if (!forceFull && !partial) Serial.println("XL3_BASELINE_RECOVERY full");
        if (forceFull) blinkXl3(client, chr, xl3->blink);
        return sendFrame(client, chr, caps, status, bw, red, partial, 15000, xl3->target, nullptr, xl3)
               ? (partial ? Refresh::Partial : Refresh::Full) : Refresh::Failed;
    }
    known = known && valid && revision == panelRevision &&
            read32(caps.bytes+16) == frameCrc(baseline->bw.data(), PlaneSize) &&
            read32(status.bytes+8) == frameCrc(baseline->red.data(), PlaneSize);
    // A manual legacy redraw reuses the baseline object itself. Never replay
    // a stale frame after a second writer or a reset.
    if (frame==baseline && (!known || !identical)) return Refresh::Failed;
    if (!forceFull && identical) {
        *baseline = *frame;
        revision = panelRevision;
        known = true;
        return Refresh::Unchanged;
    }
    const auto limit = caps.bytes[11] ? std::min<unsigned>(caps.bytes[11], MaxPartials) : MaxPartials;
    const bool partial = !forceFull && known && (caps.bytes[5] & 1) && safePartial(*baseline, *frame) &&
                         read16(status.bytes+14) < limit;
    if (partialOnly && !partial) return Refresh::Failed;
    known = sendFrame(client, chr, caps, status, bw, red, partial, PlaneSize, target, frame, nullptr);
    if (!known) return Refresh::Failed;
    *baseline = *frame;
    revision = panelRevision+1;
    return partial ? Refresh::Partial : Refresh::Full;
}
}

bool readXl3Native(fs::File &file, size_t offset, uint8_t *bw, uint8_t *red, size_t count) {
    constexpr size_t stride = 50, height = 300, plane = stride * height;
    if (offset > plane || count > plane - offset) return false;
    for (size_t done = 0; done < count;) {
        const size_t position = offset + done;
        const size_t column = position % stride;
        const size_t length = std::min(count - done, stride - column);
        const size_t source = (height - 1 - position / stride) * stride + column;
        if (!file.seek(source) || file.read(bw+done, length) != length ||
            !file.seek(plane+source) || file.read(red+done, length) != length) return false;
        done += length;
    }
    for (size_t i = 0; i < count; ++i) {
        red[i] ^= 0xff;
        bw[i] |= red[i];
    }
    return true;
}

void Frame::pixel(int x, int y, bool redInk) {
    if (x < 0 || x >= CanvasWidth || y < 0 || y >= CanvasHeight) return;
    // Match the tested M3 clock prototype: landscape (x,y) -> native (y,x).
    const size_t bit = size_t(x) * NativeWidth + y;
    const size_t pos = bit / 8;
    const uint8_t mask = 0x80u >> (bit % 8);
    if (redInk) {
        red[pos] |= mask;
        bw[pos] |= mask;
    } else if (!(red[pos] & mask)) {
        bw[pos] &= ~mask;
    }
}

uint32_t frameCrc(const uint8_t *data, size_t size) {
    return esp_rom_crc32_le(0, data, size);
}

bool initPanel() {
#if EINK_S3_WEB
    // Allocated after the S3 PSRAM policy is active, before any BLE operation.
    if (!baseline) baseline = new(std::nothrow) Frame;
    if (!baseline) return false;
#endif
    replies = xQueueCreate(8, sizeof(Reply));
    return replies != nullptr;
}

#if EINK_S3_WEB
static Refresh albumTransfer(BLEClient &client, BLERemoteCharacteristic &chr, Xl3Transfer &tx) {
    auto &a=*tx.album;
    Reply r{};
    if(!command(chr,&Caps,1,r,75000) || r.size!=20 || r.bytes[2]!=1 || r.bytes[4]!=2 ||
       read16(r.bytes+6)!=400 || read16(r.bytes+8)!=300)return Refresh::Failed;
    if(!(r.bytes[5]&16)){
        a.checked=true;
        return a.op==AlbumRequest::Info?Refresh::Unchanged:Refresh::Failed;
    }
    auto receive=[&](const uint8_t *packet,size_t n,unsigned timeout){
        if(!exchange(chr,packet,n,r,timeout) || r.size!=16 || r.bytes[2]!=1 || !r.bytes[3] || r.bytes[3]>8)return false;
        a.checked=true;a.capacity=r.bytes[3];a.mask=r.bytes[4];a.minutes=read16(r.bytes+6);
        a.error=r.bytes[1];a.lastError=r.bytes[10];a.uploading=r.bytes[11];
        return !a.error;
    };
    uint8_t packet[67]={0x60};
    if(!receive(packet,1,75000))return Refresh::Failed;
    if(a.op==AlbumRequest::Info)return Refresh::Unchanged;
    if(a.uploading)return Refresh::Failed;
    if(a.op!=AlbumRequest::Stop && a.mask!=a.expectedMask)return Refresh::Failed;
    if((a.op==AlbumRequest::Push || a.op==AlbumRequest::Delete) &&
       (a.slot>=a.capacity || a.minutes))return Refresh::Failed;
    if(a.op!=AlbumRequest::Push){
        packet[0]=0x65;packet[1]=a.op;
        write16(packet+2,a.op==AlbumRequest::Delete?a.slot:a.minutesWanted);
        return receive(packet,4,75000)?Refresh::Unchanged:Refresh::Failed;
    }
    if(a.minutes || !a.pixels || client.getMTU()<23)return Refresh::Failed;
    const size_t chunk=std::min<size_t>(64,client.getMTU()-6);
    packet[0]=0x61;packet[1]=a.slot;
    write32(packet+2,frameCrc(a.pixels,15000));
    write32(packet+6,frameCrc(a.pixels+15000,15000));
    if(!receive(packet,10,8000))return Refresh::Failed;
    for(size_t off=0;off<30000;){
        const auto n=std::min(chunk,30000-off);
        packet[0]=0x62;write16(packet+1,off);
        memcpy(packet+3,a.pixels+off,n);
        auto ack=[&](){return receive(packet,n+3,1600) && read16(r.bytes+8)==off+n;};
        if(!ack() && !ack()){
            packet[0]=0x64;receive(packet,1,1600);
            return Refresh::Failed;
        }
        if(tx.progress && (off+n)/3000!=off/3000){
            char msg[64];snprintf(msg,sizeof msg,"写入标签相册 %u%%",unsigned((off+n)/3000*10));
            tx.progress(msg);
        }
        off+=n;
        if(tx.betweenBlocks && off<30000){
            const auto saved=wantedAddress;
            const auto signal=signalSample;
            tx.betweenBlocks();wantedAddress=saved;signalSample=signal;
        }
    }
    packet[0]=0x63;
    return receive(packet,1,8000) && (a.mask&(1u<<a.slot))?Refresh::Unchanged:Refresh::Failed;
}
#endif

#if EINK_S3_WEB
// Only the OM6626 4.2-inch firmware advertises bit 4 and signs the
// profile reply with Z42P. Verify both before sending a write.
static Refresh profile42(BLERemoteCharacteristic &chr, Xl3Transfer &tx) {
    Reply caps{}, r{};
    const uint8_t packet[]={0x48,uint8_t(tx.profileRequest)};
    if(tx.profileRequest < -1 || tx.profileRequest>3 ||
       !command(chr,&Caps,1,caps) || caps.size!=20 || caps.bytes[2]!=1 ||
       caps.bytes[4]!=2 || !(caps.bytes[5]&0x10) ||
       read16(caps.bytes+6)!=400 || read16(caps.bytes+8)!=300)return Refresh::Failed;
    auto read=[&](){
        if(!command(chr,packet,1,r) || r.size!=7 || memcmp(r.bytes+3,"Z42P",4) || r.bytes[2]>3)
            return false;
        tx.profileRead=r.bytes[2];
        return true;
    };
    if(!read())return Refresh::Failed;
    if(tx.profileRequest>=0 && tx.profileRequest!=tx.profileRead){
        tx.profileRead=-1;
        if(!command(chr,packet,2,r,3000) || !read() || tx.profileRead!=tx.profileRequest)
            return Refresh::Failed;
    }
    return Refresh::Unchanged;
}
#endif

static Refresh connectAndTransfer(const Frame *frame, Xl3Transfer *xl3, uint32_t bw, uint32_t red,
                                  bool forceFull, time_t target, uint32_t started, bool partialOnly = false) {
    const uint16_t mtu = xl3 ? 83 : 247;
    BLE.setMTU(mtu);
    auto scan = BLE.getScan();
    scan.setActiveScan(false);
    scan.onResult(onFound);
    found.store(false);
    // A bound ZKC42V uses a static random address. Fall back to direct
    // connection when the scan callback misses it. Verify the profile
    // capability and signature before issuing any profile change.
    bool randomBoard=false;
#if EINK_S3_WEB
    const BTAddress bound(wantedAddress);
    randomBoard=xl3 && xl3->profileOnly && bound && (bound.data()[5]&0xc0)==0xc0;
#endif
    const unsigned scanMs=randomBoard?9000:22000;
    static std::atomic<unsigned> reports{0}, matchingName{0};
    if(randomBoard){
        reports=0;matchingName=0;
        scan.setFilterDuplicates(false);
        scan.setActiveScan(true);
        scan.onResult([](BLEAdvertisedDevice dev){
            ++reports;
            if(dev.getName().startsWith("ZKC42V"))++matchingName;
            onFound(dev);
        });
    }
    const auto scanStatus=scan.start(scanMs);
    while (!found.load() && millis() - started < scanMs+500) delay(30);
    scan.stop();
    if(randomBoard){
        scan.onResult({});
        scan.setFilterDuplicates(true);
        Serial.printf("XL3_PROBE scan=%s reports=%u zkc42=%u matched=%u\n",
            scanStatus.toString(),reports.load(),matchingName.load(),unsigned(found.load()));
    }
    scan.clearResults();
    if (!found.load()) {
#if EINK_S3_WEB
        if(randomBoard)targetAddress=BTAddress(bound.data(),BTAddress::Random);
        else
#endif
        {
            panelMessage(xl3 ? "XL3_SCAN_TIMEOUT" : "M3_SCAN_TIMEOUT");
            return Refresh::Failed;
        }
    }
    auto client = BLE.createClient();
    const auto connected=client.connect(targetAddress, 12000);
    if(randomBoard)Serial.printf("XL3_PROBE direct=%u type=%u result=%s\n",
        unsigned(!found.load()),unsigned(targetAddress.type()),connected.toString());
    if (!connected) {
        panelMessage(xl3 ? "XL3_CONNECT_FAILED" : "M3_CONNECT_FAILED");
        return Refresh::Failed;
    }
    signalSample.update(client.getRSSI());
    client.setMTU(mtu);
#if EINK_S3_WEB
    // Short-lived overlays need to transfer within their display window.
    if (xl3 && xl3->expires) client.updateConnParams({24, 28, 0, 600});
#endif
    auto service = client.getService(Service);
    auto chr = service ? service.getCharacteristic(Characteristic) : BLERemoteCharacteristic{};
    Refresh result = Refresh::Failed;
    xQueueReset(replies);
    if (chr && chr.canWriteNoResponse() && chr.canNotify() && chr.subscribe(BLESubscription::Notify, onReply)) {
        Serial.printf("%s_CONNECTED mtu=%u\n", xl3 ? "XL3" : "M3", client.getMTU());
#if EINK_S3_WEB
        if (xl3 && xl3->interval) negotiateTransfer(client,xl3->interval);
#endif
#if EINK_S3_WEB
        if(xl3 && xl3->profileOnly)result=profile42(chr,*xl3);
        else if(xl3 && xl3->album)result=albumTransfer(client,chr,*xl3);
        else
#endif
            result = transfer(client, chr, frame, xl3, bw, red, forceFull, target, partialOnly);
#if EINK_S3_WEB
        if (xl3 && xl3->interval && result!=Refresh::Failed && client.isConnected())
            signalSample.update(client.getRSSI());
#endif
    } else {
        panelMessage(xl3 ? "XL3_GATT_FAILED" : "M3_GATT_FAILED");
    }
    client.disconnect();
    return result;
}

BleSignal lastPanelSignal() { return signalSample; }

Refresh applyFrame(const char *address, const Frame &frame, bool forceFull, uint32_t &elapsedMs,
                   time_t target, bool partialOnly) {
    signalSample = {};
#if EINK_S3_WEB
    if (!baseline) return Refresh::Failed;
#endif
    if (partialOnly && (!known || strcmp(baselineAddress, address) || !safePartial(*baseline, frame)))
        return Refresh::Failed;
    const uint32_t started = millis();
    const bool alreadyRunning = BLE.isInitialized();
    if (!alreadyRunning && !BLE.begin("eink-office")) {
        Serial.println("M3_BLE_START_FAILED");
        return Refresh::Failed;
    }
    if (strcmp(baselineAddress, address) != 0) {
        known = false;
        strlcpy(baselineAddress, address, sizeof(baselineAddress));
    }
    wantedAddress = address;
    const auto result = connectAndTransfer(&frame, nullptr, frameCrc(frame.bw.data(), PlaneSize),
                                           frameCrc(frame.red.data(), PlaneSize), forceFull, target, started, partialOnly);
    // Wi-Fi stays up, but return the BLE host heap before a TLS handshake.
    if (!alreadyRunning) BLE.end(false);
    elapsedMs = millis() - started;
    return result;
}

#if EINK_S3_WEB
Refresh repaintLegacy(const char *address) {
    uint32_t elapsed=0;
    if(!known || !baseline || strcmp(baselineAddress,address))return Refresh::Failed;
    return applyFrame(address,*baseline,true,elapsed);
}
#endif

Refresh applyXl3(const char *address, Xl3Transfer &xl3) {
    signalSample = {};
    const uint32_t start = millis();
    if (!BLE.begin("eink-office")) return Refresh::Failed;
    wantedAddress = address;
    const auto result = connectAndTransfer(nullptr, &xl3, xl3.bwCrc, xl3.redCrc, xl3.forceFull, 0, start);
    BLE.end(false);
    return result;
}

namespace {
bool clockCommand(BLERemoteCharacteristic &chr, const uint8_t *packet, size_t length, Reply &reply,
                  unsigned timeout = 2500) {
    reply = {};
    return exchange(chr, packet, length, reply, timeout) && reply.size == 20 && reply.bytes[0]==packet[0] &&
           reply.bytes[1] == 0 && reply.bytes[2] == 1 && !memcmp(reply.bytes+17, "M3C", 3);
}

bool clockQuery(BLERemoteCharacteristic &chr, uint8_t op, Reply &reply) {
    return clockCommand(chr, &op, 1, reply);
}

void clockRefreshStatus(const Reply &reply, TagClockStatus &status) {
    status.flags = reply.bytes[3];
    status.known = status.flags & 1;
    status.refreshMode = reply.bytes[4];
    status.partialCount = read16(reply.bytes+5);
    status.successfulCount = read32(reply.bytes+7);
    status.activeCardCrc = read32(reply.bytes+11);
    status.policyRevision = read16(reply.bytes+15);
}

bool awaitClockCard(BLEClient &client, BLERemoteCharacteristic &chr, TagClockStatus &status,
                    uint32_t crc, uint32_t before) {
    Reply reply{};
    const uint32_t started = millis();
    while (client.isConnected() && millis()-started < 75000) {
        if (clockQuery(chr, 0x55, reply)) {
            clockRefreshStatus(reply, status);
            if ((status.flags & 3) == 1 && status.activeCardCrc == crc && status.successfulCount > before) {
                status.cardApplied = true;
                return true;
            }
        }
        delay(1000);
    }
    return false;
}

bool clockReadSnapshot(BLERemoteCharacteristic &chr, TagClockStatus &status) {
    status.valid = false;
    Reply reply{};
    if (!clockQuery(chr, 0x40, reply)) return false;
    const uint8_t geometry = reply.bytes[3] & 0xf0;
    if (geometry != 0x10 && geometry != 0x20) return false;
    status.width = geometry == 0x10 ? 212 : 250;
    status.height = geometry == 0x10 ? 104 : 122;
    status.known = reply.bytes[3] & 1;
    status.localSeconds = read32(reply.bytes+4);
    status.timeKnown = status.localSeconds != 0xffffffffu;
    status.generation = read32(reply.bytes+8);
    status.displayedMinute = read32(reply.bytes+12);
#if EINK_S3_WEB
    uint8_t style[32];
    for (uint8_t part=0; part<4; ++part) {
        const uint8_t packet[2]{0x4d, part};
        if (!clockCommand(chr,packet,sizeof packet,reply) || reply.bytes[16]!=part ||
            read32(reply.bytes+12)!=status.generation) return false;
        memcpy(style+8*part,reply.bytes+4,8);
    }
    if (style[29]>3 || style[30] || style[31]) return false;
    memcpy(status.style.data(),style,sizeof style);
    status.view = style[29];
    status.styleCrc = frameCrc(style,sizeof style);
    status.digestAvailable=(reply.bytes[3]&8)!=0;
    status.canvasCrc=0;
    if(status.view==2 && status.digestAvailable){
        if(!clockQuery(chr,0x56,reply) || reply.bytes[16]!=1 ||
           read32(reply.bytes+8)!=status.generation ||
           read32(reply.bytes+12)!=(status.width==212?5664u:8144u))return false;
        status.canvasCrc=read32(reply.bytes+4);
    }
#endif
    if (!clockQuery(chr, 0x53, reply) || reply.bytes[16] != 1) return false;
    memcpy(status.policy.data(), reply.bytes+4, status.policy.size());
    // A TLSR tag can have the same geometry. Verify the OM6626 diagnostic
    // signature as well as the capability before exposing vendor waveforms.
    const uint8_t cap=reply.bytes[3]&0xf8;
    status.omProfiles = geometry==0x20 && (cap==0x80 || cap==0x88) &&
        clockQuery(chr,0x46,reply) && !memcmp(reply.bytes+5,"OM26",4);
    status.omInvPass = status.omProfiles && cap==0x88;
    if (!clockQuery(chr, 0x55, reply)) return false;
    clockRefreshStatus(reply, status);
    if (!clockQuery(chr, 0x4c, reply)) return false;
    status.sensorFlags = reply.bytes[3];
    status.batteryMv = read16(reply.bytes+4);
    status.temperature = int8_t(reply.bytes[6]);
    status.failures = reply.bytes[7];
    status.retrySeconds = uint32_t((uint64_t(read32(reply.bytes+8))+999)/1000);
    status.valid = true;
    return true;
}

#if EINK_S3_WEB
// Keep the original snapshot intact on a failed comparison. Never adopt a new
// identity just because a different card appeared between two reads.
bool clockCheckBaseline(BLERemoteCharacteristic &chr, TagClockStatus &status,
                        const ClockIdentity &expected) {
    TagClockStatus fresh;
    if (!clockReadSnapshot(chr,fresh) || fresh.view!=status.view || (fresh.flags & 4) ||
        !(fresh.identity()==expected)) {
        status.protectedCard = true;
        return false;
    }
    status = fresh;
    return true;
}
#endif

#if EINK_S3_WEB
// Change only the view byte. Keep calibration, five original rows and policy.
bool writeCanvas(BLEClient &client,BLERemoteCharacteristic &chr,const TagClockTransfer &tx,TagClockStatus &s) {
    if(!tx.expected || !(s.identity()==*tx.expected) || !s.timeKnown ||
       (s.sensorFlags&24)!=24 || (s.flags&4) || (s.view!=0 && s.view!=2) ||
       tx.card || tx.policy || tx.sync || (tx.restoreClassic && s.view!=2))return false;
    const auto before=s.successfulCount;
    auto target=s.identity();
    auto style=s.style;
    Reply r{};
    uint8_t packet[19]{};
    if(!tx.restoreClassic){
        if(!tx.canvas || tx.canvasBytes!=(s.width==212?5664u:8144u))return false;
        packet[0]=0x50;
        write32(packet+1,frameCrc(tx.canvas,tx.canvasBytes));
        packet[5]=1;
        const bool differential=tx.allowPartial && s.view==2 && (s.sensorFlags&128);
        if(!clockCommand(chr,packet,differential?6:5,r,8000))return false;
        unsigned step=0;
        for(unsigned i=0;i<tx.canvasBytes/16;++i){
            if(tx.progress && i*10>=step*(tx.canvasBytes/16)){
                char message[64];
                snprintf(message,sizeof message,"蓝牙传图 %u%%",step++*10);
                tx.progress(message);
            }
            packet[0]=0x51;packet[1]=uint8_t(i);packet[2]=uint8_t(i>>8);
            memcpy(packet+3,tx.canvas+i*16,16);
            if(!clockCommand(chr,packet,19,r,5000) || read16(r.bytes+4)!=i+1)return false;
        }
        if(tx.progress)tx.progress("传图完成，核对位图校验值");
        if(!clockQuery(chr,0x52,r))return false;
    }
    style[29]=tx.restoreClassic?0:2;
    for(unsigned i=0;i<2;++i){
        packet[0]=0x4e;packet[1]=i;
        memcpy(packet+2,style.data()+16*i,16);
        if(!clockCommand(chr,packet,18,r))return false;
    }
    packet[0]=0x4f;
    target.style=frameCrc(style.data(),32);
    if(target.digestAvailable)target.canvasCrc=tx.restoreClassic?0:frameCrc(tx.canvas,tx.canvasBytes);
    ++target.generation;
    write32(packet+1,target.style);
    if(tx.progress)tx.progress("等待标签刷屏并核对版本");
    if(tx.commitSent)*tx.commitSent=true;
    if(tx.commitAtMs)*tx.commitAtMs=millis();
    if(tx.countBeforeCommit)*tx.countBeforeCommit=before;
    // COMMIT may be applied even if the notification was lost. Never replay it.
    if(!clockCommand(chr,packet,5,r,3000) && r.size==20 && r.bytes[0]==0x4f &&
       r.bytes[1] && r.bytes[2]==1 && !memcmp(r.bytes+17,"M3C",3))return false;
    if(!awaitClockCard(client,chr,s,target.crc,before))return false;
    TagClockStatus fresh;
    if(!clockReadSnapshot(chr,fresh)){
        if(!client.isConnected())return false;
        delay(200);
        if(!clockReadSnapshot(chr,fresh))return false;
    }
    if(!confirmedCanvas(fresh,target,before,tx.restoreClassic))return false;
    s=fresh;
    return true;
}
#endif

bool clockTransfer(BLEClient &client, BLERemoteCharacteristic &chr, const TagClockTransfer &transfer,
                   TagClockStatus &status) {
    if (!clockReadSnapshot(chr, status)) return false;
#if EINK_S3_WEB
    if(transfer.repaintCurrent){
        if(!transfer.expected || !(status.identity()==*transfer.expected) || !status.timeKnown ||
           (status.flags&4) || (status.view==2 && !(status.sensorFlags&32)))return false;
        const auto count=status.successfulCount;
        Reply r{};
        if(transfer.countBeforeCommit)*transfer.countBeforeCommit=count;
        if(!clockQuery(chr,0x45,r))return false;
        if(transfer.commitSent)*transfer.commitSent=true;
        if(!awaitClockCard(client,chr,status,status.activeCardCrc,count))return false;
        TagClockStatus after;
        if(!clockReadSnapshot(chr,after) || !(after.identity()==*transfer.expected) ||
           !after.fullSince(count))return false;
        status=after;
        return true;
    }
    if(transfer.canvas || transfer.restoreClassic)return writeCanvas(client,chr,transfer,status);
    // A device profile may change only the three waveform bits. Recheck
    // the live policy so a stale form cannot undo another client's changes.
    if(transfer.omProfileOnly){
        if(!status.omProfiles || !transfer.policy || transfer.card || transfer.sync) return false;
        auto check=status.policy;
        check[1]=(check[1]&7)|(transfer.policy[1]&0xf8);
        if(memcmp(check.data(),transfer.policy,12))return false;
    }
    const bool update = transfer.card || transfer.policy;
    const bool policyOnlyCanvas = status.view==2 && transfer.policy && !transfer.card &&
                                  (status.sensorFlags&32) && transfer.canvasPolicy;
    if (update && (!transfer.expected || (status.view && !policyOnlyCanvas && !transfer.omProfileOnly) || (status.flags & 4) ||
                   !(status.identity()==*transfer.expected))) {
        status.protectedCard = true;
        return false;
    }
    if ((status.flags & 4) && transfer.sync) return false;
    if (transfer.card && (transfer.cardSize!=(status.width==212 ? 1264u : 1728u) ||
        frameCrc(transfer.card,transfer.cardSize)!=transfer.cardCrc ||
        !transfer.localSeconds || !transfer.localSeconds())) return false;
    ClockIdentity expectedIdentity = status.identity();
#endif
    uint32_t before = status.successfulCount;
    Reply reply{};
    if (transfer.policy && memcmp(transfer.policy, status.policy.data(), 12)) {
        const unsigned profile=transfer.policy[1]>>3;
        if (profile>4 || (profile && !status.omProfiles) || (profile==4 && !status.omInvPass)) return false;
        uint8_t packet[17]{0x54};
        memcpy(packet+1, transfer.policy, 12);
        write32(packet+13, frameCrc(packet+1, 12));
        if (!clockCommand(chr, packet, sizeof(packet), reply, 8000) ||
            !clockQuery(chr, 0x53, reply) || reply.bytes[16] != 1 ||
            memcmp(reply.bytes+4, transfer.policy, 12)) return false;
        memcpy(status.policy.data(), reply.bytes+4, 12);
#if EINK_S3_WEB
        ++expectedIdentity.generation;
        if (!clockCheckBaseline(chr,status,expectedIdentity) ||
            memcmp(status.policy.data(),transfer.policy,12) ||
            (policyOnlyCanvas && !(status.sensorFlags&32))) return false;
#endif
    }
    const bool changedCard = transfer.card && status.activeCardCrc != transfer.cardCrc;
    const bool recoverCard = transfer.card && !changedCard && (status.flags & 3) != 1;
    // A changed card's COMMIT also sets time. Sending SYNC first can start painting the old card.
    if (!changedCard && (transfer.sync || recoverCard) && transfer.localSeconds) {
        const uint32_t sampled = transfer.localSeconds();
        if (sampled) {
            uint8_t packet[5]{0x41};
            write32(packet+1, sampled);
            if (!clockCommand(chr, packet, sizeof(packet), reply, 8000)) return false;
            status.synced = true;
            status.timeKnown = true;
            status.localSeconds = sampled;
            status.flags = reply.bytes[3];
            status.known = status.flags & 1;
        }
    }
    if (!transfer.card) {
        if (status.synced && (status.flags & 3) != 1)
            return awaitClockCard(client, chr, status, status.activeCardCrc, before);
        return true;
    }
    if (status.activeCardCrc == transfer.cardCrc) {
        if ((status.flags & 3) == 1) {
            status.cardApplied = true;
            return true;
        }
        return status.synced && awaitClockCard(client, chr, status, transfer.cardCrc, before);
    }
    const size_t expected = status.width == 212 ? 1264 : 1728;
    if (transfer.cardSize != expected || frameCrc(transfer.card, expected) != transfer.cardCrc) return false;
#if EINK_S3_WEB
    if (!clockCheckBaseline(chr,status,expectedIdentity)) return false;
    before = status.successfulCount;
#endif
    uint8_t packet[18]{0x42};
    write32(packet+1, transfer.cardCrc);
    if (!clockCommand(chr, packet, 5, reply, 8000)) return false;
    for (size_t offset = 0; offset < expected; offset += 16) {
        packet[0] = 0x43;
        packet[1] = offset/16;
        memcpy(packet+2, transfer.card+offset, 16);
        // A lost acknowledgment is recovered by starting a new transaction on the next attempt.
        if (!clockCommand(chr, packet, sizeof(packet), reply)) return false;
#if EINK_S3_WEB
        if (reply.bytes[16] != packet[1]+1) return false;
#endif
    }
    packet[0] = 0x44;
    const uint32_t sampled = transfer.localSeconds ? transfer.localSeconds() : 0;
    if (!sampled) return false;
    write32(packet+1, sampled);
    // COMMIT acknowledges staging. Only successful panel status confirms application.
#if EINK_S3_WEB
    if (transfer.commitSent) *transfer.commitSent=true;
    if (transfer.commitAtMs) *transfer.commitAtMs=millis();
    if (transfer.countBeforeCommit) *transfer.countBeforeCommit=before;
#endif
    unsigned commitSize=5;
#if EINK_S3_WEB
    if(transfer.allowPartial && (status.sensorFlags&128)){packet[5]=1;commitSize=6;}
#endif
    clockCommand(chr, packet, commitSize, reply, 8000);
    const bool applied = awaitClockCard(client, chr, status, transfer.cardCrc, before);
    if (applied) {
#if EINK_S3_WEB
        ++expectedIdentity.generation;
        expectedIdentity.crc = transfer.cardCrc;
        status.cardApplied = false;
        // A missing post-refresh reply can be retried without another upload.
        // An actual identity mismatch is final, even if the link remains up.
        TagClockStatus finalStatus;
        if (!clockReadSnapshot(chr,finalStatus)) {
            if (!client.isConnected()) return false;
            delay(250);
            if (!clockReadSnapshot(chr,finalStatus)) return false;
        }
        if (finalStatus.view || (finalStatus.flags&7)!=1 ||
            !(finalStatus.identity()==expectedIdentity) || finalStatus.successfulCount<=before) {
            status.protectedCard=true;
            return false;
        }
        status=finalStatus;
        status.cardApplied = true;
#else
        status.timeKnown = true;
        status.localSeconds = sampled;
#endif
        status.synced = true;
    }
    return applied;
}
}

bool exchangeTagClock(const char *address, const TagClockTransfer &transfer, TagClockStatus &status) {
    status = {};
    signalSample = {};
    if (!BLE.begin("eink-office")) return false;
    wantedAddress = address;
    BLE.setMTU(23);
    auto scan = BLE.getScan();
    scan.setActiveScan(false);
    scan.onResult(onFound);
    found.store(false);
    const uint32_t started = millis();
    scan.start(22000);
    while (!found.load() && millis()-started < 22500) delay(30);
    scan.stop();
    scan.clearResults();
    bool ok = false;
    if (found.load()) {
        auto client = BLE.createClient();
        if (client.connect(targetAddress, 20000)) {
            signalSample.update(client.getRSSI());
            auto service = client.getService(Service);
            auto chr = service ? service.getCharacteristic(Characteristic) : BLERemoteCharacteristic{};
            xQueueReset(replies);
            if (chr && chr.canWriteNoResponse() && chr.canNotify() && chr.subscribe(BLESubscription::Notify, onReply)) {
#if EINK_S3_WEB
                if(transfer.canvas || transfer.card) negotiateTransfer(client,transfer.interval);
#endif
                ok = clockTransfer(client, chr, transfer, status);
                // A verified S3 COMMIT already ends with a full sensor and identity read.
                if (status.valid
#if EINK_S3_WEB
                    && !(ok && (transfer.canvas || transfer.restoreClassic || transfer.repaintCurrent ||
                               (!transfer.sync && !transfer.card && !transfer.policy) || (status.cardApplied && transfer.commitSent && *transfer.commitSent)))
#endif
                ) {
                    // Sample the final time, sensors, policy revision and successful counters after mutations.
                    TagClockStatus finalStatus = status;
                    if (clockReadSnapshot(chr, finalStatus)) {
#if EINK_S3_WEB
                        if ((transfer.card || transfer.policy) &&
                            (!(status.identity()==finalStatus.identity()) || (finalStatus.flags & 4) ||
                             (status.cardApplied && (finalStatus.flags & 3)!=1))) {
                            ok = false;
                            finalStatus.cardApplied = false;
                            finalStatus.protectedCard = true;
                        }
#endif
                        status = finalStatus;
                    }
                    else { status.valid = false; ok = false; }
                }
            }
            client.disconnect();
        }
    }
    BLE.end(false);
    return ok;
}

#if EINK_S3_WEB
void scanEinkDisplays(JsonArray output, void (*sample)(const char*,int), bool active) {
    if (!BLE.begin("eink-office")) return;
    auto scan = BLE.getScan();
    scan.setActiveScan(active);
    scan.onResult({});
    auto results = scan.startBlocking(4200);
    for (const auto &device : results) {
        // Bound devices can omit the name/service in passive advertisements.
        const String address=device.getAddress().toString();
        sample(address.c_str(),device.getRSSI());
        if (!active || output.size()>=16) continue;
        const auto name = device.getName();
        if (!name.startsWith("M3-EPD") && !name.startsWith("M3-CLK") &&
            !name.startsWith("ZKC21V") && !name.startsWith("ZKC42V") && !name.startsWith("XL3N-EPD") &&
            !device.isAdvertisingService(Service)) continue;
        auto row = output.add<JsonObject>();
        row["name"] = name;
        row["address"] = address;
        row["rssi"] = device.getRSSI();
    }
    scan.clearResults();
    BLE.end(false);
}
#endif
