#ifndef PACKET_H
#define PACKET_H

// basic packet type for TrailLink
// later this same idea can be used when the real LoRa code is added

enum PacketType
{
    NORMAL_MESSAGE,
    SOS_MESSAGE
};

struct Packet
{
    int senderID;
    int messageCode;
    int sequenceNumber;
    PacketType type;
};

#endif
