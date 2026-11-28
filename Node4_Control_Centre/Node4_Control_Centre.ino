/*
  SANKET-X  |  NODE 4  |  CONTROL CENTRE  (1.8" ST7735 TFT)
  -------------------------------------------------
  Libraries (Library Manager): "Adafruit GFX Library", "Adafruit ST7735 and ST7789 Library"

  TFT  : VCC 3V3 | GND GND | SCL/SCK 18 | SDA/MOSI 23 | CS 5 | DC/A0 16 | RST 4 | LED/BL 3V3
  ACK  : GPIO 14 -> GND (internal pull-up)
  Buzzer (active) : GPIO 27 -> buzzer(+), buzzer(-) -> GND
  Red LED : GPIO 25 -> 220R -> LED -> GND
  Green   : GPIO 26 -> 220R -> LED -> GND

  Green steady = all known nodes OK, no alert
  Red steady   = at least one node LOST
  Red blinking + buzzer = SOS active (press ACK to clear)
*/

#include <esp_now.h>
#include <WiFi.h>
#include <SPI.h>
#include <Adafruit_GFX.h>
#include <Adafruit_ST7735.h>

#define TFT_CS     5
#define TFT_DC     21
#define TFT_RST    4
#define BUZZER_PIN 27
#define ACK_PIN    14
#define RED_PIN    25
#define GREEN_PIN  26

Adafruit_ST7735 tft = Adafruit_ST7735(TFT_CS, TFT_DC, TFT_RST);

const uint8_t       TYPE_SOS = 1;
const uint8_t       TYPE_HB  = 2;
const unsigned long TIMEOUT  = 10000;   // node LOST after 10 s of silence

typedef struct __attribute__((packed)) {
  uint8_t  type;
  uint8_t  srcId;
  uint8_t  relayId;
  uint16_t msgId;
} Packet;

// ---- receive queue (callback only fills it) ----
#define QSIZE 8
Packet rxQ[QSIZE];
volatile uint8_t qHead = 0, qTail = 0;

// ---- node status ----
// state: 0 = WAIT (never heard), 1 = OK, 2 = LOST
unsigned long lastSeen[5] = {0};
bool    heard[5]      = {false};
uint8_t nodeState[5]  = {0, 0, 0, 0, 1};
uint8_t shownState[5] = {255, 255, 255, 255, 255};

// ---- alert ----
bool alertActive = false, alertDirty = true;
uint8_t alertSrc = 0, alertRelay = 0;
unsigned long alertTime = 0;

// ---- duplicate SOS memory ----
uint16_t seenSOS[16] = {0};
uint8_t  seenIdx = 0;

unsigned long lastStatusCheck = 0, lastFooter = 0;

// ACK debounce
int ackLast = HIGH, ackStable = HIGH;
unsigned long ackChange = 0;

// Receive callback: tiny. Argument type differs between core versions,
// so it is declared as a generic pointer and ignored.
void OnDataRecv(const void *info, const uint8_t *data, int len) {
  if (len != sizeof(Packet)) return;
  uint8_t next = (qHead + 1) % QSIZE;
  if (next == qTail) return;
  memcpy(&rxQ[qHead], data, sizeof(Packet));
  qHead = next;
}

bool isDuplicateSOS(uint16_t id) {
  for (int i = 0; i < 16; i++) if (seenSOS[i] == id) return true;
  seenSOS[seenIdx] = id;
  seenIdx = (seenIdx + 1) & 15;
  return false;
}

// ================= TFT drawing =================
void drawStatic() {
  tft.fillScreen(ST77XX_BLACK);
  tft.fillRect(0, 0, 160, 14, ST77XX_BLUE);
  tft.setTextSize(1);
  tft.setTextColor(ST77XX_WHITE);
  tft.setCursor(4, 3);   tft.print("SANKET-X");
  tft.setCursor(112, 3); tft.print("ONLINE");
}

void drawNodeCell(uint8_t n, uint8_t st) {
  int x = ((n - 1) % 2) * 80 + 2;
  int y = 18 + ((n - 1) / 2) * 18;
  uint16_t bg, fg;
  const char *txt;
  if (st == 1)      { bg = ST77XX_GREEN;  fg = ST77XX_BLACK; txt = "OK"; }
  else if (st == 2) { bg = ST77XX_RED;    fg = ST77XX_WHITE; txt = "LOST"; }
  else              { bg = ST77XX_YELLOW; fg = ST77XX_BLACK; txt = ".."; }
  tft.fillRoundRect(x, y, 76, 16, 3, bg);
  tft.setTextColor(fg);
  tft.setTextSize(1);
  tft.setCursor(x + 8, y + 4);
  tft.printf("N%d %s", n, txt);
}

void drawAlertPanel() {
  if (alertActive) {
    tft.fillRect(0, 54, 160, 58, ST77XX_RED);
    tft.setTextColor(ST77XX_WHITE);
    tft.setTextSize(1);
    tft.setCursor(30, 58);  tft.print("!! SOS ALERT !!");
    tft.setCursor(6, 70);   tft.printf("From: Node %d", alertSrc);
    tft.setCursor(6, 82);
    if (alertRelay == 2)      tft.print("Via : Relay A");
    else if (alertRelay == 3) tft.print("Via : Relay B");
    else                      tft.print("Via : Direct");
    unsigned long s = alertTime / 1000;
    tft.setCursor(6, 94);
    tft.printf("At  : %02lu:%02lu:%02lu", s / 3600, (s / 60) % 60, s % 60);
    tft.setCursor(6, 104);  tft.print("Press ACK to clear");
  } else {
    tft.fillRect(0, 54, 160, 58, ST77XX_BLACK);
    tft.drawRect(0, 54, 160, 58, ST77XX_GREEN);
    tft.setTextColor(ST77XX_GREEN);
    tft.setTextSize(1);
    tft.setCursor(34, 79);  tft.print("No active alert");
  }
}

