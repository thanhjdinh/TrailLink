// TrailLink firmware, BenchTwin build (one file)
// Same logic as src/main.cpp at commit 74d0a20. What changed for the simulator:
//   1. include/Packet.h, include/HeltecV4.h and include/Logo.h are pasted in below
//      (BenchTwin takes a single sketch)
//   2. the OLED goes through a small adapter on Adafruit_SSD1306 (SSD1306Wire isn't simulated)
//   3. the battery reading uses analogRead instead of analogReadMilliVolts
//   4. unitText() instead of String(unitLetter(...)), which BenchTwin prints as a number
//   5. packets are read with readData(String), and RSSI / SNR of received packets read 0:
//      getPacketLength(), getRSSI() and getSNR() crash BenchTwin 3.81.06 (an internal simulator error)
//   6. Unit B stand-in: BenchTwin's free plan runs one board, and its "LoRa radio nearby"
//      card can only send text. So this build also accepts a packet typed as hex text
//      (5 bytes, e.g. "00 02 01 00 00") and treats it exactly like the binary packet.
//      After each send, the serial monitor prints the ACK that Unit B would send back.
//      Paste it into the card's "Text to send to the board" box within 3 s (6 s with the retry).
//
//   Unit B packets to paste into the LoRa card (type, sender, code, seq low, seq high):
//     Unit B sends "Need Help"     00 02 01 00 00   (change the 4th byte for a new message)
//     Unit B sends "On My Way"     00 02 05 01 00
//     Unit B sends SOS             01 02 63 02 00   (63 hex = 99 = SOS code)
//     Unit B answers a range ping  02 02 00 <seq> 00 (printed for you after each ping)
// Bench stand-in for the Heltec V4: ESP32-S3-DevKitC-1-N8R2 + SX1262 module + 0.96" SSD1306 OLED,
// wired to the same GPIOs as the Heltec board (see HeltecV4.h section below).
// Set DEVICE_ID to 2 to make this board Unit B.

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

#include <SPI.h>

// ===================================================================
//  BenchTwin adapter: the real firmware uses the ThingPulse SSD1306Wire
//  library, which BenchTwin doesn't simulate. This small class gives the
//  same calls (drawString with alignment, setFont, fillRect, drawXbm...)
//  on top of Adafruit_SSD1306, which BenchTwin does simulate.
//  Fonts: ArialMT_Plain_10 -> text size 1, ArialMT_Plain_16 -> text size 2
//  (falls back to size 1 when a line is too wide for size 2).
// ===================================================================
#include <Adafruit_GFX.h>
#include <Adafruit_SSD1306.h>

#define ArialMT_Plain_10 10
#define ArialMT_Plain_16 16
#define GEOMETRY_128_64 0
#define TEXT_ALIGN_LEFT 0
#define TEXT_ALIGN_CENTER 1
#define TEXT_ALIGN_RIGHT 2

class SSD1306Wire
{
public:
    SSD1306Wire(int address, int sda, int scl, int geometry)
        : oled(128, 64, &Wire, -1)
    {
        addr = address;
        sdaPin = sda;
        sclPin = scl;
        font = ArialMT_Plain_10;
        align = TEXT_ALIGN_LEFT;
        color = 1;
    }

    bool init()
    {
        Wire.begin(sdaPin, sclPin);
        bool ok = oled.begin(SSD1306_SWITCHCAPVCC, addr);
        oled.setTextWrap(false);
        oled.clearDisplay();
        oled.display();
        return ok;
    }

    void flipScreenVertically() { }   // the bench module is already the right way up
    void clear() { oled.clearDisplay(); }
    void display() { oled.display(); }
    void setFont(int f) { font = f; }
    void setTextAlignment(int a) { align = a; }
    void setColor(int c) { color = c; }
    void fillRect(int x, int y, int w, int h) { oled.fillRect(x, y, w, h, color); }

    void drawString(int x, int y, String text)
    {
        int size = 1;
        if (font == ArialMT_Plain_16 && (int)text.length() * 12 <= 128)
        {
            size = 2;
        }
        int w = text.length() * 6 * size;
        int left = x;
        if (align == TEXT_ALIGN_CENTER) left = x - w / 2;
        if (align == TEXT_ALIGN_RIGHT) left = x - w + 1;
        if (left < 0) left = 0;
        oled.setTextSize(size);
        oled.setTextColor(color);
        oled.setCursor(left, y);
        oled.print(text);
    }

