#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <type_traits>

// The wire format lives here and nowhere else:
//
//   +--------------------------+---------------------------+
//   | length: PayloadLength, BE | payload: `length` bytes   |
//   +--------------------------+---------------------------+
//
// Encoders and decoders only move header bytes around; WriteHeader / ReadHeader are the
// only code that knows what they mean. To change the length width, change PayloadLength:
// the header size and both functions follow. Adding fields (a type byte, a version) means
// changing Header and these two functions.
namespace framing
{
    using PayloadLength = std::uint32_t;
    static_assert(std::is_unsigned_v<PayloadLength>, "a length is never negative");

    inline constexpr std::size_t kHeaderSize = sizeof(PayloadLength);
    inline constexpr std::size_t kDefaultMaxPayload = 1u << 20;

    using Header = std::array<std::uint8_t, kHeaderSize>;

    // Most significant byte first: fill from the back, peeling off the low byte each time.
    constexpr Header WriteHeader(PayloadLength payloadLength) noexcept
    {
        Header header{};
        for (std::size_t i = kHeaderSize; i-- > 0;)
        {
            header[i] = static_cast<std::uint8_t>(payloadLength);
            payloadLength = static_cast<PayloadLength>(payloadLength >> 8);
        }
        return header;
    }

    // Accumulates in the unsigned length type. Shifting the uint8_t itself would promote it
    // to int, and for a 4-byte length a first byte >= 0x80 shifted by 24 would turn negative.
    constexpr PayloadLength ReadHeader(std::span<const std::uint8_t, kHeaderSize> header) noexcept
    {
        PayloadLength length = 0;
        for (const std::uint8_t byte : header)
            length = static_cast<PayloadLength>(length << 8 | byte);
        return length;
    }
}
