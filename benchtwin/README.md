# TrailLink on BenchTwin

A simulated TrailLink unit on [BenchTwin](https://benchtwin.com), running the real firmware
(`src/main.cpp`) with a few small changes for the simulator.

## Open it

1. Go to benchtwin.com and press **Start building**.
2. **File ▸ Import ▸ Project code or link…**
3. Either choose `traillink-unitA.benchtwin.json` under *Choose a file…*, or paste the whole
   contents of `traillink-unitA-project-code.txt` into the box, then press **Open project**.
4. Press the green ▶ (Upload & simulate).

## What's on the bench (Unit A)

| Real TrailLink unit | BenchTwin part | Pins (same GPIOs as the Heltec V4) |
|---|---|---|
| Heltec WiFi LoRa 32 V4 (ESP32-S3R2) | ESP32-S3-DevKitC-1-N8R2 | – |
| SX1262 on the Heltec board | SX1262 LoRa module | NSS 8, SCK 9, MOSI 10, MISO 11, RST 12, BUSY 13, DIO1 14 |
| 0.96" SSD1315 OLED on the Heltec board | 0.96" SSD1306 I2C OLED, 128x64 | SDA 17, SCL 18 |
| NEXT / SEND / SOS buttons to GND | 3 tactile buttons to GND | 4 / 6 / 47 |
| 100 µF across 3V3 and GND | 100 µF 10 V electrolytic | 3V3, GND |
| LiPo on the BAT socket | 1S 1000 mAh LiPo + TP4056 charger (stands in for the Heltec's on-board charger) | charger IN from 5V |
| Battery divider 390k / 100k on the Heltec | R1 390k + R2 100k | IO1 |
| White LED on the Heltec | red LED + 330 Ω | IO35 |
| Antenna on the LoRa IPEX socket | not modelled (the simulated radio has no antenna pin) | – |

## Firmware changes (`traillink_benchtwin.ino`)

1. `Packet.h`, `HeltecV4.h` and `Logo.h` are pasted into one file (BenchTwin takes one sketch).
2. The OLED goes through a small `SSD1306Wire` adapter on Adafruit_SSD1306, because BenchTwin
   doesn't simulate the ThingPulse library. ArialMT 10 / 16 become the Adafruit text sizes 1 / 2,
   so the screens look blockier than on the real board.
3. The battery reading uses `analogRead` instead of `analogReadMilliVolts`.
4. `unitText()` replaces `String(unitLetter(...))`, which BenchTwin prints as a number ("65" for A).
5. Unit B stand-in (see below).

Everything else, including the packet format, ACK / retry, SOS repeat and cancel, range test,
duplicate check and serial commands, is the same code as `src/main.cpp`.

## Talking to "Unit B"

BenchTwin's free plan runs one board at a time (several boards on one bench is a planned Pro
feature). Its **LoRa radio nearby** card in the Simulate panel is a second radio on the same
915 MHz / SF10 / 125 kHz / sync 0x12 settings, but it can only send text. So this build also
accepts a packet typed as hex text and handles it exactly like the binary packet. After every
send, the serial monitor prints the ACK that Unit B would send back:

```
TX,0,1,1,Need Help
  Unit B ACK to paste: 02 02 01 01 00
```

Paste that into the card's *Text to send to the board* box within 3 s (6 s with the retry).

| Unit B does this | Paste into the LoRa card |
|---|---|
| ACK your message / SOS / ping | the line the serial monitor prints |
| sends "Need Help" | `00 02 01 00 00` (change the 4th byte for each new message) |
| sends "On My Way" | `00 02 05 01 00` |
| sends an SOS | `01 02 63 02 00` |

Bytes are: type, sender, message code, sequence low, sequence high (see `include/Packet.h`).

To try Unit B's side instead, change `#define DEVICE_ID 1` to `2`.

## Tested in the simulator

- Boot: logo, self test (display OK, radio OK, battery 3.90 V, buttons OK), "Unit B not in range"
- NEXT cycles the presets, SEND → "DELIVERED in 606 ms" after the ACK is pasted
- Hold SOS 2 s → SOS SENDING → "SOS REACHED UNIT B" after the ACK
- Incoming SOS from the card → "!! SOS !!" alert and the LED on IO35 blinks
- Hold NEXT 3 s → range test, 1/1 replies counted

Found a real bug while doing this: on the home screen, "Radio: ERROR" was drawn on top of
"Radio: Ready" whenever the battery wasn't low (the `else` belonged to the battery check).
Fixed in both `src/main.cpp` and this build.
