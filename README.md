# TrailLink

Two handheld off-grid communicators that send preset messages and SOS alerts directly to each other over LoRa. They need no Wi-Fi, cellular service or internet.

This is a senior computer engineering capstone (490A), built as a solo project by Thanh Dinh.

## Hardware

- 2x Heltec WiFi LoRa 32 **V4.3**, 915 MHz (ESP32-S3 + SX1262 LoRa + 0.96" 128x64 OLED)
- 3 push buttons per unit: NEXT (GPIO4), SEND (GPIO6), SOS (GPIO47), each wired to GND
- 1-cell LiPo battery per unit
- Prototype protective enclosure (not waterproof)

## How it works

- **Startup:** logo, then a self test (display, radio, battery, stuck buttons), then one ping to see if the other unit is in range
- **NEXT** cycles through: I'm OK, Need Help, Heading Back, Delayed, Stay Put, On My Way
- **SEND** transmits the selected message over LoRa. The other unit replies automatically, so the sender shows **DELIVERED**, or **NO REPLY** after one automatic retry
- **SOS**: hold it for 2 seconds to send an emergency packet (a short tap cancels). It repeats every 30 s until the other unit acknowledges it. Hold for 4 s to cancel
- **Hold NEXT 3 s**: range test mode. Pings every 3 s, and both screens show live success % and signal strength
- The other unit shows the message, which unit sent it, and the RSSI. It stays on screen until a button is pressed
- A received SOS stays on screen with a blinking LED until a button is pressed

Packets are 5 bytes: type (normal, SOS, ACK, ping), sender ID, message code (0-5, or 99 for SOS), and a 2-byte sequence number. See `include/Packet.h`.

## Status

Spec-by-spec status is in `docs/traceability-matrix.md`.

| Feature | Status |
|---------|--------|
| Packet format, presets, encode/decode | IMPLEMENTED, TESTED on PC (28/28) |
| Two-device protocol incl. ACK | SIMULATED on PC |
| Firmware (OLED, buttons, SOS hold, LoRa TX/RX, battery voltage) | IMPLEMENTED, compiles. **Not yet run on hardware** |
| Delivery confirm (ACK), repeating SOS, range test mode | IMPLEMENTED, compiles. **Not yet run on hardware** |
| Startup logo, self test, find-other-unit ping | IMPLEMENTED, compiles. **Not yet run on hardware** |
| Low-battery warning, delivery time (ms), range-test running totals | IMPLEMENTED, compiles. **Not yet run on hardware** |
| Real LoRa between two boards | PLANNED (step-by-step in `docs/hardware-setup-guide.md`) |
| Battery operation, enclosure | PLANNED |
| Range and reliability | PLANNED, will be measured outdoors |

## Repo layout

```
platformio.ini        board config (unitA / unitB environments)
src/main.cpp          firmware for the Heltec boards
src/bringup/          small hardware tests, one per bring-up step (step1 ... step9)
include/Packet.h      packet format + preset messages (shared by firmware and sims)
include/HeltecV4.h    board pins + radio front-end setup (set R2 / R8 here)
include/Logo.h        32x32 startup logo bitmap
sim/                  PC programs: packet tests, two-device protocol simulation
                      firmware_sim/: the real firmware x2 over a simulated LoRa link
benchtwin/            one unit in the BenchTwin online simulator
docs/                 report PDF, project review, hardware setup guide + test tables
                      traceability-matrix.md: every DS/SV spec -> code -> test -> result
                      test-results/: saved test output (PC tests so far)
                      schematic/: KiCad project (kicad/) + PNG/PDF wiring and system diagrams
```

## Flash the boards

Open the folder in VS Code with PlatformIO, then:

```
pio run -e unitA -t upload     # board A
pio run -e unitB -t upload     # board B
pio device monitor             # serial monitor, 115200 baud
```

Serial commands for testing: `n` NEXT, `s` SEND, `o` SOS start/cancel, `r` range test start/stop, `c` show counters and delivery times, `v` fake low battery on/off (for testing the warning).

## Run the PC tests and simulation

```
g++ -std=c++17 -Wall -Wextra sim/packet_tests.cpp -o sim/packet_tests
./sim/packet_tests

g++ -std=c++17 -Wall -Wextra sim/two_device_sim.cpp -o sim/two_device_sim
./sim/two_device_sim
```

Two units running the real firmware over a simulated LoRa link, with both screens in the terminal
(see `sim/firmware_sim/README.md`):

```
g++ -std=c++17 -O1 -pthread -Isim/firmware_sim/mock -Iinclude sim/firmware_sim/*.cpp -o sim/firmware_sim/traillink_sim
./sim/firmware_sim/traillink_sim
```
