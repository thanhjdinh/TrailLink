// Arduino.h (PC mock for the TrailLink firmware simulator)
// just enough of the Arduino core for src/main.cpp and include/HeltecV4.h

#ifndef MOCK_ARDUINO_H
#define MOCK_ARDUINO_H

#include <cstdarg>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include "../sim_core.h"

#define HIGH 1
#define LOW 0
#define INPUT 0
#define OUTPUT 1
#define INPUT_PULLUP 2
#define IRAM_ATTR

void pinMode(int pin, int mode);
void digitalWrite(int pin, int value);
int digitalRead(int pin);
int analogReadMilliVolts(int pin);
unsigned long millis();
void delay(unsigned long ms);

// Arduino String, the parts the firmware uses
class String
{
public:
    String() {}
    String(const char* s) : text(s ? s : "") {}
    String(const std::string& s) : text(s) {}
    String(char c) : text(1, c) {}
    String(int v) : text(std::to_string(v)) {}
    String(unsigned int v) : text(std::to_string(v)) {}
    String(long v) : text(std::to_string(v)) {}
    String(unsigned long v) : text(std::to_string(v)) {}
    String(double v, int decimals = 2)
    {
        char buf[64];
        snprintf(buf, sizeof(buf), "%.*f", decimals, v);
        text = buf;
    }

    const char* c_str() const { return text.c_str(); }
    unsigned int length() const { return (unsigned int)text.size(); }
    char operator[](unsigned int i) const { return text[i]; }

    String& operator+=(const String& o) { text += o.text; return *this; }
    String& operator+=(const char* o) { text += o; return *this; }
    bool operator==(const String& o) const { return text == o.text; }
    bool operator==(const char* o) const { return text == o; }
    bool operator!=(const String& o) const { return text != o.text; }

    friend String operator+(const String& a, const String& b) { return String(a.text + b.text); }
    friend String operator+(const String& a, const char* b) { return String(a.text + b); }
    friend String operator+(const char* a, const String& b) { return String(std::string(a) + b.text); }

    std::string text;
};

class SerialMock
{
public:
    void begin(unsigned long) {}
    int available();
    int read();
    void print(const String& s) { write(s.text); }
    void print(const char* s) { write(s); }
    void print(int v) { write(std::to_string(v)); }
    void println() { write("\n"); }
    void println(const String& s) { write(s.text + "\n"); }
    void println(const char* s) { write(std::string(s) + "\n"); }
    void println(int v) { write(std::to_string(v) + "\n"); }
    void printf(const char* fmt, ...)
    {
        char buf[512];
        va_list args;
        va_start(args, fmt);
        vsnprintf(buf, sizeof(buf), fmt, args);
        va_end(args);
        write(buf);
    }
    void write(const std::string& s);
};

extern SerialMock Serial;

#endif
