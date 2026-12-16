// unit_b.cpp
// Unit B = the real src/main.cpp, compiled with DEVICE_ID 2 inside its own namespace
// so both units can live in one program (each keeps its own globals)

#include <cstddef>
#include <cstdint>
#include <Arduino.h>
#include <Wire.h>
#include <SPI.h>
#include <RadioLib.h>
#include <SSD1306Wire.h>

namespace unitB
{
#define DEVICE_ID 2
#include "../../src/main.cpp"
#undef DEVICE_ID
}

void unitB_setup() { unitB::setup(); }
void unitB_loop() { unitB::loop(); }