    // XBM: 1 bit per pixel, leftmost pixel = bit 0
    void drawXbm(int x, int y, int w, int h, const uint8_t* bits)
    {
        int bytesPerRow = (w + 7) / 8;
        for (int row = 0; row < h; row++)
        {
            for (int col = 0; col < w; col++)
            {
                if (bits[row * bytesPerRow + col / 8] & (1 << (col % 8)))
                {
                    oled.drawPixel(x + col, y + row, color);
                }
            }
        }
    }

private:
    Adafruit_SSD1306 oled;
    int addr;
    int sdaPin;
    int sclPin;
    int font;
    int align;
    int color;
};

// ---------------- include/Packet.h ----------------
// Packet.h
// TrailLink packet format + preset messages
// both the real firmware (src/main.cpp) and the pc simulations (sim/) use this file
// so the boards and the simulations always agree on what each code means


#include <stdint.h>
#include <stddef.h>

// kinds of packets
enum PacketType
{
    NORMAL_MESSAGE = 0,   // a preset message
    SOS_MESSAGE = 1,      // emergency
    ACK_MESSAGE = 2,      // automatic "i got it" reply
    PING_MESSAGE = 3      // range test ping
};

// reserved code for sos so it never overlaps a preset
const uint8_t SOS_CODE = 99;

// preset messages, the index in this array is the message code
const int NUM_PRESETS = 6;
const char* const PRESET_MESSAGES[NUM_PRESETS] =
{
    "I'm OK",        // 0
    "Need Help",     // 1
    "Heading Back",  // 2
    "Delayed",       // 3
    "Stay Put",      // 4
    "On My Way"      // 5  the answer to Need Help / SOS (the automatic ack only means the radio got it)
};

// one traillink packet
// how the fields are used for each type:
//   NORMAL  messageCode = 0-5, sequenceNumber = sender's counter
//   SOS     messageCode = 99,  sequenceNumber = sender's counter
//   PING    messageCode = 0,   sequenceNumber = sender's counter
//   ACK     messageCode and sequenceNumber are COPIED from the packet being acknowledged,
//           so the original sender knows exactly which packet got through
struct Packet
{
    uint8_t type;             // one of the PacketType values
    uint8_t senderID;         // which unit sent it (1 = A, 2 = B)
    uint8_t messageCode;      // 0-5 for presets, 99 for sos
    uint16_t sequenceNumber;  // counts up every time that unit sends
};

// on the air the packet is always exactly 5 bytes:
//   byte 0  type
//   byte 1  senderID
//   byte 2  messageCode
//   byte 3  sequenceNumber low byte
//   byte 4  sequenceNumber high byte
// i pack it by hand instead of sending the struct directly because the compiler
// can add padding inside a struct, and then the two sides might not match
const int PACKET_SIZE = 5;

// (these are "inline" because the functions live in a header file)

// turn a packet into bytes so the radio can send it
inline void packetToBytes(Packet p, uint8_t bytes[PACKET_SIZE])
{
    bytes[0] = p.type;
    bytes[1] = p.senderID;
    bytes[2] = p.messageCode;
    bytes[3] = p.sequenceNumber & 0xFF;         // low byte
    bytes[4] = (p.sequenceNumber >> 8) & 0xFF;  // high byte
}

// turn received bytes back into a packet
// returns false if the bytes don't look like a real traillink packet
// (other lora devices on 915 mhz could send random stuff, so check everything)
inline bool bytesToPacket(const uint8_t* bytes, size_t length, Packet& p)
{
    if (length != PACKET_SIZE)
    {
        return false;
    }

    p.type = bytes[0];
    p.senderID = bytes[1];
    p.messageCode = bytes[2];
    p.sequenceNumber = bytes[3] | (bytes[4] << 8);

    // normal packets must use a real preset code
    if (p.type == NORMAL_MESSAGE && p.messageCode < NUM_PRESETS)
    {
        return true;
    }

    // sos packets must use the sos code
    if (p.type == SOS_MESSAGE && p.messageCode == SOS_CODE)
    {
        return true;
    }

    // pings always use code 0
    if (p.type == PING_MESSAGE && p.messageCode == 0)
    {
        return true;
    }

    // acks copy the code of a normal, sos or ping packet
    if (p.type == ACK_MESSAGE && (p.messageCode < NUM_PRESETS || p.messageCode == SOS_CODE))
    {
        return true;
    }

    return false;
}

