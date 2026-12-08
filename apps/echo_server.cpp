#include <charconv>
#include <cstring>
#include <iostream>
#include <string>
#include <span>
#include <thread>

#include "framing/push_decoder.h"
#include "framing/codec.h"
#include "framing/socket.h"

static void ServeClient(framing::Connection client)
{
    framing::PushFrameDecoder decoder;
    std::uint8_t buffer[64 * 1024];
    bool sendFailed = false;
    while (!sendFailed)
    {
        const auto recRes = client.ReceiveSome(buffer);
        if (recRes.status == framing::ReceiveStatus::Closed)
        {
            std::cout << "Client disconnected\n";
            break;
        }
        if (recRes.status == framing::ReceiveStatus::Error)
        {
            std::cerr << "Error: " << recRes.errorCode << "\n";
            break;
        }

        decoder.Feed(std::span(buffer, recRes.count));
        while (auto frame = decoder.Next())
        {
            auto bytes = framing::Encode(*frame);
            if (!client.SendAll(bytes))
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
    try
    {
        framing::WinSocket winSocket{};
        std::cout << "WSAStartup succeeded.\n";

        framing::Listener listener = framing::Listener::Listen(port, 0x7fffffff); //SOMAXCONN
        std::cout << "Server running on port: " << port << "\n";
        
        while (true)
        {
            try
            {
                framing::Connection client = listener.Accept();
                std::thread(ServeClient, std::move(client)).detach();
            }
            catch (const std::system_error& e)
            {
                std::cerr << e.what() << "\n";
            }
        }
    }
    catch (const std::system_error& e)
    {
        std::cerr << e.what() << "\n";
        return 1;
    }
}
