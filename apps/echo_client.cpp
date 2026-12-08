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
#include <vector>

#include "framing/codec.h"
#include "framing/pull_decoder.h"
#include "framing/socket.h"

int main(int argc, char* argv[])
{
    if (argc != 4)
    {
        std::cerr << "usage: echo_client <host> <port> <count>\n";
        return 1;
    }
    const char* host = argv[1];
    std::uint16_t port = 0;
    const char* portEnd = argv[2] + std::strlen(argv[2]);
    if (const auto [ptr, ec] = std::from_chars(argv[2], portEnd, port); ec != std::errc{} || ptr != portEnd)
    {
        std::cerr << "port must be a number from 0 to 65535, got: " << argv[2] << "\n";
        return 1;
    }
    int count = 0;
    const char* countEnd = argv[3] + std::strlen(argv[3]);
    if (const auto [ptr, ec] = std::from_chars(argv[3], countEnd, count); 
        ec != std::errc{} || ptr != countEnd || count < 0)
    {
        std::cerr << "count must be a non-negative number, got: " << argv[3] << "\n";
        return 1;
    }

    try
    {
        framing::WinSocket winSocket{};
        std::cout << "WSAStartup succeeded.\n";
        std::cout << "Client: " << host << ":" << port << " frames: " << count << "\n";

        framing::Connection c = framing::Connection::Connect(host, port);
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
            std::ranges::generate(payload,
                                  [&]
                                  {
                                      return static_cast<std::uint8_t>(gen());
                                  });
            payloadBytes += payload.size();

            if (!c.SendAll(framing::Encode(payload)))
            {
                ok = false;
                break;
            }

            std::optional<std::vector<std::uint8_t>> echo;
            while (!(echo = decoder.Next()))
            {
                const auto r = c.ReceiveSome(buffer);
                if (r.status != framing::ReceiveStatus::Data)
                {
                    if (r.status == framing::ReceiveStatus::Closed)
                        std::cout << "server closed the connection\n";
                    if (r.status == framing::ReceiveStatus::Error)
                        std::cerr << "Error: " << r.errorCode << "\n";
                    ok = false;
                    break;
                }
                decoder.Feed(std::span(buffer.data(), r.count));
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
        return ok ? 0 : 1;
    }
    catch (const std::runtime_error& e)
    {
        std::cerr << e.what() << "\n";
        return 1;
    }
}
