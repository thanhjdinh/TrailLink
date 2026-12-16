// TrailLink firmware
// Heltec WiFi LoRa 32 V4 (ESP32-S3 + SX1262 + 128x64 OLED)
//
// what it does:
//   NEXT button   -> move to the next preset message
//   SEND button   -> send the selected message over lora
//                    the other unit replies automatically (ACK), so the screen shows
//                    "DELIVERED" or, after one automatic retry, "NO REPLY"
//   SOS button    -> hold for 2 seconds to send an sos
//                    the sos repeats every 30 s until the other unit acknowledges it
//                    hold SOS again for 4 s to cancel it (longer so it's hard to cancel by accident)
//   hold NEXT 3 s -> range test mode: sends a ping every 3 s, the other unit replies,
//                    both screens show the live success rate and signal strength
//                    press any button to stop
//   any received message stays on the oled until a button is pressed
//   a received sos does too, and the led blinks
//   home screen shows LOW BATTERY under 3.5 V (not when running from usb with no battery)
//   DELIVERED shows how long the ack took, for measuring latency
//
// the two boards run the same code, the only difference is DEVICE_ID
// (set in platformio.ini, unitA = 1 and unitB = 2)
//
// serial monitor commands (115200 baud), handy before the buttons are wired:
//   n = NEXT   s = SEND   o = SOS (no hold needed)   r = start / stop range test
//   c = print counters + delivery times
//   v = fake a low battery on/off (to test the warning without draining a battery)

#include <Arduino.h>
#include <Wire.h>
#include <RadioLib.h>
#include <SSD1306Wire.h>
#include "Packet.h"
#include "HeltecV4.h"
#include "Logo.h"

#ifndef DEVICE_ID
#define DEVICE_ID 1
#endif

// all the board pins (radio, oled, buttons, led) are in include/HeltecV4.h
// set HELTEC_V4_CHIP in that file to match your board (R2 or R8)

// ---------------- lora settings ----------------
// both boards MUST use the exact same settings or they won't hear each other

const float LORA_FREQUENCY = 915.0;    // MHz, US 902-928 band
const float LORA_BANDWIDTH = 125.0;    // kHz
const int LORA_SPREADING = 10;         // SF10
const int LORA_CODING_RATE = 5;        // 4/5
const int LORA_SYNC_WORD = 0x12;       // filters out lorawan / meshtastic. NOT private, 0x12 is the common hobby default
const int LORA_TX_POWER = 10;          // dBm out of the sx1262. the front end adds roughly +10 dB on top
const int LORA_PREAMBLE = 8;

// ---------------- timing ----------------

const unsigned long DEBOUNCE_MS = 30;
const unsigned long SOS_HOLD_MS = 2000;        // hold sos this long to send
const unsigned long SOS_CANCEL_HOLD_MS = 4000; // and this long to cancel one that's running
const unsigned long RANGE_HOLD_MS = 3000;      // hold NEXT this long for range test mode
const unsigned long MESSAGE_SCREEN_MS = 4000;  // how long the sent screen stays up after the result
const unsigned long ACK_TIMEOUT_MS = 3000;     // give up waiting for an ack after this
const unsigned long SOS_REPEAT_MS = 30000;     // resend an un-acked sos this often
const unsigned long PING_INTERVAL_MS = 3000;   // range test ping rate
const unsigned long RANGE_IDLE_MS = 10000;     // replying side leaves the range screen after this
const unsigned long BATTERY_CHECK_MS = 30000;
const unsigned long FIND_UNIT_TIMEOUT_MS = 2000; // how long the startup ping waits for an answer

// battery warning (DS11). a 1-cell lipo near 3.5 V doesn't have much left.
// below 2.5 V i assume there's no battery plugged in at all (running from usb), so no warning
const float LOW_BATTERY_VOLTS = 3.5;
const float NO_BATTERY_VOLTS = 2.5;
const float FAKE_BATTERY_VOLTS = 3.30;  // used by the 'v' serial command to test the warning (SV5)

// ---------------- objects ----------------

SX1262 radio = new Module(LORA_NSS_PIN, LORA_DIO1_PIN, LORA_RESET_PIN, LORA_BUSY_PIN);
SSD1306Wire display(OLED_ADDRESS, OLED_SDA_PIN, OLED_SCL_PIN, GEOMETRY_128_64);

// ---------------- device state ----------------

