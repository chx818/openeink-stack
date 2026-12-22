#include <Arduino.h>
#include <Adafruit_GFX.h>
#include <initializer_list>
#include "b72_waveform.h"

// HS_EL5102_1M_55_02. CC2640 nRST is held at GND (separate from EPD RST).
constexpr int CS=5, DC=17, RST=16, BUSY=4, CK=18, DATA_PIN=23;
constexpr int W=104, H=212, N=W/8*H;
bool busReleased=false;

void driveBus() {
  // Preload idle levels before enabling outputs, avoiding CS/RST glitches.
  digitalWrite(CS,HIGH); digitalWrite(DC,HIGH); digitalWrite(RST,HIGH);
  digitalWrite(CK,LOW); digitalWrite(DATA_PIN,LOW);
  for(int pin:{CS,DC,RST,CK,DATA_PIN}) pinMode(pin,OUTPUT);
  pinMode(BUSY,INPUT);
  digitalWrite(CS,HIGH); digitalWrite(CK,LOW); digitalWrite(RST,HIGH);
  busReleased=false;
}

void releaseBus() {
  // Keep the wired 3.3V supply as-is; release only the six signal pins.
  for(int pin:{CS,DC,RST,CK,DATA_PIN,BUSY}) pinMode(pin,INPUT);
  busReleased=true;
  Serial.println("[RELEASED] All six EPD signal pins are high impedance; supply unchanged.");
}

class PanelCanvas : public Adafruit_GFX {
 public:
  uint8_t black[N], red[N];
  PanelCanvas() : Adafruit_GFX(W,H) {}
  void clear() { memset(black,0xFF,N); memset(red,0,N); }
  void drawPixel(int16_t x,int16_t y,uint16_t color) override {
    if (x<0 || y<0 || x>=width() || y>=height()) return;
    int16_t t;
    switch(getRotation()) {
      case 1: t=x; x=W-1-y; y=t; break;
      case 2: x=W-1-x; y=H-1-y; break;
      case 3: t=x; x=y; y=H-1-t; break;
    }
    const int i=y*(W/8)+x/8;
    const uint8_t mask=0x80>>(x&7);
    black[i]|=mask; red[i]&=~mask;
    if (color==0) black[i]&=~mask;
    if (color==2) red[i]|=mask;
  }
} canvas;

