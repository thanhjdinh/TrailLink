// bring-up step 2: onboard oled
// expected: screen shows
//   TRAILLINK
//   Board 1
//   OLED OK
// serial prints "OLED test done"

#include <Arduino.h>
#include <Wire.h>
#include <SSD1306Wire.h>
#include "HeltecV4.h"

// address, data pin, clock pin, screen size
SSD1306Wire display(OLED_ADDRESS, OLED_SDA_PIN, OLED_SCL_PIN, GEOMETRY_128_64);

void setup()
{
    Serial.begin(115200);
    delay(1500);
    Serial.println("OLED test starting");

    powerOnOLED();      // the oled gets power from Vext, turn it on + reset it
    display.init();
    display.flipScreenVertically();  // remove this line if the text is upside down

    display.clear();
    display.setTextAlignment(TEXT_ALIGN_CENTER);
    display.setFont(ArialMT_Plain_16);
    display.drawString(64, 0, "TRAILLINK");
    display.setFont(ArialMT_Plain_10);
    display.drawString(64, 26, "Board 1");
    display.drawString(64, 44, "OLED OK");
    display.display();  // nothing shows until this is called

    Serial.println("OLED test done");
}

void loop()
{
    // nothing to do, the screen keeps showing the text
}
