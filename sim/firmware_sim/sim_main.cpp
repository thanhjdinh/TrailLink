// sim_main.cpp
// TrailLink two-unit simulator: runs the real firmware (src/main.cpp) twice, as Unit A and
// Unit B, each on its own thread, talking over a simulated 915 MHz LoRa link.
// Both OLED screens and serial logs are drawn in the terminal; the keyboard presses buttons.
//
// build (from the repo root):
//   g++ -std=c++17 -O1 -pthread -Isim/firmware_sim/mock -Iinclude sim/firmware_sim/*.cpp -o sim/firmware_sim/traillink_sim
// run:
//   ./sim/firmware_sim/traillink_sim            (interactive)
//   ./sim/firmware_sim/traillink_sim --demo     (plays a scripted test and exits)

#include <algorithm>
#include <cstdio>
#include <iostream>
#include <map>
#include <sstream>
#include <thread>
#include "sim_core.h"

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <conio.h>
#include <windows.h>
#else
#include <sys/select.h>
#include <termios.h>
#include <unistd.h>
#endif

void unitA_setup();
void unitA_loop();
void unitB_setup();
void unitB_loop();

DeviceContext unitA;
DeviceContext unitB;

const int NEXT_PIN = 4;
const int SEND_PIN = 6;
const int SOS_PIN = 47;
const int LED_PIN = 35;

// ---------------- running the firmware ----------------

void runUnit(DeviceContext* ctx, void (*setupFn)(), void (*loopFn)())
{
    g_ctx = ctx;
    ctx->bootTime = std::chrono::steady_clock::now();
    setupFn();
    while (g_running)
    {
        loopFn();
        std::this_thread::sleep_for(std::chrono::milliseconds(1));  // keep the cpu cool
    }
}

// hold a button down for ms milliseconds, on its own thread so the screen keeps updating
void pressButton(DeviceContext* ctx, int pin, int ms)
{
    std::thread([ctx, pin, ms]()
    {
        {
            std::lock_guard<std::mutex> guard(ctx->lock);
            ctx->pinLow[pin] = true;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(ms));
        std::lock_guard<std::mutex> guard(ctx->lock);
        ctx->pinLow[pin] = false;
    }).detach();
}

void typeSerial(DeviceContext* ctx, char c)
{
    std::lock_guard<std::mutex> guard(ctx->lock);
    ctx->serialInput.push_back(c);
}

// ---------------- drawing ----------------

std::string pressedText(DeviceContext* ctx)
{
    std::string s;
    if (ctx->pinLow[NEXT_PIN]) s += "[NEXT] ";
    if (ctx->pinLow[SEND_PIN]) s += "[SEND] ";
    if (ctx->pinLow[SOS_PIN]) s += "[SOS] ";
    return s;
}

std::vector<std::string> drawUnit(DeviceContext* ctx, int logLines)
{
    std::lock_guard<std::mutex> guard(ctx->lock);
    std::vector<std::string> out;
    bool led = ctx->pinOutput[LED_PIN] != 0;
    char title[64];
    snprintf(title, sizeof(title), "%s  LED %s  %s", ctx->name.c_str(), led ? "(*)" : "( )", pressedText(ctx).c_str());
    out.push_back(title);
    out.push_back("+---------------------+");
    for (int r = 0; r < SCREEN_ROWS; r++)
    {
        std::string row = r < (int)ctx->screen.size() ? ctx->screen[r] : std::string(SCREEN_COLS, ' ');
        bool inv = r < (int)ctx->screenInverted.size() && ctx->screenInverted[r];
        out.push_back(inv ? "|\x1b[7m" + row + "\x1b[0m|" : "|" + row + "|");
    }
    out.push_back("+---------------------+");
    out.push_back("serial:");
    int start = std::max(0, (int)ctx->serialLines.size() - logLines);
    for (int i = start; i < (int)ctx->serialLines.size(); i++)
    {
        out.push_back(" " + ctx->serialLines[i].substr(0, 44));
    }
    while ((int)out.size() < 10 + 1 + logLines)
    {
        out.push_back("");
    }
    return out;
}

int visibleWidth(const std::string& s)
{
    int w = 0;
    bool esc = false;
    for (char c : s)
    {
        if (c == '\x1b') esc = true;
        else if (esc && c == 'm') esc = false;
        else if (!esc) w++;
    }
    return w;
}

void render()
{
    std::vector<std::string> a = drawUnit(&unitA, 12);
    std::vector<std::string> b = drawUnit(&unitB, 12);
    std::ostringstream o;
    o << "\x1b[H\x1b[2J";
    o << "TrailLink two-unit simulator: real firmware x2 over a simulated 915 MHz LoRa link"
      << "   distance " << g_distanceMeters.load() << " m\n";
    o << "Unit A: q NEXT  w SEND  e SOS hold 2.5s  E SOS hold 4.5s (cancel)  a NEXT hold 3.5s (range test)  z counters\n";
    o << "Unit B: i NEXT  o SEND  p SOS hold 2.5s  P SOS hold 4.5s (cancel)  j NEXT hold 3.5s (range test)  m counters\n";
    o << "Both:   + / - distance x2   x quit\n\n";
    for (size_t i = 0; i < a.size(); i++)
    {
        std::string left = a[i];
        o << left << std::string(std::max(1, 48 - visibleWidth(left)), ' ') << (i < b.size() ? b[i] : "") << "\n";
    }
    std::cout << o.str() << std::flush;
}

// ---------------- keyboard ----------------

