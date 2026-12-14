// TrailLink firmware
// Heltec WiFi LoRa 32 V4 (ESP32-S3 + SX1262 + 128x64 OLED)
//
// what it does:
//   NEXT button   -> move to the next preset message
//   SEND button   -> send the selected message over lora
//   SOS button    -> hold for 2 seconds to send an sos
//   any received message shows up on the oled with who sent it
//   a received sos stays on screen (and the led blinks) until a button is pressed
//
// the two boards run the same code, the only difference is DEVICE_ID
// (set in platformio.ini, unitA = 1 and unitB = 2)
//
// serial monitor commands (115200 baud), handy before the buttons are wired:
//   n = NEXT   s = SEND   o = SOS (no hold needed)
//   t = send 20 test packets 2 seconds apart (for range / reliability testing)
//   c = print sent / received counters

#include <Arduino.h>
#include <Wire.h>
#include <RadioLib.h>
#include <SSD1306Wire.h>
#include "Packet.h"

#ifndef DEVICE_ID
#define DEVICE_ID 1
#endif

// ---------------- pins ----------------

// my buttons, each one goes from the pin to GND (internal pull-ups, so pressed = LOW)
// NOT using gpio5 like the report said, the V4.3 board uses gpio5 for the radio front end
const int NEXT_PIN = 4;
const int SEND_PIN = 6;
const int SOS_PIN = 47;

// built into the heltec V4 board (from the V4 pin map / meshtastic V4 variant file)
const int LED_PIN = 35;         // white led on the board
const int VEXT_PIN = 36;        // LOW = turn on power to the oled
const int OLED_RESET_PIN = 21;
const int OLED_SDA_PIN = 17;
const int OLED_SCL_PIN = 18;
const int BATTERY_PIN = 1;      // battery voltage divider goes here
const int ADC_CTRL_PIN = 37;    // HIGH = connect the battery divider

// sx1262 lora radio
const int LORA_NSS_PIN = 8;
const int LORA_SCK_PIN = 9;
const int LORA_MOSI_PIN = 10;
const int LORA_MISO_PIN = 11;
const int LORA_RESET_PIN = 12;
const int LORA_BUSY_PIN = 13;
const int LORA_DIO1_PIN = 14;

// the V4 has an extra amplifier chip (front end) between the sx1262 and the antenna
const int FEM_POWER_PIN = 7;    // HIGH = power on the front end chip
const int FEM_ENABLE_PIN = 2;   // HIGH = front end chip enabled
// the pin that switches the front end into transmit mode depends on the board revision:
//   V4.2 (GC1109 chip)   -> gpio46
//   V4.3 (KCT8103L chip) -> gpio5
// setupFrontEnd() figures out which one this board is
int femTxPin = 46;
bool isV43 = false;

// ---------------- lora settings ----------------
// both boards MUST use the exact same settings or they won't hear each other

const float LORA_FREQUENCY = 915.0;    // MHz, US 902-928 band
const float LORA_BANDWIDTH = 125.0;    // kHz
const int LORA_SPREADING = 10;         // SF10
const int LORA_CODING_RATE = 5;        // 4/5
const int LORA_SYNC_WORD = 0x12;       // private sync word, so we ignore lorawan / meshtastic traffic
const int LORA_TX_POWER = 10;          // dBm out of the sx1262. the front end adds roughly +10 dB on top
const int LORA_PREAMBLE = 8;
const float LORA_TCXO_VOLTAGE = 1.8;   // the V4 radio uses a 1.8 V tcxo

// ---------------- timing ----------------

const unsigned long DEBOUNCE_MS = 30;
const unsigned long SOS_HOLD_MS = 2000;       // hold sos this long to send
const unsigned long MESSAGE_SCREEN_MS = 4000; // how long sent / received screens stay up
const unsigned long BATTERY_CHECK_MS = 30000;

// ---------------- objects ----------------

SX1262 radio = new Module(LORA_NSS_PIN, LORA_DIO1_PIN, LORA_RESET_PIN, LORA_BUSY_PIN);
SSD1306Wire display(0x3c, OLED_SDA_PIN, OLED_SCL_PIN, GEOMETRY_128_64);

// ---------------- device state ----------------

uint8_t myDeviceID = DEVICE_ID;
int selectedIndex = 0;
uint16_t sequenceCounter = 0;
bool radioReady = false;

// what the screen is showing right now
enum ScreenMode
{
    SCREEN_HOME,
    SCREEN_SENT,
    SCREEN_RECEIVED,
    SCREEN_SOS_HOLD,
    SCREEN_SOS_ALERT
};
ScreenMode screenMode = SCREEN_HOME;
unsigned long screenStartTime = 0;

