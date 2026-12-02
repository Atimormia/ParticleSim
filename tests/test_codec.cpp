#include "framing/codec.h"
#include "framing/pull_decoder.h"
#include "framing/push_decoder.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <cstdint>
#include <random>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace
{
    using Bytes = std::vector<std::uint8_t>;
    using framing::DecodeError;
    using framing::Encode;

    Bytes ToBytes(std::string_view s)
    {
        return Bytes(s.begin(), s.end());
    }

    void Append(Bytes& dst, const Bytes& src)
    {
        dst.insert(dst.end(), src.begin(), src.end());
    }

    template <framing::FrameDecoder D>
    std::vector<Bytes> Drain(D& d)
    {
        std::vector<Bytes> out;
        while (auto f = d.Next()) out.push_back(std::move(*f));
        return out;
    }

    // ---------------------------------------------------------------------------------------
    // Header
    // ---------------------------------------------------------------------------------------

    // The byte vectors in the Header, Encode and poison tests spell out the 4-byte format.
    // A different PayloadLength needs new vectors; the decoder tests are size-independent.
    static_assert(framing::kHeaderSize == 4, "test vectors are written for a 4-byte length");

    static_assert(framing::ReadHeader(framing::WriteHeader(0x01020304u)) == 0x01020304u);

    TEST(Header, WriteIsBigEndian)
    {
        const framing::Header expected = {0x01, 0x02, 0x03, 0x04};
        EXPECT_EQ(framing::WriteHeader(0x01020304u), expected);
    }

    TEST(Header, ReadKeepsHighBitUnsigned)
    {
        const framing::Header header = {0x80, 0x00, 0x00, 0x00};
        EXPECT_EQ(framing::ReadHeader(header), 0x80000000u);

        const framing::Header max = {0xFF, 0xFF, 0xFF, 0xFF};
        EXPECT_EQ(framing::ReadHeader(max), 0xFFFFFFFFu);
    }

    // ---------------------------------------------------------------------------------------
    // Encode
    // ---------------------------------------------------------------------------------------

    TEST(Encode, WritesBigEndianLengthThenPayload)
    {
        Bytes wire = Encode(ToBytes("hi"));
        Bytes res = {0x00, 0x00, 0x00, 0x02, 'h', 'i'};
        EXPECT_EQ(wire, res);
    }

    TEST(Encode, ByteOrderIsBigEndian)
    {
        Bytes message;
        message.resize(66051u);
        Bytes wire = Encode(message);
        Bytes header(wire.begin(), wire.begin() + 4);
        Bytes res = {0x00, 0x01, 0x02, 0x03,};
        EXPECT_EQ(header, res);
        EXPECT_EQ(wire.size(), 4 + 66051u);
    }

    TEST(Encode, EmptyPayload)
    {
        Bytes wire = Encode({});
        Bytes res = {0x00, 0x00, 0x00, 0x00};
        EXPECT_EQ(wire, res);
    }

    TEST(Encode, EncodeToAppendsAfterExistingBytes)
    {
        Bytes out = ToBytes("xy");
        framing::EncodeTo(out, ToBytes("a"));
        framing::EncodeTo(out, ToBytes("bc"));

        Bytes expected = ToBytes("xy");
        Append(expected, Encode(ToBytes("a")));
        Append(expected, Encode(ToBytes("bc")));
        EXPECT_EQ(out, expected);
    }

    TEST(DecodeError, EveryValueHasAName)
    {
        EXPECT_FALSE(framing::ToString(DecodeError::None).empty());
        EXPECT_FALSE(framing::ToString(DecodeError::PayloadTooLarge).empty());
    }

    // ---------------------------------------------------------------------------------------
    // Decoders: every test runs against every type in DecoderTypes.
    // ---------------------------------------------------------------------------------------

    template <framing::FrameDecoder D>
    class FrameDecoderTest : public testing::Test {};

    struct DecoderName
    {
        template <typename D>
        static std::string GetName(int)
        {
            return std::string(D::kName);
        }
    };

    using DecoderTypes = testing::Types<framing::PushFrameDecoder, framing::PullFrameDecoder>;
    TYPED_TEST_SUITE(FrameDecoderTest, DecoderTypes, DecoderName);

    TYPED_TEST(FrameDecoderTest, RoundTripsOneFrame)
    {
        const Bytes payload = ToBytes("hello");
        TypeParam d;
        d.Feed(Encode(payload));

        auto frame = d.Next();
        ASSERT_TRUE(frame.has_value());
        EXPECT_EQ(*frame, payload);
        EXPECT_FALSE(d.Next().has_value());
    }

    TYPED_TEST(FrameDecoderTest, ZeroLengthPayloadRoundTrips)
    {
        TypeParam d;
        d.Feed(Encode({}));

        auto frame = d.Next();
        ASSERT_TRUE(frame.has_value()) << "an empty frame is a frame, not 'nothing yet'";
        EXPECT_TRUE(frame->empty());
        EXPECT_FALSE(d.Next().has_value());
    }

    TYPED_TEST(FrameDecoderTest, TwoFramesInOneFeedComeOutInOrder)
    {
        Bytes wire = Encode(ToBytes("first"));
        Append(wire, Encode(ToBytes("second")));

        TypeParam d;
        d.Feed(wire);

        auto frames = Drain(d);
        ASSERT_EQ(frames.size(), 2u);
        EXPECT_EQ(frames[0], ToBytes("first"));
        EXPECT_EQ(frames[1], ToBytes("second"));
    }

    TYPED_TEST(FrameDecoderTest, EmptyFeedChangesNothing)
    {
        TypeParam d;
        d.Feed({});
        EXPECT_FALSE(d.Next().has_value());
        EXPECT_EQ(d.Buffered(), 0u);
        EXPECT_EQ(d.Error(), DecodeError::None);
    }

    TYPED_TEST(FrameDecoderTest, FrameFedOneByteAtATimeAppearsOnlyAfterLastByte)
    {
        const Bytes payload = ToBytes("byte by byte");
        const Bytes wire = Encode(payload);
        const auto all = std::span<const std::uint8_t>(wire);

        TypeParam d;
        for (std::size_t i = 0; i + 1 < wire.size(); ++i)
        {
            d.Feed(all.subspan(i, 1));
            ASSERT_FALSE(d.Next().has_value()) << "frame emitted early, after byte " << i;
        }
        d.Feed(all.last(1));

        auto frame = d.Next();
        ASSERT_TRUE(frame.has_value());
        EXPECT_EQ(*frame, payload);
        EXPECT_FALSE(d.Next().has_value());
    }

    TYPED_TEST(FrameDecoderTest, HeaderSplitAcrossFeeds)
    {
        const Bytes payload = ToBytes("split header");
        const Bytes wire = Encode(payload);
        const auto all = std::span<const std::uint8_t>(wire);

        constexpr std::size_t kHeader = framing::kHeaderSize;
        for (std::size_t split = 1; split < kHeader; ++split)
        {
            SCOPED_TRACE(testing::Message() << "header split " << split << " + " << kHeader - split);
            TypeParam d;
            d.Feed(all.first(split));
            EXPECT_FALSE(d.Next().has_value());
            d.Feed(all.subspan(split, kHeader - split));  // header complete, payload still missing
            EXPECT_FALSE(d.Next().has_value());
            d.Feed(all.subspan(kHeader));

            auto frame = d.Next();
            ASSERT_TRUE(frame.has_value());
            EXPECT_EQ(*frame, payload);
        }
    }

    TYPED_TEST(FrameDecoderTest, LengthAboveMaxPayloadPoisonsDecoder)
    {
        constexpr std::size_t kMax = 16;
        // Only a header is fed: the error must be detected before any payload arrives.
        const Bytes oversized[] = {
            {0x00, 0x00, 0x00, 0x11},  // kMax + 1
            {0x80, 0x00, 0x00, 0x00},  // high bit set
            {0xFF, 0xFF, 0xFF, 0xFF},  // what `printf '\xff\xff\xff\xff' | nc` sends
        };
        for (const Bytes& header : oversized)
        {
            SCOPED_TRACE(testing::Message() << "first byte 0x" << std::hex << int(header[0]));
            TypeParam d(kMax);
            d.Feed(header);
            EXPECT_FALSE(d.Next().has_value());
            EXPECT_EQ(d.Error(), DecodeError::PayloadTooLarge);

            d.Feed(Encode(ToBytes("valid")));
            EXPECT_FALSE(d.Next().has_value()) << "poisoned decoder must not recover";
            EXPECT_EQ(d.Error(), DecodeError::PayloadTooLarge);
        }
    }

    TYPED_TEST(FrameDecoderTest, FramesBeforeBadHeaderAreStillReturned)
    {
        constexpr std::size_t kMax = 16;
        Bytes wire = Encode(ToBytes("first"));
        Append(wire, Encode(ToBytes("second")));
        Append(wire, Bytes{0xFF, 0xFF, 0xFF, 0xFF});
        Append(wire, Encode(ToBytes("after")));

        TypeParam d(kMax);
        d.Feed(wire);

        auto frames = Drain(d);
        ASSERT_EQ(frames.size(), 2u);
        EXPECT_EQ(frames[0], ToBytes("first"));
        EXPECT_EQ(frames[1], ToBytes("second"));
        EXPECT_EQ(d.Error(), DecodeError::PayloadTooLarge);
    }

    TYPED_TEST(FrameDecoderTest, LengthExactlyMaxPayloadIsAccepted)
    {
        constexpr std::size_t kMax = 16;
        const Bytes payload(kMax, 0xAB);
        TypeParam d(kMax);
        d.Feed(Encode(payload));

        auto frame = d.Next();
        ASSERT_TRUE(frame.has_value());
        EXPECT_EQ(*frame, payload);
        EXPECT_EQ(d.Error(), DecodeError::None);
    }

    TYPED_TEST(FrameDecoderTest, BufferedReturnsToZeroAfterAllFramesConsumed)
    {
        Bytes wire = Encode(ToBytes("a"));
        Append(wire, Encode(ToBytes("bc")));
        const Bytes partial = Encode(ToBytes("def"));

        TypeParam d;
        d.Feed(wire);
        d.Feed(std::span<const std::uint8_t>(partial).first(partial.size() - 1));
        EXPECT_EQ(Drain(d).size(), 2u);
        EXPECT_EQ(d.Buffered(), partial.size() - 1) << "the incomplete frame stays buffered";

        d.Feed(std::span<const std::uint8_t>(partial).last(1));
        EXPECT_EQ(Drain(d).size(), 1u);
        EXPECT_EQ(d.Buffered(), 0u);
    }

    // mt19937's output is identical on every platform, uniform_int_distribution's is not
    // (MSVC and libstdc++ differ), so plain modulo keeps a failing seed reproducible on both.
    std::size_t Below(std::mt19937& rng, std::size_t n)
    {
        return rng() % n;
    }

    template <framing::FrameDecoder D>
    void RunRandomChunking(std::uint32_t seed, bool drainAfterEveryFeed)
    {
        std::mt19937 rng(seed);

        std::vector<Bytes> sent;
        Bytes wire;
        for (int i = 0; i < 100; ++i)
        {
            Bytes payload(i % 10 == 0 ? 0 : Below(rng, 2048));
            for (auto& b : payload) b = static_cast<std::uint8_t>(rng());
            Append(wire, Encode(payload));
            sent.push_back(std::move(payload));
        }

        D d;
        std::vector<Bytes> received;
        const auto all = std::span<const std::uint8_t>(wire);
        for (std::size_t pos = 0; pos < wire.size();)
        {
            // Mostly tiny chunks so headers get split, some large ones so many frames arrive at once.
            const std::size_t want = Below(rng, 4) == 0 ? 1 + Below(rng, 4096) : 1 + Below(rng, 7);
            const std::size_t chunk = std::min(want, wire.size() - pos);
            d.Feed(all.subspan(pos, chunk));
            pos += chunk;
            if (drainAfterEveryFeed)
                for (auto& f : Drain(d)) received.push_back(std::move(f));
        }
        for (auto& f : Drain(d)) received.push_back(std::move(f));

        ASSERT_EQ(received.size(), sent.size());
        for (std::size_t i = 0; i < sent.size(); ++i)
            ASSERT_EQ(received[i], sent[i]) << "frame " << i;
        EXPECT_EQ(d.Buffered(), 0u);
        EXPECT_EQ(d.Error(), DecodeError::None);
    }

    TYPED_TEST(FrameDecoderTest, RandomChunkingPreservesFrames)
    {
        for (std::uint32_t seed : { 1u, 2u, 3u, 12345u })
        {
            for (bool drain : { true, false })
            {
                SCOPED_TRACE(testing::Message() << "seed " << seed << ", drain after every feed " << drain);
                RunRandomChunking<TypeParam>(seed, drain);
            }
        }
    }
}  // namespace