// is this packet a repeat of the last one i showed?
// happens when the other unit retries because my ack got lost
// same sender + same sequence number within a few seconds = duplicate
// (the time limit matters: if the other unit reboots its counter starts over,
//  and an old sequence number could come back for real much later)
const unsigned long DUPLICATE_WINDOW_MS = 10000;

inline bool isDuplicate(Packet p, Packet last, bool haveLast, unsigned long msSinceLast)
{
    if (!haveLast)
    {
        return false;
    }

    return p.senderID == last.senderID &&
           p.sequenceNumber == last.sequenceNumber &&
           msSinceLast < DUPLICATE_WINDOW_MS;
}

// message code -> text for the screen
inline const char* getMessageText(uint8_t code)
{
    if (code == SOS_CODE)
    {
        return "SOS";
    }

    if (code < NUM_PRESETS)
    {
        return PRESET_MESSAGES[code];
    }

    return "Unknown";
}


// ---------------- include/HeltecV4.h ----------------
// HeltecV4.h
// everything specific to the Heltec WiFi LoRa 32 V4 board in one place
// (pins + the little setup steps the board needs before the oled / radio work)
// the bring-up test sketches and the real firmware all use this file
//
// sources: Heltec V4 datasheet (pin headers, OLED, battery divider),
// Meshtastic heltec_v4 and heltec_v4_r8 variant files (radio front end, R8 differences)


#include <Arduino.h>

// =====================================================================
//  SET THIS ONE LINE to match the big square chip on YOUR board:
//    chip says ESP32-S3R2  ->  2
//    chip says ESP32-S3R8  ->  8
// =====================================================================
#define HELTEC_V4_CHIP 2

// ---------------- pins that are the same on R2 and R8 ----------------

// my traillink buttons (button goes from the pin to GND)
const int NEXT_PIN = 4;
const int SEND_PIN = 6;
const int SOS_PIN = 47;

// onboard PRG button (also used to get into upload mode)
const int PRG_BUTTON_PIN = 0;

// oled (SSD1315, 128x64, i2c), wired on the board itself
const int OLED_SDA_PIN = 17;
const int OLED_SCL_PIN = 18;
const int OLED_RESET_PIN = 21;
const int OLED_ADDRESS = 0x3C;

// battery voltage divider (100k / 390k) goes to this adc pin
const int BATTERY_PIN = 1;

// sx1262 lora radio, wired on the board itself
const int LORA_NSS_PIN = 8;
const int LORA_SCK_PIN = 9;
const int LORA_MOSI_PIN = 10;
const int LORA_MISO_PIN = 11;
const int LORA_RESET_PIN = 12;
const int LORA_BUSY_PIN = 13;
const int LORA_DIO1_PIN = 14;
const float LORA_TCXO_VOLTAGE = 1.8;

// radio front end (amplifier chip between the sx1262 and the antenna)
const int FEM_POWER_PIN = 7;    // HIGH = power on
const int FEM_ENABLE_PIN = 2;   // HIGH = chip enabled

// ---------------- pins that are different on R2 and R8 ----------------

#if HELTEC_V4_CHIP == 8
const int LED_PIN = 46;
const int VEXT_PIN = 40;        // LOW = oled power on
const int ADC_CTRL_PIN = -1;    // R8 has no divider switch pin (divider always connected)
#else
const int LED_PIN = 35;
const int VEXT_PIN = 36;        // LOW = oled power on
const int ADC_CTRL_PIN = 37;    // HIGH = connect the battery divider
#endif

// the pin that puts the front end into transmit mode
// V4.3 (KCT8103L) = gpio5, V4.2 (GC1109) = gpio46
// set by setupFrontEnd()
int femTxPin = 5;
bool boardIsV43 = true;