// last thing we sent (for the sent screen)
Packet lastSent;
bool lastSendOK = false;

// last thing we received
Packet lastReceived;
bool haveReceived = false;
float lastRSSI = 0;
float lastSNR = 0;

// counters for the reliability tests
unsigned long packetsSent = 0;
unsigned long packetsReceived = 0;

float batteryVoltage = 0;
unsigned long lastBatteryCheck = 0;

// set by the radio interrupt when a packet comes in
volatile bool packetWaiting = false;

// ---------------- buttons ----------------

struct Button
{
    int pin;
    bool isDown;                 // debounced state
    bool lastReading;            // raw reading from last loop
    unsigned long lastChangeTime;
    unsigned long pressStartTime;
    bool justPressed;            // true for one loop when pressed
    bool justReleased;           // true for one loop when let go
    bool holdUsed;               // so a long hold only fires once
};

Button nextButton = { NEXT_PIN, false, false, 0, 0, false, false, false };
Button sendButton = { SEND_PIN, false, false, 0, 0, false, false, false };
Button sosButton = { SOS_PIN, false, false, 0, 0, false, false, false };

// read one button and debounce it
// a change only counts once the pin has been stable for DEBOUNCE_MS
void updateButton(Button& b)
{
    bool reading = (digitalRead(b.pin) == LOW);  // pressed = LOW because of the pull-up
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
            b.holdUsed = false;
        }
        else
        {
            b.justReleased = true;
        }
    }
}

void readButtons()
{
    updateButton(nextButton);
    updateButton(sendButton);
    updateButton(sosButton);
}

// ---------------- small helpers ----------------

// 1 -> 'A', 2 -> 'B'
char unitLetter(uint8_t id)
{
    if (id >= 1 && id <= 26)
    {
        return 'A' + (id - 1);
    }
    return '?';
}

// ---------------- screen ----------------

void drawHomeScreen()
{
    display.clear();
    display.setTextAlignment(TEXT_ALIGN_LEFT);

    // top line: name, unit, battery
    display.setFont(ArialMT_Plain_10);
    display.drawString(0, 0, "TRAILLINK  Unit " + String(unitLetter(myDeviceID)));
    display.setTextAlignment(TEXT_ALIGN_RIGHT);
    display.drawString(127, 0, String(batteryVoltage, 1) + "V");
    display.setTextAlignment(TEXT_ALIGN_LEFT);

    // selected message, bigger font
    display.setFont(ArialMT_Plain_16);
    display.drawString(0, 14, PRESET_MESSAGES[selectedIndex]);

    // status lines
    display.setFont(ArialMT_Plain_10);
    if (radioReady)
    {
        display.drawString(0, 38, "Radio: Ready");
    }
    else
    {
        display.drawString(0, 38, "Radio: ERROR");
    }

    if (haveReceived)
    {
        String last = "Last: " + String(unitLetter(lastReceived.senderID)) + " " + getMessageText(lastReceived.messageCode);
        display.drawString(0, 52, last);
    }
    else
    {
        display.drawString(0, 52, "Last: none");
    }

    display.display();
}

void drawSentScreen()
{
    display.clear();
    display.setTextAlignment(TEXT_ALIGN_LEFT);
    display.setFont(ArialMT_Plain_16);

    if (!lastSendOK)
    {
        display.drawString(0, 0, "SEND FAILED");
    }
    else if (lastSent.type == SOS_MESSAGE)
    {
        display.drawString(0, 0, "SOS SENT");
    }
    else
    {
        display.drawString(0, 0, "SENT");
    }

    display.setFont(ArialMT_Plain_10);
    display.drawString(0, 22, getMessageText(lastSent.messageCode));
    display.drawString(0, 36, "Seq #" + String(lastSent.sequenceNumber));
    // "sent" only means it went out, there's no ack yet so it doesn't mean delivered
    display.drawString(0, 50, "(no delivery confirm)");
    display.display();
}

void drawReceivedScreen()
{
    display.clear();
    display.setTextAlignment(TEXT_ALIGN_LEFT);
    display.setFont(ArialMT_Plain_10);
    display.drawString(0, 0, "FROM UNIT " + String(unitLetter(lastReceived.senderID)));

    display.setFont(ArialMT_Plain_16);
    display.drawString(0, 14, getMessageText(lastReceived.messageCode));

    display.setFont(ArialMT_Plain_10);
    display.drawString(0, 38, "RSSI " + String(lastRSSI, 0) + " dBm");
    display.drawString(0, 52, "Seq #" + String(lastReceived.sequenceNumber));
    display.display();
}

