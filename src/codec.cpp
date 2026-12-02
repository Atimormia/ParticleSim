#include "framing/codec.h"

#include <limits>
#include <stdexcept>

namespace framing
{
    std::vector<std::uint8_t> Encode(std::span<const std::uint8_t> payload)
    {
        std::vector<std::uint8_t> frame;
        frame.reserve(kHeaderSize + payload.size());
        EncodeTo(frame, payload);
        return frame;
    }

    void EncodeTo(std::vector<std::uint8_t>& out, std::span<const std::uint8_t> payload)
    {
        if (payload.size() > std::numeric_limits<std::uint32_t>::max())
            throw std::length_error("framing: payload does not fit the 32-bit length field");

        // No reserve(out.size() + n) here: called once per frame on a growing buffer, it would
        // pin the capacity to the exact size each time and turn appending N frames quadratic.
        // insert() grows geometrically on its own.
        const Header header = WriteHeader(static_cast<std::uint32_t>(payload.size()));
        out.insert(out.end(), header.begin(), header.end());
        out.insert(out.end(), payload.begin(), payload.end());
    }

    std::string_view ToString(DecodeError error) noexcept
    {
        switch (error)
        {
        case DecodeError::None:            return "no error";
        case DecodeError::PayloadTooLarge: return "payload length above maxPayload";
        }
        return "unknown DecodeError";
    }
}
