// early first demo (kept for history). the preset list here is the old one,
// the current list and packet format are in include/Packet.h

#include <iostream>
#include <string>

using namespace std;

// basic message list for now
string presetMessages[5] = {
    "I'm OK",
    "Need Help",
    "Meet Here",
    "Heading Back",
    "SOS"
};

int selectedMessage = 0;
int sequenceNumber = 0;
int senderId = 1;

void showCurrentMessage()
{
    // just shows what message i am on right now
    cout << "Selected message: " << presetMessages[selectedMessage] << endl;
}

void nextMessage()
{
    // move to the next message and start over after SOS
    selectedMessage++;

    if (selectedMessage >= 5)
    {
        selectedMessage = 0;
    }
}

void fakeSendMessage()
{
    // this is not actually using lora yet
    // i am just printing the stuff that i want to send later
    cout << "\n--- simulated packet ---" << endl;
    cout << "sender id: " << senderId << endl;
    cout << "message code: " << selectedMessage << endl;
    cout << "message: " << presetMessages[selectedMessage] << endl;

    if (selectedMessage == 4)
    {
        cout << "packet type: SOS" << endl;
    }
    else
    {
        cout << "packet type: PRESET" << endl;
    }

    cout << "sequence number: " << sequenceNumber << endl;
    cout << "------------------------" << endl;

    sequenceNumber++;
}

void sendLoRaMessage()
{
    // function that i will add later when i have the boards
}

void updateOLED()
{
    // function that i will add later for the real oled screen
}

void readPhysicalButtons()
{
    // function that i will add later when the buttons are wired
}

void checkBattery()
{
    // function that i will add later once i am testing on battery power
}

void receiveLoRaMessage()
{
    // function that i will add later for receiving from the second board
}

int main()
{
    char input;

    cout << "TrailLink Demo 1" << endl;
    cout << "software only test" << endl;
    cout << "n = next message" << endl;
    cout << "s = simulate send" << endl;
    cout << "q = quit" << endl;
    cout << endl;

    showCurrentMessage();

    while (true)
    {
        cout << "\ncommand: ";
        cin >> input;

        if (input == 'n')
        {
            nextMessage();
            showCurrentMessage();
        }
        else if (input == 's')
        {
            fakeSendMessage();
        }
        else if (input == 'q')
        {
            cout << "done" << endl;
            break;
        }
        else
        {
            cout << "not a command" << endl;
        }
    }

    return 0;
}
