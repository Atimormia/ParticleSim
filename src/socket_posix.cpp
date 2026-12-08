#include <arpa/inet.h>
#include <cerrno>
#include <netdb.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <unistd.h>

#include "framing/socket.h"

#include <string>
#include <system_error>
#include <utility>

namespace
{
    int Native(const framing::SocketHandle& handle)
    {
        return static_cast<int>(handle.GetHandle());
    }

    framing::SocketHandle Wrap(int fd)
    {
        return framing::SocketHandle(static_cast<std::uintptr_t>(fd));
    }

    [[noreturn]] void ThrowLastError(const char* what)
    {
        throw std::system_error(errno, std::system_category(), what);
    }

    class ResolveCategory : public std::error_category
    {
    public:
        const char* name() const noexcept override { return "getaddrinfo"; }
        std::string message(int code) const override { return gai_strerror(code); }
    };

    [[noreturn]] void ThrowResolveError(int code)
    {
        if (code == EAI_SYSTEM)
            ThrowLastError("getaddrinfo");
        static const ResolveCategory category;
        throw std::system_error(code, category, "getaddrinfo");
    }
}

framing::WinSocket::WinSocket() = default;

framing::WinSocket::~WinSocket() = default;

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
        ThrowResolveError(addrRes);
    }

    int error = 0;
    for (addrinfo* ai = list; ai != nullptr; ai = ai->ai_next)
    {
        SocketHandle s = Wrap(socket(ai->ai_family, ai->ai_socktype, ai->ai_protocol));
        if (s.GetHandle() == SocketHandle::kInvalid)
        {
            error = errno;
            continue;
        }
        if (connect(Native(s), ai->ai_addr, ai->ai_addrlen) != 0)
        {
            error = errno;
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
    std::size_t sent = 0;
    while (sent < bytes.size())
    {
        const ssize_t n = send(Native(socket_), bytes.data() + sent, bytes.size() - sent, MSG_NOSIGNAL);
        if (n < 0)
        {
            if (errno == EINTR)
                continue;
            return false;
        }
        sent += static_cast<std::size_t>(n);
    }
    return true;
}

framing::ReceiveResult framing::Connection::ReceiveSome(std::span<std::uint8_t> buffer) const
{
    while (true)
    {
        const ssize_t n = recv(Native(socket_), buffer.data(), buffer.size(), 0);
        if (n > 0)
            return { .status = ReceiveStatus::Data, .count = static_cast<std::size_t>(n) };
        if (n == 0)
            return { .status = ReceiveStatus::Closed };
        if (errno != EINTR)
            return { .status = ReceiveStatus::Error, .count = 0, .errorCode = errno };
    }
}

framing::Connection::Connection(SocketHandle handle): socket_(std::move(handle)) {}

framing::Listener framing::Listener::Listen(std::uint16_t port, int backlog)
{
    SocketHandle s = Wrap(socket(AF_INET, SOCK_STREAM, IPPROTO_TCP));
    if (s.GetHandle() == SocketHandle::kInvalid)
    {
        ThrowLastError("socket");
    }

    const int on = 1;
    setsockopt(Native(s), SOL_SOCKET, SO_REUSEADDR, &on, sizeof(on));

    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_port = htons(port);
    addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    if (bind(Native(s), reinterpret_cast<sockaddr*>(&addr), sizeof(addr)) != 0)
    {
        ThrowLastError("bind");
    }

    if (listen(Native(s), backlog) != 0)
    {
        ThrowLastError("listen");
    }

    return Listener(std::move(s));
}

framing::Connection framing::Listener::Accept()
{
    while (true)
    {
        sockaddr_in clientAddr{};
        socklen_t clientAddrLen = sizeof(clientAddr);
        SocketHandle client = Wrap(accept(Native(socket_), reinterpret_cast<sockaddr*>(&clientAddr), &clientAddrLen));
        if (client.GetHandle() != SocketHandle::kInvalid)
            return Connection(std::move(client));
        if (errno != EINTR)
            ThrowLastError("accept");
    }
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
            close(static_cast<int>(handle));
        handle = std::exchange(other.handle, kInvalid);
    }
    return *this;
}

framing::SocketHandle::~SocketHandle()
{
    if (handle != kInvalid)
        close(static_cast<int>(handle));
}
