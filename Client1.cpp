#include <iostream>
#include <string>
#include <sstream>
#include <cstring>
#include <cstdint>
#include <arpa/inet.h>
#include <sys/socket.h>
#include <unistd.h>

using namespace std;

#define PORT 8080

void sendAll(int socketFD, const char *data, int length)
{
    int sent = 0;

    while (sent < length)
    {
        int n = send(socketFD, data + sent, length - sent, 0);

        if (n <= 0)
            return;

        sent += n;
    }
}

bool receiveAll(int socketFD, char *data, int length)
{
    int received = 0;

    while (received < length)
    {
        int n = recv(socketFD, data + received,
                     length - received, 0);

        if (n <= 0)
            return false;

        received += n;
    }

    return true;
}

// Send HTTP/2-inspired frame.

void sendFrame(int socketFD, uint8_t type, uint8_t flags,
               uint32_t streamID, string payload)
{
    uint32_t length = payload.size();

    unsigned char header[9];

    header[0] = (length >> 16) & 0xFF;
    header[1] = (length >> 8) & 0xFF;
    header[2] = length & 0xFF;

    header[3] = type;
    header[4] = flags;

    header[5] = (streamID >> 24) & 0x7F;
    header[6] = (streamID >> 16) & 0xFF;
    header[7] = (streamID >> 8) & 0xFF;
    header[8] = streamID & 0xFF;

    sendAll(socketFD, (char *)header, 9);

    if (length > 0)
        sendAll(socketFD, payload.data(), length);
}

// Receive frame.

bool receiveFrame(int socketFD, uint8_t &type,
                  uint8_t &flags, uint32_t &streamID,
                  string &payload)
{
    unsigned char header[9];

    if (!receiveAll(socketFD, (char *)header, 9))
        return false;

    uint32_t length =
        (header[0] << 16) |
        (header[1] << 8) |
        header[2];

    type = header[3];
    flags = header[4];

    streamID =
        ((header[5] & 0x7F) << 24) |
        (header[6] << 16) |
        (header[7] << 8) |
        header[8];

    if (length > 1000000)
        return false;

    payload.resize(length);

    if (length > 0)
    {
        if (!receiveAll(socketFD, &payload[0], length))
            return false;
    }

    return true;
}

// Send one request.

void sendRequest(int socketFD, int streamID,
                 string method, string body)
{
    string headers =
        method + "\n" +
        "/api/data\n" +
        "thtp\n" +
        "localhost:8080\n";

    // HEADER frame.

    sendFrame(socketFD, 0x01, 0x00, streamID, headers);

    // DATA frame.

    sendFrame(socketFD, 0x00, 0x01, streamID, body);
}

// Receive response.

void receiveResponse(int socketFD, int expectedStream)
{
    uint8_t type, flags;
    uint32_t streamID;

    string payload;
    string response;

    // Receive response HEADER.

    if (!receiveFrame(socketFD, type, flags, streamID, payload))
        return;

    if (type != 0x01 || streamID != (uint32_t)expectedStream)
        return;

    // Receive response DATA.

    while (true)
    {
        if (!receiveFrame(socketFD, type, flags, streamID, payload))
            return;

        if (type != 0x00)
            return;

        response += payload;

        if (flags & 0x01)
            break;
    }

    cout << "\nResponse for Stream " << expectedStream << ":\n";
    cout << response << endl;
}

int main()
{
    // Create TCP socket.

    int clientSocket = socket(AF_INET, SOCK_STREAM, 0);

    if (clientSocket < 0)
    {
        cerr << "Socket creation failed\n";
        return 1;
    }

    sockaddr_in serverAddress{};

    serverAddress.sin_family = AF_INET;
    serverAddress.sin_port = htons(PORT);

    inet_pton(AF_INET, "127.0.0.1", &serverAddress.sin_addr);

    // Connect to server.

    if (connect(clientSocket, (sockaddr *)&serverAddress,
                sizeof(serverAddress)) < 0)
    {
        cerr << "Connection failed\n";
        close(clientSocket);
        return 1;
    }

    cout << "Connected to Protocol A server\n";

    // Send 24-byte connection preface.

    string preface = "PRI * HTTP/2.0\r\n\r\nSM\r\n\r\n";

    sendAll(clientSocket, preface.data(), 24);

    // Receive server SETTINGS.

    uint8_t type, flags;
    uint32_t streamID;
    string payload;

    if (!receiveFrame(clientSocket, type, flags, streamID, payload))
    {
        close(clientSocket);
        return 1;
    }

    // Send client SETTINGS.

    sendFrame(clientSocket, 0x04, 0x00, 0, "");

    // Receive server SETTINGS acknowledgement.

    if (!receiveFrame(clientSocket, type, flags, streamID, payload))
    {
        close(clientSocket);
        return 1;
    }

    // Send acknowledgement.

    sendFrame(clientSocket, 0x04, 0x01, 0, "");

    cout << "SETTINGS exchange completed\n";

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
        "Protocol A: First appended data",
        "Protocol A: Second appended data",
        "Protocol A: Updated data",
        ""
    };

    // Send and receive five requests.

    for (int i = 0; i < 5; i++)
    {
        int streamID = (i + 1) * 2 - 1;

        cout << "\nSending request " << i + 1 << endl;
        cout << "Method: " << methods[i] << endl;

        sendRequest(
            clientSocket,
            streamID,
            methods[i],
            bodies[i]
        );

        receiveResponse(clientSocket, streamID);
    }

    // Close connection.

    close(clientSocket);

    cout << "\nProtocol A connection closed\n";

    return 0;
}