void drawSOSHoldScreen()
{
    display.clear();
    display.setTextAlignment(TEXT_ALIGN_CENTER);
    display.setFont(ArialMT_Plain_16);
    display.drawString(64, 10, "HOLD FOR SOS");
    display.setFont(ArialMT_Plain_10);
    display.drawString(64, 40, "release to cancel");
    display.display();
}

void drawSOSAlertScreen()
{
    display.clear();

    // white box at the top so it really stands out
    display.fillRect(0, 0, 128, 20);
    display.setColor(BLACK);
    display.setTextAlignment(TEXT_ALIGN_CENTER);
    display.setFont(ArialMT_Plain_16);
    display.drawString(64, 1, "!! SOS !!");
    display.setColor(WHITE);

    display.drawString(64, 22, "FROM UNIT " + String(unitLetter(lastReceived.senderID)));
    display.setFont(ArialMT_Plain_10);
    display.drawString(64, 40, "RSSI " + String(lastRSSI, 0) + " dBm");
    display.drawString(64, 52, "press any button");
    display.display();
}

// redraw whatever screen we are on
void updateOLED()
{
    switch (screenMode)
    {
        case SCREEN_HOME:
            drawHomeScreen();
            break;
        case SCREEN_SENT:
            drawSentScreen();
            break;
        case SCREEN_RECEIVED:
            drawReceivedScreen();
            break;
        case SCREEN_SOS_HOLD:
            drawSOSHoldScreen();
            break;
        case SCREEN_SOS_ALERT:
            drawSOSAlertScreen();
            break;
    }
}

void changeScreen(ScreenMode mode)
{
    screenMode = mode;
    screenStartTime = millis();
    digitalWrite(LED_PIN, LOW);  // led only blinks during an sos alert
    updateOLED();
}

// sent / received screens go back home by themselves after a few seconds
// the sos alert does NOT, someone has to press a button
void checkScreenTimeout()
{
    if (screenMode == SCREEN_SENT || screenMode == SCREEN_RECEIVED)
    {
        if (millis() - screenStartTime > MESSAGE_SCREEN_MS)
        {
            changeScreen(SCREEN_HOME);
        }
    }
}

// ---------------- radio setup ----------------

// turns on the V4's front end chip and figures out if this is a V4.2 or V4.3
// (same trick the meshtastic firmware uses: with the front end powered,
//  gpio2 reads HIGH on a V4.3 and LOW on a V4.2)
void setupFrontEnd()
{
    pinMode(FEM_POWER_PIN, OUTPUT);
    digitalWrite(FEM_POWER_PIN, HIGH);
    delay(5);

    pinMode(FEM_ENABLE_PIN, INPUT);
    delay(1);
    isV43 = (digitalRead(FEM_ENABLE_PIN) == HIGH);

    if (isV43)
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

    Serial.print("Board revision: ");
    Serial.println(isV43 ? "V4.3 (KCT8103L front end)" : "V4.2 (GC1109 front end)");
}

// interrupt from the radio's DIO1 pin, keep it tiny
void IRAM_ATTR onRadioInterrupt()
{
    packetWaiting = true;
}

void setupRadio()
{
    setupFrontEnd();

    SPI.begin(LORA_SCK_PIN, LORA_MISO_PIN, LORA_MOSI_PIN, LORA_NSS_PIN);

    int state = radio.begin(LORA_FREQUENCY, LORA_BANDWIDTH, LORA_SPREADING, LORA_CODING_RATE,
                            LORA_SYNC_WORD, LORA_TX_POWER, LORA_PREAMBLE, LORA_TCXO_VOLTAGE);

    if (state != RADIOLIB_ERR_NONE)
    {
        Serial.print("Radio init FAILED, code ");
        Serial.println(state);
        radioReady = false;
        return;
    }

    // the sx1262 DIO2 pin flips the front end between transmit and receive by itself
    radio.setDio2AsRfSwitch(true);

    // crc on so corrupted packets get thrown out by the radio
    radio.setCRC(2);

    radio.setPacketReceivedAction(onRadioInterrupt);
    radio.startReceive();

    radioReady = true;
    Serial.println("Radio ready, listening");
}

// ---------------- sending ----------------

