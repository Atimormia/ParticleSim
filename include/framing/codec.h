#pragma once

#include "framing/header.h"

#include <concepts>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string_view>
#include <vector>

namespace framing
{
    // Throws std::length_error if the payload does not fit the 32-bit length field:
    // that is a bug in the sender, unlike bad input on the receiving side.
    std::vector<std::uint8_t> Encode(std::span<const std::uint8_t> payload);

    // Appends one frame to `out`, e.g. a connection's outgoing buffer.
    // `payload` must not point into `out`: growing `out` would invalidate it.
    void EncodeTo(std::vector<std::uint8_t>& out, std::span<const std::uint8_t> payload);

    enum class DecodeError { None, PayloadTooLarge };

    std::string_view ToString(DecodeError error) noexcept;

    // What every decoder variant provides. Tests and benchmarks are templates over this
    // concept, so each variant runs the same test suite and is timed without a virtual call.
    //
    // Contract:
    // - Feed() accepts bytes in chunks of any size, including empty ones.
    // - Next() returns complete frames in order, each exactly once, or nullopt.
    // - A length above maxPayload is detected as soon as the header is complete, without
    //   waiting for (or allocating) the payload. Error() then reports it, and no frame after
    //   the bad header is ever returned. Frames completed before it are still returned.
    // - Once every complete frame has been taken, Buffered() is the number of bytes of the
    //   incomplete frame, header bytes included; 0 if there is none.
    template <typename D>
    concept FrameDecoder =
        std::constructible_from<D, std::size_t> &&
        requires(D decoder, const D& constDecoder, std::span<const std::uint8_t> bytes)
        {
            { D::kName } -> std::convertible_to<std::string_view>;
            decoder.Feed(bytes);
            { decoder.Next() } -> std::same_as<std::optional<std::vector<std::uint8_t>>>;
            { constDecoder.Error() } -> std::same_as<DecodeError>;
            { constDecoder.Buffered() } -> std::same_as<std::size_t>;
        };
}
