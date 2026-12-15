// bring-up step 6: start the sx1262 radio, DON'T transmit anything yet
// expected serial output:
//   Board revision: V4.3 (KCT8103L front end)
//   Radio init OK
// if it prints "Radio init FAILED, code X", write down X

#include <Arduino.h>
#include <RadioLib.h>
#include "HeltecV4.h"

// the radio module: chip select, interrupt (DIO1), reset, busy
SX1262 radio = new Module(LORA_NSS_PIN, LORA_DIO1_PIN, LORA_RESET_PIN, LORA_BUSY_PIN);

void setup()
{
    Serial.begin(115200);
    delay(1500);
    Serial.println("Radio init test");

    setupFrontEnd();
    Serial.print("Board revision: ");
    Serial.println(boardIsV43 ? "V4.3 (KCT8103L front end)" : "V4.2 (GC1109 front end)");

    SPI.begin(LORA_SCK_PIN, LORA_MISO_PIN, LORA_MOSI_PIN, LORA_NSS_PIN);

    // 915 MHz, 125 kHz bandwidth, SF10, coding rate 4/5, sync word 0x12 (the usual hobby default),
    // 10 dBm, 8 symbol preamble, 1.8 V tcxo
    int state = radio.begin(915.0, 125.0, 10, 5, 0x12, 10, 8, LORA_TCXO_VOLTAGE);

    if (state == RADIOLIB_ERR_NONE)
    {
        Serial.println("Radio init OK");
    }
    else
    {
        Serial.printf("Radio init FAILED, code %d\n", state);
    }
}

void loop()
{
}