// ---------------- setup helpers ----------------

// turn on power to the oled and reset it
// call this before display.init()
inline void powerOnOLED()
{
    pinMode(VEXT_PIN, OUTPUT);
    digitalWrite(VEXT_PIN, LOW);
    delay(50);

    pinMode(OLED_RESET_PIN, OUTPUT);
    digitalWrite(OLED_RESET_PIN, LOW);
    delay(20);
    digitalWrite(OLED_RESET_PIN, HIGH);
    delay(20);
}

// turn on the radio front end and figure out if this is a V4.2 or V4.3
// (same check meshtastic uses: once the front end has power,
//  gpio2 reads HIGH on a V4.3 and LOW on a V4.2)
// call this before radio.begin()
inline void setupFrontEnd()
{
    pinMode(FEM_POWER_PIN, OUTPUT);
    digitalWrite(FEM_POWER_PIN, HIGH);
    delay(5);

    pinMode(FEM_ENABLE_PIN, INPUT);
    delay(1);
    boardIsV43 = (digitalRead(FEM_ENABLE_PIN) == HIGH);

    if (boardIsV43)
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
}

// front end into transmit mode (true) or receive mode (false)
inline void frontEndTransmit(bool transmitting)
{
    digitalWrite(femTxPin, transmitting ? HIGH : LOW);
}

// battery voltage in volts (rough, check it against a multimeter)
inline float readBatteryVoltage()
{
    if (ADC_CTRL_PIN >= 0)
    {
        pinMode(ADC_CTRL_PIN, OUTPUT);
        digitalWrite(ADC_CTRL_PIN, HIGH);
        delay(5);
    }

    // BenchTwin: analogReadMilliVolts isn't simulated, so convert the 12-bit reading (3.3 V full scale)
    int milliVolts = (int)((long)analogRead(BATTERY_PIN) * 3300L / 4095L);

    if (ADC_CTRL_PIN >= 0)
    {
        digitalWrite(ADC_CTRL_PIN, LOW);
    }

    // undo the divider: vbat = vadc * (100 + 390) / 100
    return milliVolts * 4.9 / 1000.0;
}


// ---------------- include/Logo.h ----------------
// Logo.h
// 32x32 traillink logo (two mountains + a trail) for the startup screen
//
// this is an XBM bitmap: 32 rows, 4 bytes per row, 1 bit per pixel,
// and the LEFTMOST pixel of each byte is bit 0 (that's the format drawXbm wants)
//
// to make a new one: draw a 32x32 black and white image, open it in image2cpp
// (javl.github.io/image2cpp), set "Draw mode" to "Horizontal - 1 bit per pixel"
// and tick "swap bits in byte" (that's what makes it XBM order), then paste the bytes here


#include <stdint.h>

const int LOGO_WIDTH = 32;
const int LOGO_HEIGHT = 32;

const uint8_t LOGO_BITS[] =
{
    0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x10, 0x00,
    0x00, 0x00, 0x38, 0x00,
    0x00, 0x00, 0x38, 0x00,
    0x00, 0x00, 0x7C, 0x00,
    0x00, 0x00, 0x7C, 0x00,
    0x00, 0x00, 0xFE, 0x00,
    0x00, 0x00, 0xFF, 0x01,
    0x00, 0x02, 0x39, 0x01,
    0x00, 0x87, 0x10, 0x02,
    0x00, 0x8F, 0x00, 0x04,
    0x80, 0x48, 0x00, 0x04,
    0x40, 0x30, 0x00, 0x08,
    0x40, 0x20, 0x00, 0x08,
    0x20, 0x10, 0x00, 0x10,
    0x10, 0x10, 0x00, 0x20,
    0x08, 0x08, 0x00, 0x20,
    0x08, 0x04, 0x00, 0x40,
    0x04, 0x04, 0x00, 0x40,
    0x02, 0x02, 0x00, 0x80,
    0x02, 0x02, 0x00, 0x00,
    0xFF, 0xFF, 0xFF, 0xFF,
    0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x18, 0x00,
    0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x06, 0x00,
    0x00, 0x00, 0x00, 0x00,
    0x00, 0x60, 0x00, 0x00,
};


