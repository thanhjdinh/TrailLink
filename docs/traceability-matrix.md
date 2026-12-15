# TrailLink requirements traceability matrix

This maps every design spec (DS1-DS12) and software verification test (SV1-SV6) from the report to where it lives in the project, how it gets tested, and the result.

**Status words used here**
- **IMPLEMENTED**: the code or design for it exists and compiles. Not yet run on hardware.
- **TESTED (PC)**: checked on a PC, either a unit test or the two-device simulation.
- **TESTED (HW)**: checked on the real boards. **Nothing is at this level yet.**
- **PLANNED**: a test procedure exists, but it hasn't been done yet.
- **NOT STARTED**: no work has been done on it yet.

Test IDs like S4, F3 and P7 refer to `docs/hardware-setup-guide.md` (Parts 7-9). PC test output is saved in `docs/test-results/`.

Last updated: 2026-12-15. All hardware results are still blank.

---

## Design specifications (DS)

| Spec | Requirement (report) | Target | Where it's handled | Status | How it's verified | Result |
|------|----------------------|--------|--------------------|--------|-------------------|--------|
| DS1 | Outdoor line-of-sight message range | >= 500 m with >= 90% success | Range test mode, `startRangeTest()` / `checkRangeTest()` / `handleAck()` in `src/main.cpp`. The pinging unit shows `replies/sent %` on screen. Each reply logs `PONG,seq,rssi,snr,replies,sent` | IMPLEMENTED | Part 9 field test: hold NEXT 3 s, walk to the measured distance, and let it run for at least 20 pings. The last `PONG` line gives the success %. The pinging unit's % is round trip (ping there **and** ACK back), so it's a stricter test than one-way | ____ m, ____ % (n = ____) |
| DS2 | End-to-end message latency | <= 5 s typical | Delivery timing in `sendSelectedMessage()` / `handleAck()`. The clock starts when SEND is pressed and stops when the ACK arrives. The DELIVERED screen shows `in ___ ms`, the log prints `DELIVERED,seq,ms,retried`, and serial `c` prints the average and max | IMPLEMENTED | Test F16: SEND 10 times, then `c`. The time measured is a full round trip (message + ACK), so it's an upper bound on one-way latency | avg ____ ms, max ____ ms |
| DS3 | Emergency message access | SOS in <= 2 user actions | One dedicated SOS button: hold 2 s = 1 action, with no menu. `SOS_HOLD_MS` in `main.cpp` | IMPLEMENTED | Tests F6 (a tap does **not** send) and F7 (a 2 s hold sends). Demo | ____ |
| DS4 | Preset message count | >= 5 messages | 6 presets in `include/Packet.h` (`NUM_PRESETS`, `PRESET_MESSAGES`) | IMPLEMENTED, TESTED (PC) | `sim/packet_tests.cpp` checks all 6 and the NEXT wraparound (28/28 pass, see `docs/test-results/pc-packet-tests.txt`). On hardware: test F2 | PC: pass. HW: ____ |
| DS5 | Startup to ready screen | <= 10 s | `setup()`: logo 1.5 s, self test, find-other-unit (2 s timeout), then home. Expected about 6-7 s | IMPLEMENTED | Test S4: stopwatch from plugging in to the home screen | ____ s |
| DS6 | Two-node prototype hardware cost | <= $120 estimated | Parts list | NOT STARTED | BOM review: list every part with its real price (boards, antennas, batteries, buttons, breadboards/wire, enclosure material) | $ ____ |
| DS7 | Battery-backed operating time | report says ">= 24 h in low-duty mode" | The firmware has no sleep mode. The radio listens all the time, so 24 h is not expected to hold. The report should change this to "measured runtime" | PLANNED | Test P7: full charge, run until the screen goes dark. Record the battery mAh | ____ h ____ min with ____ mAh |
| DS8 | User I/O logic level | 3.3 V only, no level shifting | Buttons go from GPIO to GND and use the ESP32's internal pull-ups to 3.3 V. Nothing external drives a pin. See the assembly schematic and `HeltecV4.h` | IMPLEMENTED (by design) | Schematic review: no external voltage on any GPIO | ____ |
| DS9 | Packet integrity handling | sequence number + ACK/retry logic | `Packet.h`: 16-bit sequence, length + range validation in `bytesToPacket()`, `isDuplicate()`. `main.cpp`: ACK for every NORMAL/SOS/PING, one retry with the **same** seq, then NO REPLY. SOS repeats every 30 s until ACKed. Duplicates are ACKed again but not shown twice | IMPLEMENTED, TESTED (PC) | PC: 28 unit tests, plus the two-device sim (out of range, then lost ACK, retry, duplicate suppressed; see `docs/test-results/pc-two-device-sim.txt`). HW: F3, F5, F9, F14 | PC: pass. HW: ____ |
| DS10 | Future GPS expansion path | UART header reserved and documented | GPS is not in the base project. The V4 has a GNSS connector, and its pins (GPIO 38-42 area, J3) are left unused on purpose. See the pin table in hardware guide Part 4 | IMPLEMENTED (documented only) | Pin/signal review: confirm no TrailLink signal uses the GNSS pins | ____ |
| DS11 | Display feedback states | ready, send, receive, ACK, error, low battery | Home `Radio: Ready`. `SENT`. `FROM UNIT x`. `DELIVERED in ___ ms`. Errors: `Radio: ERROR`, `SEND FAILED`, `NO REPLY`, self-test `FAIL`. **Low battery: `LOW BATTERY` on home below 3.5 V** (new) | IMPLEMENTED | Demo checklist F1, F3, F5, F7 and S1. Low battery: F15 (serial `v` fakes 3.30 V) and P7 (real drain) | ____ |
| DS12 | Prototype mass per node | <= 250 g target | Enclosure (Part 10) | NOT STARTED | Weigh each finished unit on a kitchen scale | A ____ g, B ____ g |

