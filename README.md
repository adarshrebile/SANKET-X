# SANKET-X
**Smart Emergency Communication Network** · *Connect • Alert • Protect*  
By **Adarsh Rebile**

SANKET-X is an ESP32-based emergency-communication prototype. Version 1 demonstrates an SOS transmitter, two relay nodes and a control-centre display using ESP-NOW for local wireless communication.

> **Status:** V1 firmware prototype. This is not a certified life-safety system and must not be relied on as the sole means of emergency communication.

## V1 architecture

### Project Overview

![SANKET-X V1.0 Overview](docs/images/sanket-x-v1-overview.png)

*Conceptual visualization of the SANKET-X
Smart Emergency Communication Network.*

![SANKET-X V1 architecture](docs/architecture/sanket-x-v1-architecture.svg)

- **Node 1 — SOS Transmitter:** push-button SOS packet; attempts Relay A first and Relay B if the send reports failure; sends a heartbeat every 3 seconds.
- **Node 2 — Relay A:** receives packets, filters duplicate SOS message IDs, forwards to Node 4 and sends its own heartbeat.
- **Node 3 — Relay B:** alternate relay firmware (node ID 3); forwards packets and sends its own heartbeat.
- **Node 4 — Control Centre:** receives packets, tracks last-seen status for Nodes 1–3, displays node/alert information on an ST7735 TFT, and has a local ACK button to clear the displayed alert.

**V1 uses ESP-NOW.** LoRa, sensors, mobile app, server/database, remote ACK and reverse acknowledgement messaging are not implemented in these four sketches.

## Repository layout
```text
SANKET-X/
├── Node1_SOS_Transmitter/Node1_SOS_Transmitter.ino
├── Node2_RelayA/Node2_RelayA.ino
├── Node3_RelayB/Node3_RelayB.ino
├── Node4_Control_Centre/Node4_Control_Centre.ino
└── docs/
    ├── architecture/sanket-x-v1-architecture.svg
    └── photos/README.md
```

## Hardware represented
- 4 × ESP32 development boards
- 1 × 1.8-inch ST7735 TFT display (Node 4)
- SOS and local ACK push-buttons
- Status LEDs and resistors
- Active buzzer (Node 4)
- Jumper wires and suitable regulated power supplies

## Software
For Node 4, install **Adafruit GFX Library** and **Adafruit ST7735 and ST7789 Library** using Arduino IDE Library Manager. The sketches also use ESP32 Arduino core headers such as `WiFi.h` and `esp_now.h`.

## Pin reference
These assignments are from the V1 sketch comments/definitions. Verify the board pinout and actual wiring before powering the prototype.

| Board | Signal | GPIO |
|---|---|---:|
| Node 1 | SOS button | 14 |
| Node 1 | Red / Green LEDs | 25 / 26 |
| Node 2 and 3 | Red / Green LEDs | 25 / 26 |
| Node 4 | TFT CS / DC / RST | 5 / 21 / 4 |
| Node 4 | Buzzer | 27 |
| Node 4 | ACK button | 14 |
| Node 4 | Red / Green LEDs | 25 / 26 |

**Wiring discrepancy to resolve:** Node 4's sketch comment lists TFT DC/A0 as GPIO 16, but its actual `TFT_DC` definition is GPIO 21. Confirm the physical wiring before running the display. The sketch comments list TFT SCK = GPIO 18 and MOSI/SDA = GPIO 23.

## Uploading the firmware
1. Open each `.ino` file in Arduino IDE.
2. Select the correct ESP32 board and serial port.
3. Verify the MAC addresses in Node 1 and Node 2 match the boards in your setup.
4. Confirm Node 2 uses `MY_ID 2` and Node 3 uses `MY_ID 3`.
5. Check wiring, power and the TFT DC discrepancy above.
6. Install the two Adafruit libraries for Node 4.
7. Upload each sketch to its matching ESP32. Use Serial Monitor at **115200 baud** for logs.

Ensure all ESP-NOW devices use a compatible Wi-Fi channel. Test on a controlled bench setup before any field demonstration.

## V1 feature status
| Feature | Status |
|---|---|
| SOS push-button transmission | Implemented |
| ESP-NOW packet transfer | Implemented |
| Relay A / Relay B send-failure fallback | Implemented at Node 1 send-status level |
| Duplicate SOS filtering in relay | Implemented |
| 3-second heartbeat | Implemented |
| 10-second node timeout at control centre | Implemented |
| ST7735 status and alert display | Implemented |
| Local ACK clears displayed alert | Implemented |
| LoRa, sensor-based early warning | Not implemented |
| Mobile app, server and incident database | Not implemented |
| Remote / reverse ACK messaging | Not implemented |

## Safety and limitations
This is an educational prototype. Wireless delivery, range, interference tolerance, power continuity, failover and timing have not been certified for emergency use. The local ACK button clears the alert displayed by Node 4; it does not send an acknowledgement back to Node 1. Maintain established emergency procedures and certified alerting systems.

## Project photos
The supplied V1 archive contained the four firmware sketches only, not hardware photographs. The architecture diagram is included in `docs/architecture/`. Add genuine prototype photographs to `docs/photos/` as the hardware is assembled; do not present concept images as real hardware.

## Roadmap
- [ ] Add genuine prototype photographs
- [ ] Validate the four-node ESP-NOW network and publish test results
- [ ] Resolve and document Node 4 TFT DC wiring
- [ ] Implement planned LoRa communication layer
- [ ] Develop server and mobile app components
- [ ] Add sensor integration and end-to-end acknowledgement

## Author
**Adarsh Rebile** · [GitHub repository](https://github.com/adarshrebile/SANKET-X)

*Version 1 firmware snapshot.*
