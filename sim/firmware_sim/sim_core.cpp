// sim_core.cpp
// the PC side of the Arduino / RadioLib / OLED mocks, and the simulated 915 MHz "air"

#include <algorithm>
#include <cmath>
#include <random>
#include <thread>
#include "mock/Arduino.h"
#include "mock/RadioLib.h"
#include "mock/SSD1306Wire.h"

thread_local DeviceContext* g_ctx = nullptr;
std::atomic<int> g_distanceMeters(200);
std::atomic<bool> g_running(true);

SerialMock Serial;
SPIMock SPI;

// ---------------- pins and time ----------------

void pinMode(int, int) {}

void digitalWrite(int pin, int value)
{
    std::lock_guard<std::mutex> guard(g_ctx->lock);
    g_ctx->pinOutput[pin & 63] = value;
}

// buttons go to GND, so a pressed button reads LOW; every other input reads HIGH
// (that includes GPIO2 in HeltecV4.h, which makes the board report itself as a V4.3)
int digitalRead(int pin)
{
    std::lock_guard<std::mutex> guard(g_ctx->lock);
    return g_ctx->pinLow[pin & 63] ? LOW : HIGH;
}

// the 390k / 100k divider: the adc sees vbat * 100 / 490
int analogReadMilliVolts(int)
{
    std::lock_guard<std::mutex> guard(g_ctx->lock);
    return (int)(g_ctx->batteryVolts * 1000.0f * 100.0f / 490.0f);
}

unsigned long millis()
{
    auto now = std::chrono::steady_clock::now();
    return (unsigned long)std::chrono::duration_cast<std::chrono::milliseconds>(now - g_ctx->bootTime).count();
}

void delay(unsigned long ms)
{
    std::this_thread::sleep_for(std::chrono::milliseconds(ms));
}

// ---------------- serial ----------------

int SerialMock::available()
{
    std::lock_guard<std::mutex> guard(g_ctx->lock);
    return (int)g_ctx->serialInput.size();
}

int SerialMock::read()
{
    std::lock_guard<std::mutex> guard(g_ctx->lock);
    if (g_ctx->serialInput.empty())
    {
        return -1;
    }
    char c = g_ctx->serialInput.front();
    g_ctx->serialInput.pop_front();
    return c;
}

void SerialMock::write(const std::string& s)
{
    std::lock_guard<std::mutex> guard(g_ctx->lock);
    for (char c : s)
    {
        if (c == '\n')
        {
            if (g_ctx->logFile)
            {
                fprintf(g_ctx->logFile, "[%8lu] %s\n", millis(), g_ctx->serialPartial.c_str());
                fflush(g_ctx->logFile);
            }
            g_ctx->serialLines.push_back(g_ctx->serialPartial);
            while (g_ctx->serialLines.size() > 200)
            {
                g_ctx->serialLines.pop_front();
            }
            g_ctx->serialPartial.clear();
        }
        else if (c != '\r')
        {
            g_ctx->serialPartial += c;
        }
    }
}

// ---------------- the air ----------------
// every radio on the same frequency / SF / bandwidth / sync word hears every other one,
// but only if it is listening (startReceive), not transmitting itself, the signal is strong
// enough for the distance, and no other transmission overlapped it (a collision)

namespace
{
struct Transmission
{
    SX1262* sender;
    std::chrono::steady_clock::time_point start, end;
};

std::mutex airLock;
std::vector<SX1262*> radios;
std::vector<Transmission> recent;
std::mt19937 rng(12345);

// LoRa time on air (Semtech AN1200.13), explicit header, crc on
double timeOnAirMs(const SX1262* r, size_t length)
{
    double symbolMs = std::pow(2.0, r->spreading) / (r->bandwidth * 1000.0) * 1000.0;
    int lowDataRate = symbolMs > 16.0 ? 1 : 0;
    double numerator = 8.0 * length - 4.0 * r->spreading + 28 + 16;
    double payloadSymbols = 8 + std::max(std::ceil(numerator / (4.0 * (r->spreading - 2 * lowDataRate))) * r->codingRate, 0.0);
    return (r->preambleLength + 4.25 + payloadSymbols) * symbolMs;
}

// log-distance path loss, exponent 2.7 (open ground with some trees), 31.7 dB at 1 m for 915 MHz
float rssiAt(int txPowerDbm, int meters)
{
    double d = std::max(1, meters);
    double pathLoss = 31.7 + 27.0 * std::log10(d);
    return (float)(txPowerDbm - pathLoss);
}

// SF10 / 125 kHz: noise floor about -117 dBm, demodulates down to about -15 dB SNR (-132 dBm)
bool heard(float rssi)
{
    if (rssi > -126)
    {
        return true;
    }
    if (rssi < -134)
    {
        return false;
    }
    // fading near the edge: more and more packets get lost
    std::uniform_real_distribution<float> chance(-134, -126);
    return chance(rng) < rssi;
}
}

