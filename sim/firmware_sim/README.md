# Two-unit firmware simulator

Runs the **real firmware** (`src/main.cpp`, unchanged) twice, as Unit A and Unit B, on your PC.
The two copies talk over a simulated 915 MHz LoRa link, so everything between the boards is the
actual firmware code: packets, ACKs, the retry, SOS repeat and cancel, the range test, duplicate
checks and the startup "find the other unit" ping.

Both OLED screens and both serial monitors are drawn side by side in the terminal, and the
keyboard presses the buttons.

## Build and run

You need g++ with C++17 (the same compiler as the other PC tests). From the repo root:

```
g++ -std=c++17 -O1 -pthread -Isim/firmware_sim/mock -Iinclude sim/firmware_sim/*.cpp -o sim/firmware_sim/traillink_sim
./sim/firmware_sim/traillink_sim
```

On Windows, use MSYS2 / MinGW-w64 g++ and run `sim\firmware_sim\traillink_sim.exe` in Windows Terminal.
Unit B switches on first and Unit A 6 s later, so give it about 10 s to boot.

| Key | Unit A | Key | Unit B |
|---|---|---|---|
| `q` | tap NEXT | `i` | tap NEXT |
| `w` | tap SEND | `o` | tap SEND |
| `e` | hold SOS 2.5 s (send SOS) | `p` | hold SOS 2.5 s |
| `E` | hold SOS 4.5 s (cancel SOS) | `P` | hold SOS 4.5 s |
| `a` | hold NEXT 3.5 s (range test) | `j` | hold NEXT 3.5 s |
| `z` | print counters | `m` | print counters |

`+` / `-` double or halve the distance between the units (starts at 200 m), `x` quits.
Each unit's whole serial log is also saved to `traillink_unitA.log` / `traillink_unitB.log`.

`./sim/firmware_sim/traillink_sim --demo` plays a scripted test (send, reply, SOS, range test,
out of range) and prints both serial logs.

## How it works

- `unit_a.cpp` / `unit_b.cpp` `#include` `src/main.cpp` inside their own namespace with
  `DEVICE_ID` 1 or 2, so each unit has its own globals. Each runs `setup()` and `loop()` on its own thread.
- `mock/` holds small PC versions of `Arduino.h`, `RadioLib.h` (SX1262), `SSD1306Wire.h`,
  `Wire.h` and `SPI.h`, with per-unit pins, clock, serial and screen.
- The simulated air (`sim_core.cpp`):
  - Real LoRa time on air for SF10 / 125 kHz / 4/5. A 5-byte packet takes about 250 ms.
  - Half duplex: a radio can't hear while it is sending or before `startReceive()`.
  - Collisions: two transmissions that overlap are both lost.
  - Settings have to match: same frequency, SF, bandwidth and sync word.
  - RSSI comes from a log-distance path loss (exponent 2.7) with +20 dBm out, and SNR from a
    -117 dBm noise floor. Packets start getting lost around -126 dBm and none get through below -134 dBm.

## What it doesn't model

- The screen is a 21 x 6 character grid, not pixels. Big-font text is shown in capitals.
- Fading, terrain, the antenna and the front-end chip aren't modelled, so the
  path-loss numbers are a rough guide. Real range has to be measured outdoors.
- Battery voltage is fixed at 3.95 V.
