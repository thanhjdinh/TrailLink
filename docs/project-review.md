# TrailLink Project Review (Kickoff)

Written: December 14, 2026
Sources read: `490A_TrailLink_PDR.pptx` (16 slides, including the diagram images), `490A Report.docx` (full text plus all 9 embedded figures and tables), and the GitHub repo (`docs/TrailLink_Full_Report_Solo.pdf`, the two-device simulation, demo1, Packet.h).

Status labels used below: **IMPLEMENTED**, **SIMULATED**, **PLANNED**, **TESTED**.

---

## 1. What TrailLink is

TrailLink is two handheld, battery powered units that send short preset messages and an SOS alert directly to each other over LoRa, with no Wi-Fi, cellular, gateway or internet. Each unit is a Heltec WiFi LoRa 32 V4 (ESP32-S3 + SX1262 + onboard 128x64 OLED) with three external buttons (NEXT, SEND, SOS), a single-cell LiPo, and a prototype protective enclosure. It is a proof-of-concept embedded system, not a replacement for a phone or a satellite messenger.

## 2. About the course instructions

No professor-written instructions were in the uploaded files. The `.docx` is Thanh's own draft of the **490 Final Report**, not a course handout.

**Assumption:** the report's headings (Team Name, Customer Needs, Design Specifications, Constraints, Project Implementation, Subcomponent Descriptions, Block Diagrams, Schematic, Power Management, WBS, Gantt, 5 Demos Contract, Similar Products, Societal/Ethical, Simulations, Software Flowcharts, V&V, Revisioning) follow the course template, so I will keep using them. No Objective / Verification / Measurable Outcome template was supplied. If the professor has one for the milestone contract, upload it and I will reformat to it exactly.

## 3. Outdated or conflicting details

(Row numbers skip 12-13: those were about the demo schedule, which no longer applies now that the boards are in hand.)

### The PowerPoint is the outdated document. The report is mostly current.

| # | Where | What it says now | What it should say |
|---|-------|------------------|--------------------|
| 1 | PDR slides 5, 6, 10, 11 | **Heltec Wireless Tracker** is the controller board; diagrams show the Wireless Tracker | Heltec WiFi LoRa 32 V4 (ESP32-S3 + SX1262) |
| 2 | PDR slides 2, 4, 6, 7, 8, 13, 15, 16 | GPS is a core feature ("uses LoRa ... and GPS for location tracking", "SOS sends emergency alert with GPS location", GPS subsystem block, GPS lock on screen, GPS risk) | GPS removed from the base project. Mention it once as future expansion through the V4's external GNSS connector |
| 3 | PDR slides 11, 12 | **0.96-inch 160x80 TFT LCD** display, and OLED listed as a rejected alternative | Onboard **0.96-inch 128x64 OLED** (I2C, GPIO17/18 per the report). The "alternatives considered" text needs to flip: the OLED is now the chosen display |
| 4 | PDR slides 5, 6 (images) | Display drawn as a separate blue external OLED breakout board | The OLED is built onto the V4 board, not a separate module |
| 5 | PDR slides 7, 10, 14 | **4 buttons**: Select, Send, SOS, Power | **3 buttons**: NEXT, SEND, SOS. Power is handled by the board's power path / a slide switch on the battery lead (PLANNED), not a firmware button |
| 6 | PDR slide 5 image | **5 buttons** drawn (left, right, SEND, SOS, power). Also conflicts with slide 14 inside the same deck | 3 buttons |
| 7 | PDR slide 8 | Packet has GPS latitude/longitude (8 bytes), battery, seq/CRC, "Total: 14 bytes" | Base packet: type, senderID, messageCode, sequenceNumber (5 bytes when packed). LoRa already has a hardware CRC, so no separate check field is needed |
| 8 | PDR slide 8 | "Alert may repeat for reliability" | Fine to keep as an optional idea, but label it PLANNED / optional |
| 9 | PDR slide 9 | Title only ("Subsystem Breakdown & Justification"), slide is empty | Fill it or delete it |
| 10 | PDR slide 7, 12 diagrams | Screen mockups show "GPS: 3D Fix", "Lat/Lon", "Dist: 1.2 km" | Mockups should show selected message, radio status, received message, sender, SOS |
| 11 | Report: button name and pins | "Select" button on GPIO4/5/6 | Rename to **NEXT**. Pins change to **NEXT = GPIO4, SEND = GPIO6, SOS = GPIO47**, because the V4.3 board (which Thanh has) uses GPIO5 to control the radio front-end chip |
| 14 | Report: Project Implementation | Describes waiting for an ACK and retry/timeout after every send as part of normal flow | ACK and retry are now implemented (not yet tested), so this can stay. Make sure it matches the code: normal messages retry once, SOS repeats every 30 s |
| 15 | Report: Firmware section | Plans to split code into many modules (startup, buttons, UI, packet, radio, ACK, battery, GNSS) | Keep `src/main.cpp` + `include/Packet.h`, adding files only when needed |
| 16 | Report (.docx only): Design Specifications | The .docx has no spec table. The PDF in the repo does have one (DS1-DS12) | Copy the PDF's table into the .docx, with the fixes in rows 20-22 |
| 17 | Report: Block Diagram / Schematic | Refers to "Figure 1" and "Figure 2" but neither figure is in the document | Add a system diagram and a wiring/connectivity figure (I can make these) |
| 18 | Report: Block C table | Optional GNSS signal table | OK to keep, but label clearly as optional future expansion |
| 20 | Report PDF: packet format table | 8+ bytes: protocol version, type, sender, message ID, 1-byte sequence, battery %, flags, reserved, future coordinates | Replace with the 5-byte packet the code actually uses (type, sender, code, 2-byte sequence) |
| 21 | Report PDF: DS7 | ">= 24 h in low-duty field mode" | The firmware keeps the radio listening all the time (no sleep modes), so 24 h is unlikely to hold. Change to "battery runtime will be measured" and report the real number |
| 22 | Report PDF: DS9 and DS11 | "Sequence number + ACK/retry logic", display states include "ACK" | ACK is now implemented (not yet tested). Keep DS9/DS11, but word retry accurately: SOS retries every 30 s until acknowledged; normal messages retry once automatically, then show Delivered / No reply |
| 19 | Report: Power section | Datasheet numbers (RX ~75 mA, TX 290-750 mA) | Fine as datasheet values. Do not turn them into a battery-life claim until measured |