uint8_t myDeviceID = DEVICE_ID;
int selectedIndex = 0;
uint16_t sequenceCounter = 0;
bool radioReady = false;
int radioErrorCode = 0;     // shown on the self-test screen if the radio fails
bool displayReady = false;

// startup "find the other unit" ping
bool waitingForBootPing = false;
bool bootPingAnswered = false;
uint16_t bootPingSequence = 0;
float bootPingRSSI = 0;

// what the screen is showing right now
enum ScreenMode
{
    SCREEN_HOME,
    SCREEN_SENT,          // normal message sent, shows waiting / delivered / no reply
    SCREEN_RECEIVED,
    SCREEN_SOS_HOLD,      // sos button is being held
    SCREEN_SOS_SENDING,   // my sos is active and repeating
    SCREEN_SOS_ALERT,     // the other unit sent an sos
    SCREEN_RANGE_PING,    // i'm running the range test
    SCREEN_RANGE_REPLY    // the other unit is running the range test, i'm replying
};
ScreenMode screenMode = SCREEN_HOME;
unsigned long screenStartTime = 0;

// what happened to the last thing i sent
enum SendStatus
{
    STATUS_WAITING,
    STATUS_DELIVERED,
    STATUS_NO_REPLY,
    STATUS_FAILED
};

// last normal message i sent
Packet lastSent;
SendStatus sendStatus = STATUS_WAITING;
bool waitingForAck = false;       // true until the ack comes back or times out
bool retried = false;             // already resent once?
unsigned long sendTime = 0;
unsigned long firstSendTime = 0;  // when SEND was pressed, for the delivery time (DS2)
unsigned long lastDeliveryMs = 0; // send-to-ack time of the last delivered message
unsigned long deliveredCount = 0;
unsigned long totalDeliveryMs = 0;
unsigned long maxDeliveryMs = 0;

// my sos
bool sosActive = false;           // repeating until acknowledged or cancelled
bool sosAcked = false;
uint16_t sosSequence = 0;         // sequence number of the latest sos transmission
int sosAttempts = 0;
unsigned long sosLastSendTime = 0;

// last thing received
Packet lastReceived;
bool haveReceived = false;
unsigned long lastReceivedTime = 0;  // for spotting duplicates
float lastRSSI = 0;
float lastSNR = 0;

// range test, my side (pinging)
bool rangeTestActive = false;
uint16_t lastPingSequence = 0;
unsigned long lastPingTime = 0;
int pingsSent = 0;
int pingRepliesReceived = 0;
float lastPingReplyRSSI = 0;
float lastPingReplySNR = 0;

// range test, other side (replying)
int pingsHeard = 0;
uint16_t firstPingSequenceHeard = 0;
uint16_t lastPingSequenceHeard = 0;
float lastPingRSSI = 0;
float lastPingSNR = 0;
uint8_t pingSenderID = 0;
unsigned long lastPingHeardTime = 0;

// counters for the reliability tests
unsigned long packetsSent = 0;
unsigned long packetsReceived = 0;

float batteryVoltage = 0;
unsigned long lastBatteryCheck = 0;
bool batteryLow = false;
bool fakeLowBattery = false;  // serial 'v' toggles this for testing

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