int SX1262::begin(float freq, float bw, int sf, int cr, int syncWord, int power, int preamble, float)
{
    owner = g_ctx;
    frequency = freq;
    bandwidth = bw;
    spreading = sf;
    codingRate = cr - 4;   // RadioLib takes 5 for 4/5
    sync = syncWord;
    txPower = power + 10;  // the V4's front end adds about +10 dB
    preambleLength = preamble;
    std::lock_guard<std::mutex> guard(airLock);
    radios.push_back(this);
    return RADIOLIB_ERR_NONE;
}

int SX1262::startReceive()
{
    listening = true;
    // like the real SX1262: restarting receive clears the last packet's status
    lastRSSI = 0;
    lastSNR = 0;
    return RADIOLIB_ERR_NONE;
}

int SX1262::transmit(const uint8_t* data, size_t length)
{
    listening = false;   // half duplex: a radio can't hear while it sends
    transmitting = true;
    auto start = std::chrono::steady_clock::now();
    double airMs = timeOnAirMs(this, length);
    std::this_thread::sleep_for(std::chrono::microseconds((long long)(airMs * 1000)));
    auto end = std::chrono::steady_clock::now();
    transmitting = false;

    std::lock_guard<std::mutex> guard(airLock);
    recent.push_back({ this, start, end });
    // forget transmissions that ended more than 5 s ago
    recent.erase(std::remove_if(recent.begin(), recent.end(), [&](const Transmission& t)
                 { return end - t.end > std::chrono::seconds(5); }), recent.end());

    for (SX1262* other : radios)
    {
        if (other == this)
        {
            continue;
        }
        if (other->frequency != frequency || other->spreading != spreading ||
            other->bandwidth != bandwidth || other->sync != sync)
        {
            continue;
        }
        if (!other->listening || other->transmitting)
        {
            continue;
        }

        // collision: someone else was on the air at the same time
        bool collided = false;
        for (const Transmission& t : recent)
        {
            if (t.sender != this && t.start < end && t.end > start)
            {
                collided = true;
            }
        }
        if (collided)
        {
            continue;
        }

        float rssi = rssiAt(txPower, g_distanceMeters.load());
        if (!heard(rssi))
        {
            continue;
        }

        std::uniform_real_distribution<float> jitter(-1.5f, 1.5f);
        other->lastRSSI = std::round((rssi + jitter(rng)) * 10) / 10;
        other->lastSNR = std::round(std::min(12.0f, other->lastRSSI + 117.0f) * 10) / 10;
        memcpy(other->rxBuffer, data, length);
        other->rxLength = length;
        other->listening = false;   // the sx1262 drops out of rx after one packet
        if (other->onReceive)
        {
            other->onReceive();     // the DIO1 interrupt
        }
    }
    return RADIOLIB_ERR_NONE;
}

size_t SX1262::getPacketLength()
{
    return rxLength;
}

int SX1262::readData(uint8_t* data, size_t length)
{
    memcpy(data, rxBuffer, std::min(length, rxLength));
    return RADIOLIB_ERR_NONE;
}

// ---------------- the oled ----------------

bool SSD1306Wire::init()
{
    owner = g_ctx;
    clear();
    return true;
}

void SSD1306Wire::clear()
{
    grid.assign(SCREEN_ROWS, std::string(SCREEN_COLS, ' '));
    inverted.assign(SCREEN_ROWS, false);
    color = WHITE;
}

static int rowFor(int y)
{
    return std::min(SCREEN_ROWS - 1, std::max(0, y * SCREEN_ROWS / 64));
}

void SSD1306Wire::fillRect(int, int y, int, int h)
{
    // the only filled box is the "!! SOS !!" banner: show that row inverted
    for (int row = rowFor(y); row <= rowFor(y + h - 1); row++)
    {
        inverted[row] = (color == WHITE);
    }
}

void SSD1306Wire::drawString(int x, int y, const String& s)
{
    std::string text = s.text;
    if (font == ArialMT_Plain_16)
    {
        // big text: make it stand out
        for (char& c : text)
        {
            c = (char)toupper((unsigned char)c);
        }
    }
    int width = (int)text.size();
    int col = x / 6;
    if (align == TEXT_ALIGN_CENTER)
    {
        col = (x / 6) - width / 2;
    }
    else if (align == TEXT_ALIGN_RIGHT)
    {
        col = (x + 1) / 6 - width;
    }
    col = std::max(0, col);
    int row = rowFor(y);
    for (int i = 0; i < width && col + i < SCREEN_COLS; i++)
    {
        grid[row][col + i] = text[i];
    }
}

void SSD1306Wire::drawXbm(int, int y, int, int, const uint8_t*)
{
    // the 32x32 mountain logo
    std::string logo = "/\\/\\";
    int row = rowFor(y);
    int col = (SCREEN_COLS - (int)logo.size()) / 2;
    for (size_t i = 0; i < logo.size(); i++)
    {
        grid[row][col + i] = logo[i];
    }
}

void SSD1306Wire::display()
{
    if (!owner)
    {
        return;
    }
    std::lock_guard<std::mutex> guard(owner->lock);
    owner->screen = grid;
    owner->screenInverted = inverted;
}
