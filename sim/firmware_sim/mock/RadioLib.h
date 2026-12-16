// RadioLib.h (PC mock)
// an SX1262 whose "air" is shared by every simulated unit (see sim_core.cpp)
// time on air, half duplex, collisions, distance -> RSSI / SNR / lost packets

#ifndef MOCK_RADIOLIB_H
#define MOCK_RADIOLIB_H

#include <cstddef>
#include <cstdint>
#include "Arduino.h"
#include "SPI.h"

#define RADIOLIB_ERR_NONE 0
#define RADIOLIB_ERR_CHIP_NOT_FOUND (-2)
#define RADIOLIB_ERR_RX_TIMEOUT (-6)

struct Module
{
    Module(int nss, int dio1, int rst, int busy) : nss(nss), dio1(dio1), rst(rst), busy(busy) {}
    int nss, dio1, rst, busy;
};

class SX1262
{
public:
    SX1262(Module* m) : module(m) {}

    int begin(float freq, float bw, int sf, int cr, int syncWord, int power, int preamble, float tcxo);
    int setDio2AsRfSwitch(bool) { return RADIOLIB_ERR_NONE; }
    int setCRC(int) { return RADIOLIB_ERR_NONE; }
    void setPacketReceivedAction(void (*action)(void)) { onReceive = action; }
    int startReceive();
    int transmit(const uint8_t* data, size_t length);
    size_t getPacketLength();
    int readData(uint8_t* data, size_t length);
    float getRSSI() { return lastRSSI; }
    float getSNR() { return lastSNR; }

    // used by the simulated air
    Module* module;
    DeviceContext* owner = nullptr;
    void (*onReceive)(void) = nullptr;
    bool listening = false;
    bool transmitting = false;
    float frequency = 0, bandwidth = 0;
    int spreading = 0, codingRate = 0, sync = 0, txPower = 0, preambleLength = 8;
    uint8_t rxBuffer[256] = {};
    size_t rxLength = 0;
    float lastRSSI = 0, lastSNR = 0;
};

#endif
