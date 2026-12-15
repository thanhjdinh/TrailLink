// bring-up step 5: buttons + oled together, still NO radio
// expected:
//   startup screen shows TRAILLINK / I'm OK
//   NEXT  -> Need Help -> Heading Back -> Delayed -> Stay Put -> On My Way -> I'm OK
//   SEND  -> "Sending..." then "Message Sent" (fake, nothing is transmitted)
//   hold SOS 2 s -> "SOS ACTIVATED" (fake)

#include <Arduino.h>
#include <Wire.h>
#include <SSD1306Wire.h>
#include "HeltecV4.h"
#include "Packet.h"

const unsigned long DEBOUNCE_MS = 30;
const unsigned long SOS_HOLD_MS = 2000;

SSD1306Wire display(OLED_ADDRESS, OLED_SDA_PIN, OLED_SCL_PIN, GEOMETRY_128_64);

struct Button
{
    int pin;
    bool isDown;
    bool lastReading;
    unsigned long lastChangeTime;
    unsigned long pressStartTime;
    bool justPressed;
    bool justReleased;
};

Button nextButton = { NEXT_PIN, false, false, 0, 0, false, false };
Button sendButton = { SEND_PIN, false, false, 0, 0, false, false };
Button sosButton = { SOS_PIN, false, false, 0, 0, false, false };

int selectedIndex = 0;
bool sosFired = false;

void updateButton(Button& b)
{
    bool reading = (digitalRead(b.pin) == LOW);
    unsigned long now = millis();

    b.justPressed = false;
    b.justReleased = false;

    if (reading != b.lastReading)
    {
        b.lastChangeTime = now;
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

// two lines: a small title and one bigger line
void showScreen(const char* title, const char* bigText)
{
    display.clear();
    display.setTextAlignment(TEXT_ALIGN_LEFT);
    display.setFont(ArialMT_Plain_10);
    display.drawString(0, 0, title);
    display.setFont(ArialMT_Plain_16);
    display.drawString(0, 20, bigText);
    display.display();
}

void showHome()
{
    showScreen("TRAILLINK", PRESET_MESSAGES[selectedIndex]);
}

void setup()
{
    Serial.begin(115200);
    delay(1500);

    pinMode(NEXT_PIN, INPUT_PULLUP);
    pinMode(SEND_PIN, INPUT_PULLUP);
    pinMode(SOS_PIN, INPUT_PULLUP);

    powerOnOLED();
    display.init();
    display.flipScreenVertically();  // remove if upside down (same as step 2)

    showHome();
    Serial.println("Buttons + OLED test (no radio)");
}

void loop()
{
    updateButton(nextButton);
    updateButton(sendButton);
    updateButton(sosButton);

    if (nextButton.justPressed)
    {
        selectedIndex++;
        if (selectedIndex >= NUM_PRESETS)
        {
            selectedIndex = 0;  // wrap back to I'm OK
        }
        showHome();
        Serial.printf("Selected: %s\n", PRESET_MESSAGES[selectedIndex]);
    }

    if (sendButton.justPressed)
    {
        // fake send for now, the radio comes in step 7
        showScreen("TRAILLINK", "Sending...");
        Serial.printf("Would send: %s\n", PRESET_MESSAGES[selectedIndex]);
        delay(700);
        showScreen("TRAILLINK", "Message Sent");
        delay(1200);
        showHome();
    }

    if (sosButton.justPressed)
    {
        sosFired = false;
        showScreen("Keep holding...", "HOLD FOR SOS");
    }

    if (sosButton.isDown && !sosFired && millis() - sosButton.pressStartTime >= SOS_HOLD_MS)
    {
        sosFired = true;
        showScreen("TRAILLINK", "SOS ACTIVATED");
        Serial.println("SOS ACTIVATED (fake, nothing sent)");
    }

    if (sosButton.justReleased)
    {
        if (sosFired)
        {
            delay(1500);  // leave the sos screen up a moment
        }
        showHome();
    }
}
