#include <Arduino.h>
#include <BLE.h>
#include <freertos/queue.h>

static const BLEUUID SVC("f000fff0-0451-4000-b000-000000000000");
static const BLEUUID CHR("f000fff1-0451-4000-b000-000000000000");
static const char *TARGET = "AA:BB:CC:DD:EE:FF"; // Replace with your tag BLE MAC address
BLEClient client;
BTAddress address;
volatile bool found = false;
QueueHandle_t ackQueue;
uint8_t *imageData = nullptr;
uint32_t imageCrc(const uint8_t *data, size_t size) {
  uint32_t crc = 0xffffffff;
  for (size_t i = 0; i < size; ++i) {
    crc ^= data[i];
    for (int bit = 0; bit < 8; ++bit) crc = (crc >> 1) ^ (0xedb88320u & -(crc & 1u));
  }
  return ~crc;
}
struct Ack { uint8_t op; uint8_t status; uint8_t len; };

void notification(BLERemoteCharacteristic &, const uint8_t *data, size_t len, BLESubscription) {
  Ack a = {len ? data[0] : uint8_t(0xff), len > 1 ? data[1] : uint8_t(0xff), uint8_t(len)};
  xQueueSend(ackQueue, &a, 0);
}
void onFound(BLEAdvertisedDevice device) {
  if (!device.getAddress().toString().equalsIgnoreCase(TARGET)) return;
  Serial.printf("FOUND %s name=%s rssi=%d\n", device.getAddress().toString().c_str(), device.getName().c_str(), device.getRSSI());
  address = device.getAddress(); found = true; BLE.getScan().stop();
}
bool command(BLERemoteCharacteristic &chr, const uint8_t *buf, size_t len, uint32_t timeout) {
  Ack a;
  if (uxQueueMessagesWaiting(ackQueue)) { Serial.println("ERROR unexpected pending ACK"); return false; }
  BTStatus status = chr.writeValue(buf, len, chr.canWrite());
  if (!status) { Serial.printf("ERROR write %02x %s\n", buf[0], status.toString()); return false; }
  if (xQueueReceive(ackQueue, &a, pdMS_TO_TICKS(timeout)) != pdTRUE) { Serial.printf("ERROR ack timeout op=%02x\n", buf[0]); return false; }
  if (a.len != 2 || a.op != buf[0] || a.status != 0) { Serial.printf("ERROR ack op=%02x expected=%02x status=%02x len=%u\n", a.op, buf[0], a.status, a.len); return false; }
  return true;
}
bool sendTest(BLERemoteCharacteristic &chr) {
  uint32_t start = millis(); uint8_t init[] = {0, 2};
  if (!command(chr, init, 2, 30000)) return false;
  for (int plane = 0; plane < 2; plane++) {
    uint8_t select = plane ? 5 : 4;
    if (!command(chr, &select, 1, 12000)) return false;
    uint8_t packet[20]; packet[0] = 2;
    for (int offset = 0; offset < 15000; offset += 19) {
      int n = min(19, 15000 - offset);
      for (int i = 0; i < n; i++) {
        if (imageData) { packet[i + 1] = imageData[plane * 15000 + offset + i]; continue; }
        uint8_t out = 0;
        for (int bit = 0; bit < 8; bit++) {
          int k = (offset + i) * 8 + bit; int x = 299 - k / 400, y = k % 400;
          // Clearly different from the previous band/checkerboard image: black
          // border and one large red/white split across the panel.
          int color = (x < 8 || x >= 292 || y < 8 || y >= 392) ? 1 : (y < 200 ? 2 : 0);
          out = (out << 1) | (plane == 0 ? color == 0 : color == 2);
        }
        packet[i + 1] = out;
      }
      if (!command(chr, packet, n + 1, 12000)) return false;
      if ((offset / 19) % 100 == 0) Serial.printf("plane=%d bytes=%d heap=%lu elapsed=%lu\n", plane, offset + n, ESP.getFreeHeap(), millis() - start);
    }
  }
  uint8_t refresh = 3;
  if (!command(chr, &refresh, 1, 90000)) return false;
  Serial.printf("TRANSFER_OK elapsed_ms=%lu heap=%lu min_heap=%lu; confirm image visually\n", millis() - start, ESP.getFreeHeap(), ESP.getMinFreeHeap());
  return true;
}
void setup() {
  Serial.begin(115200); delay(1500);
  Serial.printf("ESP32 XL3N TEST heap=%lu\n", ESP.getFreeHeap());
  ackQueue = xQueueCreate(8, sizeof(Ack));
  BTStatus s = BLE.begin("xl3n-test"); if (!s) { Serial.printf("BLE ERROR %s\n", s.toString()); return; }
  Serial.printf("BLE initialized heap=%lu\n", ESP.getFreeHeap());
  BLEScan scan = BLE.getScan(); scan.setActiveScan(true); scan.onResult(onFound);
  Serial.println("Send t for test, or i for 30000-byte image upload.");
}
void loop() {
  if (Serial.available()) {
    char op = Serial.read();
    if (op == 't' || op == 'i') {
      if (imageData) { free(imageData); imageData = nullptr; }
      bool ready = true;
      if (op == 'i') {
        imageData = static_cast<uint8_t *>(malloc(30000));
        if (!imageData) { Serial.println("IMAGE ERROR out of memory"); ready = false; }
        else {
          Serial.println("IMAGE READY");
          Serial.setTimeout(10000);
          uint8_t expected[4] = {};
          size_t h = Serial.readBytes(expected, 4);
          size_t n = h == 4 ? Serial.readBytes(imageData, 30000) : 0;
          uint32_t crc = uint32_t(expected[0]) | (uint32_t(expected[1]) << 8) | (uint32_t(expected[2]) << 16) | (uint32_t(expected[3]) << 24);
          if (h != 4 || n != 30000 || imageCrc(imageData, 30000) != crc) {
            Serial.printf("IMAGE ERROR size=%u\n", unsigned(n)); free(imageData); imageData = nullptr; ready = false;
          } else Serial.println("IMAGE CRC OK");
        }
      }
      if (ready) { Serial.println("Scanning target..."); BLE.getScan().start(0); }
    }
  }
  if (found) {
    found = false; client = BLE.createClient();
    BTStatus s = client.connect(address, 10000); if (!s) { Serial.printf("CONNECT ERROR %s\n", s.toString()); return; }
    Serial.printf("CONNECTED heap=%lu\n", ESP.getFreeHeap());
    if (!client.discoverServices()) { Serial.println("DISCOVERY ERROR"); client.disconnect(); return; }
    BLERemoteService svc = client.getService(SVC); if (!svc) { Serial.println("SERVICE MISSING"); client.disconnect(); return; }
    BLERemoteCharacteristic chr = svc.getCharacteristic(CHR); if (!chr) { Serial.println("CHAR MISSING"); client.disconnect(); return; }
    Serial.printf("CHAR notify=%d write=%d write_no_resp=%d\n", chr.canNotify(), chr.canWrite(), chr.canWriteNoResponse());
    if (!chr.canNotify() || (!chr.canWrite() && !chr.canWriteNoResponse()) || !chr.subscribe(BLESubscription::Notify, notification)) { Serial.println("SUBSCRIBE ERROR"); client.disconnect(); return; }
    Serial.println("Sending image once..."); bool ok = sendTest(chr); if (!ok) Serial.println("TRANSFER FAILED"); client.disconnect();
    if (imageData) { free(imageData); imageData = nullptr; }
    Serial.println("TEST ENDED");
  }
  delay(200);
}
