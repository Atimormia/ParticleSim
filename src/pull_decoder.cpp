#include "framing/pull_decoder.h"

#include <memory>

namespace framing
{
    PullFrameDecoder::PullFrameDecoder(std::size_t maxPayload)
        : maxPayload(maxPayload)
    {}

    void PullFrameDecoder::Feed(std::span<const std::uint8_t> bytes)
    {
        if (error != DecodeError::None)
            return;
        if (buffer.size() / 2 < cur || cur == buffer.size())
        {
            buffer.erase(buffer.begin(), buffer.begin() + cur);
            cur = 0;
        }

        buffer.insert(buffer.end(), bytes.begin(), bytes.end());
    }

    std::optional<std::vector<std::uint8_t>> PullFrameDecoder::Next()
    {
        if (buffer.empty() || error != DecodeError::None)
            return std::nullopt;

        const auto available = Buffered();
        if (available < kHeaderSize)
            return std::nullopt;

        Header header{};
        std::copy_n(buffer.begin() + cur, kHeaderSize, header.begin());
        const PayloadLength length = ReadHeader(header);
        if (length > maxPayload)
        {
            error = DecodeError::PayloadTooLarge;
            return std::nullopt;
        }

        if (available - kHeaderSize >= length)
        {
            const auto begin = buffer.begin() + cur + kHeaderSize;
            auto res = std::vector(begin, begin + length);
            cur += kHeaderSize + length;
            return res;
        }
        return std::nullopt;
    }

    DecodeError PullFrameDecoder::Error() const
    {
        return error;
    }

    std::size_t PullFrameDecoder::Buffered() const
    {
        return buffer.size() - cur;
    }
}
