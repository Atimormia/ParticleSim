#include "framing/socket.h"

#include <iostream>
#include <string>
#include <winsock2.h>
#include <WS2tcpip.h>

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

framing::SocketHandle::SocketHandle(SocketHandle&& other) noexcept
{
    handle = std::exchange(other.handle, kInvalid);
}

framing::SocketHandle::SocketHandle(std::uintptr_t const handle) : handle(handle) {}

framing::SocketHandle& framing::SocketHandle::operator=(SocketHandle&& other) noexcept
{
    if (this != &other)
    {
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
