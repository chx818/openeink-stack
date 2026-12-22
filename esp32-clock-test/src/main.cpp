#include <Arduino.h>
#include <BLE.h>
#include <freertos/queue.h>
#include <sys/time.h>
#include <time.h>

// Development prototype: serial time is UTC epoch; display uses UTC+8.
static const char *TARGET = "AA:BB:CC:DD:EE:FF"; // Replace with your M3 BLE MAC address
static const BLEUUID SVC("f000fff0-0451-4000-b000-000000000000");
static const BLEUUID CHR("f000fff1-0451-4000-b000-000000000000");
static const size_t PLANE_SIZE = 2756;
static const uint8_t segments[10] = {0x3f,0x06,0x5b,0x4f,0x66,0x6d,0x7d,0x07,0x7f,0x6f};
static uint8_t bw[PLANE_SIZE];
static uint8_t previousBw[PLANE_SIZE];
static uint8_t zeroRed[PLANE_SIZE];
static bool baselineValid = false;
static uint32_t baselineRevision = 0;
static uint16_t nextTxid = 1;
struct Ack { uint8_t data[20]; uint8_t len; };
static QueueHandle_t acks;
static BLEClient client;
static BTAddress address;
static volatile bool found = false;
static bool clockSet = false;
static bool scanning = false;
static unsigned long scanStarted = 0, nextTry = 0;
static long lastDisplayedMinute = -1;
static long lastFullPeriod = -1;
static char line[40];
static size_t lineLength = 0;

