// Protocol A: TCP socket, HTTP/2-inspired framing
// Protocol B: UDP socket, QUIC-inspired packet framing
// Educational implementation: simplified custom protocols.
// This is not wire-compatible HTTP/2, HPACK, or QUIC.
// Uses POSIX socket system calls and standard C++ libraries.

#include <iostream>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>
#include <cstring>
#include <thread>
#include <mutex>
#include <cstdint>
#include <arpa/inet.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <unistd.h>

using namespace std;

#define PORT 8080

mutex fileMutex;

// --------------------------------------------------
// DATA FILE OPERATIONS
// --------------------------------------------------

string processRequest(string method, string body)
{
    lock_guard<mutex> lock(fileMutex);

    if (method == "Vanguthal")
    {
        ifstream file("data.txt");

        string result;
        string line;

        while (getline(file, line))
            result += line + "\n";

        return result.empty() ? "File is empty" : result;
    }

    if (method == "Pathithal")
    {
        ofstream file("data.txt", ios::app);

        file << body << endl;

        return "Data appended successfully";
    }

    if (method == "Iduthal")
    {
        ofstream file("data.txt", ios::trunc);

        file << body << endl;

        return "Data updated successfully";
    }

    if (method == "Azhithal")
    {
        ifstream input("data.txt");

        vector<string> lines;
        string line;

        while (getline(input, line))
        {
            if (line != body)
                lines.push_back(line);
        }

        input.close();

        ofstream output("data.txt");

        for (string item : lines)
            output << item << endl;

        return "Specified data deleted";
    }

    return "Invalid method";
}

// --------------------------------------------------
// COMMON TCP FRAME FUNCTIONS
// --------------------------------------------------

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
        int n = recv(socketFD, data + received, length - received, 0);

        if (n <= 0)
            return false;

        received += n;
    }

    return true;
}

// HTTP/2-inspired frame:
// Length: 3 bytes
// Type: 1 byte
// Flags: 1 byte
// Stream ID: 31 bits
// Payload: Variable