void writeByte(uint8_t b) {
  for (int i=7;i>=0;--i) {
    digitalWrite(DATA_PIN,(b>>i)&1); delayMicroseconds(2);
    digitalWrite(CK,HIGH); delayMicroseconds(2); digitalWrite(CK,LOW);
  }
}
uint8_t readByte() {
  uint8_t b=0;
  for (int i=7;i>=0;--i) {
    digitalWrite(CK,HIGH); delayMicroseconds(2);
    if (digitalRead(DATA_PIN)) b|=1<<i;
    digitalWrite(CK,LOW); delayMicroseconds(2);
  }
  return b;
}
void cmd(uint8_t c,std::initializer_list<uint8_t> params={}) {
  digitalWrite(DC,LOW); digitalWrite(CS,LOW); delayMicroseconds(2);
  writeByte(c); digitalWrite(DC,HIGH);
  for (auto b:params) writeByte(b);
  delayMicroseconds(2); digitalWrite(CS,HIGH);
}
void writeData(const uint8_t* data,size_t size) {
  digitalWrite(DC,HIGH); digitalWrite(CS,LOW); delayMicroseconds(2);
  for (size_t i=0;i<size;++i) { writeByte(data[i]); if ((i&255)==255) yield(); }
  digitalWrite(CS,HIGH);
}
void readReg(uint8_t c,uint8_t* data,size_t size) {
  digitalWrite(DC,LOW); digitalWrite(CS,LOW); delayMicroseconds(2); writeByte(c);
  // Release DATA_PIN once for the whole read; never drive against the IC between bytes.
  pinMode(DATA_PIN,INPUT); digitalWrite(DC,HIGH); delayMicroseconds(5);
  for (size_t i=0;i<size;++i) data[i]=readByte();
  digitalWrite(CS,HIGH); delayMicroseconds(2); pinMode(DATA_PIN,OUTPUT);
}
uint8_t status(const char* tag) {
  uint8_t v; readReg(0x2F,&v,1);
  Serial.printf("[STATUS %s] raw=%02X chip_bits=%u busy=%u reserved=%02X\n",
                tag,v,v&3,(v>>2)&1,v&0xC8);
  return v; // HV/VCI flags are valid ONLY after explicit 0x14/0x15 detection.
}
bool waitIdle(const char* tag,uint32_t timeout) {
  const uint32_t start=millis(); uint32_t report=start; bool sawBusy=false;
  do {
    const bool busy=digitalRead(BUSY)==HIGH; sawBusy|=busy;
    // Observe launch time instead of treating initially LOW BUSY as instant success.
    if (!busy && (sawBusy || millis()-start>=20)) {
      Serial.printf("[WAIT %s] idle after %lums; busy_seen=%u\n",tag,millis()-start,sawBusy);
      return true;
    }
    if (millis()-report>=5000) {
      Serial.printf("[WAIT %s] still BUSY at %lums\n",tag,millis()-start); report=millis();
    }
    delay(1);
  } while(millis()-start<timeout);
  Serial.printf("[FAIL %s] BUSY timeout after %lums; aborting sequence\n",tag,millis()-start);
  return false;
}
void resetPanel() {
  if(busReleased) driveBus();
  digitalWrite(CS,HIGH); digitalWrite(CK,LOW);
  digitalWrite(RST,HIGH); delay(20); digitalWrite(RST,LOW); delay(2);
  digitalWrite(RST,HIGH); delay(20);
}
void abortPanel() {
  resetPanel();
  Serial.println("[ABORT] Panel reset; no further test commands sent.");
  releaseBus();
}
bool beginPanel() {
  resetPanel(); if (!waitIdle("hardware reset",1500)) return false;
  cmd(0x12); if (!waitIdle("software reset",1500)) return false;
  delay(10); // SSD1675B operation flow specifies 10ms after software reset.
  const uint8_t v=status("reset; HV/VCI flags not valid yet");
  if (v==0xFF || (v&3)!=1) {
    Serial.println("[FAIL] No credible SSD1675-family response. Check CC2640 nRST and SPI.");
    return false;
  }
  return true;
}
void window() { cmd(0x11,{3}); cmd(0x44,{0,0x0C}); cmd(0x45,{0,0,0xD3,0}); }
void cursor() { cmd(0x4E,{0}); cmd(0x4F,{0,0}); }
bool testRAM() {
  uint8_t expected[32],actual[33]; window();
  for(uint8_t plane=0;plane<2;++plane) for(uint8_t pass=0;pass<2;++pass) {
    for(size_t i=0;i<sizeof(expected);++i) expected[i]=uint8_t((i*73+0xA5)^(pass?0xFF:0)^(plane*0x33));
    cursor(); cmd(plane?0x26:0x24); writeData(expected,sizeof(expected));
    cursor(); cmd(0x41,{plane}); readReg(0x27,actual,sizeof(actual)); // First byte is dummy.
    if(memcmp(expected,actual+1,sizeof(expected))) {
      Serial.printf("[FAIL RAM] plane=%u pass=%u expected/actual:",plane,pass);
      for(size_t i=0;i<sizeof(expected);++i) Serial.printf(" %02X/%02X",expected[i],actual[i+1]);
      Serial.println(); return false;
    }
  }
  Serial.println("[PASS RAM] both planes, two different 32-byte patterns each"); return true;
}
void testConnection() {
  Serial.println("\n=== Digital connection test; no analog startup ===");
  digitalWrite(CS,HIGH); digitalWrite(CK,LOW);
  // With CS inactive the display must not drive SDA. These are controls,
  // not a continuity test or evidence that any particular wire is open.
  pinMode(DATA_PIN,INPUT_PULLUP); delay(2);
  const uint8_t pulledUp=readByte();
  pinMode(DATA_PIN,INPUT_PULLDOWN); delay(2);
  const uint8_t pulledDown=readByte();
  pinMode(DATA_PIN,OUTPUT);
  Serial.printf("[CONTROL CS inactive] pull-up=%02X pull-down=%02X\n",pulledUp,pulledDown);
  // This disconnected control deliberately does not gate reads on BUSY:
  // without a panel BUSY can float. No analog activation is issued.
  resetPanel(); cmd(0x12); delay(20);
  status("connection probe; raw only");
  const bool responded=testRAM();
  Serial.println(responded ? "[CONNECTION] Changing RAM patterns read back correctly."
                          : "[CONNECTION] Screen response not established.");
  releaseBus();
  Serial.println("=== CONNECTION TEST DONE ===");
}
void configurePanel() {
  // DKE reference sequence, with 212 actual gate lines (0xD3+1).
  cmd(0x74,{0x54}); cmd(0x7E,{0x3B}); cmd(0x01,{0xD3,0,0});
  window(); cmd(0x3C,{1}); cmd(0x18,{0x80});
}
bool activate(uint8_t stages,const char* tag,uint32_t timeout) {
  cmd(0x22,{stages}); cmd(0x20); return waitIdle(tag,timeout);
}
bool loadOTP() {
  if(!activate(0xB1,"temperature + OTP LUT",2000)) return false;
  uint8_t t[2]; readReg(0x1B,t,2);
  const int16_t raw=int16_t(uint16_t(t[0])<<8|t[1]);
  const float temperature=raw/256.0;
  Serial.printf("[TEMP] raw=%02X %02X value=%.2fC\n",t[0],t[1],temperature);
  if(temperature<0 || temperature>40) {
    Serial.println("[FAIL TEMP] Outside this panel's operating range; stopping before analog startup.");
    return false;
  }
  return true;
}
void diagnose() {
  Serial.println("\n=== M3N diagnostic v2 ===");
  if(!beginPanel() || !testRAM()) { abortPanel(); return; }
  configurePanel();
  if(!loadOTP() || !activate(0xC0,"analog ON",2000)) { abortPanel(); return; }
  cmd(0x15,{4}); // Explicit VCI detection at 2.3V.
  if(!waitIdle("VCI detection",500)) { abortPanel(); return; }
  const uint8_t vci=status("after VCI detection");
  cmd(0x14,{0});
  if(!waitIdle("HV detection",500)) { abortPanel(); return; }
  const uint8_t hv=status("after HV detection");
  Serial.printf("[DETECT] VCI=%s HV=%s (after explicit detection only)\n",
                (vci&0x10)?"LOW":"OK",(hv&0x20)?"NOT_READY":"READY");
  if(!activate(3,"analog + clock OFF",2000)) { abortPanel(); return; }
  Serial.println("=== DIAG DONE; analog OFF ===");
}
void isolateInit() {
  Serial.println("\n=== INIT isolation (reset between cases) ===");
  for (uint8_t test=0;test<7;++test) {
    Serial.printf("\n[CASE %u] 0=baseline 1=74 2=7E 3=01 4=3C 5=all 6=window\n",test);
    if(!beginPanel()) { abortPanel(); return; }
    if(test==1 || test==5) cmd(0x74,{0x54});
    if(test==2 || test==5) cmd(0x7E,{0x3B});
    if(test==3 || test==5) cmd(0x01,{0xD3,0,0});
    if(test==4 || test==5) cmd(0x3C,{1});
    if(test==5 || test==6) window();
    cmd(0x18,{0x80});
    if(!loadOTP()) { abortPanel(); continue; }
    if(!activate(0xC0,"isolation analog ON",2000)) { abortPanel(); continue; }
    cmd(0x14,{0});
    if(!waitIdle("isolation HV detection",500)) { abortPanel(); continue; }
    status("isolation detected HV");
    if(!activate(3,"isolation OFF",2000)) abortPanel();
  }
  resetPanel();
  Serial.println("=== ISOLATION DONE ===");
}
void recoverPower() {
  Serial.println("\n=== Power recovery cases ===");
  for(uint8_t test=0;test<4;++test) {
    Serial.printf("[POWER CASE %u] 0=no OTP 1=long reset 2=POR booster settings 3=explicit OFF first\n",test);
    if(test==1) {
      digitalWrite(RST,LOW); delay(1000); digitalWrite(RST,HIGH); delay(200);
    }
    if(!beginPanel()) { abortPanel(); return; }
    if(test==3 && !activate(3,"recovery OFF",1500)) { abortPanel(); continue; }
    if(test==2) {
      cmd(0x0C,{0x8B,0x9C,0x96,0x0F});
      cmd(0x03,{0x17}); cmd(0x04,{0x41,0xA8,0x32});
    }
    if(test && !loadOTP()) { abortPanel(); continue; }
    if(!activate(0xC0,"recovery analog ON",4000)) { abortPanel(); continue; }
    cmd(0x14,{0});
    if(!waitIdle("recovery HV",500)) { abortPanel(); continue; }
    status("recovery HV result");
    if(!activate(3,"recovery OFF",1500)) abortPanel();
  }
  resetPanel(); Serial.println("=== POWER CASES DONE ===");
}
void referencePowerTest() {
  Serial.println("\n=== Reference power parameters ===");
  if(!beginPanel() || !testRAM()) { abortPanel(); return; }
  configurePanel();
  if(!loadOTP()) { abortPanel(); return; }
  uint8_t displayOptions[11],userId[10];
  readReg(0x2D,displayOptions,sizeof(displayOptions));
  readReg(0x2E,userId,sizeof(userId));
  Serial.print("[OTP display options]");
  for(auto value:displayOptions) Serial.printf(" %02X",value);
  Serial.print("\n[OTP user ID]");
  for(auto value:userId) Serial.printf(" %02X",value);
  Serial.println();
  if(!activate(0x80,"clock only",1000)) { abortPanel(); return; }
  // ihopebleepd black/white profile voltage and frame parameters.
  // No OTP programming commands are used.
  cmd(0x2C,{0x5A});
  cmd(0x03,{0x15});
  cmd(0x04,{0x41,0xA8,0x32});
  cmd(0x3A,{0x30}); cmd(0x3B,{0x0A});
  cmd(0x0C,{0x8B,0x9C,0x96,0x0F});
  delay(100);
  if(!activate(0xC0,"explicit reference analog ON",3000)) { abortPanel(); return; }
  cmd(0x15,{4});
  if(!waitIdle("reference VCI detection",500)) { abortPanel(); return; }
  const uint8_t vci=status("reference VCI");
  cmd(0x14,{0});
  if(!waitIdle("reference HV detection",500)) { abortPanel(); return; }
  const uint8_t hv=status("reference HV");
  Serial.printf("[REFERENCE DETECT] VCI=%s HV=%s\n",
                (vci&0x10)?"LOW":"OK",(hv&0x20)?"NOT_READY":"READY");
  if(!activate(3,"reference power OFF",2000)) { abortPanel(); return; }
  Serial.println("=== REFERENCE POWER DONE ===");
}
void strictPowerTest() {
  Serial.println("\n=== Native documented startup timing and VCOM control ===");
  if(!beginPanel() || !testRAM()) { abortPanel(); return; }
  configurePanel();
  if(!loadOTP()) { abortPanel(); return; }
  // SSD1675B command table: VCOM glitch control bytes should be 04 63.
  // Explicitly restore documented soft-start defaults after loading OTP.
  // This test only enables analog power; it does not start panel scanning.
  cmd(0x2B,{0x04,0x63});
  cmd(0x0C,{0x8B,0x9C,0x96,0x0F});
  delay(100);
  if(!activate(0xC0,"strict analog ON",3000)) { abortPanel(); return; }
  cmd(0x14,{0});
  if(!waitIdle("strict HV detection",500)) { abortPanel(); return; }
  const uint8_t result=status("strict explicit HV detection");
  Serial.printf("[STRICT HV] %s\n",(result&0x20)?"NOT_READY":"READY");
  if(!activate(3,"strict power OFF",2000)) { abortPanel(); return; }
  releaseBus();
  Serial.println("=== STRICT POWER DONE ===");
}
void testB72Profile() {
  Serial.println("\n=== B72 compatibility experiment; panel identity unconfirmed ===");
  if(!beginPanel()) { abortPanel(); return; }
  // GxEPD2_213_B72::_InitDisplay + _Init_Full; no OTP LUT selection.
  cmd(0x74,{0x54}); cmd(0x7E,{0x3B});
  cmd(0x01,{0xF9,0,0}); cmd(0x3C,{0x03}); cmd(0x2C,{0x70});
  cmd(0x03,{0x15}); cmd(0x04,{0x41,0xA8,0x32});
  cmd(0x3A,{0x30}); cmd(0x3B,{0x0A});
  cmd(0x11,{3}); cmd(0x44,{0,15}); cmd(0x45,{0,0,249,0}); cursor();
  cmd(0x32); writeData(B72_FULL_LUT,sizeof(B72_FULL_LUT));
  if(!activate(0xC0,"B72 power ON",3000)) { abortPanel(); return; }
  static uint8_t frame[4000];
  for(int y=0;y<250;++y) for(int xByte=0;xByte<16;++xByte)
    frame[y*16+xByte]=((y/16+xByte)&1)?0x00:0xFF;
  cursor(); cmd(0x24); writeData(frame,sizeof(frame));
  memset(frame,0xFF,sizeof(frame));
  cursor(); cmd(0x26); writeData(frame,sizeof(frame));
  if(!activate(0xC4,"B72 full update",10000)) { abortPanel(); return; }
  if(!activate(0xC3,"B72 power OFF",2000)) { abortPanel(); return; }
  cmd(0x10,{1});
  Serial.println("=== B72 TEST DONE; inspect checkerboard visually ===");
}
void testWaveshareV2() {
  Serial.println("\n=== Waveshare epd2in13_V2 full-update comparison ===");
  digitalWrite(RST,HIGH); delay(200); digitalWrite(RST,LOW); delay(10);
  digitalWrite(RST,HIGH); delay(200);
  if(!waitIdle("V2 hardware reset",1500)) { abortPanel(); return; }
  cmd(0x12);
  if(!waitIdle("V2 software reset",1500)) { abortPanel(); return; }
  // Upstream FULL path, original 128-byte-aligned x 250 memory geometry.
  // Purpose: reproduce the forum's working but distorted black/white demo.
  cmd(0x74,{0x54}); cmd(0x7E,{0x3B}); cmd(0x01,{0xF9,0,0});
  cmd(0x11,{1}); cmd(0x44,{0,15}); cmd(0x45,{249,0,0,0});
  cmd(0x3C,{3}); cmd(0x2C,{0x55}); cmd(0x03,{0x15});
  cmd(0x04,{0x41,0xA8,0x32}); cmd(0x3A,{0x30}); cmd(0x3B,{0x0A});
  // Upstream V2 first 70 LUT bytes are identical to B72_FULL_LUT.
  cmd(0x32); writeData(B72_FULL_LUT,sizeof(B72_FULL_LUT));
  cmd(0x4E,{0}); cmd(0x4F,{249,0});
  if(!waitIdle("V2 initialized",1500)) { abortPanel(); return; }
  static uint8_t frame[4000];
  for(int y=0;y<250;++y) for(int x=0;x<16;++x)
    frame[y*16+x]=((y/16+x)&1)?0x00:0xFF;
  cmd(0x24); writeData(frame,sizeof(frame));
  if(!activate(0xC7,"V2 direct full update",15000)) { abortPanel(); return; }
  cmd(0x10,{1});
  Serial.println("=== WAVESHARE V2 DONE; inspect checkerboard visually ===");
}
void makeImage() {
  canvas.clear(); canvas.setRotation(1); canvas.drawRect(0,0,212,104,0);
  canvas.setTextColor(0); canvas.setTextSize(2);
  canvas.setCursor(8,8); canvas.print("ESP32 / M3N");
  canvas.setCursor(8,32); canvas.print("212 x 104");
  canvas.setTextSize(1); canvas.setCursor(8,58); canvas.print("HS_EL5102_1M_55_02");
  canvas.fillRect(8,76,142,20,2); canvas.setTextColor(1);
  canvas.setCursor(17,82); canvas.print("BLACK / WHITE / RED");
  for(int y=60;y<96;y+=6) for(int x=166;x<202;x+=6)
    if(((x-166)/6+(y-60)/6)&1) canvas.fillRect(x,y,6,6,0);
}
bool verifyFrame(uint8_t plane,const uint8_t* expected) {
  static uint8_t actual[N+1];
  cursor(); cmd(0x41,{plane}); readReg(0x27,actual,sizeof(actual));
  for(size_t i=0;i<N;++i) if(actual[i+1]!=expected[i]) {
    Serial.printf("[FAIL FRAME] plane=%u byte=%u expected=%02X actual=%02X\n",
                  plane,unsigned(i),expected[i],actual[i+1]);
    return false;
  }
  Serial.printf("[PASS FRAME] plane=%u all %u bytes verified\n",plane,N);
  return true;
}
void refreshImage() {
  Serial.println("\n=== M3N OTP full refresh ===");
  if(!beginPanel() || !testRAM()) { abortPanel(); return; }
  configurePanel(); if(!loadOTP()) { abortPanel(); return; }
  makeImage();
  cursor(); cmd(0x24); writeData(canvas.black,N);
  cursor(); cmd(0x26); writeData(canvas.red,N);
  if(!verifyFrame(0,canvas.black) || !verifyFrame(1,canvas.red)) { abortPanel(); return; }
  Serial.println("[IMAGE] both 2756-byte planes loaded; starting refresh");
  if(!activate(0xC7,"OTP full refresh",45000)) { abortPanel(); return; }
  status("refresh complete; HV/VCI flags not assessed"); cmd(0x10,{1});
  Serial.println("[DONE] Refresh sequencer finished; panel sleeping. Verify image visually.");
}
void setup() {
  Serial.begin(115200);
  releaseBus();
  delay(300);
  Serial.println("\nM3N ready; bus released. No automatic test or refresh. Send ? for commands.");
}
void loop() {
  if(Serial.available()) {
    const char action=Serial.read();
    if(action=='z') { releaseBus(); return; }
    if(busReleased && (action=='c' || action=='d' || action=='i' || action=='p' || action=='v' || action=='s' || action=='b' || action=='w' || action=='t' || action=='r')) driveBus();
    switch(action) {
    case 'c': testConnection(); break;
    case 'd': diagnose(); break;
    case 'i': isolateInit(); break;
    case 'p': recoverPower(); break;
    case 'v': referencePowerTest(); break;
    case 's': strictPowerTest(); break;
    case 'b': testB72Profile(); break;
    case 'w': testWaveshareV2(); break;
    case 't': refreshImage(); break;
    case 'r': resetPanel(); Serial.println("[RESET]"); break;
    case '?':
      Serial.println("[HELP] c=connection d=diagnose s=strict-power t=image z=release r=reset");
      Serial.println("[EXPERIMENTS] i=init-cases p=recovery v=reference-power b=B72 w=Waveshare-V2");
      break;
    }
  }
  delay(5);
}