No other board names (other than the Wireless Tracker and V4) appear anywhere, and the UC6580 is not named in either file, but the Wireless Tracker's built-in GNSS is what the PDR's GPS content is based on.

## 4. Final architecture

**Hardware (per unit, two units):**

```
 NEXT  SEND  SOS   (momentary buttons to GND, internal pull-ups, active-low)
   |     |    |
   v     v    v
+----------------------------------------+
| Heltec WiFi LoRa 32 V4                 |
|   ESP32-S3  <--I2C-->  128x64 OLED     |
|      |                                 |
|      +--SPI-->  SX1262 LoRa  ---> antenna  ~~~ LoRa ~~~>  Unit B
|   power path / charger <-- USB-C (dev) |
+----------------------------------------+
            ^
   1-cell LiPo 3.7 V (final prototype)
```

**Radio:** raw peer-to-peer LoRa, US 902-928 MHz board variant. Starting point from the report: 915 MHz, BW 125 kHz, SF 10, CR 4/5, CRC on, moderate TX power. Both units must use identical settings.

**Software:** VS Code + PlatformIO, Arduino framework, RadioLib for the SX1262, ThingPulse SSD1306 library for the OLED. PC simulations and tests in plain C++ with g++ (`sim/`).

**Packet (base version):**

| Field | Type | Notes |
|-------|------|-------|
| type | 1 byte | 0 = NORMAL_MESSAGE, 1 = SOS_MESSAGE |
| senderID | 1 byte | Device A = 1, Device B = 2 |
| messageCode | 1 byte | 0-4 presets, 99 = SOS |
| sequenceNumber | 2 bytes | per-device counter starting at 0 |

5 bytes on air when packed by hand. Optional later: ack field, battery %. RSSI is measured by the receiving radio, so it never needs to be in the packet.