#ifndef _WIN32
termios savedTerminal;
void rawTerminal()
{
    tcgetattr(STDIN_FILENO, &savedTerminal);
    termios raw = savedTerminal;
    raw.c_lflag &= ~(ICANON | ECHO);
    tcsetattr(STDIN_FILENO, TCSANOW, &raw);
}
void restoreTerminal() { tcsetattr(STDIN_FILENO, TCSANOW, &savedTerminal); }
int readKey()
{
    fd_set set;
    FD_ZERO(&set);
    FD_SET(STDIN_FILENO, &set);
    timeval wait = { 0, 150000 };
    if (select(STDIN_FILENO + 1, &set, nullptr, nullptr, &wait) > 0)
    {
        char c;
        if (::read(STDIN_FILENO, &c, 1) == 1) return c;
    }
    return -1;
}
#else
void rawTerminal()
{
    HANDLE out = GetStdHandle(STD_OUTPUT_HANDLE);
    DWORD mode = 0;
    GetConsoleMode(out, &mode);
    SetConsoleMode(out, mode | 0x0004);  // ENABLE_VIRTUAL_TERMINAL_PROCESSING for the colours
}
void restoreTerminal() {}
int readKey()
{
    for (int i = 0; i < 15; i++)
    {
        if (_kbhit()) return _getch();
        Sleep(10);
    }
    return -1;
}
#endif

void handleKey(int c)
{
    switch (c)
    {
        case 'q': pressButton(&unitA, NEXT_PIN, 150); break;
        case 'w': pressButton(&unitA, SEND_PIN, 150); break;
        case 'e': pressButton(&unitA, SOS_PIN, 2500); break;
        case 'E': pressButton(&unitA, SOS_PIN, 4500); break;
        case 'a': pressButton(&unitA, NEXT_PIN, 3500); break;
        case 'z': typeSerial(&unitA, 'c'); break;
        case 'i': pressButton(&unitB, NEXT_PIN, 150); break;
        case 'o': pressButton(&unitB, SEND_PIN, 150); break;
        case 'p': pressButton(&unitB, SOS_PIN, 2500); break;
        case 'P': pressButton(&unitB, SOS_PIN, 4500); break;
        case 'j': pressButton(&unitB, NEXT_PIN, 3500); break;
        case 'm': typeSerial(&unitB, 'c'); break;
        case '+': g_distanceMeters = std::min(64000, g_distanceMeters.load() * 2); break;
        case '-': g_distanceMeters = std::max(25, g_distanceMeters.load() / 2); break;
        case 'x': g_running = false; break;
        default: break;
    }
}

// ---------------- scripted demo ----------------
// every step: wait (ms after the previous step), then press a key. prints both logs at the end.

void runDemo()
{
    struct Step { int waitMs; char key; const char* what; };
    const Step steps[] = {
        { 7000, 'q', "A: NEXT -> Need Help" },
        { 800, 'w', "A: SEND (B should show it and ACK, A shows DELIVERED)" },
        { 3000, 'i', "B: any button clears the received message" },
        { 800, 'i', "B: NEXT -> Need Help" },
        { 600, 'i', "B: NEXT -> Heading Back" },
        { 600, 'o', "B: SEND" },
        { 3000, 'q', "A: clear received message" },
        { 800, 'e', "A: hold SOS 2.5 s" },
        { 5000, 'p', "B: any button clears the SOS alert" },
        { 1500, 'q', "A: clear SOS REACHED" },
        { 800, 'a', "A: hold NEXT 3.5 s -> range test" },
        { 11000, 'q', "A: stop range test" },
        { 1000, '0', "distance 64 km: out of range" },
        { 500, 'w', "A: SEND (should end in NO REPLY)" },
        { 9000, 'z', "A: counters" },
        { 500, 'm', "B: counters" },
        { 1000, 0, nullptr },
    };
    for (const Step& s : steps)
    {
        std::this_thread::sleep_for(std::chrono::milliseconds(s.waitMs));
        if (!s.what) break;
        if (s.key == '0') g_distanceMeters = 64000;
        else handleKey(s.key);
        std::cout << "--- " << s.what << std::endl;
    }
    g_running = false;
}

void dumpLog(DeviceContext* ctx)
{
    std::lock_guard<std::mutex> guard(ctx->lock);
    std::cout << "\n===== " << ctx->name << " serial =====\n";
    for (const std::string& line : ctx->serialLines) std::cout << line << "\n";
}

int main(int argc, char** argv)
{
    bool demo = argc > 1 && std::string(argv[1]) == "--demo";

    unitA.name = "Unit A";
    unitA.id = 1;
    unitB.name = "Unit B";
    unitB.id = 2;
    unitA.logFile = fopen("traillink_unitA.log", "w");
    unitB.logFile = fopen("traillink_unitB.log", "w");

    // B is switched on first and A 6 s later, once B is on its home screen and listening,
    // so A's startup ping finds B (if both start together, each one is busy in its own
    // startup delay() when the other pings, and both report "not in range")
    std::thread b(runUnit, &unitB, unitB_setup, unitB_loop);
    std::this_thread::sleep_for(std::chrono::milliseconds(6000));
    std::thread a(runUnit, &unitA, unitA_setup, unitA_loop);

    if (demo)
    {
        runDemo();
    }
    else
    {
        rawTerminal();
        while (g_running)
        {
            int key = readKey();
            if (key >= 0) handleKey(key);
            render();
        }
        restoreTerminal();
    }

    a.join();
    b.join();
    if (demo)
    {
        dumpLog(&unitA);
        dumpLog(&unitB);
    }
    std::cout << "\nFull logs: traillink_unitA.log, traillink_unitB.log\n";
    return 0;
}
