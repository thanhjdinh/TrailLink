// SPI.h (PC mock)
#ifndef MOCK_SPI_H
#define MOCK_SPI_H
#include "Arduino.h"
class SPIMock
{
public:
    void begin(int, int, int, int) {}
};
extern SPIMock SPI;
#endif
