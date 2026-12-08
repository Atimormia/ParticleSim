#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <winsock2.h>
#include <ws2tcpip.h>

#include "framing/socket.h"

#include <algorithm>
#include <climits>
#include <string>
#include <system_error>
#include <utility>

namespace
{
    constexpr std::size_t kMaxIoChunk = INT_MAX;

    SOCKET Native(const framing::SocketHandle& handle)
    {
        return handle.GetHandle();
    }

    [[noreturn]] void ThrowLastError(const char* what)
    {
        throw std::system_error(WSAGetLastError(), std::system_category(), what);
    }
}

framing::WinSocket::WinSocket()
{
    WSADATA data;
    if (const int startupRes = WSAStartup(MAKEWORD(2, 2), &data); startupRes != 0)
    {
        throw std::system_error(startupRes, std::system_category(), "WSAStartup");
    }
}

framing::WinSocket::~WinSocket()
{
    WSACleanup();
}

std::uintptr_t framing::SocketHandle::GetHandle() const
{
    return handle;
}

framing::Connection framing::Connection::Connect(std::string_view host, std::uint16_t port)
{
    const std::string hostName(host);
    addrinfo hints{};
    hints.ai_family = AF_UNSPEC;
    hints.ai_socktype = SOCK_STREAM;
    hints.ai_protocol = IPPROTO_TCP;
    addrinfo* list = nullptr;
    if (const int addrRes = getaddrinfo(hostName.c_str(), std::to_string(port).c_str(), &hints, &list); addrRes != 0)
    {
        throw std::system_error(addrRes, std::system_category(), "getaddrinfo");
    }

    int error = 0;
    for (addrinfo* ai = list; ai != nullptr; ai = ai->ai_next)
    {
        SocketHandle s(socket(ai->ai_family, ai->ai_socktype, ai->ai_protocol));
        if (s.GetHandle() == SocketHandle::kInvalid)
        {
            error = WSAGetLastError();
            continue;
        }
        if (connect(Native(s), ai->ai_addr, static_cast<int>(ai->ai_addrlen)) == SOCKET_ERROR)
        {
            error = WSAGetLastError();
            continue;
        }
        freeaddrinfo(list);
        return Connection(std::move(s));
    }
    freeaddrinfo(list);
    throw std::system_error(error, std::system_category(), "connect");
}

bool framing::Connection::SendAll(std::span<const std::uint8_t> bytes) const
{
    const char* data = reinterpret_cast<const char*>(bytes.data());
    std::size_t sent = 0;
    while (sent < bytes.size())
    {
        const std::size_t chunk = std::min(bytes.size() - sent, kMaxIoChunk);
        const int n = send(Native(socket_), data + sent, static_cast<int>(chunk), 0);
        if (n == SOCKET_ERROR)
        {
            return false;
        }
        sent += static_cast<std::size_t>(n);
    }
    return true;
}

framing::ReceiveResult framing::Connection::ReceiveSome(std::span<std::uint8_t> buffer) const
{
    const std::size_t chunk = std::min(buffer.size(), kMaxIoChunk);
    const int n = recv(Native(socket_), reinterpret_cast<char*>(buffer.data()), static_cast<int>(chunk), 0);
    if (n == 0)
    {
        return { .status = ReceiveStatus::Closed };
    }
    if (n == SOCKET_ERROR)
    {
        return { .status = ReceiveStatus::Error, .count = 0, .errorCode = WSAGetLastError() };
    }
    return { .status = ReceiveStatus::Data, .count = static_cast<std::size_t>(n) };
}

framing::Connection::Connection(SocketHandle handle): socket_(std::move(handle)) {}

framing::Listener framing::Listener::Listen(std::uint16_t port, int backlog)
{
    SocketHandle s(socket(AF_INET, SOCK_STREAM, IPPROTO_TCP));
    if (s.GetHandle() == SocketHandle::kInvalid)
    {
        ThrowLastError("socket");
    }

    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_port = htons(port);
    addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    if (bind(Native(s), reinterpret_cast<sockaddr*>(&addr), sizeof(addr)) == SOCKET_ERROR)
    {
        ThrowLastError("bind");
    }

    if (listen(Native(s), backlog) == SOCKET_ERROR)
    {
        ThrowLastError("listen");
    }

    return Listener(std::move(s));
}

framing::Connection framing::Listener::Accept()
{
    sockaddr_in clientAddr{};
    int clientAddrLen = sizeof(clientAddr);
    const SOCKET client = accept(Native(socket_), reinterpret_cast<sockaddr*>(&clientAddr), &clientAddrLen);
    if (client == INVALID_SOCKET)
    {
        ThrowLastError("accept");
    }

    return Connection(SocketHandle(client));
}

framing::Listener::Listener(SocketHandle handle): socket_(std::move(handle)) {}

framing::SocketHandle::SocketHandle(SocketHandle&& other) noexcept
{
    handle = std::exchange(other.handle, kInvalid);
}

framing::SocketHandle::SocketHandle(std::uintptr_t const handle) : handle(handle) {}

framing::SocketHandle& framing::SocketHandle::operator=(SocketHandle&& other) noexcept
{
    if (this != &other)
    {
        if (handle != kInvalid)
            closesocket(handle);
        handle = std::exchange(other.handle, kInvalid);
    }
    return *this;
}

framing::SocketHandle::~SocketHandle()
{
    if (handle != kInvalid)
        closesocket(handle);
}
