# TrailLink Hardware Setup Guide

Board: **Heltec WiFi LoRa 32 V4.3, 915 MHz** (KCT8103L front-end chip, confirmed by Thanh). Computer: Windows.

This guide goes one piece of hardware at a time. Each part ends with a **CHECKPOINT**. Don't move on until the checkpoint passes.

**Status of everything in this guide: PREPARED.** All step programs **compile** for the ESP32-S3 (Arduino-ESP32 2.0.17, the version PlatformIO uses, for both R2 and R8 settings, with no warnings). None of them has been **uploaded** or **tested** on a board yet. Fill in the "Result" boxes as you go.

Where the information comes from:
- Heltec WiFi LoRa 32 V4 datasheet (V4.2.0): pin headers, OLED, battery input, battery divider, buttons, LED, size
- Heltec V4 product page: package contents, IPEX antenna connectors, SH1.25 battery plug, R2/R8 versions
- Meshtastic firmware board files `heltec_v4` and `heltec_v4_r8`: radio front-end pins, V4.3 detection, R8 pin differences. Heltec's own V4.3 schematic wasn't reachable from here. Where only Meshtastic covers something, the guide says so.

| Status word | Meaning |
|-------------|---------|
| PLANNED | written down, nothing built |
| WIRED | physically connected |
| COMPILED | code builds |
| UPLOADED | code is on the board |
| TESTED | you saw the expected result |

---

## Part 1: Before you plug anything in

### 1.1 Hardware checklist

**Required now**

| Item | What it's for |
|------|---------------|
| 2x Heltec V4 boards | one per TrailLink unit |
| 2x LoRa antennas (in the box) | the radio needs one any time it's powered |
| USB-C **data** cable (2 is easier) | power + programming + Serial Monitor |
| Windows PC | VS Code + PlatformIO |
| Soldering iron + solder | the 18-pin header strips come loose in the bag. They have to be soldered on before the board can plug into a breadboard (needed from Part 4) |
| 2 breadboards | one per unit, for the buttons |
| Male-to-male jumper wires | button to GPIO, button to GND |
| 6x four-leg tactile push buttons | 3 per unit |

**No resistors needed.** The ESP32's internal pull-up resistors do that job (explained in Part 4).

**Required later**

| Item | What it's for |
|------|---------------|
| 2x 3.7 V single-cell LiPo with an SH1.25 2-pin plug | portable power (Part 8) |
| Enclosure material (3D print or project box) | Part 10 |

**Optional but useful**

| Item | What it's for |
|------|---------------|
| Multimeter | checking battery polarity before connecting it (practically required for Part 8) |
| Masking tape + marker | labeling the boards "1" and "2" |

### 1.2 Identify which V4 you have

Two things matter.

1. **Hardware revision, V4.2 or V4.3.** Look at the small chip near the LoRa antenna connector. `KCT8103L` means **V4.3** (yours), and `GC1109` means V4.2. The firmware also detects this by itself and prints it at startup.
2. **Chip version, R2 or R8.** The chip marking may only say `ESP32-S3` plus a date code. The reliable check is the upload log: every PlatformIO upload prints a line like `Features: WiFi, BLE, Embedded PSRAM 2MB (AP_3v3)`. **2MB = R2**, **8MB = R8**. Some pins are different:

| Function | R2 | R8 | Source |
|----------|----|----|--------|
| OLED power switch (Vext, LOW = on) | GPIO36 | GPIO40 | Heltec datasheet (R2), Meshtastic R8 file |
| White LED | GPIO35 | GPIO46 | Heltec datasheet (R2), Meshtastic R8 file |
| Battery divider switch | GPIO37 | none | Heltec datasheet (R2), Meshtastic R8 file |
| GPIO33-37 | usable | **used internally by the memory chip, don't touch** | Heltec product page, espboards pin map |

**Set this once:** open `include/HeltecV4.h` and set `#define HELTEC_V4_CHIP 2` or `8` to match your chip. Every step program and the real firmware read it from there.

The pins TrailLink uses for buttons (GPIO4, 6, 47), the OLED data lines (17, 18) and the radio (2, 5, 7-14) are the same on R2 and R8.

### 1.3 Parts of the board

