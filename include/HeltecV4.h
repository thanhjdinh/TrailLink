// HeltecV4.h
// everything specific to the Heltec WiFi LoRa 32 V4 board in one place
// (pins + the little setup steps the board needs before the oled / radio work)
// the bring-up test sketches and the real firmware all use this file
//
// sources: Heltec V4 datasheet (pin headers, OLED, battery divider),
// Meshtastic heltec_v4 and heltec_v4_r8 variant files (radio front end, R8 differences)

#ifndef HELTEC_V4_H
#define HELTEC_V4_H

#include <Arduino.h>

// =====================================================================
//  SET THIS ONE LINE to match the big square chip on YOUR board:
//    chip says ESP32-S3R2  ->  2
//    chip says ESP32-S3R8  ->  8
// =====================================================================
#define HELTEC_V4_CHIP 2

// ---------------- pins that are the same on R2 and R8 ----------------

// my traillink buttons (button goes from the pin to GND)
const int NEXT_PIN = 4;
const int SEND_PIN = 6;
const int SOS_PIN = 47;

// onboard PRG button (also used to get into upload mode)
const int PRG_BUTTON_PIN = 0;

// oled (SSD1315, 128x64, i2c), wired on the board itself
const int OLED_SDA_PIN = 17;
const int OLED_SCL_PIN = 18;
const int OLED_RESET_PIN = 21;
const int OLED_ADDRESS = 0x3C;

// battery voltage divider (100k / 390k) goes to this adc pin
const int BATTERY_PIN = 1;

// sx1262 lora radio, wired on the board itself
const int LORA_NSS_PIN = 8;
const int LORA_SCK_PIN = 9;
const int LORA_MOSI_PIN = 10;
const int LORA_MISO_PIN = 11;
const int LORA_RESET_PIN = 12;
const int LORA_BUSY_PIN = 13;
const int LORA_DIO1_PIN = 14;
const float LORA_TCXO_VOLTAGE = 1.8;

// radio front end (amplifier chip between the sx1262 and the antenna)
const int FEM_POWER_PIN = 7;    // HIGH = power on
const int FEM_ENABLE_PIN = 2;   // HIGH = chip enabled

// ---------------- pins that are different on R2 and R8 ----------------

#if HELTEC_V4_CHIP == 8
const int LED_PIN = 46;
const int VEXT_PIN = 40;        // LOW = oled power on
const int ADC_CTRL_PIN = -1;    // R8 has no divider switch pin (divider always connected)
#else
const int LED_PIN = 35;
const int VEXT_PIN = 36;        // LOW = oled power on
const int ADC_CTRL_PIN = 37;    // HIGH = connect the battery divider
#endif

// the pin that puts the front end into transmit mode
// V4.3 (KCT8103L) = gpio5, V4.2 (GC1109) = gpio46
// set by setupFrontEnd()
int femTxPin = 5;
bool boardIsV43 = true;

// ---------------- setup helpers ----------------

// turn on power to the oled and reset it
// call this before display.init()
inline void powerOnOLED()
{
    pinMode(VEXT_PIN, OUTPUT);
    digitalWrite(VEXT_PIN, LOW);
    delay(50);

    pinMode(OLED_RESET_PIN, OUTPUT);
    digitalWrite(OLED_RESET_PIN, LOW);
    delay(20);
    digitalWrite(OLED_RESET_PIN, HIGH);
    delay(20);
}

// turn on the radio front end and figure out if this is a V4.2 or V4.3
// (same check meshtastic uses: once the front end has power,
//  gpio2 reads HIGH on a V4.3 and LOW on a V4.2)
// call this before radio.begin()
inline void setupFrontEnd()
{
    pinMode(FEM_POWER_PIN, OUTPUT);
    digitalWrite(FEM_POWER_PIN, HIGH);
    delay(5);

    pinMode(FEM_ENABLE_PIN, INPUT);
    delay(1);
    boardIsV43 = (digitalRead(FEM_ENABLE_PIN) == HIGH);

    if (boardIsV43)
    {
        femTxPin = 5;
    }
    else
    {
        femTxPin = 46;
    }

    pinMode(FEM_ENABLE_PIN, OUTPUT);
    digitalWrite(FEM_ENABLE_PIN, HIGH);

    // start in receive mode
    pinMode(femTxPin, OUTPUT);
    digitalWrite(femTxPin, LOW);
}

// front end into transmit mode (true) or receive mode (false)
inline void frontEndTransmit(bool transmitting)
{
    digitalWrite(femTxPin, transmitting ? HIGH : LOW);
}

// battery voltage in volts (rough, check it against a multimeter)
inline float readBatteryVoltage()
{
    if (ADC_CTRL_PIN >= 0)
    {
        pinMode(ADC_CTRL_PIN, OUTPUT);
        digitalWrite(ADC_CTRL_PIN, HIGH);
        delay(5);
    }

    int milliVolts = analogReadMilliVolts(BATTERY_PIN);

    if (ADC_CTRL_PIN >= 0)
    {
        digitalWrite(ADC_CTRL_PIN, LOW);
    }

    // undo the divider: vbat = vadc * (100 + 390) / 100
    return milliVolts * 4.9 / 1000.0;
}

#endif
