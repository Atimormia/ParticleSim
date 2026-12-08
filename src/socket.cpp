#define WIN32_LEAN_AND_MEAN
#define NOMINMAX

#include "framing/socket.h"

#include <string>
#include <winsock2.h>
#include <ws2tcpip.h>
#include <system_error>
#include <utility>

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
    addrinfo addr{};
    addr.ai_family = AF_UNSPEC;
    addr.ai_socktype = SOCK_STREAM;
    addr.ai_protocol = IPPROTO_TCP;
    PADDRINFOA clientInfo{};
    if (const int addrRes = getaddrinfo(hostName.c_str(), std::to_string(port).c_str(), &addr, &clientInfo); addrRes != 0)
    {
        throw std::system_error(addrRes, std::system_category(), "getaddrinfo");
    }

    int error = 0;
    for (addrinfo* ai = clientInfo; ai != nullptr; ai = ai->ai_next)
    {
        SocketHandle s(socket(ai->ai_family, ai->ai_socktype, ai->ai_protocol));
        
        if (s.GetHandle() == INVALID_SOCKET)
        {
            error = WSAGetLastError();
            continue;
        }
        if (const int connectRes = connect(s.GetHandle(), ai->ai_addr, static_cast<int>(ai->ai_addrlen)); connectRes == SOCKET_ERROR)
        {
            error = WSAGetLastError();    
            continue;
        }
        freeaddrinfo(clientInfo);
        return Connection(std::move(s));
    }
    freeaddrinfo(clientInfo);
    throw std::system_error(error, std::system_category(), "connect");
}
bool framing::Connection::SendAll(std::span<const std::uint8_t> bytes) const
{
    std::size_t sent = 0;
    while (sent < bytes.size())
    {
        const char* data = reinterpret_cast<const char*>(bytes.data());
        const int n = send(socket_.GetHandle(), data + sent, static_cast<int>(bytes.size() - sent), 0);
        if (n == SOCKET_ERROR)
        {
            return false;
        }
        sent += n;
    }
    return true;
}
framing::ReceiveResult framing::Connection::ReceiveSome(std::span<std::uint8_t> buffer) const
{
    const int recvRes = recv(socket_.GetHandle(), reinterpret_cast<char*>(buffer.data()), static_cast<int>(buffer.size()), 0);
    if (recvRes == 0)
    {
        return { .status = ReceiveStatus::Closed};
    }
    if (recvRes == SOCKET_ERROR)
    {
        return { .status = ReceiveStatus::Error, .count = 0, .errorCode = WSAGetLastError() };
    }
    return { .status = ReceiveStatus::Data, .count = static_cast<std::size_t>(recvRes)};
}

framing::Connection::Connection(SocketHandle handle): socket_(std::move(handle)) {}

framing::Listener framing::Listener::Listen(std::uint16_t port, int backlog)
{
    SocketHandle s(socket(AF_INET, SOCK_STREAM, IPPROTO_TCP));
    if (s.GetHandle() == INVALID_SOCKET)
    {
        throw std::system_error(WSAGetLastError(),std::system_category(), "socket");
    }
    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_port = htons(port);
    addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    if (const int bindRes = bind(s.GetHandle(), reinterpret_cast<SOCKADDR*>(&addr), sizeof(addr)); bindRes == SOCKET_ERROR)
    {
        throw std::system_error(WSAGetLastError(),std::system_category(), "bind");
    }

    const int listenRes = listen(s.GetHandle(), backlog);
    if (listenRes == SOCKET_ERROR)
    {
        throw std::system_error(WSAGetLastError(),std::system_category(), "listen");
    }
    
    return Listener(std::move(s));
}

framing::Connection framing::Listener::Accept()
{
    sockaddr_in clientAddr{};
    int clientAddrLen = sizeof(clientAddr);
    const SOCKET client = accept(socket_.GetHandle(), reinterpret_cast<sockaddr*>(&clientAddr), &clientAddrLen);
    if (client == INVALID_SOCKET)
    {
        throw std::system_error(WSAGetLastError(),std::system_category(), "accept");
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