Lay the board flat, OLED facing up. Find each of these by its printed label (I couldn't confirm exact positions from the docs, so go by the labels, not by a guess):

| Part | What it looks like / does |
|------|---------------------------|
| USB-C connector | on one short edge. Power and programming |
| OLED | 0.96" screen, SSD1315 controller, 128x64 pixels, I2C. Wired on the board, no external wiring |
| ESP32-S3 | big square chip, the microcontroller |
| SX1262 + front end | the LoRa radio and the amplifier chip (KCT8103L), near the antenna connector |
| **RST** button | resets the board (restarts your program) |
| **PRG** button | GPIO0. Held during reset, it puts the board into upload mode |
| 2x IPEX 1.0 connectors | tiny round gold snap connectors. One is **LoRa**, one is **2.4 GHz** (Wi-Fi/BT; the OLED version uses a flat antenna on the screen bracket by default, so leave it empty) |
| 2x SH1.25 2-pin sockets | one **battery**, one **solar**. Don't mix them up |
| 2 rows of 18 holes | the GPIO headers |

The two headers, from the datasheet:
- **J2:** GND, 5V, Ve, Ve, GPIO44 (RX), GPIO43 (TX), RST, GPIO0, 36, 35, 34, 33, **47**, 48, 26, 21, 20, 19
- **J3:** GND, 3V3, 3V3, GPIO37, 46, 45, 42, 41, 40, 39, 38, 1, 2, 3, **4**, 5, **6**, 7

### 1.4 Antenna safety (before USB power, every time)

- The antenna goes on the IPEX connector labeled **LoRa**.
- Use the antenna from the box. It matches your 915 MHz board, and both boards should use the same type.
- Line the antenna cable's round plug up directly over the connector and press straight down with a fingertip until it **clicks**. Don't twist or screw it. To remove it, lift straight up at the connector, never by pulling the cable. These snaps are only meant for a limited number of reconnections.
- **Rule: the antenna is on any time the board has power.** The demo firmware that ships on the board may transmit, and the V4.3 can put out up to about 28 dBm. Transmitting with no antenna reflects that power back into the amplifier and can damage it.

### 1.5 First USB connection (one board)

1. Use a USB-C cable you know carries data (for example one you've used to transfer phone files). Charge-only cables power the board, but Windows never sees it.
2. Plug board 1 into a USB port directly on the PC (not a hub).
3. Expected: the OLED may light up with a demo screen, Windows makes its "device connected" sound, and an LED may light.
4. The V4 has **no CP2102 USB chip** (the V3 had one). It uses the ESP32-S3's built-in USB, so **Windows 10/11 needs no driver**.

### 1.6 Check Device Manager

1. Right-click **Start**, then click **Device Manager**.
2. Expand **Ports (COM & LPT)**.
3. Look for **USB Serial Device (COMx)** or **USB JTAG/serial debug unit**. Unplug and plug back in: the entry that disappears and comes back is your board. Write down the COM number.

**Troubleshooting**

| Problem | Try |
|---------|-----|
| Board doesn't power on | other cable, other USB port |
| Windows doesn't see it / no COM port | other cable (most common cause), other port, then force upload mode: **hold PRG, tap RST, release PRG**. A COM port should appear. That's normal |
| COM port appears and disappears | the demo firmware is probably rebooting over and over. Use the PRG + RST trick. Our own firmware fixes it |
| OLED stays blank | fine for now. The demo firmware might not use it. Part 3 tests the OLED with our own code |
| "Unknown device" with a yellow ! | try another cable/port. If it persists, note the exact name it shows and send it to me |

**CHECKPOINT 1**
- [ ] Antenna clicked onto the **LoRa** connector of both boards
- [ ] Board 1 shows a COM port in Device Manager: COM____
- [ ] Board 2 shows a COM port: COM____
- [ ] Chip marking: ESP32-S3R____, and `HELTEC_V4_CHIP` set to match

---

## Part 2: VS Code, PlatformIO, first upload

### 2.1 Install

1. Install **VS Code** from code.visualstudio.com.
2. Open VS Code. Click the **Extensions** icon on the left bar (four squares), search **PlatformIO IDE**, click **Install**. Wait until it says it's done (it installs its own Python and tools, a few minutes), then restart VS Code when asked.
3. A new **alien-head icon** appears on the left bar. That's PlatformIO.
4. Get the TrailLink repo onto the PC: in VS Code, **File > Open Folder** on your cloned `TrailLink` folder. (If it isn't cloned yet: **Source Control** icon > **Clone Repository** > paste `https://github.com/thanhjdinh/TrailLink`.)
5. PlatformIO sees `platformio.ini` and treats the folder as a project. The first time, it downloads the ESP32 platform and the two libraries. Let it finish (watch the bottom status bar).

### 2.2 What all of this is

| Thing | What it is |
|-------|-----------|
| PlatformIO | a build system inside VS Code. It knows how to compile C++ for the ESP32-S3, download libraries, upload, and open a serial monitor |
| PlatformIO project | a folder with a `platformio.ini`. TrailLink stays **one** project |
| `platformio.ini` | the settings: which chip, which framework, which libraries, which files to build |
| `src/` | code that gets compiled. `src/main.cpp` is the real TrailLink firmware. `src/bringup/` holds the small step tests |
| `include/` | header files. `Packet.h` = packet format + messages. `HeltecV4.h` = board pins |
| libraries | you don't download them by hand. They're listed under `lib_deps` and PlatformIO fetches them into a hidden `.pio` folder |
| Compile | PlatformIO turns the C++ into a binary for the ESP32-S3 |
| Upload | PlatformIO sends that binary over USB into the board's flash memory. It stays there after unplugging |
| Serial Monitor | a text window showing what the board prints with `Serial.println()`, and where you can type to it |

### 2.3 `platformio.ini` line by line

```ini
[env]                                  ; settings shared by every environment below
platform = espressif32@^6.9.0          ; the ESP32 toolchain (Arduino-ESP32 2.0.x underneath)
board = esp32-s3-devkitc-1             ; generic ESP32-S3 board
framework = arduino                    ; use Arduino functions (setup/loop, digitalRead, Serial...)
monitor_speed = 115200                 ; serial monitor speed, matches Serial.begin(115200)
lib_deps =
    jgromes/RadioLib@^7.8.1            ; driver for the SX1262 LoRa radio
    thingpulse/ESP8266 and ESP32 OLED driver for SSD1306 displays@^4.6.1   ; OLED driver
build_flags =
    -DARDUINO_USB_MODE=1               ; use the S3's built-in USB...
    -DARDUINO_USB_CDC_ON_BOOT=1        ; ...and make Serial come out of it
build_src_filter = +<*> -<bringup/>    ; normally build everything in src/ except the step tests

[env:unitA]                            ; real firmware for board A
build_flags = ${env.build_flags} -DDEVICE_ID=1

[env:step1_serial_led]                 ; one environment per bring-up step
build_src_filter = +<bringup/step1_serial_led.cpp>   ; build ONLY this file
```

**Why the generic S3 board instead of a Heltec V4 board?** PlatformIO's official ESP32 platform has a Heltec **V3** board entry but no V4. The V3 entry assumes V3 hardware (8 MB flash inside the chip, a CP2102 USB chip), so reusing it would be wrong. The V4 is "an ESP32-S3 with 16 MB flash and native USB", so the generic ESP32-S3 board plus the two USB flags is the honest match, and every V4-specific pin lives in `HeltecV4.h`. (The generic board assumes 8 MB of flash. That's fine on a 16 MB board; it just leaves half unused, and TrailLink is under 0.5 MB.)

**Why not the Heltec Arduino library?** Not needed. RadioLib drives the SX1262 directly and the ThingPulse library drives the OLED. Fewer layers means fewer surprises.

### 2.4 Step 1: serial + LED (`step1_serial_led`)

Goal: prove the board runs **your** code. No OLED, radio or buttons.

1. Bottom blue status bar: click the environment selector (it shows something like `env:unitA`) and pick **step1_serial_led**.
2. Click the **checkmark** (Build) in the bottom bar. Expected: `SUCCESS` in the terminal. That's **COMPILED**.
3. Board 1 plugged in (antenna on). Click the **right arrow** (Upload). PlatformIO finds the COM port by itself. Expected: progress percentages, then `SUCCESS`. That's **UPLOADED**.
4. Press **RST** on the board once.
5. Click the **plug icon** (Serial Monitor). Baud is already 115200 from `platformio.ini`.

Expected output:
```
TrailLink board starting...
Chip setting in HeltecV4.h: ESP32-S3R2
alive 1
alive 2
alive 3
```
and the white LED blinks once per second. That's **TESTED**.

**Do I need to hold PRG/BOOT?** Usually no. PlatformIO resets the board into upload mode by itself over USB. Only if the upload fails with "Failed to connect" or "No serial data received":
1. Hold **PRG**, tap **RST**, release **PRG** (the board is now in upload mode, and the screen may go blank).
2. Click Upload again.
3. When it says SUCCESS, tap **RST** to start the program.

**Troubleshooting**

| Problem | Try |
|---------|-----|
| Build fails on first try | wait for library downloads to finish, build again. Send me the first red error line |
| Upload: port not found / failed to connect | PRG + RST trick above. Close the Serial Monitor first (it holds the port) |
| Upload works but no text in monitor | press RST with the monitor open. The COM number can change after upload: close and reopen the monitor |
| Text but no blink | check `HELTEC_V4_CHIP` (R2 LED = GPIO35, R8 LED = GPIO46) |
| Garbage characters | monitor speed isn't 115200 |

**CHECKPOINT 2**
- [ ] step1 compiles (SUCCESS)
- [ ] step1 uploads to board 1 and board 2
- [ ] Serial Monitor shows `TrailLink board starting...` and the counter
- [ ] LED blinks

---

## Part 3: OLED test (`step2_oled`)

- **Library:** ThingPulse "ESP8266 and ESP32 OLED driver for SSD1306 displays". The V4's SSD1315 controller accepts the same commands as the SSD1306 (Meshtastic drives it the same way).
- **Interface:** I2C. SDA = GPIO17, SCL = GPIO18, reset = GPIO21 (Heltec datasheet). All wired on the board, **no external wiring**.
- **Resolution:** 128x64. **Address:** 0x3C (the datasheet doesn't list the address; 0x3C is the standard one for these screens and what the Heltec and Meshtastic code uses. If the screen stays blank, this is one thing we'd check).
- **Power:** the OLED is powered through the board's switchable "Vext" rail, which is ON when its pin is LOW (GPIO36 on R2, GPIO40 on R8). `powerOnOLED()` in `HeltecV4.h` turns it on and pulses the reset line. Forgetting this is the #1 reason these screens stay blank.

What the code does, in order: turn on Vext, reset the screen, `display.init()`, clear the buffer, draw three lines into the buffer, then `display.display()` copies the buffer to the actual screen.

Upload **step2_oled**. Expected screen:
```
TRAILLINK
Board 1
OLED OK
```

| Problem | Try |
|---------|-----|
| Blank screen | check `HELTEC_V4_CHIP` (wrong Vext pin = no power to the screen). Press RST. Send me the serial output |
| Upside down | delete the `display.flipScreenVertically();` line (in all the step files and main.cpp) |
| Garbled pixels | press RST. If it stays garbled, tell me |

**CHECKPOINT 3**
- [ ] Both boards show TRAILLINK / Board 1 / OLED OK
- [ ] Text the right way up (or flip line removed)

---

## Part 4: Buttons

### 4.1 Solder the headers (both boards)

The buttons connect to header pins, so the 2x 18-pin strips need soldering now. Insert them from the bottom (pins pointing **down**, away from the OLED) so the board sits on the breadboard screen-up. A trick: push the header strips into the breadboard first, set the board on top, and solder. The breadboard holds everything straight.

Once it's on the breadboard, check that there's a free row of holes next to GPIO4, GPIO6, GPIO47 and a GND pin. The board is 25.4 mm wide, so on some breadboards it covers most holes. If you can't reach a pin, use two breadboards side by side (one under each header row).

### 4.2 Which pins and why

The firmware uses **INPUT_PULLUP**. Inside the ESP32 is a resistor from the pin to 3.3 V that you switch on in code. Wire the button between the pin and GND:

```
   3.3 V
     |
  [internal pull-up resistor]   <- inside the ESP32, turned on by INPUT_PULLUP
     |
   GPIO ----------+
                  |
               [button]
                  |
                 GND
```

- **Released:** nothing pulls the pin down, so the resistor holds it **HIGH**.
- **Pressed:** the button connects the pin straight to GND, so it reads **LOW**.

That's why the code says `pressed = (digitalRead(pin) == LOW)`. External resistors would do the same job, but they're extra parts and extra wires for no benefit here.

How the three pins were picked. Each one had to be on a header, not used by the radio/OLED/USB/front end, not a boot "strapping" pin, and the same on R2 and R8:

| GPIO | On header? | Used by board? | Strapping pin? | OK for TrailLink? |
|------|-----------|----------------|----------------|-------------------|
| **4** | J3 | only by the optional "QuickLink" I2C connector, which we don't use | no | **yes: NEXT** |
| 5 | J3 | **V4.3 radio front end (CTX)** | no | **no** (this is why the report's GPIO4/5/6 plan changed) |
| **6** | J3 | no | no | **yes: SEND** |
| **47** | J2 | no | no | **yes: SOS** |
| 0, 3, 45, 46 | yes | 0 = PRG button, 46 = R8 LED | yes | no |
| 2, 7 | J3 | radio front end | no | no |
| 19, 20 | J2 | USB data lines | no | no |
| 33-37 | J2/J3 | R2: Vext/LED/ADC; R8: memory chip | no | no |
| 38-42 | J3 | GNSS connector + JTAG | no | avoid |

**Wiring table (both units identical)**

| Button | Board pin | Other side of button |
|--------|-----------|----------------------|
| NEXT | GPIO4 (J3) | GND |
| SEND | GPIO6 (J3) | GND |
| SOS | GPIO47 (J2) | GND |

### 4.3 How a 4-leg tactile button works

A 4-leg button has two pairs of legs that are **always connected inside**. Pressing it connects pair A to pair B.

```
   leg 1 ===== leg 2      <- always connected (pair A)
     |  [button]  |
   leg 3 ===== leg 4      <- always connected (pair B)

   pressing connects pair A to pair B
```

Which legs are paired: usually the legs that are **farther apart** are already connected. If you're not sure, use a multimeter in continuity (beep) mode. Two legs that beep **without** pressing are a pair.

**Simplest safe wiring:** use two legs that are **diagonally opposite** (for example leg 1 and leg 4). Diagonal legs are always on different pairs, so it works whichever way the button is rotated.

Place the button so it **straddles the breadboard's center gap**. That way each pair of legs sits in different breadboard rows.

```
  breadboard
  row 10:  [leg1]  |gap|  [leg2]
  row 12:  [leg3]  |gap|  [leg4]

  jumper: GPIO4  -> row 10, same side as leg1
  jumper: GND    -> row 12, same side as leg4   (diagonal from leg1)
```

### 4.4 Step 3: one button (`step3_one_button`)

1. Wire **only NEXT**: GPIO4 to one leg, GND to the diagonal leg.
2. Upload **step3_one_button**, open the Serial Monitor.

Expected:
```
One button test
NEXT released
NEXT pressed      <- when you push
NEXT released     <- when you let go
```
You might sometimes see extra pressed/released lines from one push. That's **bounce** (next section). It's expected in this step.

| Problem | Try |
|---------|-----|
| Says "pressed" all the time without touching | the two wires are on legs that are always connected. Move one wire to the diagonal leg |
| Never changes | wire not on GPIO4 or not on GND. Check with continuity beep from the pin to the button leg |

### 4.5 Bounce and debouncing

When the metal contacts in a button close, they physically bounce for a few milliseconds, so the pin flickers LOW-HIGH-LOW before it settles. The ESP32 is fast enough to see every flicker as a separate press.

The fix in software: **only accept a change after the reading has stayed the same for 30 ms.** Every time the raw reading changes, restart a timer. When the timer reaches 30 ms without another change, the new state is real. 30 ms is too short for a human to notice and longer than the bounce lasts.

**SOS long press:** when SOS goes down, remember the time (`pressStartTime`). While it's still held, keep checking `millis() - pressStartTime`. When it reaches 2000 ms, fire SOS **once** (a flag stops it repeating). Letting go before 2 s cancels.

### 4.6 Step 4: all three buttons (`step4_three_buttons`)

Wire SEND (GPIO6) and SOS (GPIO47) the same way as NEXT. Upload **step4_three_buttons**.

| # | Do this | Expected | Result |
|---|---------|----------|--------|
| B1 | Tap NEXT 5 times | exactly `NEXT press #1` ... `#5`, one line per tap | |
| B2 | Tap SEND 5 times | exactly `SEND press #1` ... `#5` | |
| B3 | Tap SOS quickly | `SOS held...` then `SOS cancelled` | |
| B4 | Hold SOS 3 s | `SOS held...` then **one** `SOS ACTIVATED` after about 2 s | |

**CHECKPOINT 4**
- [ ] Headers soldered on both boards
- [ ] Each button prints exactly one line per press (both boards)
- [ ] SOS only fires after a 2 s hold

---

## Part 5: Buttons + OLED, still no radio (`step5_buttons_oled`)

This is the TrailLink interface before any LoRa.

| Do this | Screen should show |
|---------|--------------------|
| Power on | `TRAILLINK` / `I'm OK` |
| NEXT x6 | Need Help, Heading Back, Delayed, Stay Put, On My Way, back to I'm OK |
| SEND | `Sending...` then `Message Sent`, then back home (**fake**, nothing is transmitted) |
| Hold SOS | `HOLD FOR SOS`, then after 2 s `SOS ACTIVATED` (**fake**) |
| Tap SOS | `HOLD FOR SOS`, then back home on release |

The message list comes from `include/Packet.h`, the same list the real firmware uses.

**CHECKPOINT 5**
- [ ] All rows of the table behave as listed on both boards

---

## Part 6: LoRa radio

### 6.1 The basics

| Term | Meaning for TrailLink |
|------|-----------------------|
| SX1262 | the LoRa radio chip on the board. The ESP32 talks to it over SPI (pins 8-14, wired on the board) |
| LoRa | a radio modulation that trades speed for range. It's slow (hundreds of bits per second at our settings), but TrailLink only sends 5 bytes |
| Peer-to-peer LoRa | board talks directly to board. No gateway, no internet |
| LoRaWAN (not used) | a network system on top of LoRa that needs gateways and a server. It doesn't fit an off-grid two-device project |
| Front end (KCT8103L) | amplifier chip between the SX1262 and the antenna. It needs power and an enable signal before the radio works, which `setupFrontEnd()` handles |
| Library | **RadioLib**, the standard open-source SX1262 driver |
| Frequency | **915.0 MHz**, inside the US 902-928 MHz ISM band your board is built for |
| Spreading factor (SF) | how long each symbol is stretched. Higher = longer range but slower. Using **SF10** |
| Bandwidth (BW) | how wide a slice of spectrum the signal uses. Narrower = more sensitive but slower. Using **125 kHz** |
| Coding rate (CR) | extra error-correction bits. Using **4/5** (the lightest) |
| Sync word | a "network ID" byte the radio checks before accepting a packet. Using **0x12**, which filters out LoRaWAN (0x34) and Meshtastic (0x2B) traffic. It is **not** private: 0x12 is the common default for hobby LoRa, so other hobby devices can use it too. That's why the firmware also checks every packet's length and fields |
| TX power | **10 dBm** from the SX1262. The front end amplifies it by roughly another 10 dB (that number is measured for the V4.2's amplifier; Heltec doesn't publish it for the V4.3). Moderate on purpose |
| TCXO | the radio's reference clock. The V4 uses 1.8 V (from the Meshtastic V4 file) |

**Both boards must use identical frequency, BW, SF, CR and sync word**, or they won't hear each other. Every step program uses the same line:
```cpp
radio.begin(915.0, 125.0, 10, 5, 0x12, 10, 8, LORA_TCXO_VOLTAGE);
//          freq   BW     SF CR sync pwr preamble tcxo
```

### 6.2 Step 6: radio init only (`step6_radio_init`)

This step starts the radio but **does not transmit**. Upload it to both boards.

Expected:
```
Radio init test
Board revision: V4.3 (KCT8103L front end)
Radio init OK
```

| Problem | Try |
|---------|-----|
| `Radio init FAILED, code -2` | radio didn't answer on SPI (chip not found). Send me the output |
| Any other code | send me the number. RadioLib error codes tell us exactly what failed |
| Says V4.2 | tell me. Your board's chip says V4.3, so the detection would be wrong |

### 6.3 Steps 7 + 8: one-way LoRa

1. **Antennas on both boards.** Put the boards about 1-2 m apart (too close can overload the receiver).
2. Label them with tape: **TrailLink 1** and **TrailLink 2**.
3. Plug in **board 2**. Upload **step8_lora_rx**. Open its Serial Monitor. The OLED says `Listening...`.
4. Plug in **board 1** (a second USB port or cable; if you only have one cable, power board 2 from a USB phone charger after uploading). Upload **step7_lora_tx** to board 1.

Running two Serial Monitors: PlatformIO can open one per COM port. Use the terminal and run `pio device monitor -p COMx` with each board's COM number.

Expected:
```
BOARD 1:
Sending: HELLO FROM TRAILLINK 1 #1
Sent OK

BOARD 2:
Received: HELLO FROM TRAILLINK 1 #1
RSSI: -__ dBm   SNR: __ dB
```

**RSSI** (Received Signal Strength Indicator) is how strong the signal was at the receiver, in dBm. It's always negative. Closer to 0 = stronger. Roughly: -30 to -60 very strong (bench), -60 to -100 normal, -110 to -120 near the limit at SF10. **SNR** is how far the signal was above the background noise. LoRa can still decode below 0 dB.

**This is the first real LoRa milestone.** Only once board 2 prints `Received:` can the project say "LoRa communication works".

| Problem | Try |
|---------|-----|
| Board 1 says `Sent OK`, board 2 nothing | antennas on the LoRa connectors (not 2.4G)? Both boards ran step6 OK? Move them 2-3 m apart. Send me both outputs |
| `CRC error` lines | packets arrive damaged. Try more distance or check the antenna snap |
| `Send FAILED` | send me the code |

### 6.4 Step 9: two-way LoRa (`step9_unit1` / `step9_unit2`)

Same program on both boards; only `DEVICE_ID` differs (set by the environment). Both boards **listen all the time**. Pressing SEND (or typing `s` in the Serial Monitor) sends `HELLO FROM TRAILLINK <id> #n`, then the board goes straight back to listening.

1. Upload **step9_unit1** to board 1, **step9_unit2** to board 2.
2. Press SEND on board 1. Board 2 shows `RECEIVED: HELLO FROM TRAILLINK 1 #1`.
3. Press SEND on board 2. Board 1 shows `RECEIVED: HELLO FROM TRAILLINK 2 #1`.
4. Repeat a few times each way.

**CHECKPOINT 6**
- [ ] step6: both boards `Radio init OK` and `V4.3`
- [ ] step7/8: board 2 receives from board 1. RSSI at ~1-2 m: ______ dBm
- [ ] step9: messages go both directions

---

## Part 7: Real TrailLink firmware (packet, delivery confirm, SOS, range test)

Upload **unitA** to board 1 and **unitB** to board 2 (`src/main.cpp`).

### 7.1 The packet

```
byte 0  type            0 = NORMAL, 1 = SOS, 2 = ACK, 3 = PING
byte 1  senderID        1 = A, 2 = B
byte 2  messageCode     0-5 preset, 99 = SOS (PING uses 0)
byte 3  sequence (low byte)
byte 4  sequence (high byte)
```

**ACK (delivery confirm):** when a unit receives a NORMAL, SOS or PING packet, it automatically sends back an ACK with the **same message code and sequence number**. The sender matches the sequence number to know exactly which packet got through. ACKs are never ACKed (no loops). "Delivered" means the other unit's **radio** got it, not that a person read it.

Why 5 raw bytes instead of a text string like `1,2,7,0`: text is easy to read, but it changes length and needs parsing (splitting on commas, converting to numbers, handling junk). Fixed bytes are shorter (less airtime), and the receiver can reject anything that isn't exactly 5 bytes with valid values. `packetToBytes()` and `bytesToPacket()` in `Packet.h` are each about 10 lines, and `sim/packet_tests.cpp` tests them on the PC (28/28 pass). The struct isn't sent directly because the compiler can add hidden padding bytes inside a struct.

### 7.2 Startup sequence

When a unit powers on it goes through three screens before the home screen (about 6-7 s total, inside the report's DS5 target of 10 s):

1. **Logo:** a small mountain/trail icon, `TRAILLINK`, and `Unit A` or `Unit B`. The icon is a 32x32 bitmap in `include/Logo.h` (the file explains how to make a new one with image2cpp).
2. **Self test:** each line appears as that part is checked. Nothing here stops the device. If a part fails, the screen says so and everything else still works.
   - `Display OK` (also printed to serial, in case the screen is the broken part)
   - `Radio 915 MHz OK`, or `Radio FAIL <code>` with the RadioLib error code
   - `Battery x.xx V` (on USB with no battery this number isn't meaningful)
   - `Buttons OK`, or `Stuck: NEXT SEND SOS` listing any button that reads pressed before anyone touched it (usually a wiring mistake)
3. **Find the other unit:** one PING. If the other unit answers within 2 s: `Unit B found, RSSI -xx dBm`. Otherwise: `Unit B not in range (or turned off)`. That's not an error. The other unit may just be off. A single startup ping does **not** switch the other unit into its range test screen.

Tip: if you power both units at the exact same moment, their startup pings can collide and both may say "not in range". Power them a few seconds apart.

### 7.3 How the three added features work

| Feature | How it works | Timing |
|---------|--------------|--------|
| Delivery confirm | after SEND the screen shows `SENT / waiting for reply...`, then `DELIVERED` if the ACK comes back. If no ACK comes back in 3 s, it resends the **same** packet once (same sequence number, screen says `no reply, retrying...`). If that also gets nothing: `NO REPLY`. If only the ACK was lost, the receiver gets the same message twice: it ACKs both times but only shows it once | 3 s wait, 1 retry, so NO REPLY after about 6-7 s |
| Repeating SOS | hold SOS 2 s: `SOS SENDING`. It resends every 30 s (each try gets a new sequence number) until an ACK comes back, then shows `SOS REACHED UNIT B`. **Hold SOS 4 s** to cancel (longer than sending, so it's hard to cancel by accident). NEXT and SEND are ignored while SOS is active | 30 s between tries, no limit |
| Range test | **hold NEXT 3 s** (or type `r`). This unit sends a PING every 3 s and counts the ACKs: `RANGE TEST (pinging) 17/20 85%`, plus RSSI/SNR of the replies. The other unit switches to `RANGE TEST (replying)` by itself and shows how many pings it heard out of how many were sent (worked out from the gap in sequence numbers) plus RSSI/SNR. Press any button on the pinging unit to stop | ping every 3 s; the replying screen goes home 10 s after the last ping |

### 7.4 What to test

| # | Do this | Expected | Result |
|---|---------|----------|--------|
| S1 | Power A alone | logo, then self test: Display OK, Radio 915 MHz OK, Battery, Buttons OK. Then `Unit B not in range`, then home | |
| S2 | With A running, power B | B's self test passes, then `Unit A found` + RSSI. A stays on its home screen (doesn't jump to the range test screen) | |
| S3 | Hold NEXT down while pressing RST on A | self test shows `Stuck: NEXT` (then let go; the unit still works) | |
| S4 | Time from power-on to home screen | about 6-7 s: ____ s | |
| F1 | After startup | home: `TRAILLINK Unit A`, selected message, `Radio: Ready` | |
| F2 | NEXT on A | message changes, wraps after On My Way | |
| F3 | SEND on A | A: `SENT`, then `DELIVERED` within a second or two. B: `FROM UNIT A` + message + RSSI + `press any button`. **It stays there** until a button is pressed on B; then home shows `Last: A ...` | |
| F4 | SEND on B | same, reversed | |
| F5 | Unplug B, SEND on A | A: `SENT`, about 3 s later `no reply, retrying...`, about 3 s after that `NO REPLY`. Serial shows two `TX` lines with the **same** sequence number | |
| F6 | Tap SOS on A | `HOLD FOR SOS`, then home. **Nothing sent** | |
| F7 | Hold SOS on A 2 s | A: `SOS SENDING`, then `SOS REACHED UNIT B`. B: `!! SOS !!` / `FROM UNIT A`, LED blinking, stays until a button is pressed | |
| F8 | Press any button on B | alert clears. That press does nothing else | |
| F9 | Unplug B, hold SOS on A | A: `SOS SENDING`, `try 1`, countdown to 30 s, then `try 2`... Plug B back in: next try gets `SOS REACHED UNIT B` | |
| F10 | SOS running on A, hold SOS 4 s | `CANCEL SOS?` / `keep holding 4 s`, then home. No more tries in serial. Letting go after 2-3 s does **not** cancel | |
| F11 | Hold NEXT 3 s on A | A: `RANGE TEST (pinging)` and the count goes up every 3 s. B: `RANGE TEST (replying)` | |
| F12 | Press any button on A | range test stops. Serial prints the final score. B goes home about 10 s later | |
| F13 | Received message on B, wait 30 s | message is still on B's screen. Any button clears it, and that press does nothing else | |
| F14 | Duplicate check (hard to cause on purpose) | if B's serial ever shows `Duplicate of seq ... ACKed again, not shown`, B showed that message only once. Note it if you see it | |
| F15 | Type `v` in A's serial monitor | home shows `LOW BATTERY`, serial prints `LOW BATTERY 3.30 V`. Type `v` again: warning goes away within a second (this is the SV5 "injected value" test) | |
| F16 | SEND on A 10 times (B nearby), then type `c` | 10 `DELIVERED,seq,ms,0` lines; `c` prints the average and max delivery time. DELIVERED screen shows `in ___ ms`. Record avg ____ ms, max ____ ms (DS2 target: 5 s or less) | |

Serial commands (115200): `n` NEXT, `s` SEND, `o` SOS start/cancel, `r` range test start/stop, `c` counters and delivery times, `v` fake low battery on/off.

**CHECKPOINT 7**
- [ ] S1-S4 and F1-F16 pass on both units

---

## Part 8: Battery

### 8.1 What the board supports (Heltec datasheet)

| Item | Value |
|------|-------|
| Battery type | single-cell 3.7 V lithium (LiPo / Li-ion) |
| Voltage range | 3.3-4.2 V |
| Connector | **SH1.25 2-pin** (1.25 mm pitch). One of the two loose 2-pin plugs in the bag fits it |
| Charging | the board charges the battery from USB when USB is plugged in (the datasheet lists about 500 mA from USB while charging) |
| Battery voltage sense | GPIO1 through a 100k/390k divider (`readBatteryVoltage()` in `HeltecV4.h`) |

**Capacity:** something in the **1000-2000 mAh** range is reasonable. Bigger runs longer; smaller fits the enclosure better. Use a cell **with a built-in protection circuit** (most hobby LiPos with leads have one). Don't promise a runtime. We measure it.

**Safety:** never short the leads, don't puncture or bend the cell, don't charge a swollen or damaged cell, and don't leave it charging unattended at first. **Don't plug a battery into the solar socket.** The datasheet also says not to power the board from USB and the 5V pin at the same time.

### 8.2 Polarity: check before connecting

JST-style plugs are **not wired the same way by every seller**. Red isn't always +. Plugging in reversed can destroy the charger.

1. Find the **+** and **-** markings next to the board's battery socket (silkscreen). If you can't find markings, send me a photo and **don't connect**.
2. Multimeter on **DC volts** (20 V range). Touch the **red probe** to one metal contact of the battery plug and the **black probe** to the other.
3. Reading **+3.7 to +4.2 V**: the contact under the red probe is **positive**. Reading **negative** (like -3.9 V): the red probe is on negative.
4. Make sure the plug's positive lines up with the board's **+**. If it's reversed, the plug's pins can be swapped (lift the tiny plastic latch and slide the crimped wire out) or use a different plug. Ask me before cutting anything.

### 8.3 Test

| # | Do this | Expected | Result |
|---|---------|----------|--------|
| P1 | Board on USB, plug in battery | board keeps running, battery charges | |
| P2 | Unplug USB | board **keeps running** (no reset) | |
| P3 | OLED | still works, voltage shown top right is about 3.7-4.2 V | |
| P4 | Buttons | all three work | |
| P5 | LoRa | send both ways on battery | |
| P6 | Multimeter vs. screen | multimeter on battery: ____ V, screen: ____ V | |
| P7 | Runtime (DS7) | fully charged, unplug USB, leave both units on home screen with a range test running on one. Note start time ____ and the time the screen goes dark ____ . Also note when `LOW BATTERY` first appeared ____ | |

The `LOW BATTERY` warning comes on below 3.5 V (`LOW_BATTERY_VOLTS` in `main.cpp`). Readings under 2.5 V are treated as "no battery plugged in", so running from USB alone never shows the warning. If P6 shows the screen reads noticeably off from the multimeter, tell me and we'll adjust the divider factor.

**CHECKPOINT 8**
- [ ] Both units run on battery alone and exchange messages

---

## Part 9: Two complete breadboard prototypes + testing

Both units are wired **identically**. The only difference is the firmware environment.

| | Unit 1 (A) | Unit 2 (B) |
|---|------------|------------|
| Firmware env | `unitA` (DEVICE_ID 1) | `unitB` (DEVICE_ID 2) |
| NEXT | GPIO4 to button to GND | GPIO4 to button to GND |
| SEND | GPIO6 to button to GND | GPIO6 to button to GND |
| SOS | GPIO47 to button to GND | GPIO47 to button to GND |
| Antenna | LoRa IPEX | LoRa IPEX |
| Battery | SH1.25 battery socket, polarity checked | same |

### 9.1 Reliability test (uses range test mode)

1. Start range test mode on one unit (hold NEXT 3 s). Let it run for **20 pings** (about 1 minute), then press a button to stop.
2. Write down both screens: the pinging unit's `replies / pings` and the replying unit's `heard / sent`, plus the RSSI and SNR on each.
3. For a full log, keep the pinging unit plugged into a laptop. Every reply prints a line `PONG,sequence,rssi,snr,replies,pings_sent` (paste into a spreadsheet; the last two are the running totals, so the last line is the final success rate). Delivered messages print `DELIVERED,sequence,ms,retried`, where `ms` is the time from pressing SEND to the ACK arriving. All other traffic prints `TX,type,sequence,code,text` and `RX,type,from,sequence,code,text,rssi,snr`.

A ping only counts as answered if the PING made it there **and** the ACK made it back, so the pinging unit's % is the round-trip success. The replying unit's % is one-way (pings heard).

| Location / conditions | Distance | Pings sent | Replies (round trip) | Round-trip % | Pings heard (one way) | RSSI at pinger | RSSI at replier |
|-----------------------|----------|-----------|----------------------|--------------|-----------------------|----------------|-----------------|
| Bench (indoors) | ~1-2 m | 20 | | | | | |
| | | 20 | | | | | |

### 9.2 Outdoor range test

Keep increasing the distance until the success rate drops off or you run out of space. Write down line of sight, terrain and how high each unit was held.

Use range test mode the same way as 9.1: walk out with one unit, stop, let 20 pings run, read both screens, move further.

| Distance | Line of sight? | Pings sent | Replies | Round-trip % | Pings heard | RSSI (pinger / replier) | Notes |
|----------|----------------|-----------|---------|--------------|-------------|-------------------------|-------|
| | | 20 | | | | | |
| | | 20 | | | | | |
| | | 20 | | | | | |
| | | 20 | | | | | |

The report's range claim (DS1 target: >= 500 m at >= 90%) comes only from this table.

---

## Part 10: Enclosure preparation (after everything above works)

Measure your actual assembled unit first. The datasheet numbers are a starting point only.

| Item | Value / note |
|------|--------------|
| Board size (datasheet) | 51.7 x 25.4 x 10.7 mm (includes the OLED bracket, not the soldered headers) |
| OLED window | measure the visible screen area on your board |
| Buttons | 3 holes on the front or side. SOS physically separated or recessed so it isn't pressed by accident |
| Antenna | the included antenna, or a short IPEX-to-SMA cable to a panel-mount antenna. Keep it away from the battery and wires |
| USB-C | opening for charging/programming |
| Battery | under or beside the board, held so it can't move. Leave room for the lead |
| Wiring clearance | room for 6 button wires. Consider soldering the buttons to wires instead of a breadboard for the final unit |
| Material | plastic only near the antenna (metal blocks RF) |

Call it a **prototype protective enclosure**. Don't call it waterproof unless it has been tested for that.

---

## Quick troubleshooting index

| Symptom | Where to look |
|---------|---------------|
| No COM port | Part 1.6 |
| Upload fails | Part 2.4 |
| OLED blank | Part 3 (Vext pin = `HELTEC_V4_CHIP` setting) |
| Button stuck "pressed" | Part 4.4 (wired to two legs of the same pair) |
| Extra presses | Part 4.5 (use the debounced steps) |
| Radio init fails | Part 6.2 |
| Sends but nothing received | Part 6.3 |
| Battery questions | Part 8 |
