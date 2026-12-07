#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <charconv>
#include <cstring>
#include <iostream>
#include <string>
#include <winsock2.h>
#include <ws2tcpip.h>

int main(int argc, char* argv[])
{
    if (argc != 4)
    {
        std::cerr << "usage: echo_client <host> <port> <count>\n";
        return 1;
    }
    const char* host = argv[1];
    const char* port = argv[2];
    int count = 0;
    const char* countEnd = argv[3] + std::strlen(argv[3]);
    if (const auto [ptr, ec] = std::from_chars(argv[3], countEnd, count); ec != std::errc{} || ptr != countEnd || count < 0)
    {
        std::cerr << "count must be a non-negative number, got: " << argv[3] << "\n";
        return 1;
    }

    WSADATA data;
    if (const int startupRes = WSAStartup(MAKEWORD(2, 2), &data); startupRes != 0)
    {
        std::cerr << "WSAStartup failed with error: " << startupRes << "\n";
        return 1;
    }
    std::cout << "WSAStartup succeeded.\n";
    std::cout << "Client: " << host << ":" << port << " frames: " << count << "\n";

    addrinfo addr{};
    addr.ai_family = AF_UNSPEC;
    addr.ai_socktype = SOCK_STREAM;
    addr.ai_protocol = IPPROTO_TCP;
    PADDRINFOA clientInfo{};
    if (const int addrRes = getaddrinfo(host, port, &addr, &clientInfo); addrRes != 0)
    {
        std::cerr << "Could not resolve " << host << ":" << port << ", error " << addrRes << ": " << gai_strerrorA(addrRes) << "\n";
        WSACleanup();
        return 1;
    }

    SOCKET sender = INVALID_SOCKET;
    for (addrinfo* ai = clientInfo; ai != nullptr; ai = ai->ai_next)
    {
        sender = socket(ai->ai_family, ai->ai_socktype, ai->ai_protocol);
        if (sender == INVALID_SOCKET)
        {
            std::cerr << "Could not create socket with error: " << WSAGetLastError() << "\n";
            continue;
        }

        if (const int connectRes = connect(sender, ai->ai_addr, static_cast<int>(ai->ai_addrlen)); connectRes == SOCKET_ERROR)
        {
            std::cerr << "bad connection: " << WSAGetLastError() << "\n";
            closesocket(sender);
            sender = INVALID_SOCKET;
            continue;
        }

        std::cout << "Connection is set up\n";
        break;
    }
    freeaddrinfo(clientInfo);
    if (sender == INVALID_SOCKET)
    {
        std::cerr << "Could not connect to " << host << ":" << port << "\n";
        WSACleanup();
        return 1;
    }

    closesocket(sender);
    WSACleanup();
    return 0;
}
