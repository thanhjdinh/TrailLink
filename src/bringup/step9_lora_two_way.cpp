// bring-up step 9: TWO-WAY lora, same code on both boards
// board 1 uses the step9_unit1 environment, board 2 uses step9_unit2 (only DEVICE_ID changes)
// both boards listen all the time. press SEND (or type s in the serial monitor)
// to send "HELLO FROM TRAILLINK <id> #n", then it goes back to listening
// expected: whatever one board sends shows up on the other board's oled + serial

#include <Arduino.h>
#include <Wire.h>
#include <RadioLib.h>
#include <SSD1306Wire.h>
#include "HeltecV4.h"

#ifndef DEVICE_ID
#define DEVICE_ID 1
#endif

const unsigned long DEBOUNCE_MS = 30;

SX1262 radio = new Module(LORA_NSS_PIN, LORA_DIO1_PIN, LORA_RESET_PIN, LORA_BUSY_PIN);
SSD1306Wire display(OLED_ADDRESS, OLED_SDA_PIN, OLED_SCL_PIN, GEOMETRY_128_64);

volatile bool packetArrived = false;
bool radioOK = false;
int sendCount = 0;

// simple debounce just for SEND
bool sendIsDown = false;
bool sendLastReading = false;
unsigned long sendLastChange = 0;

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

void sendHello()
{
    if (!radioOK)
    {
        return;
    }

    sendCount++;
    String message = "HELLO FROM TRAILLINK " + String(DEVICE_ID) + " #" + String(sendCount);
    Serial.print("Sending: ");
    Serial.println(message);

    frontEndTransmit(true);
    int state = radio.transmit(message);
    frontEndTransmit(false);

    // the "done sending" interrupt sets the same flag, ignore it
    packetArrived = false;
    radio.startReceive();  // back to listening

    if (state == RADIOLIB_ERR_NONE)
    {
        showText("TRAILLINK " + String(DEVICE_ID), "SENT:", message);
    }
    else
    {
        Serial.printf("Send FAILED, code %d\n", state);
        showText("TRAILLINK " + String(DEVICE_ID), "SEND FAILED", "code " + String(state));
    }
}

bool sendPressed()
{
    bool reading = (digitalRead(SEND_PIN) == LOW);
    unsigned long now = millis();
    bool pressed = false;

    if (reading != sendLastReading)
    {
        sendLastChange = now;
        sendLastReading = reading;
    }

    if (now - sendLastChange >= DEBOUNCE_MS && reading != sendIsDown)
    {
        sendIsDown = reading;
        if (sendIsDown)
        {
            pressed = true;
        }
    }
    return pressed;
}

void setup()
{
    Serial.begin(115200);
    delay(1500);
    Serial.printf("LoRa two-way test, device %d\n", DEVICE_ID);

    pinMode(SEND_PIN, INPUT_PULLUP);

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
    radio.startReceive();
    radioOK = true;

    Serial.println("Radio OK, listening. Press SEND or type s");
    showText("TRAILLINK " + String(DEVICE_ID), "Listening...", "press SEND");
}

void loop()
{
    if (sendPressed())
    {
        sendHello();
    }

    if (Serial.available() && Serial.read() == 's')
    {
        sendHello();
    }

    if (packetArrived)
    {
        packetArrived = false;
        String message;
        int state = radio.readData(message);

        if (state == RADIOLIB_ERR_NONE)
        {
            float rssi = radio.getRSSI();
            Serial.print("Received: ");
            Serial.println(message);
            Serial.printf("RSSI: %.1f dBm\n", rssi);
            showText("RECEIVED:", message, "RSSI " + String(rssi, 0) + " dBm");
        }
        radio.startReceive();
    }
}
