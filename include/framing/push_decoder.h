#pragma once

#include "framing/codec.h"

#include <queue>

namespace framing
{
    // Push parser: Feed() decodes everything it is given and queues finished frames as owned
    // vectors; Next() only pops. Holds at most one incomplete frame, so there is nothing to
    // compact and per-connection memory drops back to ~0 between frames. Pays one allocation
    // per non-empty frame.
    class PushFrameDecoder
    {
    public:
        static constexpr std::string_view kName = "Push";

        explicit PushFrameDecoder(std::size_t maxPayload = kDefaultMaxPayload);

        void Feed(std::span<const std::uint8_t> bytes);

        std::optional<std::vector<std::uint8_t>> Next();

        DecodeError Error() const;

        std::size_t Buffered() const;

    private:
        enum class State { Header, Payload };

        void OnHeaderComplete();
        void EmitFrame();

        std::queue<std::vector<std::uint8_t>> frames;

        State state = State::Header;
        Header header{};
        std::size_t headerBytesRead = 0;
        std::vector<std::uint8_t> payload;
        std::size_t payloadBytesLeft = 0;

        std::size_t maxPayload;
        DecodeError error = DecodeError::None;
    };

    static_assert(FrameDecoder<PushFrameDecoder>);
}