void drawFooter() {
  char buf[32];
  char a[3][6];
  unsigned long now = millis();
  for (int i = 0; i < 3; i++) {
    int n = i + 1;
    if (!heard[n]) snprintf(a[i], 6, "--");
    else {
      unsigned long age = (now - lastSeen[n]) / 1000;
      if (age > 99) snprintf(a[i], 6, "99+");
      else          snprintf(a[i], 6, "%lu", age);
    }
  }
  snprintf(buf, sizeof(buf), "HB(s) N1:%s N2:%s N3:%s", a[0], a[1], a[2]);
  tft.setTextSize(1);
  tft.setTextColor(ST77XX_WHITE, ST77XX_BLACK);   // overwrite, no flicker
  tft.setCursor(2, 118);
  tft.printf("%-26s", buf);
}

// ================= packet handling =================
void handlePacket(const Packet &p) {
  if (p.srcId < 1 || p.srcId > 4) return;
  unsigned long now = millis();

  heard[p.srcId] = true;
  lastSeen[p.srcId] = now;
  if (p.relayId == 2 || p.relayId == 3) {     // forwarding proves relay is alive
    heard[p.relayId] = true;
    lastSeen[p.relayId] = now;
  }

  if (p.type == TYPE_SOS) {
    if (isDuplicateSOS(p.msgId)) {
      Serial.printf("Duplicate SOS %u ignored\n", p.msgId);
      return;
    }
    alertActive = true;
    alertSrc    = p.srcId;
    alertRelay  = p.relayId;
    alertTime   = now;
    alertDirty  = true;
    Serial.printf("SOS from node %u via relay %u (id %u)\n", p.srcId, p.relayId, p.msgId);
  }
}

void setup() {
  delay(2000);
  Serial.begin(115200);

  pinMode(ACK_PIN, INPUT_PULLUP);
  pinMode(BUZZER_PIN, OUTPUT);
  pinMode(RED_PIN, OUTPUT);
  pinMode(GREEN_PIN, OUTPUT);
  digitalWrite(BUZZER_PIN, LOW);
  digitalWrite(RED_PIN, LOW);
  digitalWrite(GREEN_PIN, LOW);

  tft.initR(INITR_BLACKTAB);     // if edges/colours look off try INITR_GREENTAB or INITR_REDTAB
  tft.setRotation(1);            // landscape 160 x 128
  drawStatic();

  WiFi.mode(WIFI_STA);
  WiFi.disconnect();
  Serial.print("Control Centre MAC: "); Serial.println(WiFi.macAddress());

  if (esp_now_init() != ESP_OK) {
    Serial.println("ESP-NOW init failed");
    tft.setCursor(4, 60); tft.setTextColor(ST77XX_RED); tft.print("ESP-NOW FAIL");
    return;
  }
  esp_now_register_recv_cb((esp_now_recv_cb_t)OnDataRecv);
  Serial.println("Control Centre ready");
}

void loop() {
  unsigned long now = millis();

  // ---- process received packets ----
  while (qTail != qHead) {
    Packet p = rxQ[qTail];
    qTail = (qTail + 1) % QSIZE;
    handlePacket(p);
  }

  // ---- node status check (5x per second) ----
  if (now - lastStatusCheck >= 200) {
    lastStatusCheck = now;
    for (uint8_t n = 1; n <= 3; n++) {
      nodeState[n] = !heard[n] ? 0 : ((now - lastSeen[n] > TIMEOUT) ? 2 : 1);
    }
    nodeState[4] = 1;                          // this board is the control centre
    for (uint8_t n = 1; n <= 4; n++) {
      if (nodeState[n] != shownState[n]) {
        shownState[n] = nodeState[n];
        drawNodeCell(n, nodeState[n]);
      }
    }
  }

  // ---- alert panel only when changed ----
  if (alertDirty) { alertDirty = false; drawAlertPanel(); }

  // ---- footer once per second ----
  if (now - lastFooter >= 1000) { lastFooter = now; drawFooter(); }

  // ---- ACK button (debounced) ----
  int r = digitalRead(ACK_PIN);
  if (r != ackLast) { ackChange = now; ackLast = r; }
  if ((now - ackChange) > 40 && r != ackStable) {
    ackStable = r;
    if (ackStable == LOW && alertActive) {
      alertActive = false;
      alertDirty = true;
      Serial.println("Alert acknowledged");
    }
  }

  // ---- buzzer + LEDs ----
  bool anyLost = false;
  for (uint8_t n = 1; n <= 3; n++) if (nodeState[n] == 2) anyLost = true;

  if (alertActive) {
    bool beat = ((now / 250) % 2);
    digitalWrite(BUZZER_PIN, beat);
    digitalWrite(RED_PIN, beat);
    digitalWrite(GREEN_PIN, LOW);
  } else {
    digitalWrite(BUZZER_PIN, LOW);
    digitalWrite(RED_PIN, anyLost ? HIGH : LOW);
    digitalWrite(GREEN_PIN, anyLost ? LOW : HIGH);
  }
}
