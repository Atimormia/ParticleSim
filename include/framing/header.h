#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>

// The wire format lives here and nowhere else:
//
//   +----------------------+---------------------------+
//   | length: uint32, BE   | payload: `length` bytes   |
//   +----------------------+---------------------------+
//
// Encoders and decoders only move header bytes around; WriteHeader / ReadHeader
// are the only code that knows what they mean. Changing the format (a type byte,
// a version, a different length width) means changing this file.
namespace framing
{
    inline constexpr std::size_t kHeaderSize = 4;
    inline constexpr std::size_t kDefaultMaxPayload = 1u << 20;

    using Header = std::array<std::uint8_t, kHeaderSize>;

    constexpr Header WriteHeader(std::uint32_t payloadLength) noexcept
    {
        return {
            static_cast<std::uint8_t>(payloadLength >> 24),
            static_cast<std::uint8_t>(payloadLength >> 16),
            static_cast<std::uint8_t>(payloadLength >> 8),
            static_cast<std::uint8_t>(payloadLength),
        };
    }

    // Each byte is widened to uint32_t before shifting: a uint8_t would be promoted
    // to int, and a first byte >= 0x80 shifted by 24 would turn negative.
    constexpr std::uint32_t ReadHeader(std::span<const std::uint8_t, kHeaderSize> header) noexcept
    {
        return std::uint32_t{header[0]} << 24
             | std::uint32_t{header[1]} << 16
             | std::uint32_t{header[2]} << 8
             | std::uint32_t{header[3]};
    }
}