void sendTCPFrame(int socketFD, uint8_t type, uint8_t flags,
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

bool receiveTCPFrame(int socketFD, uint8_t &type,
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

// --------------------------------------------------
// PROTOCOL A - TCP SERVER
// --------------------------------------------------

void handleTCPClient(int clientSocket)
{
    cout << "\nProtocol A client connected\n";

    // Receive 24-byte connection preface.

    char preface[24];

    if (!receiveAll(clientSocket, preface, 24))
    {
        close(clientSocket);
        return;
    }

    string expected = "PRI * HTTP/2.0\r\n\r\nSM\r\n\r\n";

    if (string(preface, 24) != expected)
    {
        cout << "Invalid connection preface\n";
        close(clientSocket);
        return;
    }

    cout << "Protocol A identified\n";

    // Send server SETTINGS frame.

    sendTCPFrame(clientSocket, 0x04, 0x00, 0, "");

    // Receive client SETTINGS frame.

    uint8_t type, flags;
    uint32_t streamID;
    string payload;

    if (!receiveTCPFrame(clientSocket, type, flags, streamID, payload))
    {
        close(clientSocket);
        return;
    }

    if (type != 0x04 || streamID != 0)
    {
        close(clientSocket);
        return;
    }

    // Acknowledge client SETTINGS.

    sendTCPFrame(clientSocket, 0x04, 0x01, 0, "");

    // Receive server SETTINGS acknowledgement.

    if (!receiveTCPFrame(clientSocket, type, flags, streamID, payload))
    {
        close(clientSocket);
        return;
    }

    cout << "SETTINGS exchange completed\n";

    // Process requests until the client closes the connection.

    while (true)
    {
        string headerPayload;
        string dataPayload;

        // Receive HEADER frame.

        if (!receiveTCPFrame(clientSocket, type, flags,
                             streamID, headerPayload))
            break;

        if (type != 0x01)
            break;

        // Extract request headers.

        stringstream headerStream(headerPayload);

        string method, path, scheme, authority;

        getline(headerStream, method);
        getline(headerStream, path);
        getline(headerStream, scheme);
        getline(headerStream, authority);

        // Receive DATA frames.

        while (true)
        {
            if (!receiveTCPFrame(clientSocket, type, flags,
                                 streamID, payload))
            {
                close(clientSocket);
                return;
            }

            if (type != 0x00)
                break;

            dataPayload += payload;

            if (flags & 0x01)
                break;
        }

        cout << "\nProtocol A Request\n";
        cout << "Stream ID: " << streamID << endl;
        cout << "Method: " << method << endl;
        cout << "Path: " << path << endl;
        cout << "Scheme: " << scheme << endl;
        cout << "Authority: " << authority << endl;
        cout << "Body: " << dataPayload << endl;

        // Process request.

        string response = processRequest(method, dataPayload);

        // Construct response headers.

        string responseHeader =
            ":status\n200\nthtp\nlocalhost:8080\n";

        // Send HEADER frame.

        sendTCPFrame(clientSocket, 0x01, 0x00,
                     streamID, responseHeader);

        // Send DATA frame.

        sendTCPFrame(clientSocket, 0x00, 0x01,
                     streamID, response);

        cout << "Response sent for stream " << streamID << endl;
    }

    close(clientSocket);

    cout << "Protocol A connection closed\n";
}

// --------------------------------------------------
// PROTOCOL B - UDP SERVER
// --------------------------------------------------

void handleUDPServer(int serverSocket)
{
    cout << "\nProtocol B UDP server started\n";

    while (true)
    {
        unsigned char packet[65536];

        sockaddr_in clientAddress{};

        socklen_t addressLength = sizeof(clientAddress);

        int received = recvfrom(
            serverSocket,
            packet,
            sizeof(packet),
            0,
            (sockaddr *)&clientAddress,
            &addressLength
        );

        if (received <= 0)
            continue;

        /*
            Simplified QUIC-inspired envelope:

            Public Flags                 1 byte
            QUIC Version                 4 bytes
            Destination Connection ID   1 byte
            Source Connection ID        1 byte
            Destination Connection ID  variable
            Source Connection ID       variable

            Packet payload:

            Frame Type                   1 byte
            Stream ID                    4 bytes
            Offset                       4 bytes
            Length                       2 bytes
            Data                         variable
        */

        if (received < 14)
            continue;

        int position = 0;

        uint8_t publicFlags = packet[position++];

        uint32_t version =
            ((uint32_t)packet[position] << 24) |
            ((uint32_t)packet[position + 1] << 16) |
            ((uint32_t)packet[position + 2] << 8) |
            packet[position + 3];

        position += 4;

        uint8_t destinationLength = packet[position++];
        uint8_t sourceLength = packet[position++];

        if (destinationLength > 20 || sourceLength > 20)
            continue;

        if (position + destinationLength + sourceLength + 11 > received)
            continue;

        string destinationID(
            (char *)packet + position,
            destinationLength
        );

        position += destinationLength;

        string sourceID(
            (char *)packet + position,
            sourceLength
        );

        position += sourceLength;

        // Read QUIC frame header.

        uint8_t frameType = packet[position++];

        uint32_t streamID =
            ((uint32_t)packet[position] << 24) |
            ((uint32_t)packet[position + 1] << 16) |
            ((uint32_t)packet[position + 2] << 8) |
            packet[position + 3];

        position += 4;

        uint32_t offset =
            ((uint32_t)packet[position] << 24) |
            ((uint32_t)packet[position + 1] << 16) |
            ((uint32_t)packet[position + 2] << 8) |
            packet[position + 3];

        position += 4;

        uint16_t dataLength =
            ((uint16_t)packet[position] << 8) |
            packet[position + 1];

        position += 2;

        if (position + dataLength != received)
            continue;

        string requestData(
            (char *)packet + position,
            dataLength
        );

        // Extract method and body.

        size_t separator = requestData.find('\n');

        if (separator == string::npos)
            continue;

        string method = requestData.substr(0, separator);

        string body = requestData.substr(separator + 1);

        cout << "\nProtocol B Request\n";
        cout << "Version: " << version << endl;
        cout << "Public Flags: " << (int)publicFlags << endl;
        cout << "Destination ID: " << destinationID << endl;
        cout << "Source ID: " << sourceID << endl;
        cout << "Frame Type: " << (int)frameType << endl;
        cout << "Stream ID: " << streamID << endl;
        cout << "Offset: " << offset << endl;
        cout << "Method: " << method << endl;
        cout << "Body: " << body << endl;

        // Process request.

        string response = processRequest(method, body);

        // Construct response packet.

        unsigned char responsePacket[65536];

        int p = 0;

        // Public flags.

        responsePacket[p++] = 0x80;

        // QUIC version.

        responsePacket[p++] = 0x00;
        responsePacket[p++] = 0x00;
        responsePacket[p++] = 0x00;
        responsePacket[p++] = 0x01;

        // Destination ID length.

        responsePacket[p++] = sourceLength;

        // Source ID length.

        responsePacket[p++] = destinationLength;

        // Swap connection IDs.

        memcpy(responsePacket + p, sourceID.data(), sourceLength);
        p += sourceLength;

        memcpy(responsePacket + p, destinationID.data(), destinationLength);
        p += destinationLength;

        // Response frame type.

        responsePacket[p++] = 0x01;

        // Stream ID.

        responsePacket[p++] = (streamID >> 24) & 0xFF;
        responsePacket[p++] = (streamID >> 16) & 0xFF;
        responsePacket[p++] = (streamID >> 8) & 0xFF;
        responsePacket[p++] = streamID & 0xFF;

        // Offset.

        responsePacket[p++] = 0x00;
        responsePacket[p++] = 0x00;
        responsePacket[p++] = 0x00;
        responsePacket[p++] = 0x00;

        // Response length.

        uint16_t responseLength = response.size();

        responsePacket[p++] = (responseLength >> 8) & 0xFF;
        responsePacket[p++] = responseLength & 0xFF;

        // Response payload.

        memcpy(responsePacket + p, response.data(), responseLength);
        p += responseLength;

        sendto(
            serverSocket,
            responsePacket,
            p,
            0,
            (sockaddr *)&clientAddress,
            addressLength
        );

        cout << "Protocol B response sent\n";
    }
}

// --------------------------------------------------
// MAIN SERVER
// --------------------------------------------------

int main()
{
    // TCP socket for Protocol A.

    int tcpSocket = socket(AF_INET, SOCK_STREAM, 0);

    // UDP socket for Protocol B.

    int udpSocket = socket(AF_INET, SOCK_DGRAM, 0);

    if (tcpSocket < 0 || udpSocket < 0)
    {
        cerr << "Socket creation failed\n";
        return 1;
    }

    int reuse = 1;

    setsockopt(tcpSocket, SOL_SOCKET, SO_REUSEADDR,
               &reuse, sizeof(reuse));

    setsockopt(udpSocket, SOL_SOCKET, SO_REUSEADDR,
               &reuse, sizeof(reuse));

    sockaddr_in serverAddress{};

    serverAddress.sin_family = AF_INET;
    serverAddress.sin_port = htons(PORT);
    serverAddress.sin_addr.s_addr = INADDR_ANY;

    // Bind TCP socket.

    if (::bind(tcpSocket, (sockaddr *)&serverAddress,
             sizeof(serverAddress)) < 0)
    {
        cerr << "TCP bind failed\n";
        return 1;
    }

    // Bind UDP socket.

    if (::bind(udpSocket, (sockaddr *)&serverAddress,
             sizeof(serverAddress)) < 0)
    {
        cerr << "UDP bind failed\n";
        return 1;
    }

    // Listen for TCP connections.

    if (listen(tcpSocket, 5) < 0)
    {
        cerr << "Listen failed\n";
        return 1;
    }

    cout << "Server started on port " << PORT << endl;
    cout << "Protocol A: TCP\n";
    cout << "Protocol B: UDP\n";

    // Run UDP server independently.

    thread udpThread(handleUDPServer, udpSocket);

    // Accept TCP clients.

    while (true)
    {
        sockaddr_in clientAddress{};

        socklen_t addressLength = sizeof(clientAddress);

        int clientSocket = accept(
            tcpSocket,
            (sockaddr *)&clientAddress,
            &addressLength
        );

        if (clientSocket < 0)
            continue;

        thread clientThread(handleTCPClient, clientSocket);

        clientThread.detach();
    }

    udpThread.join();

    close(tcpSocket);
    close(udpSocket);

    return 0;
}