#include <BLE.h>
#include "Adafruit_TinyUSB.h"
#include "pico/critical_section.h"
#if __has_include("secrets.h")
#include "secrets.h"
#else
#error "secrets.h が見つかりません。secrets.h.example をコピーして AUTH_KEY_HEX を設定してください"
#endif

#define SERVICE_UUID "6e400001-b5a3-f393-e0a9-e50e24dcca9e"
#define RX_UUID      "6e400002-b5a3-f393-e0a9-e50e24dcca9e"
#define NONCE_UUID   "6e400003-b5a3-f393-e0a9-e50e24dcca9e"
#define AUTH_UUID    "6e400004-b5a3-f393-e0a9-e50e24dcca9e"
#define STATUS_UUID  "6e400005-b5a3-f393-e0a9-e50e24dcca9e"

enum { RID_KEYBOARD = 1, RID_MOUSE };

uint8_t const desc_hid_report[] = {
  TUD_HID_REPORT_DESC_KEYBOARD(HID_REPORT_ID(RID_KEYBOARD)),
  TUD_HID_REPORT_DESC_MOUSE(HID_REPORT_ID(RID_MOUSE)),
};

Adafruit_USBD_HID usb_hid;

struct Pkt {
  uint8_t len;
  uint8_t d[20];
};
#define QN 64
Pkt q[QN];
volatile uint8_t qh = 0, qt = 0;
critical_section_t qcs;

void qpush(const uint8_t *d, size_t n) {
  if (n == 0 || n > 20) return;
  critical_section_enter_blocking(&qcs);
  uint8_t nt = (qt + 1) % QN;
  if (nt != qh) {
    q[qt].len = n;
    memcpy(q[qt].d, d, n);
    qt = nt;
  }
  critical_section_exit(&qcs);
}

bool qpop(Pkt &p) {
  critical_section_enter_blocking(&qcs);
  bool ok = qh != qt;
  if (ok) {
    p = q[qh];
    qh = (qh + 1) % QN;
  }
  critical_section_exit(&qcs);
  return ok;
}

uint8_t kmod = 0;
uint8_t kkeys[6] = {0, 0, 0, 0, 0, 0};
uint8_t mbtn = 0;
volatile bool connected = false;
volatile bool authed = false;
bool needAdv = false;

uint8_t authKey[16];
bool keyOk = false;
uint8_t nonce[16];

int hexv(char c) {
  if (c >= '0' && c <= '9') return c - '0';
  if (c >= 'a' && c <= 'f') return c - 'a' + 10;
  if (c >= 'A' && c <= 'F') return c - 'A' + 10;
  return -1;
}

bool parseKey() {
  if (strlen(AUTH_KEY_HEX) != 32) return false;
  for (int i = 0; i < 16; i++) {
    int hi = hexv(AUTH_KEY_HEX[2 * i]), lo = hexv(AUTH_KEY_HEX[2 * i + 1]);
    if (hi < 0 || lo < 0) return false;
    authKey[i] = (hi << 4) | lo;
  }
  return true;
}

BLEService svc(BLEUUID(SERVICE_UUID));
BLECharacteristic rx(BLEUUID(RX_UUID), BLEWrite | BLEWriteWithoutResponse, "PicoHID RX");
BLECharacteristic nonceChar(BLEUUID(NONCE_UUID), BLERead, "auth nonce");
BLECharacteristic authChar(BLEUUID(AUTH_UUID), BLEWrite, "auth response");
BLECharacteristic statusChar(BLEUUID(STATUS_UUID), BLERead, "auth status");

void newNonce() {
  for (int i = 0; i < 16; i += 4) {
    uint32_t r = rp2040.hwrand32();
    memcpy(nonce + i, &r, 4);
  }
  nonceChar.setValue(nonce, sizeof(nonce));
}

static inline uint32_t ror32(uint32_t x, int n) {
  return (x >> n) | (x << (32 - n));
}

const uint32_t K256[64] = {
  0x428a2f98, 0x71374491, 0xb5c0fbcf, 0xe9b5dba5, 0x3956c25b, 0x59f111f1, 0x923f82a4, 0xab1c5ed5,
  0xd807aa98, 0x12835b01, 0x243185be, 0x550c7dc3, 0x72be5d74, 0x80deb1fe, 0x9bdc06a7, 0xc19bf174,
  0xe49b69c1, 0xefbe4786, 0x0fc19dc6, 0x240ca1cc, 0x2de92c6f, 0x4a7484aa, 0x5cb0a9dc, 0x76f988da,
  0x983e5152, 0xa831c66d, 0xb00327c8, 0xbf597fc7, 0xc6e00bf3, 0xd5a79147, 0x06ca6351, 0x14292967,
  0x27b70a85, 0x2e1b2138, 0x4d2c6dfc, 0x53380d13, 0x650a7354, 0x766a0abb, 0x81c2c92e, 0x92722c85,
  0xa2bfe8a1, 0xa81a664b, 0xc24b8b70, 0xc76c51a3, 0xd192e819, 0xd6990624, 0xf40e3585, 0x106aa070,
  0x19a4c116, 0x1e376c08, 0x2748774c, 0x34b0bcb5, 0x391c0cb3, 0x4ed8aa4a, 0x5b9cca4f, 0x682e6ff3,
  0x748f82ee, 0x78a5636f, 0x84c87814, 0x8cc70208, 0x90befffa, 0xa4506ceb, 0xbef9a3f7, 0xc67178f2,
};

