// bring-up step 1: serial + led
// no oled, no radio, no buttons. just proves the board runs my code
// expected serial output (115200 baud):
//   TrailLink board starting...
//   alive 1
//   alive 2 ...
// and the white led on the board blinks once a second

#include <Arduino.h>
#include "HeltecV4.h"

int counter = 0;

void setup()
{
    Serial.begin(115200);
    delay(1500);  // usb serial needs a moment after reset or the first line gets lost

    Serial.println();
    Serial.println("TrailLink board starting...");
    Serial.printf("Chip setting in HeltecV4.h: ESP32-S3R%d\n", HELTEC_V4_CHIP);

    pinMode(LED_PIN, OUTPUT);
}

void loop()
{
    counter++;
    Serial.printf("alive %d\n", counter);

    digitalWrite(LED_PIN, HIGH);
    delay(500);
    digitalWrite(LED_PIN, LOW);
    delay(500);
}
