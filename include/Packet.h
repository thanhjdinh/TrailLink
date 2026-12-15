// Packet.h
// TrailLink packet format + preset messages
// both the real firmware (src/main.cpp) and the pc simulations (sim/) use this file
// so the boards and the simulations always agree on what each code means

#ifndef PACKET_H
#define PACKET_H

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

#endif