Packet buildNormalPacket()
{
    Packet p;
    p.type = NORMAL_MESSAGE;
    p.senderID = myDeviceID;
    p.messageCode = (uint8_t)selectedIndex;
    p.sequenceNumber = sequenceCounter;
    sequenceCounter++;
    return p;
}

Packet buildSOSPacket()
{
    Packet p;
    p.type = SOS_MESSAGE;
    p.senderID = myDeviceID;
    p.messageCode = SOS_CODE;
    p.sequenceNumber = sequenceCounter;
    sequenceCounter++;
    return p;
}

// send one packet over lora
// returns true if the radio says it went out
bool sendLoRaMessage(Packet p)
{
    if (!radioReady)
    {
        Serial.println("Can't send, radio not ready");
        return false;
    }

    uint8_t bytes[PACKET_SIZE];
    packetToBytes(p, bytes);

    // front end into transmit mode, send, then back to receive
    digitalWrite(femTxPin, HIGH);
    int state = radio.transmit(bytes, PACKET_SIZE);
    digitalWrite(femTxPin, LOW);

    // the "transmit done" interrupt sets the same flag as a received packet, so clear it
    packetWaiting = false;
    radio.startReceive();

    if (state == RADIOLIB_ERR_NONE)
    {
        packetsSent++;
        // log line for test records: TX,seq,code,text
        Serial.printf("TX,%u,%u,%s\n", p.sequenceNumber, p.messageCode, getMessageText(p.messageCode));
        return true;
    }

    Serial.printf("TX FAILED, code %d\n", state);
    return false;
}

void sendAndShow(Packet p)
{
    lastSent = p;
    lastSendOK = sendLoRaMessage(p);
    changeScreen(SCREEN_SENT);
}

// ---------------- receiving ----------------

void receiveLoRaMessage()
{
    packetWaiting = false;

    uint8_t bytes[256];
    size_t length = radio.getPacketLength();
    int state = radio.readData(bytes, length);

    // go right back to listening
    radio.startReceive();

    if (state != RADIOLIB_ERR_NONE)
    {
        Serial.printf("RX error, code %d\n", state);
        return;
    }

    Packet p;
    if (!bytesToPacket(bytes, length, p))
    {
        Serial.printf("Ignored a packet that isn't TrailLink (%u bytes)\n", (unsigned)length);
        return;
    }

    if (p.senderID == myDeviceID)
    {
        // shouldn't happen unless both boards got flashed with the same id
        Serial.println("Ignored a packet with my own ID (check DEVICE_ID on both boards)");
        return;
    }

    lastReceived = p;
    haveReceived = true;
    lastRSSI = radio.getRSSI();
    lastSNR = radio.getSNR();
    packetsReceived++;

    // log line for test records: RX,from,seq,code,text,rssi,snr
    Serial.printf("RX,%u,%u,%u,%s,%.1f,%.1f\n", p.senderID, p.sequenceNumber, p.messageCode,
                  getMessageText(p.messageCode), lastRSSI, lastSNR);

    if (p.type == SOS_MESSAGE)
    {
        changeScreen(SCREEN_SOS_ALERT);
    }
    else if (screenMode != SCREEN_SOS_ALERT)
    {
        // a normal message shouldn't cover up an sos that hasn't been seen yet
        changeScreen(SCREEN_RECEIVED);
    }
}

// ---------------- button actions ----------------

void nextMessage()
{
    selectedIndex++;

    // back to the first message after the last one
    if (selectedIndex >= NUM_PRESETS)
    {
        selectedIndex = 0;
    }
}

void handleButtons()
{
    // if an sos alert is up, the first press of any button just clears it
    if (screenMode == SCREEN_SOS_ALERT)
    {
        if (nextButton.justPressed || sendButton.justPressed || sosButton.justPressed)
        {
            sosButton.holdUsed = true;  // so this press can't also start an sos
            changeScreen(SCREEN_HOME);
        }
        return;
    }

    if (nextButton.justPressed)
    {
        nextMessage();
        changeScreen(SCREEN_HOME);
    }

    if (sendButton.justPressed)
    {
        sendAndShow(buildNormalPacket());
    }

    // sos needs a 2 second hold so it doesn't go off by accident
    if (sosButton.justPressed && !sosButton.holdUsed)
    {
        changeScreen(SCREEN_SOS_HOLD);
    }

    if (sosButton.isDown && !sosButton.holdUsed)
    {
        if (millis() - sosButton.pressStartTime >= SOS_HOLD_MS)
        {
            sosButton.holdUsed = true;
            sendAndShow(buildSOSPacket());
        }
    }

    // let go too early = cancel
    if (sosButton.justReleased && screenMode == SCREEN_SOS_HOLD)
    {
        changeScreen(SCREEN_HOME);
    }
}

