// bring-up step 4: all three buttons, debounced, with the sos long press
// wiring: GPIO4 = NEXT, GPIO6 = SEND, GPIO47 = SOS, other side of each to GND
// expected:
//   tap NEXT -> "NEXT press #1" (exactly one line per tap)
//   tap SEND -> "SEND press #1"
//   tap SOS  -> "SOS held... (release before 2 s cancels)" then "SOS cancelled"
//   hold SOS -> after 2 s "SOS ACTIVATED" (only once per hold)

#include <Arduino.h>
#include "HeltecV4.h"

const unsigned long DEBOUNCE_MS = 30;
const unsigned long SOS_HOLD_MS = 2000;

struct Button
{
    int pin;
    bool isDown;                  // debounced state
    bool lastReading;             // raw reading from the last loop
    unsigned long lastChangeTime;
    unsigned long pressStartTime;
    bool justPressed;
    bool justReleased;
};

Button nextButton = { NEXT_PIN, false, false, 0, 0, false, false };
Button sendButton = { SEND_PIN, false, false, 0, 0, false, false };
Button sosButton = { SOS_PIN, false, false, 0, 0, false, false };

int nextCount = 0;
int sendCount = 0;
bool sosFired = false;

// a change only counts once the reading has stayed the same for DEBOUNCE_MS
void updateButton(Button& b)
{
    bool reading = (digitalRead(b.pin) == LOW);
    unsigned long now = millis();

    b.justPressed = false;
    b.justReleased = false;

    if (reading != b.lastReading)
    {
        b.lastChangeTime = now;  // still bouncing, restart the timer
        b.lastReading = reading;
    }

    if (now - b.lastChangeTime >= DEBOUNCE_MS && reading != b.isDown)
    {
        b.isDown = reading;
        if (b.isDown)
        {
            b.justPressed = true;
            b.pressStartTime = now;
        }
        else
        {
            b.justReleased = true;
        }
    }
}

void setup()
{
    Serial.begin(115200);
    delay(1500);

    pinMode(NEXT_PIN, INPUT_PULLUP);
    pinMode(SEND_PIN, INPUT_PULLUP);
    pinMode(SOS_PIN, INPUT_PULLUP);

    Serial.println("Three button test (debounced)");
}

void loop()
{
    updateButton(nextButton);
    updateButton(sendButton);
    updateButton(sosButton);

    if (nextButton.justPressed)
    {
        nextCount++;
        Serial.printf("NEXT press #%d\n", nextCount);
    }

    if (sendButton.justPressed)
    {
        sendCount++;
        Serial.printf("SEND press #%d\n", sendCount);
    }

    if (sosButton.justPressed)
    {
        sosFired = false;
        Serial.println("SOS held... (release before 2 s cancels)");
    }

    // fire once the button has been held long enough
    if (sosButton.isDown && !sosFired && millis() - sosButton.pressStartTime >= SOS_HOLD_MS)
    {
        sosFired = true;
        Serial.println("SOS ACTIVATED");
    }

    if (sosButton.justReleased && !sosFired)
    {
        Serial.println("SOS cancelled");
    }
}