## Software verification tests (SV)

| Test | What is tested | Pass criteria (report) | Where in the project | Status | Result |
|------|----------------|------------------------|----------------------|--------|--------|
| SV1 | Preset message menu | correct wraparound, no multi-trigger bounce | Wraparound: `sim/packet_tests.cpp`. Bounce: 30 ms debounce in the `Button` struct. HW: test F2 (press NEXT 12 times and count 12 steps) | Wrap: TESTED (PC). Bounce: PLANNED | PC wrap: pass. HW: ____ |
| SV2 | Packet encode/decode | decoded fields equal encoded fields | `sim/packet_tests.cpp`: round trip of every type, plus rejecting bad lengths and codes | TESTED (PC) | 28/28 pass |
| SV3 | One-way transmission | receiver displays the correct message | Test F3 / F4 (each direction). Bring-up steps 7-8 first | PLANNED | ____ |
| SV4 | ACK handling | sender reports ACK or timeout correctly | PC: two-device sim options 8 and 9. HW: F3 (DELIVERED), F5 (retry then NO REPLY), F16 (timing) | TESTED (PC), HW PLANNED | PC: pass. HW: ____ |
| SV5 | Low-battery status path | warning appears at the intended threshold | Injected value: serial `v` forces 3.30 V (test F15). Real: P7 notes when `LOW BATTERY` appears, and P6 checks the reading against a multimeter | IMPLEMENTED | ____ |
| SV6 | Outdoor range and success rate | meets DS1 | Same as DS1 | PLANNED | ____ |

## Evidence to collect for the final report

- [ ] Serial logs saved as `.txt` for: S1-S4, F3/F4, F5, F7, F9, F15, F16, and every range test (in `docs/test-results/`)
- [ ] Photos: both units wired, both screens showing a delivered message and an SOS alert
- [ ] Short video: SEND then DELIVERED, SOS then the alert with the LED blinking
- [ ] Range test table: distance, pings sent, replies, %, average RSSI, location description
- [ ] Battery runtime (P7) and multimeter check (P6)
- [ ] Parts list with prices (DS6) and weights (DS12)

## Report wording to change (so it matches the build)

- DS7: change ">= 24 h in low-duty field mode" to "battery runtime measured: ____ h with a ____ mAh cell".
- DS9 / DS11: ACK, retry and the low-battery warning now exist. Describe retry accurately: normal messages retry once, and SOS repeats every 30 s until acknowledged.
- DS2: say that the measured value is the round trip (message + ACK), which is an upper bound on one-way latency.
