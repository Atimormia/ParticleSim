#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <charconv>
#include <iostream>
#include <string>
#include <winsock2.h>
#include <ws2tcpip.h>
#include <span>
#include <tuple>
#include <cstring>
#include <thread>

#include "framing/push_decoder.h"
#include "framing/codec.h"

static bool SendAll(SOCKET client, std::span<const std::uint8_t> bytes)
{
    std::size_t sent = 0;
    while (sent < bytes.size())
    {
        const char* data = reinterpret_cast<const char*>(bytes.data());
        const int n = send(client, data + sent, static_cast<int>(bytes.size() - sent), 0);
        if (n == SOCKET_ERROR)
        {
            std::cerr << "Could not send data with error: " << WSAGetLastError() << "\n";
            return false;
        }
        sent += n;
    }
    return true;
}

static std::tuple<bool, int> ReceiveSome(SOCKET client, std::span<std::uint8_t> bytes)
{
    const int recvRes = recv(client, reinterpret_cast<char*>(bytes.data()), static_cast<int>(bytes.size()), 0);
    if (recvRes == 0)
    {
        std::cout << "Client disconnected. \n";
        return { false, 0 };
    }
    if (recvRes == SOCKET_ERROR)
    {
        std::cerr << "recv failed with error: " << WSAGetLastError() << "\n";
        return { false, 0 };
    }
    return { true, recvRes };
}

static void ServeClient(SOCKET client)
{
    framing::PushFrameDecoder decoder;
    std::uint8_t buffer[64 * 1024];
    bool sendFailed = false;
    while (!sendFailed)
    {
        const auto [ok,recvRes] = ReceiveSome(client, buffer);
        if (!ok)
            break;

        decoder.Feed(std::span(buffer, recvRes));
        while (auto frame = decoder.Next())
        {
            auto bytes = framing::Encode(*frame);
            if (!SendAll(client, bytes))
            {
                sendFailed = true; // the connection is broken: stop, don't recv on it again
                break;
            }
        }
        if (const auto err = decoder.Error(); !sendFailed && err != framing::DecodeError::None)
        {
            std::cerr << "Error: " << ToString(err) << "\n";
            break;
        }
    }
    closesocket(client);
}

int main(int argc, char* argv[])
{
    std::uint16_t port = 9100u;
    if (argc > 2)
    {
        std::cerr << "usage: echo_server [port]\n";
        return 1;
    }
    if (argc == 2)
    {
        const char* portEnd = argv[1] + std::strlen(argv[1]);
        if (const auto [ptr, ec] = std::from_chars(argv[1], portEnd, port); ec != std::errc{} || ptr != portEnd)
        {
            std::cerr << "port must be a number from 0 to 65535, got: " << argv[1] << "\n";
            return 1;
        }
    }

    WSADATA data;
    if (const int startupRes = WSAStartup(MAKEWORD(2, 2), &data); startupRes != 0)
    {
        std::cerr << "WSAStartup failed with error: " << startupRes << "\n";
        return 1;
    }
    std::cout << "WSAStartup succeeded.\n";

    const SOCKET listener = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (listener == INVALID_SOCKET)
    {
        std::cerr << "Could not create socket with error: " << WSAGetLastError() << "\n";
        WSACleanup();
        return 1;
    }

    std::cout << "Server running on port: " << port << "\n";
    
    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_port = htons(port);
    addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    if (const int bindRes = bind(listener, reinterpret_cast<SOCKADDR*>(&addr), sizeof(addr)); bindRes == SOCKET_ERROR)
    {
        std::cerr << "bind failed with error: " << WSAGetLastError() << "\n";
        closesocket(listener);
        WSACleanup();
        return 1;
    }

    const int listenRes = listen(listener, SOMAXCONN);
    if (listenRes == SOCKET_ERROR)
    {
        std::cerr << "listen failed with error: " << WSAGetLastError() << "\n";
        closesocket(listener);
        WSACleanup();
        return 1;
    }

    while (true)
    {
        sockaddr_in clientAddr{};
        int clientAddrLen = sizeof(clientAddr);
        const SOCKET client = accept(listener, reinterpret_cast<sockaddr*>(&clientAddr), &clientAddrLen);
        if (client == INVALID_SOCKET)
        {
            std::cerr << "accept failed with error: " << WSAGetLastError() << "\n";
            continue;
        }
        char ip[INET_ADDRSTRLEN]{};
        inet_ntop(AF_INET, &clientAddr.sin_addr, ip, sizeof(ip));
        std::cout << "client connected: " << ip << ':' << ntohs(clientAddr.sin_port) << '\n';

        std::thread(ServeClient, client).detach();
    }
}
