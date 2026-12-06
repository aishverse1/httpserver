#include <iostream>
#include <string>
#include <cstring>
#include <cstdint>
#include <arpa/inet.h>
#include <sys/socket.h>
#include <unistd.h>

using namespace std;

#define PORT 8080

// Send one QUIC-inspired UDP request.

void sendRequest(int clientSocket, sockaddr_in serverAddress,
                 int streamID, string method, string body)
{
    unsigned char packet[65536];

    int position = 0;

    // ------------------------------------
    // OUTER PROTOCOL ENVELOPE
    // ------------------------------------

    // Public flags: 8 bits.

    packet[position++] = 0x80;

    // QUIC version: 32 bits.

    packet[position++] = 0x00;
    packet[position++] = 0x00;
    packet[position++] = 0x00;
    packet[position++] = 0x01;

    // Destination connection ID length.

    packet[position++] = 4;

    // Source connection ID length.

    packet[position++] = 4;

    // Destination connection ID.

    string destinationID = "SERV";

    memcpy(packet + position, destinationID.data(), 4);

    position += 4;

    // Source connection ID.

    string sourceID = "CLNT";

    memcpy(packet + position, sourceID.data(), 4);

    position += 4;

    // ------------------------------------
    // QUIC PACKET PAYLOAD
    // ------------------------------------

    // Frame type.

    packet[position++] = 0x00;

    // Stream identifier.

    packet[position++] = (streamID >> 24) & 0xFF;
    packet[position++] = (streamID >> 16) & 0xFF;
    packet[position++] = (streamID >> 8) & 0xFF;
    packet[position++] = streamID & 0xFF;

    // Offset.

    packet[position++] = 0x00;
    packet[position++] = 0x00;
    packet[position++] = 0x00;
    packet[position++] = 0x00;

    // Stream payload.

    string payload = method + "\n" + body;

    uint16_t length = payload.size();

    // Length.

    packet[position++] = (length >> 8) & 0xFF;
    packet[position++] = length & 0xFF;

    // Payload.

    memcpy(packet + position, payload.data(), length);

    position += length;

    // Send UDP packet.

    sendto(
        clientSocket,
        packet,
        position,
        0,
        (sockaddr *)&serverAddress,
        sizeof(serverAddress)
    );

    cout << "\nRequest sent: " << method << endl;

    // ------------------------------------
    // RECEIVE RESPONSE
    // ------------------------------------

    unsigned char responsePacket[65536];

    socklen_t addressLength = sizeof(serverAddress);

    int received = recvfrom(
        clientSocket,
        responsePacket,
        sizeof(responsePacket),
        0,
        (sockaddr *)&serverAddress,
        &addressLength
    );

    if (received <= 0)
    {
        cout << "No response received\n";
        return;
    }

    int p = 0;

    // Skip public flags.

    p += 1;

    // Skip QUIC version.

    p += 4;

    // Read connection ID lengths.

    uint8_t destinationLength = responsePacket[p++];
    uint8_t sourceLength = responsePacket[p++];

    // Skip connection IDs.

    p += destinationLength + sourceLength;

    // Read frame type.

    uint8_t frameType = responsePacket[p++];

    // Read stream ID.

    uint32_t receivedStreamID =
        ((uint32_t)responsePacket[p] << 24) |
        ((uint32_t)responsePacket[p + 1] << 16) |
        ((uint32_t)responsePacket[p + 2] << 8) |
        responsePacket[p + 3];

    p += 4;

    // Read offset.

    p += 4;

    // Read payload length.

    uint16_t responseLength =
        ((uint16_t)responsePacket[p] << 8) |
        responsePacket[p + 1];

    p += 2;

    if (p + responseLength > received ||
        receivedStreamID != (uint32_t)streamID)
    {
        cout << "Invalid response\n";
        return;
    }

    // Read response payload.

    string response(
        (char *)responsePacket + p,
        responseLength
    );

    cout << "Response for Stream " << receivedStreamID << ":\n";
    cout << response << endl;
}

int main()
{
    // Create UDP socket.

    int clientSocket = socket(AF_INET, SOCK_DGRAM, 0);

    if (clientSocket < 0)
    {
        cerr << "Socket creation failed\n";
        return 1;
    }

    sockaddr_in serverAddress{};

    serverAddress.sin_family = AF_INET;
    serverAddress.sin_port = htons(PORT);

    inet_pton(AF_INET, "127.0.0.1", &serverAddress.sin_addr);

    cout << "Protocol B client started\n";

    // Five requests.

    string methods[5] =
    {
        "Vanguthal",
        "Pathithal",
        "Pathithal",
        "Iduthal",
        "Vanguthal"
    };

    string bodies[5] =
    {
        "",
        "Protocol B: First appended data",
        "Protocol B: Second appended data",
        "Protocol B: Updated data",
        ""
    };

    for (int i = 0; i < 5; i++)
    {
        int streamID = i + 1;

        sendRequest(
            clientSocket,
            serverAddress,
            streamID,
            methods[i],
            bodies[i]
        );
    }

    close(clientSocket);

    cout << "\nProtocol B client closed\n";

    return 0;
}