# TrailLink Hardware Bring-Up and Test Plan

Board: Heltec WiFi LoRa 32 **V4.3**, 915 MHz (both units)
Firmware: `src/main.cpp` (same code on both boards, `unitA` = ID 1, `unitB` = ID 2)

> Status: the firmware **compiles** for the ESP32-S3 (checked with Arduino-ESP32 2.0.17 and 3.3.5, RadioLib 7.8.1, ThingPulse SSD1306 4.6.2) but has **not been run on a board yet**. Every result table below is blank on purpose. Fill it in with what you actually see.

---

## 0. Safety first

- **Screw the antenna on before powering the board.** Transmitting with no antenna can damage the radio.
- Check LiPo connector polarity with a multimeter before plugging a battery in. JST polarity is not standard between sellers.
- Keep the two boards at least ~1 m apart for bench tests. Too close can overload the receiver.

## 1. One-time setup

1. Install VS Code and the PlatformIO extension.
2. Clone the repo and open the `TrailLink` folder in VS Code.
3. PlatformIO downloads the ESP32 platform and the two libraries automatically on the first build (it can take a few minutes).

## 2. Flash both boards

1. Plug in board A with USB-C.
2. In the PlatformIO toolbar pick environment **unitA**, then click **Upload** (or run `pio run -e unitA -t upload`).
3. If the upload can't find the port: hold the **PRG** button, tap **RST**, let go of PRG, then upload again. After the upload, tap RST.
4. Open the **Serial Monitor** (115200 baud).
5. Label board A with tape. Repeat with board B using environment **unitB**.

## 3. Bring-up checklist (one thing at a time)

| # | Check | What you should see | Result |
|---|-------|---------------------|--------|
| 1 | Serial output | `TrailLink starting, Unit A (ID 1)` | |
| 2 | Board detected | `Board revision: V4.3 (KCT8103L front end)` | |
| 3 | Radio init | `Radio ready, listening` (if it says `Radio init FAILED, code X`, send me the code) | |
| 4 | OLED startup | "TRAILLINK / Unit A / Starting..." then the home screen | |
| 5 | OLED orientation | Text right side up. If it's upside down, delete the `flipScreenVertically()` line | |
| 6 | Serial NEXT | Type `n` in the serial monitor and press Enter. The selected message changes on the OLED | |
| 7 | Serial SEND | Type `s` on A. Serial shows a `TX,...` line and the OLED shows SENT | |
| 8 | **First real LoRa** | After `s` on A, board B prints an `RX,1,...` line and shows "FROM UNIT A" with the message | |
| 9 | Reverse direction | `s` on B shows up on A | |
| 10 | Serial SOS | `o` on A. B shows the SOS screen and the white LED blinks until you press a button (once buttons are wired) or type `n` | |
| 11 | Battery reading | Home screen shows a voltage. Compare it with a multimeter on the battery once one is connected | |

Check 8 is the big milestone: **the first real LoRa message between the two boards**. Until it passes, the project can only say LoRa is "implemented", not "working".

## 4. Button wiring

Each button has two legs: one leg goes to the GPIO pin and the other goes to **GND**. No resistors are needed because the firmware turns on the ESP32's internal pull-ups, so a pressed button reads LOW.

| Button | GPIO | Header pin |
|--------|------|------------|
| NEXT | 4 | check the V4 pin map silkscreen |
| SEND | 6 | check the V4 pin map silkscreen |
| SOS | 47 | check the V4 pin map silkscreen |
| (all) | GND | any GND pin |

GPIO5 is **not** used. On the V4.3 it controls the radio front-end chip.

| # | Button test | Expected | Result |
|---|-------------|----------|--------|
| B1 | Press NEXT 6 times | Goes I'm OK, Need Help, Heading Back, Delayed, Stay Put, then back to I'm OK. Exactly one step per press | |
| B2 | Press SEND once | Exactly one `TX` line in serial (no double sends from bounce) | |
| B3 | Tap SOS quickly | "HOLD FOR SOS" appears, then it goes back home. **Nothing sent** | |
| B4 | Hold SOS for 2+ s | One SOS sent. Holding longer does not send more | |
| B5 | Received SOS, press any button | The alert clears. That press does not also send anything | |

## 5. Reliability test (indoors first, then outdoors)

1. Put the boards at the distance you're testing. Plug the **sender** into a laptop with the serial monitor open.
2. Type `t`. The sender sends 20 packets, 2 s apart.
3. On the receiver, count the `RX` lines, or type `c` to get the counters. Use the sequence numbers to see exactly which packets were missed.
4. Write down the RSSI and SNR shown in the `RX` lines.

Serial log format (copy and paste into a spreadsheet):
- Sender: `TX,sequence,code,text`
- Receiver: `RX,from,sequence,code,text,rssi,snr`

| Location / conditions | Distance | Sent | Received | Success % | Avg RSSI (dBm) | Avg SNR (dB) |
|-----------------------|----------|------|----------|-----------|----------------|--------------|
| Bench (indoors) | ~1 m | 20 | | | | |
| | | 20 | | | | |
| | | 20 | | | | |

## 6. Range test (outdoors)

Keep increasing the distance until the success rate drops off, or until you run out of open space. Measure the distance with a phone map or by pacing. Note the terrain, whether you had line of sight, and the height of each unit.

| Distance | Line of sight? | Sent | Received | Success % | Avg RSSI | Notes |
|----------|----------------|------|----------|-----------|----------|-------|
| | | 20 | | | | |
| | | 20 | | | | |
| | | 20 | | | | |
| | | 20 | | | | |

The report should state the furthest distance that still got at least 90% (the DS1 target is >= 500 m at >= 90%). That claim needs this table filled in first.

## 7. Battery test

1. Charge both batteries over USB.
2. Unplug USB and confirm both units boot and exchange messages on battery alone.
3. Optional runtime test: leave one unit running from a full charge and check every 30-60 minutes until it shuts off.

| Unit | Battery (mAh) | Start V | Works on battery only? | Runtime (if measured) |
|------|---------------|---------|------------------------|-----------------------|
| A | | | | |
| B | | | | |

## 8. LoRa settings used (both boards)

915.0 MHz, BW 125 kHz, SF10, CR 4/5, sync word 0x12 (private), CRC on, preamble 8, SX1262 power 10 dBm (the V4 front-end amplifier adds roughly 10 dB on top, so it's not the board's max power). These match the report's "first-pass configuration".
