// sim_core.h
// shared state for the two-unit firmware simulator
// each simulated unit gets its own DeviceContext (pins, clock, serial log, screen)
// and runs the REAL src/main.cpp on its own thread

#ifndef SIM_CORE_H
#define SIM_CORE_H

#include <atomic>
#include <chrono>
#include <cstdint>
#include <deque>
#include <mutex>
#include <string>
#include <vector>

const int SCREEN_COLS = 21;   // 128 px / 6 px per character
const int SCREEN_ROWS = 6;    // 64 px, about 10.7 px per text line

struct DeviceContext
{
    std::string name;        // "Unit A"
    int id = 0;
    std::chrono::steady_clock::time_point bootTime;

    std::mutex lock;
    bool pinLow[64] = {};     // true = something pulls the pin to GND (a pressed button)
    int pinOutput[64] = {};   // last digitalWrite value
    float batteryVolts = 3.95f;

    std::deque<std::string> serialLines;   // last lines printed
    std::string serialPartial;             // line being printed
    std::deque<char> serialInput;          // keys typed for Serial.read()

    std::vector<std::string> screen;       // last display() output, SCREEN_ROWS lines
    std::vector<bool> screenInverted;      // rows drawn white-on-black (the SOS banner)

    FILE* logFile = nullptr;
};

// the unit whose code is running on the current thread
extern thread_local DeviceContext* g_ctx;

// sim settings the keyboard can change
extern std::atomic<int> g_distanceMeters;
extern std::atomic<bool> g_running;

#endif
