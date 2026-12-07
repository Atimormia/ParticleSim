#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <algorithm>
#include <charconv>
#include <chrono>
#include <cstdint>
#include <cstring>
#include <iostream>
#include <optional>
#include <random>
#include <span>
#include <string>
#include <tuple>
#include <vector>
#include <winsock2.h>
#include <ws2tcpip.h>

#include "framing/codec.h"
#include "framing/pull_decoder.h"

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
        std::cerr << "Server closed the connection.\n";
        return { false, 0 };
    }
    if (recvRes == SOCKET_ERROR)
    {
        std::cerr << "recv failed with error: " << WSAGetLastError() << "\n";
        return { false, 0 };
    }
    return { true, recvRes };
}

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

    // Fixed seed: a failing run can be repeated exactly. Every 10th frame is empty on purpose,
    // random sizes alone would almost never produce one.
    constexpr std::uint32_t kSeed = 12345;
    constexpr std::size_t kMaxFrame = 64 * 1024;
    std::mt19937 gen(kSeed);
    
    framing::PullFrameDecoder decoder;
    std::vector<std::uint8_t> buffer(64 * 1024);
    std::size_t payloadBytes = 0;
    bool ok = true;
    const auto start = std::chrono::steady_clock::now();
    for (int i = 0; i < count && ok; ++i)
    {
        std::vector<std::uint8_t> payload(i % 10 == 0 ? 0 : gen() % (kMaxFrame + 1));
        std::generate(payload.begin(), payload.end(), [&] { return static_cast<std::uint8_t>(gen()); });
        payloadBytes += payload.size();

        if (!SendAll(sender, framing::Encode(payload)))
        {
            ok = false;
            break;
        }

        std::optional<std::vector<std::uint8_t>> echo;
        while (!(echo = decoder.Next()))
        {
            const auto [received, n] = ReceiveSome(sender, buffer);
            if (!received)
            {
                ok = false;
                break;
            }
            decoder.Feed(std::span(buffer.data(), static_cast<std::size_t>(n)));
            if (decoder.Error() != framing::DecodeError::None)
            {
                std::cerr << "Bad echo stream: " << framing::ToString(decoder.Error()) << "\n";
                ok = false;
                break;
            }
        }
        if (ok && *echo != payload)
        {
            std::cerr << "Frame " << i << ": echo differs from what was sent (" << echo->size()
                      << " bytes back, " << payload.size() << " sent)\n";
            ok = false;
        }
    }
    const std::chrono::duration<double> seconds = std::chrono::steady_clock::now() - start;

    if (ok)
    {
        // Payload bytes travel twice: to the server and back.
        const double megabytes = 2.0 * static_cast<double>(payloadBytes) / (1024.0 * 1024.0);
        std::cout << count << " frames verified, " << payloadBytes << " payload bytes, "
                  << seconds.count() << " s, " << megabytes / seconds.count() << " MiB/s, "
                  << count / seconds.count() << " frames/s\n";
    }

    closesocket(sender);
    WSACleanup();
    return ok ? 0 : 1;
}
