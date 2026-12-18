// packet tests - runs on a pc, no hardware needed
// checks the stuff in include/Packet.h that both boards depend on
//
// build: g++ -std=c++17 -Wall -Wextra sim/packet_tests.cpp -o sim/packet_tests
// run:   ./sim/packet_tests     (exit code 0 = everything passed)

#include <cstdio>
#include <cstring>
#include "../include/Packet.h"

int testsPassed = 0;
int testsFailed = 0;

void check(bool condition, const char* name)
{
    if (condition)
    {
        printf("  PASS  %s\n", name);
        testsPassed++;
    }
    else
    {
        printf("  FAIL  %s\n", name);
        testsFailed++;
    }
}

// same logic as the firmware's NEXT button
int nextIndex(int index)
{
    index++;
    if (index >= NUM_PRESETS)
    {
        index = 0;
    }
    return index;
}

Packet makePacket(uint8_t type, uint8_t sender, uint8_t code, uint16_t seq)
{
    Packet p;
    p.type = type;
    p.senderID = sender;
    p.messageCode = code;
    p.sequenceNumber = seq;
    return p;
}

int main()
{
    printf("TrailLink packet tests\n\n");

    // preset list
    check(NUM_PRESETS == 5, "there are 5 presets");
    check(strcmp(PRESET_MESSAGES[0], "I'm OK") == 0, "code 0 is I'm OK");
    check(strcmp(PRESET_MESSAGES[4], "Stay Put") == 0, "code 4 is Stay Put");

    // NEXT goes through all of them and wraps
    int index = 0;
    const char* expectedOrder[] = { "Need Help", "Heading Back", "Delayed", "Stay Put", "I'm OK" };
    bool orderOK = true;
    for (int i = 0; i < 5; i++)
    {
        index = nextIndex(index);
        if (strcmp(PRESET_MESSAGES[index], expectedOrder[i]) != 0)
        {
            orderOK = false;
        }
    }
    check(orderOK, "NEXT cycles through all 5 and wraps to I'm OK");

    // code -> text
    check(strcmp(getMessageText(2), "Heading Back") == 0, "code 2 decodes to Heading Back");
    check(strcmp(getMessageText(SOS_CODE), "SOS") == 0, "code 99 decodes to SOS");
    check(strcmp(getMessageText(42), "Unknown") == 0, "bad code gives Unknown");

    // encode a normal packet and check the exact bytes
    uint8_t bytes[PACKET_SIZE];
    packetToBytes(makePacket(NORMAL_MESSAGE, 1, 3, 7), bytes);
    check(bytes[0] == 0 && bytes[1] == 1 && bytes[2] == 3 && bytes[3] == 7 && bytes[4] == 0,
          "normal packet encodes to 0 1 3 7 0");

    // sequence numbers above 255 need both bytes
    packetToBytes(makePacket(NORMAL_MESSAGE, 2, 0, 300), bytes);
    check(bytes[3] == 44 && bytes[4] == 1, "sequence 300 encodes as low 44, high 1");

    // every preset survives encode -> decode for both units
    bool roundTripOK = true;
    for (int sender = 1; sender <= 2; sender++)
    {
        for (int code = 0; code < NUM_PRESETS; code++)
        {
            Packet sent = makePacket(NORMAL_MESSAGE, sender, code, 1000 + code);
            Packet got;
            packetToBytes(sent, bytes);
            bool ok = bytesToPacket(bytes, PACKET_SIZE, got);
            if (!ok || got.type != sent.type || got.senderID != sent.senderID ||
                got.messageCode != sent.messageCode || got.sequenceNumber != sent.sequenceNumber)
            {
                roundTripOK = false;
            }
        }
    }
    check(roundTripOK, "all presets from both units decode back exactly");

    // sos round trip
    Packet got;
    packetToBytes(makePacket(SOS_MESSAGE, 2, SOS_CODE, 65535), bytes);
    bool ok = bytesToPacket(bytes, PACKET_SIZE, got);
    check(ok && got.type == SOS_MESSAGE && got.messageCode == SOS_CODE && got.senderID == 2 &&
          got.sequenceNumber == 65535, "SOS packet decodes back exactly (max sequence)");

    // receiver should throw out junk
    check(!bytesToPacket(bytes, 4, got), "rejects a packet that is too short");
    check(!bytesToPacket(bytes, 6, got), "rejects a packet that is too long");

    uint8_t badType[PACKET_SIZE] = { 7, 1, 0, 0, 0 };  // types only go up to 3
    check(!bytesToPacket(badType, PACKET_SIZE, got), "rejects an unknown packet type");

    uint8_t badCode[PACKET_SIZE] = { NORMAL_MESSAGE, 1, 9, 0, 0 };
    check(!bytesToPacket(badCode, PACKET_SIZE, got), "rejects a normal packet with code 9");

    uint8_t pastLast[PACKET_SIZE] = { NORMAL_MESSAGE, 1, NUM_PRESETS, 0, 0 };  // one past the last preset
    check(!bytesToPacket(pastLast, PACKET_SIZE, got), "rejects a normal packet with code 5 (one past the last preset)");

    uint8_t sosWrongCode[PACKET_SIZE] = { SOS_MESSAGE, 1, 2, 0, 0 };
    check(!bytesToPacket(sosWrongCode, PACKET_SIZE, got), "rejects an SOS packet without code 99");

    uint8_t normalWithSosCode[PACKET_SIZE] = { NORMAL_MESSAGE, 1, SOS_CODE, 0, 0 };
    check(!bytesToPacket(normalWithSosCode, PACKET_SIZE, got), "rejects a normal packet with code 99");

    // ack and ping packets
    Packet ackGot;
    packetToBytes(makePacket(ACK_MESSAGE, 2, 3, 41), bytes);
    ok = bytesToPacket(bytes, PACKET_SIZE, ackGot);
    check(ok && ackGot.type == ACK_MESSAGE && ackGot.messageCode == 3 && ackGot.sequenceNumber == 41,
          "ACK packet decodes back exactly");

    packetToBytes(makePacket(ACK_MESSAGE, 1, SOS_CODE, 7), bytes);
    check(bytesToPacket(bytes, PACKET_SIZE, ackGot), "ACK for an SOS (code 99) is accepted");

    uint8_t badAck[PACKET_SIZE] = { ACK_MESSAGE, 1, 50, 0, 0 };
    check(!bytesToPacket(badAck, PACKET_SIZE, got), "rejects an ACK with code 50");

    packetToBytes(makePacket(PING_MESSAGE, 1, 0, 12), bytes);
    ok = bytesToPacket(bytes, PACKET_SIZE, got);
    check(ok && got.type == PING_MESSAGE && got.sequenceNumber == 12, "PING packet decodes back exactly");

    uint8_t badPing[PACKET_SIZE] = { PING_MESSAGE, 1, 4, 0, 0 };
    check(!bytesToPacket(badPing, PACKET_SIZE, got), "rejects a PING with a nonzero code");

    // duplicate check (used when the other unit retries because an ack got lost)
    Packet shown = makePacket(NORMAL_MESSAGE, 1, 2, 40);
    check(!isDuplicate(shown, shown, false, 0), "nothing shown yet = never a duplicate");
    check(isDuplicate(makePacket(NORMAL_MESSAGE, 1, 2, 40), shown, true, 3500),
          "same sender + seq 3.5 s later = duplicate (a retry)");
    check(!isDuplicate(makePacket(NORMAL_MESSAGE, 1, 2, 41), shown, true, 3500),
          "next sequence number = new message");
    check(!isDuplicate(makePacket(NORMAL_MESSAGE, 2, 2, 40), shown, true, 3500),
          "same seq from the other unit = new message");
    check(!isDuplicate(makePacket(NORMAL_MESSAGE, 1, 2, 40), shown, true, 60000),
          "same seq a minute later = new message (sender probably rebooted)");

    printf("\n%d passed, %d failed\n", testsPassed, testsFailed);

    if (testsFailed > 0)
    {
        return 1;
    }
    return 0;
}
