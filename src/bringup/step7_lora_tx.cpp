// bring-up step 7: ONE-WAY lora, transmitter (put this on board 1)
// ANTENNA MUST BE ATTACHED before uploading this
// sends "HELLO FROM TRAILLINK 1 #n" every 5 seconds
// expected serial output:
//   Sending: HELLO FROM TRAILLINK 1 #1
//   Sent OK

#include <Arduino.h>
#include <RadioLib.h>
#include "HeltecV4.h"

SX1262 radio = new Module(LORA_NSS_PIN, LORA_DIO1_PIN, LORA_RESET_PIN, LORA_BUSY_PIN);

int count = 0;
bool radioOK = false;

void setup()
{
    Serial.begin(115200);
    delay(1500);
    Serial.println("LoRa transmitter test (board 1)");

    setupFrontEnd();
    SPI.begin(LORA_SCK_PIN, LORA_MISO_PIN, LORA_MOSI_PIN, LORA_NSS_PIN);

    int state = radio.begin(915.0, 125.0, 10, 5, 0x12, 10, 8, LORA_TCXO_VOLTAGE);
    if (state != RADIOLIB_ERR_NONE)
    {
        Serial.printf("Radio init FAILED, code %d\n", state);
        return;
    }

    // DIO2 on the sx1262 flips the front end between tx and rx by itself
    radio.setDio2AsRfSwitch(true);
    radioOK = true;
    Serial.println("Radio init OK");
}

void loop()
{
    if (!radioOK)
    {
        return;
    }

    count++;
    String message = "HELLO FROM TRAILLINK 1 #" + String(count);
    Serial.print("Sending: ");
    Serial.println(message);

    frontEndTransmit(true);
    int state = radio.transmit(message);
    frontEndTransmit(false);

    if (state == RADIOLIB_ERR_NONE)
    {
        Serial.println("Sent OK");
    }
    else
    {
        Serial.printf("Send FAILED, code %d\n", state);
    }

    delay(5000);
}
