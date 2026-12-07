#pragma once

#include <cstdint>
#include <span>
#include <string_view>
#include <cstddef>

namespace framing
{
    enum class ReceiveStatus { Data, Closed, Error };
    struct ReceiveResult
    {
        ReceiveStatus status = ReceiveStatus::Error;
        std::size_t count = 0;
        int errorCode = 0;
    };
    
    class WinSocket   
    {
    public:
        WinSocket();                                                                                                                       
        ~WinSocket();
        WinSocket(const WinSocket&) = delete;
        WinSocket& operator=(const WinSocket&) = delete;
    };

    class SocketHandle
    {
    public:
        static constexpr std::uintptr_t kInvalid = ~std::uintptr_t{ 0 };

        SocketHandle() = default;
        explicit SocketHandle(std::uintptr_t const handle);
        SocketHandle(const SocketHandle&) = delete;
        SocketHandle(SocketHandle&&) noexcept;
        SocketHandle& operator=(const SocketHandle&) = delete;
        SocketHandle& operator=(SocketHandle&&) noexcept;

        ~SocketHandle();

        std::uintptr_t GetHandle() const;
    private:
        std::uintptr_t handle = kInvalid;
    };

    class Connection
    {
    public:
        static Connection Connect(std::string_view host, std::uint16_t port);
        bool SendAll(std::span<const std::uint8_t> bytes) const;   // false: peer gone or error                                                                                                                           
        ReceiveResult ReceiveSome(std::span<std::uint8_t> buffer) const;
        void ShutdownSend();
        void SetNoDelay(bool on);
    private:
        friend class Listener;
        explicit Connection(SocketHandle handle);
        SocketHandle socket_;
    };

    class Listener
    {
    public:
        static Listener Listen(std::uint16_t port, int backlog);
        Connection Accept();
    private:
        explicit Listener(SocketHandle handle);
        SocketHandle socket_;
    };
    
}