// ---------------- battery ----------------

void checkBattery()
{
    // the board has a divider (100k / 390k) on the battery, gpio37 connects it
    digitalWrite(ADC_CTRL_PIN, HIGH);
    delay(5);
    int milliVolts = analogReadMilliVolts(BATTERY_PIN);
    digitalWrite(ADC_CTRL_PIN, LOW);

    // undo the divider: vbat = vadc * (100 + 390) / 100
    // TODO check this against a multimeter, it might need a small correction
    batteryVoltage = milliVolts * 4.9 / 1000.0;
    lastBatteryCheck = millis();
}

// ---------------- serial commands ----------------

void runTestBurst()
{
    const int TEST_COUNT = 20;
    Serial.printf("Test burst: sending %d packets, 2 s apart\n", TEST_COUNT);

    for (int i = 0; i < TEST_COUNT; i++)
    {
        sendAndShow(buildNormalPacket());
        delay(2000);
    }

    Serial.printf("Test burst done. Total sent so far: %lu\n", packetsSent);
    changeScreen(SCREEN_HOME);
}

void checkSerialCommands()
{
    if (!Serial.available())
    {
        return;
    }

    char c = Serial.read();

    if (c == 'n')
    {
        nextMessage();
        changeScreen(SCREEN_HOME);
        Serial.printf("Selected: %s\n", PRESET_MESSAGES[selectedIndex]);
    }
    else if (c == 's')
    {
        sendAndShow(buildNormalPacket());
    }
    else if (c == 'o')
    {
        sendAndShow(buildSOSPacket());
    }
    else if (c == 't')
    {
        runTestBurst();
    }
    else if (c == 'c')
    {
        Serial.printf("Unit %c  sent: %lu  received: %lu  last RSSI: %.1f dBm  battery: %.2f V\n",
                      unitLetter(myDeviceID), packetsSent, packetsReceived, lastRSSI, batteryVoltage);
    }
}

// ---------------- setup / loop ----------------

void setupOLED()
{
    // the oled gets its power from Vext, which is on when the pin is LOW
    pinMode(VEXT_PIN, OUTPUT);
    digitalWrite(VEXT_PIN, LOW);
    delay(50);

    // reset pulse for the oled
    pinMode(OLED_RESET_PIN, OUTPUT);
    digitalWrite(OLED_RESET_PIN, LOW);
    delay(20);
    digitalWrite(OLED_RESET_PIN, HIGH);
    delay(20);

    display.init();
    display.flipScreenVertically();  // TODO: remove this if the text shows up upside down

    // startup screen
    display.clear();
    display.setTextAlignment(TEXT_ALIGN_CENTER);
    display.setFont(ArialMT_Plain_16);
    display.drawString(64, 10, "TRAILLINK");
    display.setFont(ArialMT_Plain_10);
    display.drawString(64, 32, "Unit " + String(unitLetter(myDeviceID)));
    display.drawString(64, 46, "Starting...");
    display.display();
}

void setup()
{
    Serial.begin(115200);
    delay(1000);  // give the usb serial a second so the first prints aren't lost
    Serial.println();
    Serial.printf("TrailLink starting, Unit %c (ID %u)\n", unitLetter(myDeviceID), myDeviceID);

    pinMode(NEXT_PIN, INPUT_PULLUP);
    pinMode(SEND_PIN, INPUT_PULLUP);
    pinMode(SOS_PIN, INPUT_PULLUP);
    pinMode(LED_PIN, OUTPUT);
    digitalWrite(LED_PIN, LOW);
    pinMode(ADC_CTRL_PIN, OUTPUT);
    digitalWrite(ADC_CTRL_PIN, LOW);

    setupOLED();
    setupRadio();
    checkBattery();

    delay(1000);  // leave the startup screen up for a sec
    changeScreen(SCREEN_HOME);
}

void loop()
{
    readButtons();
    handleButtons();

    if (packetWaiting)
    {
        receiveLoRaMessage();
    }

    checkScreenTimeout();
    checkSerialCommands();

    // blink the led while an sos alert is showing
    if (screenMode == SCREEN_SOS_ALERT)
    {
        digitalWrite(LED_PIN, (millis() / 300) % 2);
    }

    if (millis() - lastBatteryCheck > BATTERY_CHECK_MS)
    {
        checkBattery();
        if (screenMode == SCREEN_HOME)
        {
            updateOLED();
        }
    }
}