void notification(BLERemoteCharacteristic &, const uint8_t *data, size_t len, BLESubscription) {
  Ack a = {}; a.len = len <= sizeof(a.data) ? len : 0;
  if (a.len) memcpy(a.data, data, a.len);
  xQueueSend(acks, &a, 0);
}
void onFound(BLEAdvertisedDevice dev) {
  if (!dev.getAddress().toString().equalsIgnoreCase(TARGET)) return;
  address = dev.getAddress(); found = true;
  BLE.getScan().stop();
}
uint16_t u16(const uint8_t *p) { return uint16_t(p[0]) | uint16_t(p[1]) << 8; }
uint32_t u32(const uint8_t *p) { return uint32_t(u16(p)) | uint32_t(u16(p+2)) << 16; }
void put16(uint8_t *p, uint16_t v) { p[0]=v; p[1]=v>>8; }
void put32(uint8_t *p, uint32_t v) { put16(p,v); put16(p+2,v>>16); }
uint32_t crc32(const uint8_t *p, size_t n) {
  uint32_t c=0xffffffff;
  while(n--) { c ^= *p++; for(int i=0;i<8;i++) c=(c>>1) ^ (0xedb88320u & (0u-(c&1))); }
  return ~c;
}
bool command(BLERemoteCharacteristic &chr, const uint8_t *buf, size_t n, unsigned timeout, Ack &a) {
  if (uxQueueMessagesWaiting(acks)) { Serial.println("ERROR unexpected ACK"); return false; }
  BTStatus result = chr.writeValue(buf, n, chr.canWrite());
  if (!result) { Serial.printf("ERROR write %02x %s\n", buf[0], result.toString()); return false; }
  if (xQueueReceive(acks, &a, pdMS_TO_TICKS(timeout)) != pdTRUE) { Serial.printf("ERROR timeout %02x\n", buf[0]); return false; }
  if (a.len < 2 || a.data[0] != buf[0] || a.data[1]) { Serial.printf("ERROR ack %02x %02x len=%u\n", a.data[0], a.data[1], a.len); return false; }
  return true;
}
void black(int x, int y) {
  if (x < 0 || x >= 212 || y < 0 || y >= 104) return;
  x = 211 - x;
  size_t bit = size_t(211-x)*104 + y;
  bw[bit/8] &= ~(0x80 >> (bit%8));
}
void rect(int x, int y, int w, int h) {
  for (int a=x; a<x+w; ++a) for (int b=y; b<y+h; ++b) black(a,b);
}
void digit(int x, int y, int value) {
  const uint8_t s=segments[value];
  if (s&1) rect(x+5,y,26,5);
  if (s&2) rect(x+31,y+5,5,26);
  if (s&4) rect(x+31,y+36,5,26);
  if (s&8) rect(x+5,y+62,26,5);
  if (s&16) rect(x,y+36,5,26);
  if (s&32) rect(x,y+5,5,26);
  if (s&64) rect(x+5,y+31,26,5);
}
void makeFrame(time_t t) {
  memset(bw, 0xff, sizeof(bw));
  t += 8*3600; struct tm ti; gmtime_r(&t,&ti);
  digit(14,18,ti.tm_hour/10); digit(54,18,ti.tm_hour%10);
  rect(102,36,7,7); rect(102,61,7,7);
  digit(121,18,ti.tm_min/10); digit(161,18,ti.tm_min%10);
  Serial.printf("FRAME %02d:%02d\n",ti.tm_hour,ti.tm_min);
}
bool transmit(BLERemoteCharacteristic &chr, bool scheduledFull, bool &usedFull, time_t frameMinute) {
  Ack caps={}, status={}, a={};
  uint8_t cmd=0x30;
  if (!command(chr,&cmd,1,12000,caps) || caps.len!=20 || caps.data[2]!=1 || caps.data[4]!=1 || u16(caps.data+6)!=104 || u16(caps.data+8)!=212) {
    Serial.println("ERROR incompatible protocol or panel"); return false;
  }
  cmd=0x31;
  if (!command(chr,&cmd,1,12000,status) || status.len!=20 || status.data[2]!=0 || u32(status.data+4)!=u32(caps.data+12)) {
    Serial.println("ERROR invalid status or active transaction"); return false;
  }
  uint32_t revision=u32(caps.data+12);
  bool valid=baselineValid && (caps.data[5]&4) && baselineRevision==revision &&
             u32(caps.data+16)==crc32(previousBw,PLANE_SIZE) && u32(status.data+8)==crc32(zeroRed,PLANE_SIZE);
  usedFull=scheduledFull || !valid;
  if (!usedFull && !(caps.data[5]&1)) { Serial.println("ERROR partial unsupported"); return false; }
  if (revision==0xffffffff) { Serial.println("ERROR revision exhausted"); return false; }
  uint16_t txid=nextTxid++;
  if (!nextTxid) nextTxid=1;
  if (!txid || txid==u16(status.data+18)) { txid=nextTxid++; if(!nextTxid) nextTxid=1; }
  Serial.printf("REFRESH MODE %s revision=%lu\n",usedFull ? "FULL" : "PARTIAL",revision);
  uint8_t begin[16]={0x32,uint8_t(usedFull ? 0 : 1)};
  put16(begin+2,txid); put32(begin+4,revision); put32(begin+8,crc32(bw,PLANE_SIZE)); put32(begin+12,crc32(zeroRed,PLANE_SIZE));
  if(!command(chr,begin,sizeof(begin),12000,a) || a.len!=8 || u16(a.data+2)!=txid || u16(a.data+4)!=0) return false;
  uint8_t pkt[20]; pkt[0]=0x33; put16(pkt+1,txid);
  size_t block=min(size_t(caps.data[10]),size_t(usedFull ? 7 : 4));
  if(!block) { Serial.println("ERROR zero block size"); return false; }
  for(size_t off=0;off<PLANE_SIZE;off+=block) {
    size_t n=min(block,PLANE_SIZE-off); put16(pkt+3,off); pkt[5]=n;
    size_t pos=6;
    if(!usedFull) { memcpy(pkt+pos,previousBw+off,n); pos+=n; }
    memcpy(pkt+pos,bw+off,n); pos+=n;
    memcpy(pkt+pos,zeroRed+off,n); pos+=n;
    if(!command(chr,pkt,pos,12000,a) || a.len!=8 || u16(a.data+2)!=txid || u16(a.data+4)!=off+n) {
      uint8_t abort[]={0x35, uint8_t(txid), uint8_t(txid>>8)}; command(chr,abort,3,3000,a); return false;
    }
  }
  uint8_t commit[]={0x34,uint8_t(txid),uint8_t(txid>>8)};
  // Do not display an obsolete minute if transfer straddled the boundary.
  if (time(nullptr)/60 != frameMinute) {
    uint8_t abort[]={0x35,uint8_t(txid),uint8_t(txid>>8)};
    command(chr,abort,3,3000,a);
    Serial.println("STALE FRAME discarded; retry with current time");
    return false;
  }
  if(!command(chr,commit,3,45000,a) || a.len!=6 || u32(a.data+2)!=revision+1) {
    baselineValid=false; Serial.println("ERROR commit unconfirmed; next attempt uses full refresh"); return false;
  }
  memcpy(previousBw,bw,PLANE_SIZE); baselineRevision=revision+1; baselineValid=true;
  return true;
}
void setup() {
  Serial.begin(115200); delay(1500);
  acks=xQueueCreate(8,sizeof(Ack));
  BTStatus s=BLE.begin("m3-clock");
  if(!s) { Serial.printf("BLE ERROR %s\n",s.toString()); return; }
  BLEScan scan=BLE.getScan(); scan.setActiveScan(true); scan.onResult(onFound);
  Serial.println("CLOCK READY: set time using T<UTC epoch seconds> newline");
}
void loop() {
  while(Serial.available()) {
    char c=Serial.read();
    if(c=='\n') {
      line[lineLength]=0;
      if(line[0]=='T') {
        char *end; long epoch=strtol(line+1,&end,10);
        if(*end=='\0' && epoch>=1700000000L) {
          timeval tv={epoch,0}; settimeofday(&tv,nullptr); clockSet=true;
          lastDisplayedMinute=-1; lastFullPeriod=-1; nextTry=0; Serial.printf("TIME SET %ld\n",epoch);
        } else Serial.println("ERROR invalid time");
      }
      lineLength=0;
    } else if(c!='\r' && lineLength<sizeof(line)-1) line[lineLength++]=c;
  }
  time_t now=time(nullptr);
  if(clockSet && !scanning && !found && now/60 != lastDisplayedMinute && int32_t(millis()-nextTry)>=0) {
    xQueueReset(acks); Serial.println("SCANNING M3");
    BTStatus s=BLE.getScan().start(0);
    if(s) { scanning=true; scanStarted=millis(); }
    else { Serial.printf("SCAN ERROR %s\n",s.toString()); nextTry=millis()+15000; }
  }
  if(scanning && !found && millis()-scanStarted>15000) {
    BLE.getScan().stop(); scanning=false; nextTry=millis()+15000; Serial.println("SCAN TIMEOUT");
  }
  if(found) {
    found=false; scanning=false; unsigned long started=millis();
    client=BLE.createClient(); BTStatus s=client.connect(address,10000); bool ok=false;
    if(!s) Serial.printf("CONNECT ERROR %s\n",s.toString());
    else if(!client.discoverServices()) Serial.println("DISCOVERY ERROR");
    else {
      BLERemoteService svc=client.getService(SVC);
      BLERemoteCharacteristic chr=svc ? svc.getCharacteristic(CHR) : BLERemoteCharacteristic();
      if(!chr || !chr.canNotify() || (!chr.canWrite() && !chr.canWriteNoResponse())) Serial.println("CHAR ERROR");
      else if(!chr.subscribe(BLESubscription::Notify,notification)) Serial.println("SUBSCRIBE ERROR");
      else {
        time_t frameTime=time(nullptr); makeFrame(frameTime);
        bool full = false;
        ok=transmit(chr, lastFullPeriod != frameTime/21600, full, frameTime/60);
        if(ok) { lastDisplayedMinute=frameTime/60; if(full) lastFullPeriod=frameTime/21600; Serial.printf("UPDATE OK ms=%lu heap=%lu\n",millis()-started,ESP.getFreeHeap()); }
        else Serial.println("UPDATE FAILED");
      }
    }
    if(client && client.isConnected()) client.disconnect();
    if(!ok) nextTry=millis()+15000;
  }
  delay(50);
}
