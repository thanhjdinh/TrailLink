#include <iostream>
#include <string>
#include "Packet.h"

// preset messages for the first version of TrailLink
std::string presetMessages[] = {
    "I'm OK",
    "Need Help",
    "Heading Back",
    "Delayed",
    "Stay Put"
};

const int MESSAGE_COUNT = 5;

// just enough information to represent one fake TrailLink device for Sprint 3
struct Device
{
    int id;
    int selectedMessage;
    int sequenceNumber;
};

std::string packetTypeToString(PacketType type)
{
    if (type == SOS_MESSAGE)
    {
        return "SOS";
    }

    return "NORMAL";
}

std::string getMessageText(int messageCode)
{
    if (messageCode == 99)
    {
        return "SOS";
    }

    if (messageCode < 0 || messageCode >= MESSAGE_COUNT)
    {
        return "Unknown Message";
    }

    return presetMessages[messageCode];
}

void showDevice(const Device& device)
{
    std::cout << "Device " << device.id << std::endl;
    std::cout << "Selected message: " << presetMessages[device.selectedMessage] << std::endl;
    std::cout << "Next sequence: " << device.sequenceNumber << std::endl;
}

void nextMessage(Device& device)
{
    // this acts like the NEXT button we will have later
    device.selectedMessage++;

    if (device.selectedMessage >= MESSAGE_COUNT)
    {
        device.selectedMessage = 0;
    }

    std::cout << "Device " << device.id << " selected: "
              << presetMessages[device.selectedMessage] << std::endl;
}

Packet makePacket(Device& sender, PacketType type)
{
    Packet packet;

    packet.senderID = sender.id;
    packet.sequenceNumber = sender.sequenceNumber;
    packet.type = type;

    if (type == SOS_MESSAGE)
    {
        packet.messageCode = 99;
    }
    else
    {
        packet.messageCode = sender.selectedMessage;
    }

    sender.sequenceNumber++;

    return packet;
}

void receivePacket(const Device& receiver, const Packet& packet)
{
    // later this data will come from the SX1262 radio instead of another function
    std::cout << "\n----- DEVICE " << receiver.id << " RECEIVED -----" << std::endl;
    std::cout << "From device: " << packet.senderID << std::endl;
    std::cout << "Type: " << packetTypeToString(packet.type) << std::endl;
    std::cout << "Message code: " << packet.messageCode << std::endl;
    std::cout << "Message: " << getMessageText(packet.messageCode) << std::endl;
    std::cout << "Sequence: " << packet.sequenceNumber << std::endl;
    std::cout << "--------------------------------\n" << std::endl;
}

void sendPacket(Device& sender, Device& receiver, PacketType type)
{
    Packet packet = makePacket(sender, type);

    std::cout << "\nDevice " << sender.id << " is sending..." << std::endl;
    std::cout << "Type: " << packetTypeToString(packet.type) << std::endl;
    std::cout << "Message: " << getMessageText(packet.messageCode) << std::endl;
    std::cout << "Sequence: " << packet.sequenceNumber << std::endl;

    // sprint 3 is only software, so this directly passes the packet to the other device
    // in sprint 4 this is where the real LoRa send function will go
    receivePacket(receiver, packet);
}

void showMenu()
{
    std::cout << "\n========== TRAILLINK SPRINT 3 ==========" << std::endl;
    std::cout << "1. Device 1 - next message" << std::endl;
    std::cout << "2. Device 1 - send message to Device 2" << std::endl;
    std::cout << "3. Device 1 - send SOS to Device 2" << std::endl;
    std::cout << "4. Device 2 - next message" << std::endl;
    std::cout << "5. Device 2 - send message to Device 1" << std::endl;
    std::cout << "6. Device 2 - send SOS to Device 1" << std::endl;
    std::cout << "7. Show both devices" << std::endl;
    std::cout << "0. Exit" << std::endl;
    std::cout << "Choose: ";
}

int main()
{
    Device device1 = {1, 0, 0};
    Device device2 = {2, 0, 0};

    int choice = -1;

    std::cout << "TrailLink Sprint 3 software simulation" << std::endl;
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