// ---------------- src/main.cpp ----------------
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

// BenchTwin: String(char) turns the letter into its number there ('A' -> "65"),
// so build the one-letter String from a char array instead
String unitText(uint8_t id)
{
    char text[2] = { unitLetter(id), 0 };
    return String(text);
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
    display.drawString(0, 0, "TRAILLINK  Unit " + unitText(myDeviceID));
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
    if (batteryLow)
    {
        display.setTextAlignment(TEXT_ALIGN_RIGHT);
        display.drawString(127, 38, "LOW BATTERY");
        display.setTextAlignment(TEXT_ALIGN_LEFT);
    }
    else
    {
        display.drawString(0, 38, "Radio: ERROR");
    }

    if (haveReceived)
    {
        String last = "Last: " + unitText(lastReceived.senderID) + " " + getMessageText(lastReceived.messageCode);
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
    display.drawString(0, 0, "FROM UNIT " + unitText(lastReceived.senderID));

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
        display.drawString(64, 18, "UNIT " + unitText(otherUnitID()));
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

    display.drawString(64, 22, "FROM UNIT " + unitText(lastReceived.senderID));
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
    display.drawString(0, 50, "from unit " + unitText(pingSenderID));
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
        // BenchTwin only: what Unit B would answer, ready to paste into the LoRa card
        if (p.type != ACK_MESSAGE)
        {
            Serial.printf("  Unit B ACK to paste: 02 %02X %02X %02X %02X\n", otherUnitID(), p.messageCode,
                          p.sequenceNumber & 0xFF, (p.sequenceNumber >> 8) & 0xFF);
        }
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

// BenchTwin only: turn hex text from the LoRa card ("00 02 01 00 00") into bytes, in place.
// Returns the new length, or the old one if the payload isn't hex text (a real binary packet).
size_t hexTextToBytes(uint8_t* bytes, size_t length)
{
    uint8_t out[64];
    size_t count = 0;
    int high = -1;
    for (size_t i = 0; i < length; i++)
    {
        char c = (char)bytes[i];
        int value = -1;
        if (c >= '0' && c <= '9') value = c - '0';
        else if (c >= 'a' && c <= 'f') value = c - 'a' + 10;
        else if (c >= 'A' && c <= 'F') value = c - 'A' + 10;
        else if (c == ' ' || c == ',' || c == '\r' || c == '\n') continue;
        else return length;   // not hex text
        if (high < 0)
        {
            high = value;
        }
        else
        {
            if (count >= sizeof(out)) return length;
            out[count] = (uint8_t)(high * 16 + value);
            count++;
            high = -1;
        }
    }
    if (count == 0 || high >= 0)
    {
        return length;
    }
    for (size_t i = 0; i < count; i++)
    {
        bytes[i] = out[i];
    }
    return count;
}

void receiveLoRaMessage()
{
    packetWaiting = false;

    uint8_t bytes[256];
    // BenchTwin: radio.getPacketLength() crashes the simulator, so read the packet as a String
    // (the real firmware does: length = radio.getPacketLength(); radio.readData(bytes, length);)
    String text;
    int state = radio.readData(text);
    size_t length = text.length();
    if (length > sizeof(bytes))
    {
        length = sizeof(bytes);
    }
    for (size_t i = 0; i < length; i++)
    {
        bytes[i] = (uint8_t)text[i];
    }

    // go right back to listening
    radio.startReceive();

    if (state != RADIOLIB_ERR_NONE)
    {
        Serial.printf("RX error, code %d\n", state);
        return;
    }

    // BenchTwin only: the LoRa card (standing in for Unit B) sends packets as hex text
    length = hexTextToBytes(bytes, length);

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

    // BenchTwin: getRSSI() / getSNR() (and getPacketLength()) stop the simulator with an internal
    // error in BenchTwin 3.81.06, so RSSI and SNR of received packets read 0 here.
    // The real firmware does: lastRSSI = radio.getRSSI(); lastSNR = radio.getSNR();
    lastRSSI = 0;
    lastSNR = 0;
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
    display.drawString(64, 52, "Unit " + unitText(myDeviceID));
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
    String other = "Unit " + unitText(otherUnitID());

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