void sha256(const uint8_t *m, size_t len, uint8_t out[32]) {
  uint8_t p[192];
  size_t total = ((len + 9 + 63) / 64) * 64;
  memset(p, 0, total);
  memcpy(p, m, len);
  p[len] = 0x80;
  uint64_t bits = (uint64_t)len * 8;
  for (int i = 0; i < 8; i++) p[total - 1 - i] = (uint8_t)(bits >> (8 * i));
  uint32_t h[8] = {0x6a09e667, 0xbb67ae85, 0x3c6ef372, 0xa54ff53a, 0x510e527f, 0x9b05688c, 0x1f83d9ab, 0x5be0cd19};
  for (size_t off = 0; off < total; off += 64) {
    uint32_t w[64];
    for (int i = 0; i < 16; i++) {
      const uint8_t *q4 = p + off + 4 * i;
      w[i] = ((uint32_t)q4[0] << 24) | ((uint32_t)q4[1] << 16) | ((uint32_t)q4[2] << 8) | q4[3];
    }
    for (int i = 16; i < 64; i++) {
      uint32_t s0 = ror32(w[i - 15], 7) ^ ror32(w[i - 15], 18) ^ (w[i - 15] >> 3);
      uint32_t s1 = ror32(w[i - 2], 17) ^ ror32(w[i - 2], 19) ^ (w[i - 2] >> 10);
      w[i] = w[i - 16] + s0 + w[i - 7] + s1;
    }
    uint32_t a = h[0], b = h[1], c = h[2], d = h[3], e = h[4], f = h[5], g = h[6], hh = h[7];
    for (int i = 0; i < 64; i++) {
      uint32_t S1 = ror32(e, 6) ^ ror32(e, 11) ^ ror32(e, 25);
      uint32_t ch = (e & f) ^ (~e & g);
      uint32_t t1 = hh + S1 + ch + K256[i] + w[i];
      uint32_t S0 = ror32(a, 2) ^ ror32(a, 13) ^ ror32(a, 22);
      uint32_t mj = (a & b) ^ (a & c) ^ (b & c);
      uint32_t t2 = S0 + mj;
      hh = g; g = f; f = e; e = d + t1;
      d = c; c = b; b = a; a = t1 + t2;
    }
    h[0] += a; h[1] += b; h[2] += c; h[3] += d;
    h[4] += e; h[5] += f; h[6] += g; h[7] += hh;
  }
  for (int i = 0; i < 8; i++) {
    out[4 * i] = h[i] >> 24; out[4 * i + 1] = h[i] >> 16;
    out[4 * i + 2] = h[i] >> 8; out[4 * i + 3] = h[i];
  }
}

void hmacSha256(const uint8_t *key, size_t klen, const uint8_t *msg, size_t mlen, uint8_t out[32]) {
  uint8_t k[64] = {0};
  memcpy(k, key, klen);
  uint8_t ip[64 + 64], op[64 + 32], inner[32];
  for (int i = 0; i < 64; i++) {
    ip[i] = k[i] ^ 0x36;
    op[i] = k[i] ^ 0x5c;
  }
  memcpy(ip + 64, msg, mlen);
  sha256(ip, 64 + mlen, inner);
  memcpy(op + 64, inner, 32);
  sha256(op, 96, out);
}

bool verifyAuth(const uint8_t *resp) {
  if (!keyOk) return false;
  uint8_t mac[32];
  hmacSha256(authKey, sizeof(authKey), nonce, sizeof(nonce), mac);
  uint8_t diff = 0;
  for (int i = 0; i < 16; i++) diff |= mac[i] ^ resp[i];
  return diff == 0;
}

void setAuthStatus(bool ok) {
  uint8_t s = ok ? 1 : 0;
  statusChar.setValue(&s, 1);
}

void sendKeyboard() {
  usb_hid.keyboardReport(RID_KEYBOARD, kmod, kkeys);
}

