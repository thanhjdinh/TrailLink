// bring-up step 8: ONE-WAY lora, receiver (put this on board 2)
// ANTENNA MUST BE ATTACHED
// expected serial output when board 1 is sending:
//   Received: HELLO FROM TRAILLINK 1 #3
//   RSSI: -40.0 dBm   SNR: 9.5 dB
// the oled shows the same thing

#include <Arduino.h>
#include <Wire.h>
#include <RadioLib.h>
#include <SSD1306Wire.h>
#include "HeltecV4.h"

SX1262 radio = new Module(LORA_NSS_PIN, LORA_DIO1_PIN, LORA_RESET_PIN, LORA_BUSY_PIN);
SSD1306Wire display(OLED_ADDRESS, OLED_SDA_PIN, OLED_SCL_PIN, GEOMETRY_128_64);

// set by the radio's interrupt when a packet arrives
volatile bool packetArrived = false;

void IRAM_ATTR onPacket()
{
    packetArrived = true;
}

void showText(String line1, String line2, String line3)
{
    display.clear();
    display.setTextAlignment(TEXT_ALIGN_LEFT);
    display.setFont(ArialMT_Plain_10);
    display.drawString(0, 0, line1);
    display.drawString(0, 20, line2);
    display.drawString(0, 40, line3);
    display.display();
}

void setup()
{
    Serial.begin(115200);
    delay(1500);
    Serial.println("LoRa receiver test (board 2)");

    powerOnOLED();
    display.init();
    display.flipScreenVertically();

    setupFrontEnd();
    SPI.begin(LORA_SCK_PIN, LORA_MISO_PIN, LORA_MOSI_PIN, LORA_NSS_PIN);

    int state = radio.begin(915.0, 125.0, 10, 5, 0x12, 10, 8, LORA_TCXO_VOLTAGE);
    if (state != RADIOLIB_ERR_NONE)
    {
        Serial.printf("Radio init FAILED, code %d\n", state);
        showText("RADIO INIT FAILED", "code " + String(state), "");
        return;
    }

    radio.setDio2AsRfSwitch(true);
    radio.setPacketReceivedAction(onPacket);
    radio.startReceive();  // keep listening from now on

    Serial.println("Radio init OK, listening...");
    showText("TRAILLINK 2", "Listening...", "");
}

void loop()
{
    if (!packetArrived)
    {
        return;
    }
    packetArrived = false;

    String message;
    int state = radio.readData(message);

    if (state == RADIOLIB_ERR_NONE)
    {
        float rssi = radio.getRSSI();
        float snr = radio.getSNR();
        Serial.print("Received: ");
        Serial.println(message);
        Serial.printf("RSSI: %.1f dBm   SNR: %.1f dB\n", rssi, snr);
        showText("RECEIVED:", message, "RSSI " + String(rssi, 0) + " dBm");
    }
    else if (state == RADIOLIB_ERR_CRC_MISMATCH)
    {
        Serial.println("Got a packet but it was corrupted (CRC error)");
    }
    else
    {
        Serial.printf("Receive FAILED, code %d\n", state);
    }

    radio.startReceive();
}
