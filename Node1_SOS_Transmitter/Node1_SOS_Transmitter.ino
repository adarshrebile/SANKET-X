/*
  SANKET-X  |  NODE 1  |  SOS TRANSMITTER
  -------------------------------------------------
  Button  : GPIO 14 -> GND   (internal pull-up)
  Red LED : GPIO 25 -> 220R -> LED -> GND
  Green   : GPIO 26 -> 220R -> LED -> GND

  Green steady   = last packet reached a relay (link OK)
  Green blinking = neither relay answered (link problem)
  Red steady 3 s = SOS sent
  Red fast blink = SOS could NOT be delivered to any relay

  Route: Node1 -> Relay A (primary); if that send FAILS -> Relay B.
*/

#include <esp_now.h>
#include <WiFi.h>

// ================= EDIT: MAC ADDRESSES =================
// 24:6F:28:AA:BB:CC  ->  {0x24,0x6F,0x28,0xAA,0xBB,0xCC}
uint8_t relayA_MAC[6] = {0x7C, 0xD5, 0x44, 0x33, 0xFA, 0x44};  // Node 2 (7C:D5:44:33:FA:44)
uint8_t relayB_MAC[6] = {0x7C, 0xD5, 0x44, 0x34, 0x05, 0xF8};  // Node 3 (7C:D5:44:34:05:F8)
// =======================================================

#define BTN_PIN   14
#define RED_PIN   25
#define GREEN_PIN 26

const uint8_t       MY_ID       = 1;
const uint8_t       TYPE_SOS    = 1;
const uint8_t       TYPE_HB     = 2;
const unsigned long HB_INTERVAL = 3000;   // heartbeat every 3 s
const unsigned long SOS_LOCKOUT = 3000;   // ignore presses for 3 s after one
const unsigned long DEBOUNCE_MS = 40;

typedef struct __attribute__((packed)) {
  uint8_t  type;     // 1 = SOS, 2 = HEARTBEAT
  uint8_t  srcId;    // original sender
  uint8_t  relayId;  // 0 = direct, 2/3 = relay that forwarded
  uint16_t msgId;    // unique id
} Packet;

Packet txPkt;
volatile bool statusReady = false;
volatile bool statusOk    = false;
bool awaiting   = false;     // a send is in flight
uint8_t target  = 0;         // 0 = Relay A, 1 = Relay B
bool sosPending = false;
bool linkOk     = true;
uint16_t sosCounter = 1;
uint16_t hbCounter  = 0;

unsigned long lastHB = 0, lastSOS = 0, redUntil = 0, failUntil = 0;

// button debounce
int lastReading = HIGH, stableState = HIGH;
unsigned long lastChange = 0;

// Send-status callback. The first argument differs between ESP32 core
// versions, so we take it as a generic pointer and ignore it.
void OnDataSent(const void *info, esp_now_send_status_t status) {
  statusOk = (status == ESP_NOW_SEND_SUCCESS);
  statusReady = true;
}

bool addPeer(const uint8_t *mac) {
  esp_now_peer_info_t p = {};
  memcpy(p.peer_addr, mac, 6);
  p.channel = 0;
  p.encrypt = false;
  return esp_now_add_peer(&p) == ESP_OK;
}

void startSend(const Packet &p, uint8_t tgt) {
  txPkt = p;
  target = tgt;
  awaiting = true;
  esp_err_t r = esp_now_send(tgt == 0 ? relayA_MAC : relayB_MAC,
                             (uint8_t *)&txPkt, sizeof(txPkt));
  if (r != ESP_OK) {          // could not even queue it -> treat as fail
    statusOk = false;
    statusReady = true;
  }
}

void setup() {
  delay(2000);                // let power settle
  Serial.begin(115200);
  pinMode(BTN_PIN, INPUT_PULLUP);
  pinMode(RED_PIN, OUTPUT);
  pinMode(GREEN_PIN, OUTPUT);
  digitalWrite(RED_PIN, LOW);
  digitalWrite(GREEN_PIN, HIGH);

  sosCounter = (uint16_t)(esp_random() & 0xFFFF);   // avoid repeats after reboot
  if (sosCounter == 0) sosCounter = 1;

  WiFi.mode(WIFI_STA);
  WiFi.disconnect();
  Serial.print("Node 1 MAC: "); Serial.println(WiFi.macAddress());

  if (esp_now_init() != ESP_OK) {
    Serial.println("ESP-NOW init failed");
    return;
  }
  esp_now_register_send_cb((esp_now_send_cb_t)OnDataSent);
  if (!addPeer(relayA_MAC)) Serial.println("Failed to add Relay A");
  if (!addPeer(relayB_MAC)) Serial.println("Failed to add Relay B");
  Serial.println("Node 1 ready");
}

void loop() {
  unsigned long now = millis();

  // ---------- button (debounced, falling edge) ----------
  int reading = digitalRead(BTN_PIN);
  if (reading != lastReading) { lastChange = now; lastReading = reading; }
  if ((now - lastChange) > DEBOUNCE_MS && reading != stableState) {
    stableState = reading;
    if (stableState == LOW) {
      if (lastSOS == 0 || (now - lastSOS) >= SOS_LOCKOUT) {
        sosPending = true;
        lastSOS = now;
        failUntil = 0;
        redUntil = now + 3000;
        Serial.println("SOS button pressed");
      }
    }
  }

  // ---------- handle result of the last send ----------
  if (statusReady) {
    statusReady = false;
    if (statusOk) {
      awaiting = false;
      linkOk = true;
      if (txPkt.type == TYPE_SOS) {
        Serial.printf("SOS id %u delivered to Relay %c\n", txPkt.msgId, target ? 'B' : 'A');
      }
    } else if (target == 0) {
      Serial.println("Relay A failed -> trying Relay B");
      startSend(txPkt, 1);                       // FAILOVER
    } else {
      awaiting = false;
      linkOk = false;
      Serial.println("Both relays failed");
      if (txPkt.type == TYPE_SOS) { failUntil = now + 3000; redUntil = 0; }
    }
  }

  // ---------- start a new send if idle ----------
  if (!awaiting) {
    if (sosPending) {
      sosPending = false;
      Packet p = { TYPE_SOS, MY_ID, 0, ++sosCounter };
      Serial.printf("Sending SOS id %u\n", p.msgId);
      startSend(p, 0);
    } else if (now - lastHB >= HB_INTERVAL) {
      lastHB = now;
      Packet p = { TYPE_HB, MY_ID, 0, ++hbCounter };
      startSend(p, 0);
    }
  }

  // ---------- LEDs ----------
  bool red;
  if (now < failUntil) red = ((now / 100) % 2);
  else                 red = (now < redUntil);
  digitalWrite(RED_PIN, red);
  digitalWrite(GREEN_PIN, linkOk ? HIGH : ((now / 500) % 2));
}