void releaseAll() {
  kmod = 0;
  memset(kkeys, 0, sizeof(kkeys));
  mbtn = 0;
  sendKeyboard();
  usb_hid.mouseReport(RID_MOUSE, 0, 0, 0, 0, 0);
}

void handle(const Pkt &p) {
  const uint8_t *d = p.d;
  switch (d[0]) {
    case 0x00:
      releaseAll();
      break;
    case 0x01:
      if (p.len >= 4) usb_hid.mouseReport(RID_MOUSE, mbtn, (int8_t)d[1], (int8_t)d[2], (int8_t)d[3], 0);
      break;
    case 0x02:
      if (p.len >= 2) {
        mbtn = d[1] & 0x07;
        usb_hid.mouseReport(RID_MOUSE, mbtn, 0, 0, 0, 0);
      }
      break;
    case 0x03:
      if (p.len >= 8) {
        kmod = d[1];
        memcpy(kkeys, d + 2, 6);
        sendKeyboard();
      }
      break;
    case 0x04:
      if (p.len >= 3) {
        uint8_t tap[6] = {d[2], 0, 0, 0, 0, 0};
        usb_hid.keyboardReport(RID_KEYBOARD, d[1], tap);
        delay(8);
        usb_hid.keyboardReport(RID_KEYBOARD, kmod, kkeys);
        delay(8);
      }
      break;
  }
}

class ServerCB : public BLEServerCallbacks {
  void onConnect(BLEServer *s) override {
    (void)s;
    connected = true;
    authed = false;
    setAuthStatus(false);
    newNonce();
    Serial.println("BLE connected");
  }
  void onDisconnect(BLEServer *s) override {
    (void)s;
    connected = false;
    authed = false;
    setAuthStatus(false);
    needAdv = true;
    uint8_t r = 0x00;
    qpush(&r, 1);
    Serial.println("BLE disconnected");
  }
};
ServerCB serverCB;

char line[96];
uint8_t lineLen = 0;

void serialHook() {
  while (Serial.available()) {
    char c = Serial.read();
    if (c == '\n' || c == '\r') {
      if (lineLen >= 1 && line[0] == 'n') {
        for (int i = 0; i < 16; i++) Serial.printf("%02x", nonce[i]);
        Serial.println();
      } else if (lineLen >= 34 && line[0] == 'a') {
        uint8_t resp[16];
        bool ok = true;
        for (int i = 0; i < 16; i++) {
          int hi = hexv(line[2 + 2 * i]), lo = hexv(line[3 + 2 * i]);
          if (hi < 0 || lo < 0) { ok = false; break; }
          resp[i] = (hi << 4) | lo;
        }
        Serial.println(ok && verifyAuth(resp) ? "auth ok" : "auth fail");
      } else if (lineLen > 1 && line[0] == 'h') {
        uint8_t b[20];
        uint8_t n = 0;
        char *p = line + 1;
        while (*p && n < 20) {
          while (*p == ' ') p++;
          if (!*p) break;
          b[n++] = (uint8_t)strtol(p, &p, 16);
        }
        qpush(b, n);
      }
      lineLen = 0;
    } else if (lineLen < sizeof(line) - 1) {
      line[lineLen++] = c;
    }
  }
}

void setup() {
  Serial.begin(115200);
  critical_section_init(&qcs);
  keyOk = parseKey();
  if (!keyOk) Serial.println("AUTH_KEY_HEX is invalid: all remote input is locked");
  newNonce();

  usb_hid.setPollInterval(2);
  usb_hid.setReportDescriptor(desc_hid_report, sizeof(desc_hid_report));
  usb_hid.setStringDescriptor("PicoHID");
  usb_hid.begin();

  rx.onWrite([](BLECharacteristic *c) {
    if (!authed) return;
    qpush((const uint8_t *)c->valueData(), c->valueLen());
  });
  authChar.onWrite([](BLECharacteristic *c) {
    bool ok = c->valueLen() == 16 && verifyAuth((const uint8_t *)c->valueData());
    authed = ok;
    setAuthStatus(ok);
    Serial.println(ok ? "auth ok (BLE)" : "auth fail (BLE)");
  });
  setAuthStatus(false);

  svc.addCharacteristic(&rx);
  svc.addCharacteristic(&nonceChar);
  svc.addCharacteristic(&authChar);
  svc.addCharacteristic(&statusChar);

  BLE.begin("PicoHID");
  BLE.server()->addService(&svc);
  BLE.server()->setCallbacks(&serverCB);
  BLE.startAdvertising();
}

void loop() {
  serialHook();
  if (needAdv && !connected) {
    needAdv = false;
    BLE.startAdvertising();
  }
  if (!usb_hid.ready()) return;
  Pkt p;
  if (qpop(p)) handle(p);
}
