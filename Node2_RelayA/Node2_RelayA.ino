/*
  SANKET-X  |  NODE 2 (Relay A)  and  NODE 3 (Relay B)
  -------------------------------------------------
  Same code for both boards. ONLY change MY_ID below:
     Node 2 -> #define MY_ID 2
     Node 3 -> #define MY_ID 3

  Red LED : GPIO 25 -> 220R -> LED -> GND   (flashes on every forward)
  Green   : GPIO 26 -> 220R -> LED -> GND   (steady = relay alive)
*/

#include <esp_now.h>
#include <WiFi.h>

// ================= EDIT THESE =================
#define MY_ID 2        // Relay A
uint8_t controlMAC[6] = {0x7C, 0xD5, 0x44, 0x35, 0x2E, 0xDC};  // Node 4 (7C:D5:44:35:2E:DC)
// ==============================================

#define RED_PIN   25
#define GREEN_PIN 26

const uint8_t       TYPE_SOS    = 1;
const uint8_t       TYPE_HB     = 2;
const unsigned long HB_INTERVAL = 3000;

typedef struct __attribute__((packed)) {
  uint8_t  type;
  uint8_t  srcId;
  uint8_t  relayId;
  uint16_t msgId;
} Packet;

// ---- small receive queue (callback only fills it) ----
#define QSIZE 8
Packet rxQ[QSIZE];
volatile uint8_t qHead = 0, qTail = 0;

// ---- duplicate memory for SOS ids ----
uint16_t seen[16] = {0};
uint8_t  seenIdx = 0;

unsigned long lastHB = 0, redOffAt = 0;
uint16_t hbCounter = 0;

bool alreadySeen(uint16_t id) {
  for (int i = 0; i < 16; i++) if (seen[i] == id) return true;
  seen[seenIdx] = id;
  seenIdx = (seenIdx + 1) & 15;
  return false;
}

// Receive callback: keep it tiny. First arg type differs between core
// versions, so it is taken as a generic pointer and ignored.
void OnDataRecv(const void *info, const uint8_t *data, int len) {
  if (len != sizeof(Packet)) return;
  uint8_t next = (qHead + 1) % QSIZE;
  if (next == qTail) return;                 // queue full, drop
  memcpy(&rxQ[qHead], data, sizeof(Packet));
  qHead = next;
}

void sendToControl(Packet &p) {
  for (int tries = 0; tries < 3; tries++) {
    if (esp_now_send(controlMAC, (uint8_t *)&p, sizeof(p)) == ESP_OK) return;
    delay(5);
  }
  Serial.println("Could not queue packet to control centre");
}

void setup() {
  delay(2000);
  Serial.begin(115200);
  pinMode(RED_PIN, OUTPUT);
  pinMode(GREEN_PIN, OUTPUT);
  digitalWrite(RED_PIN, LOW);
  digitalWrite(GREEN_PIN, HIGH);

  WiFi.mode(WIFI_STA);
  WiFi.disconnect();
  Serial.printf("Relay node %d, MAC: ", MY_ID);
  Serial.println(WiFi.macAddress());

  if (esp_now_init() != ESP_OK) {
    Serial.println("ESP-NOW init failed");
    return;
  }
  esp_now_register_recv_cb((esp_now_recv_cb_t)OnDataRecv);

  esp_now_peer_info_t peer = {};
  memcpy(peer.peer_addr, controlMAC, 6);
  peer.channel = 0;
  peer.encrypt = false;
  if (esp_now_add_peer(&peer) != ESP_OK) Serial.println("Failed to add control peer");
}

void loop() {
  unsigned long now = millis();

  // ---- forward everything that arrived ----
  while (qTail != qHead) {
    Packet p = rxQ[qTail];
    qTail = (qTail + 1) % QSIZE;

    if (p.type == TYPE_SOS && alreadySeen(p.msgId)) {
      Serial.printf("Duplicate SOS %u dropped\n", p.msgId);
      continue;
    }
    p.relayId = MY_ID;
    sendToControl(p);
    Serial.printf("Forwarded type %u from node %u (id %u)\n", p.type, p.srcId, p.msgId);

    digitalWrite(RED_PIN, HIGH);             // visible "hop"
    redOffAt = now + (p.type == TYPE_SOS ? 400 : 80);
  }
  if (redOffAt && now >= redOffAt) { digitalWrite(RED_PIN, LOW); redOffAt = 0; }

  // ---- own heartbeat to control centre ----
  if (now - lastHB >= HB_INTERVAL) {
    lastHB = now;
    Packet hb = { TYPE_HB, MY_ID, 0, ++hbCounter };
    sendToControl(hb);
  }
}
