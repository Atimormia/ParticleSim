#include "framing/push_decoder.h"

#include <algorithm>

namespace framing
{
    PushFrameDecoder::PushFrameDecoder(std::size_t maxPayload)
        : maxPayload(maxPayload)
    {}

    void PushFrameDecoder::Feed(std::span<const std::uint8_t> bytes)
    {
        std::size_t i = 0;
        while (i < bytes.size() && error == DecodeError::None)
        {
            if (state == State::Header)
            {
                const std::size_t taken = std::min(kHeaderSize - headerBytesRead, bytes.size() - i);
                std::copy_n(bytes.begin() + i, taken, header.begin() + headerBytesRead);
                headerBytesRead += taken;
                i += taken;
                if (headerBytesRead == kHeaderSize)
                    OnHeaderComplete();
            }
            else
            {
                const std::size_t taken = std::min(payloadBytesLeft, bytes.size() - i);
                payload.insert(payload.end(), bytes.begin() + i, bytes.begin() + i + taken);
                payloadBytesLeft -= taken;
                i += taken;
                if (payloadBytesLeft == 0)
                    EmitFrame();
            }
        }
    }

    void PushFrameDecoder::OnHeaderComplete()
    {
        headerBytesRead = 0;
        const std::uint32_t length = ReadHeader(header);
        if (length > maxPayload)
        {
            error = DecodeError::PayloadTooLarge;
            return;
        }
        if (length == 0)
        {
            frames.emplace(); // a complete, empty frame; the next byte starts a new header
            return;
        }
        payload.reserve(length); // safe: the length has just been checked against maxPayload
        payloadBytesLeft = length;
        state = State::Payload;
    }

    void PushFrameDecoder::EmitFrame()
    {
        frames.push(std::move(payload));
        payload = {}; // a moved-from vector is valid but unspecified; make it empty
        state = State::Header;
    }

    std::optional<std::vector<std::uint8_t>> PushFrameDecoder::Next()
    {
        if (frames.empty())
            return std::nullopt;
        auto frame = std::move(frames.front());
        frames.pop();
        return frame;
    }

    DecodeError PushFrameDecoder::Error() const
    {
        return error;
    }

    std::size_t PushFrameDecoder::Buffered() const
    {
        return state == State::Payload ? kHeaderSize + payload.size() : headerBytesRead;
    }
}
