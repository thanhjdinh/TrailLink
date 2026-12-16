// unit_a.cpp
// Unit A = the real src/main.cpp, compiled with DEVICE_ID 1 inside its own namespace
// so both units can live in one program (each keeps its own globals)

#include <cstddef>
#include <cstdint>
#include <Arduino.h>
#include <Wire.h>
#include <SPI.h>
#include <RadioLib.h>
#include <SSD1306Wire.h>

namespace unitA
{
#define DEVICE_ID 1
#include "../../src/main.cpp"
#undef DEVICE_ID
}

void unitA_setup() { unitA::setup(); }
void unitA_loop() { unitA::loop(); }
