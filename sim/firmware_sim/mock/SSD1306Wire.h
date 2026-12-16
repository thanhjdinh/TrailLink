// SSD1306Wire.h (PC mock)
// keeps the text the firmware draws, placed on a 21 x 6 character grid
// (128 x 64 px, ~6 px per character, ~10.7 px per line), so the terminal can show both screens.
// Big (16 px) and small (10 px) fonts both become one character per 6 px.

#ifndef MOCK_SSD1306WIRE_H
#define MOCK_SSD1306WIRE_H

#include <cstdint>
#include <string>
#include <vector>
#include "Arduino.h"

#define GEOMETRY_128_64 0
#define ArialMT_Plain_10 10
#define ArialMT_Plain_16 16
#define TEXT_ALIGN_LEFT 0
#define TEXT_ALIGN_CENTER 1
#define TEXT_ALIGN_RIGHT 2
#define BLACK 0
#define WHITE 1

class SSD1306Wire
{
public:
    SSD1306Wire(int, int, int, int) { clear(); }

    bool init();
    void flipScreenVertically() {}
    void clear();
    void display();
    void setFont(int f) { font = f; }
    void setTextAlignment(int a) { align = a; }
    void setColor(int c) { color = c; }
    void fillRect(int x, int y, int w, int h);
    void drawString(int x, int y, const String& text);
    void drawXbm(int x, int y, int w, int h, const uint8_t* bits);

private:
    DeviceContext* owner = nullptr;
    std::vector<std::string> grid;
    std::vector<bool> inverted;
    int font = ArialMT_Plain_10;
    int align = TEXT_ALIGN_LEFT;
    int color = WHITE;
};

#endif
