#include <iostream>
#include <string>
#include "../include/Packet.h"

// pc simulation of two traillink units talking to each other
// NO real lora here. the "radio" is just a byte array passed between functions,
// but it uses the same packetToBytes / bytesToPacket as the real firmware
//
// build: g++ -std=c++17 -Wall -Wextra sim/two_device_sim.cpp -o sim/two_device_sim

// just enough information to represent one fake TrailLink device
struct Device
{
    uint8_t id;
    int selectedMessage;
    int sequenceNumber;
    Packet lastShown;   // last message this device displayed (for spotting duplicates)
    bool haveShown;
};

std::string packetTypeToString(uint8_t type)
{
    if (type == SOS_MESSAGE)
    {
        return "SOS";
    }
    if (type == ACK_MESSAGE)
    {
        return "ACK";
    }
    if (type == PING_MESSAGE)
    {
        return "PING";
    }

    return "NORMAL";
}

void showDevice(const Device& device)
{
    std::cout << "Device " << (int)device.id << std::endl;
    std::cout << "Selected message: " << PRESET_MESSAGES[device.selectedMessage] << std::endl;
    std::cout << "Next sequence: " << device.sequenceNumber << std::endl;
}

void nextMessage(Device& device)
{
    // this acts like the NEXT button we will have later
    device.selectedMessage++;

    if (device.selectedMessage >= NUM_PRESETS)
    {
        device.selectedMessage = 0;
    }

    std::cout << "Device " << (int)device.id << " selected: "
              << PRESET_MESSAGES[device.selectedMessage] << std::endl;
}

Packet makePacket(Device& sender, PacketType type)
{
    Packet packet;

    packet.senderID = sender.id;
    packet.sequenceNumber = sender.sequenceNumber;
    packet.type = type;

    if (type == SOS_MESSAGE)
    {
        packet.messageCode = SOS_CODE;
    }
    else
    {
        packet.messageCode = (uint8_t)sender.selectedMessage;
    }

    sender.sequenceNumber++;

    return packet;
}

void receivePacket(const Device& receiver, const Packet& packet)
{
    // later this data will come from the SX1262 radio instead of another function
    std::cout << "\n----- DEVICE " << (int)receiver.id << " RECEIVED -----" << std::endl;
    std::cout << "From device: " << (int)packet.senderID << std::endl;
    std::cout << "Type: " << packetTypeToString(packet.type) << std::endl;
    std::cout << "Message code: " << (int)packet.messageCode << std::endl;
    std::cout << "Message: " << getMessageText(packet.messageCode) << std::endl;
    std::cout << "Sequence: " << packet.sequenceNumber << std::endl;
    std::cout << "--------------------------------\n" << std::endl;
}

// the receiver's automatic reply goes back over the same fake link
// (same rule as the firmware: copy the code + sequence number back)
void sendAck(const Device& from, const Device& to, const Packet& original)
{
    Packet ack;
    ack.type = ACK_MESSAGE;
    ack.senderID = from.id;
    ack.messageCode = original.messageCode;
    ack.sequenceNumber = original.sequenceNumber;

    uint8_t airBytes[PACKET_SIZE];
    packetToBytes(ack, airBytes);

    Packet got;
    if (bytesToPacket(airBytes, PACKET_SIZE, got) && got.sequenceNumber == original.sequenceNumber)
    {
        std::cout << "Device " << (int)to.id << " got ACK for seq " << got.sequenceNumber
                  << " from device " << (int)got.senderID << " -> DELIVERED" << std::endl;
    }
}

// the packet arrives, but the ACK coming back gets lost, so the sender retries once
// with the SAME sequence number. the receiver acks again but doesn't show it twice
// (same isDuplicate() check the firmware uses; the sim has no clock so the time gap is 0)
void sendWithLostAck(Device& sender, Device& receiver)
{
    Packet packet = makePacket(sender, NORMAL_MESSAGE);

    for (int attempt = 1; attempt <= 2; attempt++)
    {
        std::cout << "\nDevice " << (int)sender.id << " sends seq " << packet.sequenceNumber
                  << " (attempt " << attempt << ")" << std::endl;

        uint8_t airBytes[PACKET_SIZE];
        packetToBytes(packet, airBytes);
        Packet received;
        if (!bytesToPacket(airBytes, PACKET_SIZE, received))
        {
            return;
        }

        if (isDuplicate(received, receiver.lastShown, receiver.haveShown, 0))
        {
            std::cout << "Device " << (int)receiver.id << ": duplicate of seq " << received.sequenceNumber
                      << ", not shown again, ACK sent again" << std::endl;
        }
        else
        {
            receivePacket(receiver, received);
            receiver.lastShown = received;
            receiver.haveShown = true;
        }

        if (attempt == 1)
        {
            std::cout << "(simulated: the ACK back to Device " << (int)sender.id << " gets lost)" << std::endl;
            std::cout << "Device " << (int)sender.id << ": no ACK after 3 s, retrying once" << std::endl;
        }
        else
        {
            sendAck(receiver, sender, received);
        }
    }
}

