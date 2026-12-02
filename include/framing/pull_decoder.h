#pragma once

#include "framing/codec.h"

namespace framing
{
    // Pull parser: Feed() only appends to one contiguous buffer; Next() parses a frame from
    // the read position, copies it out and advances. Bytes stay in the buffer until consumed,
    // so it needs a compaction policy.
    //
    // TODO(you): implement. Private members are yours to choose.
    class PullFrameDecoder
    {
    public:
        static constexpr std::string_view kName = "Pull";

        explicit PullFrameDecoder(std::size_t maxPayload = kDefaultMaxPayload);

        void Feed(std::span<const std::uint8_t> bytes);

        std::optional<std::vector<std::uint8_t>> Next();

        DecodeError Error() const;

        std::size_t Buffered() const;

    private:
    };

    static_assert(FrameDecoder<PullFrameDecoder>);
}
