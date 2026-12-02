#include "framing/pull_decoder.h"

// TODO(you): stubs only. The decoder tests run against this class too and fail until it works.
namespace framing
{
    PullFrameDecoder::PullFrameDecoder(std::size_t /*maxPayload*/)
    {}

    void PullFrameDecoder::Feed(std::span<const std::uint8_t> /*bytes*/)
    {}

    std::optional<std::vector<std::uint8_t>> PullFrameDecoder::Next()
    {
        return std::nullopt;
    }

    DecodeError PullFrameDecoder::Error() const
    {
        return DecodeError::None;
    }

    std::size_t PullFrameDecoder::Buffered() const
    {
        return 0;
    }
}
