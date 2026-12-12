#include <BLE.h>
#include "Adafruit_TinyUSB.h"
#include "pico/critical_section.h"

#define SERVICE_UUID "6e400001-b5a3-f393-e0a9-e50e24dcca9e"
#define RX_UUID      "6e400002-b5a3-f393-e0a9-e50e24dcca9e"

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
bool connected = false;
bool needAdv = false;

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
    Serial.println("BLE connected");
  }
  void onDisconnect(BLEServer *s) override {
    (void)s;
    connected = false;
    needAdv = true;
    uint8_t r = 0x00;
    qpush(&r, 1);
    Serial.println("BLE disconnected");
  }
};
ServerCB serverCB;

BLEService svc(BLEUUID(SERVICE_UUID));
BLECharacteristic rx(BLEUUID(RX_UUID), BLEWrite | BLEWriteWithoutResponse, "PicoHID RX");

char line[96];
uint8_t lineLen = 0;

void serialHook() {
  while (Serial.available()) {
    char c = Serial.read();
    if (c == '\n' || c == '\r') {
      if (lineLen > 1 && line[0] == 'h') {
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

  usb_hid.setPollInterval(2);
  usb_hid.setReportDescriptor(desc_hid_report, sizeof(desc_hid_report));
  usb_hid.setStringDescriptor("PicoHID");
  usb_hid.begin();

  rx.onWrite([](BLECharacteristic *c) {
    qpush((const uint8_t *)c->valueData(), c->valueLen());
  });
  svc.addCharacteristic(&rx);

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