bool anyButtonJustPressed()
{
    return nextButton.justPressed || sendButton.justPressed || sosButton.justPressed;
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

// with only two units, the "other" one is whichever i'm not
uint8_t otherUnitID()
{
    if (myDeviceID == 1)
    {
        return 2;
    }
    return 1;
}

// whole-number percent, and no dividing by zero
int percent(int part, int whole)
{
    if (whole <= 0)
    {
        return 0;
    }
    return (part * 100) / whole;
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
    if (batteryLow)
    {
        display.setTextAlignment(TEXT_ALIGN_RIGHT);
        display.drawString(127, 38, "LOW BATTERY");
        display.setTextAlignment(TEXT_ALIGN_LEFT);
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

    switch (sendStatus)
    {
        case STATUS_WAITING:
            display.drawString(0, 0, "SENT");
            break;
        case STATUS_DELIVERED:
            display.drawString(0, 0, "DELIVERED");
            break;
        case STATUS_NO_REPLY:
            display.drawString(0, 0, "NO REPLY");
            break;
        case STATUS_FAILED:
            display.drawString(0, 0, "SEND FAILED");
            break;
    }

    display.setFont(ArialMT_Plain_10);
    display.drawString(0, 22, getMessageText(lastSent.messageCode));
    display.drawString(0, 36, "Seq #" + String(lastSent.sequenceNumber));

    if (sendStatus == STATUS_WAITING && retried)
    {
        display.drawString(0, 50, "no reply, retrying...");
    }
    else if (sendStatus == STATUS_WAITING)
    {
        display.drawString(0, 50, "waiting for reply...");
    }
    else if (sendStatus == STATUS_NO_REPLY)
    {
        display.drawString(0, 50, "press SEND to retry");
    }
    else if (sendStatus == STATUS_DELIVERED)
    {
        display.drawString(0, 50, "in " + String(lastDeliveryMs) + " ms");
    }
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
    display.drawString(0, 52, "press any button");
    display.display();
}

void drawSOSHoldScreen()
{
    display.clear();
    display.setTextAlignment(TEXT_ALIGN_CENTER);
    display.setFont(ArialMT_Plain_16);

    if (sosActive)
    {
        display.drawString(64, 10, "CANCEL SOS?");
        display.setFont(ArialMT_Plain_10);
        display.drawString(64, 40, "keep holding 4 s to cancel");
    }
    else
    {
        display.drawString(64, 10, "HOLD FOR SOS");
        display.setFont(ArialMT_Plain_10);
        display.drawString(64, 40, "release to cancel");
    }
    display.display();
}

void drawSOSSendingScreen()
{
    display.clear();
    display.setTextAlignment(TEXT_ALIGN_CENTER);
    display.setFont(ArialMT_Plain_16);

    if (sosAcked)
    {
        // the ack only proves the other unit's radio got it, not that a person saw it
        display.drawString(64, 0, "SOS REACHED");
        display.drawString(64, 18, "UNIT " + String(unitLetter(otherUnitID())));
        display.setFont(ArialMT_Plain_10);
        display.drawString(64, 40, "after " + String(sosAttempts) + " tries");
        display.drawString(64, 52, "press any button");
    }
    else
    {
        display.drawString(64, 0, "SOS SENDING");
        display.setFont(ArialMT_Plain_10);
        display.drawString(64, 20, "try " + String(sosAttempts) + ", no reply yet");

        unsigned long sinceLast = millis() - sosLastSendTime;
        int secondsLeft = 0;
        if (sinceLast < SOS_REPEAT_MS)
        {
            secondsLeft = (SOS_REPEAT_MS - sinceLast) / 1000;
        }
        display.drawString(64, 34, "resend in " + String(secondsLeft) + " s");
        display.drawString(64, 48, "hold SOS 4 s to cancel");
    }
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

void drawRangePingScreen()
{
    display.clear();
    display.setTextAlignment(TEXT_ALIGN_LEFT);
    display.setFont(ArialMT_Plain_10);
    display.drawString(0, 0, "RANGE TEST (pinging)");

    display.setFont(ArialMT_Plain_16);
    display.drawString(0, 12, String(pingRepliesReceived) + "/" + String(pingsSent) + "  " +
                       String(percent(pingRepliesReceived, pingsSent)) + "%");

    display.setFont(ArialMT_Plain_10);
    if (pingRepliesReceived > 0)
    {
        display.drawString(0, 32, "RSSI " + String(lastPingReplyRSSI, 0) + "  SNR " + String(lastPingReplySNR, 1));
    }
    else
    {
        display.drawString(0, 32, "no replies yet");
    }
    display.drawString(0, 50, "any button = stop");
    display.display();
}

void drawRangeReplyScreen()
{
    // the other unit numbers its pings, so the gap between the first and last
    // sequence number tells me how many it sent while i was listening
    int expected = (uint16_t)(lastPingSequenceHeard - firstPingSequenceHeard) + 1;

    display.clear();
    display.setTextAlignment(TEXT_ALIGN_LEFT);
    display.setFont(ArialMT_Plain_10);
    display.drawString(0, 0, "RANGE TEST (replying)");

    display.setFont(ArialMT_Plain_16);
    display.drawString(0, 12, String(pingsHeard) + "/" + String(expected) + "  " +
                       String(percent(pingsHeard, expected)) + "%");

    display.setFont(ArialMT_Plain_10);
    display.drawString(0, 32, "RSSI " + String(lastPingRSSI, 0) + "  SNR " + String(lastPingSNR, 1));
    display.drawString(0, 50, "from unit " + String(unitLetter(pingSenderID)));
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
        case SCREEN_SOS_SENDING:
            drawSOSSendingScreen();
            break;
        case SCREEN_SOS_ALERT:
            drawSOSAlertScreen();
            break;
        case SCREEN_RANGE_PING:
            drawRangePingScreen();
            break;
        case SCREEN_RANGE_REPLY:
            drawRangeReplyScreen();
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

// what screen to go back to when nothing special is happening
void goHome()
{
    if (sosActive)
    {
        changeScreen(SCREEN_SOS_SENDING);
    }
    else if (rangeTestActive)
    {
        changeScreen(SCREEN_RANGE_PING);
    }
    else
    {
        changeScreen(SCREEN_HOME);
    }
}

// the sent screen goes back home by itself a few seconds after the result
// received messages and sos alerts do NOT, someone has to press a button
void checkScreenTimeout()
{
    if (screenMode == SCREEN_SENT && sendStatus != STATUS_WAITING)
    {
        if (millis() - screenStartTime > MESSAGE_SCREEN_MS)
        {
            goHome();
        }
    }

    // the other unit stopped pinging
    if (screenMode == SCREEN_RANGE_REPLY && millis() - lastPingHeardTime > RANGE_IDLE_MS)
    {
        goHome();
    }
}

// ---------------- radio setup ----------------

// interrupt from the radio's DIO1 pin, keep it tiny
void IRAM_ATTR onRadioInterrupt()
{
    packetWaiting = true;
}

void setupRadio()
{
    // turn on the radio front end chip (in HeltecV4.h)
    setupFrontEnd();
    Serial.print("Board revision: ");
    Serial.println(boardIsV43 ? "V4.3 (KCT8103L front end)" : "V4.2 (GC1109 front end)");

    SPI.begin(LORA_SCK_PIN, LORA_MISO_PIN, LORA_MOSI_PIN, LORA_NSS_PIN);

    int state = radio.begin(LORA_FREQUENCY, LORA_BANDWIDTH, LORA_SPREADING, LORA_CODING_RATE,
                            LORA_SYNC_WORD, LORA_TX_POWER, LORA_PREAMBLE, LORA_TCXO_VOLTAGE);

    if (state != RADIOLIB_ERR_NONE)
    {
        Serial.print("Radio init FAILED, code ");
        Serial.println(state);
        radioReady = false;
        radioErrorCode = state;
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

// every packet i start (normal, sos, ping) gets the next sequence number
Packet buildPacket(uint8_t type, uint8_t code)
{
    Packet p;
    p.type = type;
    p.senderID = myDeviceID;
    p.messageCode = code;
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
    frontEndTransmit(true);
    int state = radio.transmit(bytes, PACKET_SIZE);
    frontEndTransmit(false);

    // the "transmit done" interrupt sets the same flag as a received packet, so clear it
    packetWaiting = false;
    radio.startReceive();

    if (state == RADIOLIB_ERR_NONE)
    {
        packetsSent++;
        // log line for test records: TX,type,seq,code,text
        Serial.printf("TX,%u,%u,%u,%s\n", p.type, p.sequenceNumber, p.messageCode, getMessageText(p.messageCode));
        return true;
    }

    Serial.printf("TX FAILED, code %d\n", state);
    return false;
}

// SEND button: send the selected preset and wait for the ack
void sendSelectedMessage()
{
    lastSent = buildPacket(NORMAL_MESSAGE, (uint8_t)selectedIndex);

    retried = false;
    firstSendTime = millis();  // start the clock before the radio sends

    if (sendLoRaMessage(lastSent))
    {
        sendStatus = STATUS_WAITING;
        waitingForAck = true;
        sendTime = millis();
    }
    else
    {
        sendStatus = STATUS_FAILED;
        waitingForAck = false;
    }
    changeScreen(SCREEN_SENT);
}

// one sos transmission (the first one, and every repeat)
void sendSOSOnce()
{
    Packet p = buildPacket(SOS_MESSAGE, SOS_CODE);
    sosSequence = p.sequenceNumber;
    sosAttempts++;
    sosLastSendTime = millis();
    sendLoRaMessage(p);
}

void startSOS()
{
    sosActive = true;
    sosAcked = false;
    sosAttempts = 0;
    Serial.println("SOS started");
    sendSOSOnce();
    changeScreen(SCREEN_SOS_SENDING);
}

void cancelSOS()
{
    sosActive = false;
    Serial.println("SOS cancelled by user");
    changeScreen(SCREEN_HOME);
}

// keep resending the sos until it gets acknowledged
void checkSOSRepeat()
{
    if (!sosActive || sosAcked)
    {
        return;
    }

    if (millis() - sosLastSendTime >= SOS_REPEAT_MS)
    {
        sendSOSOnce();
    }

    // refresh the countdown about once a second
    static unsigned long lastDraw = 0;
    if (screenMode == SCREEN_SOS_SENDING && millis() - lastDraw > 1000)
    {
        lastDraw = millis();
        updateOLED();
    }
}

// a normal message that never got an ack
// first time: resend the exact same packet (same sequence number) once
// second time: give up and show NO REPLY
void checkAckTimeout()
{
    if (waitingForAck && millis() - sendTime > ACK_TIMEOUT_MS && !retried)
    {
        retried = true;
        Serial.printf("No ack for seq %u, retrying once\n", lastSent.sequenceNumber);
        sendLoRaMessage(lastSent);
        sendTime = millis();
        if (screenMode == SCREEN_SENT)
        {
            updateOLED();
        }
        return;
    }

    if (waitingForAck && millis() - sendTime > ACK_TIMEOUT_MS)
    {
        waitingForAck = false;
        sendStatus = STATUS_NO_REPLY;
        Serial.printf("NO REPLY for seq %u\n", lastSent.sequenceNumber);
        if (screenMode == SCREEN_SENT)
        {
            changeScreen(SCREEN_SENT);
        }
    }
}

// automatic reply: copy their code + sequence number back to them
void sendAck(Packet received)
{
    Packet ack;
    ack.type = ACK_MESSAGE;
    ack.senderID = myDeviceID;
    ack.messageCode = received.messageCode;
    ack.sequenceNumber = received.sequenceNumber;

    delay(50);  // small gap so the other radio is back in receive mode
    sendLoRaMessage(ack);
}

// ---------------- range test ----------------

void startRangeTest()
{
    rangeTestActive = true;
    pingsSent = 0;
    pingRepliesReceived = 0;
    lastPingTime = 0;
    Serial.println("Range test started");
    changeScreen(SCREEN_RANGE_PING);
}

void stopRangeTest()
{
    rangeTestActive = false;
    Serial.printf("Range test stopped: %d of %d replies (%d%%)\n",
                  pingRepliesReceived, pingsSent, percent(pingRepliesReceived, pingsSent));
    goHome();
}

void checkRangeTest()
{
    if (!rangeTestActive)
    {
        return;
    }

    if (lastPingTime == 0 || millis() - lastPingTime >= PING_INTERVAL_MS)
    {
        Packet ping = buildPacket(PING_MESSAGE, 0);
        lastPingSequence = ping.sequenceNumber;
        lastPingTime = millis();
        if (sendLoRaMessage(ping))
        {
            pingsSent++;
        }
        if (screenMode == SCREEN_RANGE_PING)
        {
            updateOLED();
        }
    }
}

// ---------------- receiving ----------------

void handleAck(Packet p)
{
    // answer to the "find the other unit" ping at startup
    if (waitingForBootPing && p.sequenceNumber == bootPingSequence)
    {
        bootPingAnswered = true;
        bootPingRSSI = lastRSSI;
        return;
    }

    // ack for the normal message i'm waiting on
    if (waitingForAck && p.sequenceNumber == lastSent.sequenceNumber)
    {
        waitingForAck = false;
        sendStatus = STATUS_DELIVERED;

        // delivery time = SEND pressed -> ack back (includes the retry if there was one)
        lastDeliveryMs = millis() - firstSendTime;
        deliveredCount++;
        totalDeliveryMs += lastDeliveryMs;
        if (lastDeliveryMs > maxDeliveryMs)
        {
            maxDeliveryMs = lastDeliveryMs;
        }
        // log line for test records: DELIVERED,seq,ms,retried
        Serial.printf("DELIVERED,%u,%lu,%d\n", p.sequenceNumber, lastDeliveryMs, retried ? 1 : 0);
        if (screenMode == SCREEN_SENT)
        {
            changeScreen(SCREEN_SENT);
        }
        return;
    }

    // ack for my sos (any of the repeats counts)
    if (sosActive && !sosAcked && p.messageCode == SOS_CODE)
    {
        sosAcked = true;
        sosActive = false;
        Serial.printf("SOS ACKNOWLEDGED after %d tries\n", sosAttempts);
        changeScreen(SCREEN_SOS_SENDING);
        return;
    }

    // ack for a range test ping
    if (rangeTestActive && p.sequenceNumber == lastPingSequence)
    {
        pingRepliesReceived++;
        lastPingReplyRSSI = lastRSSI;
        lastPingReplySNR = lastSNR;
        // log line for range test records: PONG,seq,rssi,snr,replies,pings sent
        Serial.printf("PONG,%u,%.1f,%.1f,%d,%d\n", p.sequenceNumber, lastRSSI, lastSNR,
                      pingRepliesReceived, pingsSent);
        if (screenMode == SCREEN_RANGE_PING)
        {
            updateOLED();
        }
    }
}

void handlePing(Packet p)
{
    // a gap of more than RANGE_IDLE_MS means a new test started, reset my numbers
    if (pingsHeard == 0 || millis() - lastPingHeardTime > RANGE_IDLE_MS)
    {
        pingsHeard = 0;
        firstPingSequenceHeard = p.sequenceNumber;
    }

    pingsHeard++;
    lastPingSequenceHeard = p.sequenceNumber;
    lastPingRSSI = lastRSSI;
    lastPingSNR = lastSNR;
    pingSenderID = p.senderID;
    lastPingHeardTime = millis();

    sendAck(p);

    // a single ping is just the other unit's startup check, so only switch to the
    // range test screen once a second ping shows a real test is running
    // also don't cover up an sos or a message nobody has looked at yet
    if (pingsHeard >= 2 && screenMode != SCREEN_SOS_ALERT && screenMode != SCREEN_RECEIVED)
    {
        if (screenMode == SCREEN_RANGE_REPLY)
        {
            updateOLED();
        }
        else
        {
            changeScreen(SCREEN_RANGE_REPLY);
        }
    }
}

void receiveLoRaMessage()
{
    packetWaiting = false;

    uint8_t bytes[256];
    size_t length = radio.getPacketLength();
    int state = radio.readData(bytes, length);

    // read signal strength now: startReceive() clears the packet status, so RSSI/SNR would read 0 after it
    lastRSSI = radio.getRSSI();
    lastSNR = radio.getSNR();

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

    packetsReceived++;

    // log line for test records: RX,type,from,seq,code,text,rssi,snr
    Serial.printf("RX,%u,%u,%u,%u,%s,%.1f,%.1f\n", p.type, p.senderID, p.sequenceNumber, p.messageCode,
                  getMessageText(p.messageCode), lastRSSI, lastSNR);

    if (p.type == ACK_MESSAGE)
    {
        handleAck(p);
        return;
    }

    if (p.type == PING_MESSAGE)
    {
        handlePing(p);
        return;
    }

    // normal or sos: always ack it (even a repeat, since my last ack might be the thing that got lost)
    sendAck(p);

    // ...but don't show the same message twice
    if (isDuplicate(p, lastReceived, haveReceived, millis() - lastReceivedTime))
    {
        Serial.printf("Duplicate of seq %u (my ack was probably lost), ACKed again, not shown\n", p.sequenceNumber);
        return;
    }

    lastReceived = p;
    haveReceived = true;
    lastReceivedTime = millis();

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
        if (anyButtonJustPressed())
        {
            sosButton.holdUsed = true;    // so this press can't also start an sos
            nextButton.holdUsed = true;   // or the range test
            goHome();
        }
        return;
    }

    // a received message stays up until any button is pressed, and that press does nothing else
    if (screenMode == SCREEN_RECEIVED)
    {
        if (anyButtonJustPressed())
        {
            sosButton.holdUsed = true;
            nextButton.holdUsed = true;
            goHome();
        }
        return;
    }

    // "sos reached" screen: any button goes back home
    if (screenMode == SCREEN_SOS_SENDING && sosAcked)
    {
        if (anyButtonJustPressed())
        {
            sosAcked = false;
            sosButton.holdUsed = true;
            nextButton.holdUsed = true;
            goHome();
        }
        return;
    }

    // range test running: any button stops it
    if (rangeTestActive)
    {
        if (anyButtonJustPressed())
        {
            sosButton.holdUsed = true;
            nextButton.holdUsed = true;
            stopRangeTest();
        }
        return;
    }

    // ---- sos button: hold 2 s to start, or hold 4 s to cancel one that's running ----
    if (sosButton.justPressed && !sosButton.holdUsed)
    {
        changeScreen(SCREEN_SOS_HOLD);
    }

    unsigned long holdNeeded = SOS_HOLD_MS;
    if (sosActive)
    {
        holdNeeded = SOS_CANCEL_HOLD_MS;
    }

    if (sosButton.isDown && !sosButton.holdUsed && millis() - sosButton.pressStartTime >= holdNeeded)
    {
        sosButton.holdUsed = true;
        if (sosActive)
        {
            cancelSOS();
        }
        else
        {
            startSOS();
        }
    }

    // let go too early = nothing happens
    if (sosButton.justReleased && screenMode == SCREEN_SOS_HOLD)
    {
        goHome();
    }

    // while an sos is running, NEXT and SEND do nothing
    if (sosActive)
    {
        return;
    }

    // ---- next: tap = next message, hold 3 s = range test ----
    if (nextButton.justPressed)
    {
        nextMessage();
        changeScreen(SCREEN_HOME);
    }

    if (nextButton.isDown && !nextButton.holdUsed && millis() - nextButton.pressStartTime >= RANGE_HOLD_MS)
    {
        nextButton.holdUsed = true;
        selectedIndex = (selectedIndex + NUM_PRESETS - 1) % NUM_PRESETS;  // undo the tap's next-message step
        startRangeTest();
    }

    // ---- send ----
    if (sendButton.justPressed)
    {
        sendSelectedMessage();
    }
}

// ---------------- battery ----------------

void checkBattery()
{
    if (fakeLowBattery)
    {
        batteryVoltage = FAKE_BATTERY_VOLTS;
    }
    else
    {
        batteryVoltage = readBatteryVoltage();  // in HeltecV4.h
    }
    lastBatteryCheck = millis();

    bool wasLow = batteryLow;
    batteryLow = (batteryVoltage > NO_BATTERY_VOLTS && batteryVoltage < LOW_BATTERY_VOLTS);

    // only print when it changes, not every 30 s
    if (batteryLow && !wasLow)
    {
        Serial.printf("LOW BATTERY %.2f V\n", batteryVoltage);
    }
    else if (!batteryLow && wasLow)
    {
        Serial.printf("Battery OK again %.2f V\n", batteryVoltage);
    }
}

// ---------------- serial commands ----------------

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
        sendSelectedMessage();
    }
    else if (c == 'o')
    {
        if (sosActive)
        {
            cancelSOS();
        }
        else
        {
            startSOS();
        }
    }
    else if (c == 'r')
    {
        if (rangeTestActive)
        {
            stopRangeTest();
        }
        else
        {
            startRangeTest();
        }
    }
    else if (c == 'c')
    {
        Serial.printf("Unit %c  sent: %lu  received: %lu  last RSSI: %.1f dBm  battery: %.2f V\n",
                      unitLetter(myDeviceID), packetsSent, packetsReceived, lastRSSI, batteryVoltage);
        Serial.printf("Range test: %d of %d pings answered\n", pingRepliesReceived, pingsSent);
        if (deliveredCount > 0)
        {
            Serial.printf("Delivery time: %lu delivered, average %lu ms, max %lu ms\n",
                          deliveredCount, totalDeliveryMs / deliveredCount, maxDeliveryMs);
        }
    }
    else if (c == 'v')
    {
        // pretend the battery is low so the warning can be tested on usb power
        fakeLowBattery = !fakeLowBattery;
        Serial.printf("Fake low battery %s\n", fakeLowBattery ? "ON" : "OFF");
        checkBattery();
        if (screenMode == SCREEN_HOME)
        {
            updateOLED();
        }
    }
}

// ---------------- setup / loop ----------------

void setupOLED()
{
    // turn on oled power (Vext) and reset it, in HeltecV4.h
    powerOnOLED();

    // init() returns false if the screen didn't answer on i2c
    displayReady = display.init();
    display.flipScreenVertically();  // TODO: remove this if the text shows up upside down

    // startup screen: logo, name, which unit this is
    display.clear();
    display.drawXbm(48, 0, LOGO_WIDTH, LOGO_HEIGHT, LOGO_BITS);  // 48 = (128 - 32) / 2, centered
    display.setTextAlignment(TEXT_ALIGN_CENTER);
    display.setFont(ArialMT_Plain_16);
    display.drawString(64, 32, "TRAILLINK");
    display.setFont(ArialMT_Plain_10);
    display.drawString(64, 52, "Unit " + String(unitLetter(myDeviceID)));
    display.display();
}

// ---------------- startup self-test ----------------

// one line of the self-test screen: name on the left, result on the right
void drawTestLine(int y, String name, String result)
{
    display.setTextAlignment(TEXT_ALIGN_LEFT);
    display.drawString(0, y, name);
    display.setTextAlignment(TEXT_ALIGN_RIGHT);
    display.drawString(127, y, result);
    display.display();  // show each line as soon as it's done
}

// checks each part one at a time and shows the result
// nothing here stops the device: if something fails it says so and keeps going,
// so the parts that DO work can still be used
void runSelfTest()
{
    display.clear();
    display.setFont(ArialMT_Plain_10);
    display.setTextAlignment(TEXT_ALIGN_CENTER);
    display.drawString(64, 0, "SELF TEST");
    display.display();

    // if we can see this screen the display works, but print it to serial too
    // in case the screen is the thing that's broken
    Serial.printf("Self test: display %s\n", displayReady ? "OK" : "FAIL");
    drawTestLine(12, "Display", displayReady ? "OK" : "FAIL");
    delay(300);

    setupRadio();
    if (radioReady)
    {
        drawTestLine(24, "Radio " + String(LORA_FREQUENCY, 0) + " MHz", "OK");
    }
    else
    {
        drawTestLine(24, "Radio", "FAIL " + String(radioErrorCode));
    }
    delay(300);

    checkBattery();
    Serial.printf("Self test: battery %.2f V\n", batteryVoltage);
    drawTestLine(36, "Battery", String(batteryVoltage, 2) + " V");
    delay(300);

    // a button that reads "pressed" before anyone touched it is probably mis-wired
    String stuck = "";
    if (digitalRead(NEXT_PIN) == LOW)
    {
        stuck += "NEXT ";
    }
    if (digitalRead(SEND_PIN) == LOW)
    {
        stuck += "SEND ";
    }
    if (digitalRead(SOS_PIN) == LOW)
    {
        stuck += "SOS";
    }

    if (stuck == "")
    {
        drawTestLine(48, "Buttons", "OK");
        Serial.println("Self test: buttons OK");
    }
    else
    {
        drawTestLine(48, "Stuck:", stuck);
        Serial.println("Self test: button(s) stuck pressed: " + stuck);
    }

    delay(1500);  // leave the results up long enough to read
}

// send one ping and see if the other unit answers
void findOtherUnit()
{
    String other = "Unit " + String(unitLetter(otherUnitID()));

    display.clear();
    display.setTextAlignment(TEXT_ALIGN_CENTER);
    display.setFont(ArialMT_Plain_10);
    display.drawString(64, 0, "LOOKING FOR");
    display.setFont(ArialMT_Plain_16);
    display.drawString(64, 16, other + "...");
    display.display();

    bool found = false;

    if (radioReady)
    {
        Packet ping = buildPacket(PING_MESSAGE, 0);
        bootPingSequence = ping.sequenceNumber;
        bootPingAnswered = false;
        waitingForBootPing = true;
        sendLoRaMessage(ping);

        // wait for the ack, but never longer than the timeout so startup can't hang
        unsigned long start = millis();
        while (millis() - start < FIND_UNIT_TIMEOUT_MS && !bootPingAnswered)
        {
            if (packetWaiting)
            {
                receiveLoRaMessage();
            }
            delay(5);
        }

        waitingForBootPing = false;
        found = bootPingAnswered;
    }

    display.clear();
    display.setTextAlignment(TEXT_ALIGN_CENTER);
    display.setFont(ArialMT_Plain_16);
    display.drawString(64, 8, other);
    display.setFont(ArialMT_Plain_10);

    if (found)
    {
        display.drawString(64, 30, "found");
        display.drawString(64, 44, "RSSI " + String(bootPingRSSI, 0) + " dBm");
        Serial.printf("%s found, RSSI %.1f dBm\n", other.c_str(), bootPingRSSI);
    }
    else if (!radioReady)
    {
        display.drawString(64, 30, "can't check, radio off");
        Serial.println("Find other unit skipped, radio not ready");
    }
    else
    {
        // not an error: the other unit might just be off
        display.drawString(64, 30, "not in range");
        display.drawString(64, 44, "(or turned off)");
        Serial.printf("%s not in range\n", other.c_str());
    }
    display.display();
    delay(2000);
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

    setupOLED();     // logo screen
    delay(1500);
    runSelfTest();   // display, radio, battery, buttons
    findOtherUnit(); // one ping to the other unit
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

    checkAckTimeout();
    checkSOSRepeat();
    checkRangeTest();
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