**Preset list:** 0 I'm OK, 1 Need Help, 2 Heading Back, 3 Delayed, 4 Stay Put, 5 On My Way, 99 SOS. "On My Way" was added so the other person can answer Need Help or SOS (the automatic Delivered only means the radio got it, not that someone is coming). Need Help = non-urgent (twisted ankle, low on water). SOS = real emergency, repeats until confirmed. Every message fits on one OLED line.

## 5. Features

**Required (core project)**
- 5 preset messages, NEXT cycles and wraps
- SEND transmits selected message
- SOS (hold ~2 s) sends SOS packet, bypasses selection
- Packet with type, sender ID, message code, sequence number
- Real two-way LoRa between two V4 boards
- OLED shows startup, selected message, radio status, sending/sent, received message + sender, SOS alert
- Runs from LiPo battery during a test session
- Prototype protective enclosure
- Reliability test (sent / received / % / RSSI / distance)

**Optional (if time allows after core works)**
- Receiver shows RSSI of last packet
- Battery voltage reading on screen
- Duplicate detection using sequence numbers
- Buzzer or LED on SOS receive

**Stretch goals** (ACK / "Delivered" was moved into the build on request, along with repeating SOS and a range test mode)
- External GNSS module, coordinates attached to SOS
- Sleep modes / low-duty listening for longer battery life
- Range comparison with a different antenna

## 6. Roadmap (no more sprint framing, just what's left to finish)

| Step | Status |
|------|--------|
| Packet format, presets, encode/decode, PC tests | IMPLEMENTED, TESTED on PC (`sim/packet_tests.cpp`, 28/28) |
| Two-device simulation through the same 5-byte encoding | SIMULATED (`sim/two_device_sim.cpp`) |
| Full firmware: OLED, 3 buttons, SOS hold, LoRa TX/RX, received/SOS screens, battery voltage, serial test commands | IMPLEMENTED, compiles for ESP32-S3. **Not yet run on a board** |
| Added on request: delivery confirm (ACK), SOS repeats every 30 s until acknowledged, range test mode | IMPLEMENTED, compiles. **Not yet run on a board** |
| Flash both boards, step-by-step bring-up (`docs/hardware-setup-guide.md`) | PLANNED (needs Thanh with the boards) |
| Wire the 3 buttons | PLANNED |
| Battery operation | PLANNED |
| Enclosure | PLANNED |
| Reliability + range testing | PLANNED |
| Update report + slides with real results | PLANNED |

## 7. Major risks

| Risk | Why it matters | Mitigation |
|------|----------------|------------|
| First hardware run finds a pin or library issue | Firmware has only been compiled, not run | Bring-up checklist tests one thing at a time (serial, OLED, radio init, TX/RX, buttons) |
| V4 board support in PlatformIO / pin definitions | No official V4 board entry; V4.3 front-end chip differs from V4.2 | Uses the generic ESP32-S3 board. Pins taken from the Meshtastic V4 variant file; front-end revision detected at boot |
| Transmitting without the antenna attached | Can damage the SX1262 front end | Always attach antenna before any TX test |
| Button pin choice clashes with board functions | GPIO5 is used on V4.3; some pins are strapping pins | Using GPIO4, 6, 47 (none are strapping or used on the V4.3). Serial commands let you test before wiring |
| Battery wiring / connector polarity | LiPo JST polarity is not standardized | Check polarity with a meter before plugging in |
| Range lower than expected | Terrain, antenna, body blocking | Report measured range only; test outdoors as soon as two boards talk on the bench |
| Demo-day RF interference or indoor demo | Professor may see it indoors | Indoor short-range demo is fine; outdoor results go in the report with data |
| Solo schedule | Report + slides compete with code time | Keep code small; reuse the review and test logs for report sections |

## 8. Before hardware vs. after hardware

**Can do now (no boards):** preset table, selection, packet struct, sequence numbers, SOS logic, packet encode/decode to bytes, two-device simulation, UI state machine and screen text, SOS 2-second hold logic (simulated with timing), test cases, report fixes (items in section 3), updated PPT, diagrams, spec table, test plans and blank test-log tables, platformio.ini draft.

**Must wait for boards:** PlatformIO upload to ESP32-S3, actual OLED drawing, real GPIO buttons and debounce tuning, SX1262 init and LoRa settings, real TX/RX, RSSI values, battery operation, enclosure fit, all range and reliability measurements.