// outOfRange = true pretends the packet never arrives, so no ack comes back
void sendPacket(Device& sender, Device& receiver, PacketType type, bool outOfRange = false)
{
    Packet packet = makePacket(sender, type);

    std::cout << "\nDevice " << (int)sender.id << " is sending..." << std::endl;
    std::cout << "Type: " << packetTypeToString(packet.type) << std::endl;
    std::cout << "Message: " << getMessageText(packet.messageCode) << std::endl;
    std::cout << "Sequence: " << packet.sequenceNumber << std::endl;

    // simulated radio link: turn the packet into the same 5 bytes the real board sends,
    // then the receiver turns them back into a packet
    uint8_t airBytes[PACKET_SIZE];
    packetToBytes(packet, airBytes);

    std::cout << "Bytes on the (simulated) air:";
    for (int i = 0; i < PACKET_SIZE; i++)
    {
        std::cout << " " << (int)airBytes[i];
    }
    std::cout << std::endl;

    if (outOfRange)
    {
        std::cout << "(simulated: Device " << (int)receiver.id << " is out of range, nothing arrives)" << std::endl;
        std::cout << "Device " << (int)sender.id << " waited for an ACK, retried once, still nothing -> NO REPLY" << std::endl;
        return;
    }

    Packet received;
    if (bytesToPacket(airBytes, PACKET_SIZE, received))
    {
        receivePacket(receiver, received);
        sendAck(receiver, sender, received);
    }
    else
    {
        std::cout << "Receiver threw the packet out (not valid)" << std::endl;
    }
}

void showMenu()
{
    std::cout << "\n========== TRAILLINK TWO-DEVICE SIM ==========" << std::endl;
    std::cout << "1. Device 1 - next message" << std::endl;
    std::cout << "2. Device 1 - send message to Device 2" << std::endl;
    std::cout << "3. Device 1 - send SOS to Device 2" << std::endl;
    std::cout << "4. Device 2 - next message" << std::endl;
    std::cout << "5. Device 2 - send message to Device 1" << std::endl;
    std::cout << "6. Device 2 - send SOS to Device 1" << std::endl;
    std::cout << "7. Show both devices" << std::endl;
    std::cout << "8. Device 1 - send to Device 2 while it's out of range" << std::endl;
    std::cout << "9. Device 1 - send to Device 2, first ACK gets lost (retry)" << std::endl;
    std::cout << "0. Exit" << std::endl;
    std::cout << "Choose: ";
}

int main()
{
    Device device1 = {1, 0, 0, {}, false};
    Device device2 = {2, 0, 0, {}, false};

    int choice = -1;

    std::cout << "TrailLink two-device software simulation" << std::endl;
    std::cout << "No real LoRa hardware is being used yet.\n" << std::endl;

    while (choice != 0)
    {
        showMenu();
        std::cin >> choice;

        if (choice == 1)
        {
            nextMessage(device1);
        }
        else if (choice == 2)
        {
            sendPacket(device1, device2, NORMAL_MESSAGE);
        }
        else if (choice == 3)
        {
            sendPacket(device1, device2, SOS_MESSAGE);
        }
        else if (choice == 4)
        {
            nextMessage(device2);
        }
        else if (choice == 5)
        {
            sendPacket(device2, device1, NORMAL_MESSAGE);
        }
        else if (choice == 6)
        {
            sendPacket(device2, device1, SOS_MESSAGE);
        }
        else if (choice == 9)
        {
            sendWithLostAck(device1, device2);
        }
        else if (choice == 8)
        {
            sendPacket(device1, device2, NORMAL_MESSAGE, true);
        }
        else if (choice == 7)
        {
            std::cout << std::endl;
            showDevice(device1);
            std::cout << std::endl;
            showDevice(device2);
        }
        else if (choice != 0)
        {
            std::cout << "Invalid option." << std::endl;
        }
    }

    std::cout << "Exiting TrailLink demo." << std::endl;
    return 0;
}
