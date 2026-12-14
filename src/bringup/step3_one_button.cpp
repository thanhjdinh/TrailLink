// bring-up step 3: one button (NEXT)
// wiring: GPIO4 -> button -> GND
// expected: prints "NEXT released" at start, then
//   "NEXT pressed" / "NEXT released" every time the state changes
// (no debounce on purpose yet, you might see extra lines, that's bounce)

#include <Arduino.h>
#include "HeltecV4.h"

bool lastPressed = false;

void setup()
{
    Serial.begin(115200);
    delay(1500);

    // internal pull-up: pin reads HIGH normally, LOW when the button connects it to GND
    pinMode(NEXT_PIN, INPUT_PULLUP);

    Serial.println("One button test");
    Serial.println("NEXT released");
}

void loop()
{
    bool pressed = (digitalRead(NEXT_PIN) == LOW);

    // only print when something changes so the monitor doesn't flood
    if (pressed != lastPressed)
    {
        if (pressed)
        {
            Serial.println("NEXT pressed");
        }
        else
        {
            Serial.println("NEXT released");
        }
        lastPressed = pressed;
    }
}
