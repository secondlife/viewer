/**
 * @file llzerocode_test.cpp
 * @brief LLZeroCode test cases.
 *
 * $LicenseInfo:firstyear=2026&license=viewerlgpl$
 * Second Life Viewer Source Code
 * Copyright (C) 2010, Linden Research, Inc.
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation;
 * version 2.1 of the License only.
 *
 * This library is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
 * Lesser General Public License for more details.
 *
 * You should have received a copy of the GNU Lesser General Public
 * License along with this library; if not, write to the Free Software
 * Foundation, Inc., 51 Franklin Street, Fifth Floor, Boston, MA  02110-1301  USA
 *
 * Linden Research, Inc., 945 Battery Street, San Francisco, CA  94111  USA
 * $/LicenseInfo$
 */

#include "linden_common.h"

#include "support/llcommontest.h"

#include "llzerocode.h"

#include <cstring>
#include <vector>

namespace
{

// Builds header_size bytes of header (with header[0] == header0) followed by body.
std::vector<U8> makeBuffer(U32 header_size, U8 header0, const std::vector<U8>& body)
{
    std::vector<U8> buf(header_size, 0);
    if (header_size)
    {
        buf[0] = header0;
    }
    buf.insert(buf.end(), body.begin(), body.end());
    return buf;
}

// Runs src through encode() then decode(), and (when compression is expected to help)
// checks the round trip reproduces src exactly, including untouched header bits other
// than the zero-code flag. When compression is not expected to help, checks encode()
// refuses it.  Use as ASSERT_TRUE(roundTrip(...)): reports the first failed check.
::testing::AssertionResult roundTrip(const char* msg, U32 header_size, U8 header0,
                                     const std::vector<U8>& body, bool expect_compressed)
{
    std::vector<U8> src = makeBuffer(header_size, header0, body);
    std::vector<U8> enc(2 * src.size() + 16, 0xAA);

    S32 enc_size = LLZeroCode::encode(src.data(), (U32)src.size(),
                                       enc.data(), (U32)enc.size(), header_size);

    if (!expect_compressed)
    {
        if (!(enc_size < 0))
        {
            return ::testing::AssertionFailure()
                << msg << ": encode should refuse (no benefit) (returned " << enc_size << ")";
        }
        return ::testing::AssertionSuccess();
    }

    if (!(enc_size >= 0))
    {
        return ::testing::AssertionFailure() << msg << ": encode should succeed";
    }
    if (!((U32)enc_size < src.size()))
    {
        return ::testing::AssertionFailure()
            << msg << ": encoded size should be smaller (" << enc_size << " vs " << src.size() << ")";
    }
    if (!((enc[0] & LLZeroCode::FLAG) != 0))
    {
        return ::testing::AssertionFailure() << msg << ": FLAG should be set on encoded output";
    }
    if (header_size > 0)
    {
        U8 actual = (U8)(enc[0] & ~LLZeroCode::FLAG);
        U8 expected = (U8)(header0 & ~LLZeroCode::FLAG);
        if (actual != expected)
        {
            return ::testing::AssertionFailure()
                << msg << ": non-flag header bits preserved on encode (actual "
                << (U32)actual << ", expected " << (U32)expected << ")";
        }
    }

    std::vector<U8> dec(src.size() + 16, 0xBB);
    bool overflow = false;
    U32 dec_size = LLZeroCode::decode(enc.data(), (U32)enc_size,
                                       dec.data(), (U32)dec.size(), header_size, overflow);
    if (overflow)
    {
        return ::testing::AssertionFailure() << msg << ": decode should not overflow";
    }
    if (dec_size != (U32)src.size())
    {
        return ::testing::AssertionFailure()
            << msg << ": decoded size should match original (actual " << dec_size
            << ", expected " << src.size() << ")";
    }
    if (memcmp(dec.data(), src.data(), src.size()) != 0)
    {
        return ::testing::AssertionFailure() << msg << ": decoded bytes should match original";
    }
    return ::testing::AssertionSuccess();
}

} // namespace

// Basic mixed body; header carries an unrelated flag bit (0x40) that must survive untouched.
TEST(LLZeroCode, MixedBodyRoundTrip)
{
    ASSERT_TRUE(roundTrip("mixed body", 6, 0x40,
                          {0,0,0,5,0,0,0,0,0,0,7,8,9,0,0}, true));
}

// A body with no zero bytes at all cannot benefit from zero-coding.
TEST(LLZeroCode, NoZeroBytesNotCompressed)
{
    ASSERT_TRUE(roundTrip("no zero bytes", 1, 0x00, {1,2,3,4,5,6,7,8,9}, false));
}

// Isolated zero-byte runs of length 1 or 2 cost as much or more than they save
// (marker + terminator == 2 bytes), so encode must refuse them.
TEST(LLZeroCode, IsolatedShortZeroRunsNotCompressed)
{
    ASSERT_TRUE(roundTrip("isolated single zero", 1, 0x00, {5, 0}, false));
    ASSERT_TRUE(roundTrip("isolated double zero", 1, 0x00, {5, 0, 0, 9}, false));
}

// A long enough zero run followed by other data pays off.
TEST(LLZeroCode, LongZeroRunRoundTrip)
{
    std::vector<U8> body(20, 0);
    body.push_back(99);
    ASSERT_TRUE(roundTrip("long zero run", 1, 0x00, body, true));
}

// Wrap boundary: runs are split into chunks of at most 255 zero bytes each
// (encode never emits the doubled-0x00 wire form; see DecodeDoubledMarkerWrapFormat
// for that).
// A run only shrinks the packet once it is longer than 2 bytes.
TEST(LLZeroCode, WrapBoundaryWithTrailingByte)
{
    static const U32 lengths[] = {1, 2, 253, 254, 255, 256, 257, 300, 509, 510, 511, 1000};
    for (U32 n : lengths)
    {
        SCOPED_TRACE(n);
        std::vector<U8> body(n, 0);
        body.push_back(42); // trailing nonzero byte
        ASSERT_TRUE(roundTrip("wrap boundary (with trailing byte)", 1, 0x00, body, n > 2));
    }
}

// Same boundary check, but with the zero run flushed at end-of-buffer
// (no trailing nonzero byte to force the terminator write mid-loop).
TEST(LLZeroCode, WrapBoundaryEndOfBufferFlush)
{
    static const U32 lengths[] = {1, 2, 254, 255, 256, 300};
    for (U32 n : lengths)
    {
        SCOPED_TRACE(n);
        std::vector<U8> body(n, 0);
        ASSERT_TRUE(roundTrip("wrap boundary (end-of-buffer flush)", 1, 0x00, body, n > 2));
    }
}

// decode() must also accept the "0x00 0x00 N" doubled-marker wire format
// (worth +255 zero bytes per extra marker) for compatibility with any
// encoder other than this one's chunking strategy, even though encode()
// itself never emits it.
TEST(LLZeroCode, DecodeDoubledMarkerWrapFormat)
{
    // header (1 byte, FLAG set) + [0x00 marker][0x00 extra-wrap-marker][terminator=5]
    // decoded body length = 1 (marker) + 1 (extra marker) + 255 (memset) + (5 - 1) = 261
    std::vector<U8> encoded = {(U8)LLZeroCode::FLAG, 0x00, 0x00, 0x05};
    std::vector<U8> dec(1024, 0xDD);
    bool overflow = false;
    U32 dec_size = LLZeroCode::decode(encoded.data(), (U32)encoded.size(),
                                       dec.data(), (U32)dec.size(), 1, overflow);
    ASSERT_FALSE(overflow) << "wrap format: no overflow";
    ASSERT_EQ(dec_size, (U32)262) << "wrap format: decoded size";
    ASSERT_EQ(dec[0], (U8)0x00) << "wrap format: FLAG cleared on header";
    for (U32 i = 1; i < dec_size; ++i)
    {
        ASSERT_EQ(dec[i], (U8)0) << "wrap format: decoded byte is zero (index " << i << ")";
    }
}

// decode() is a no-op (returns 0, does not touch dst) when FLAG is not set.
TEST(LLZeroCode, DecodeNotZeroCodedIsNoOp)
{
    std::vector<U8> src = makeBuffer(6, 0x00, {1,2,3,0,0,0});
    std::vector<U8> dec(64, 0xCC);
    bool overflow = false;
    U32 dec_size = LLZeroCode::decode(src.data(), (U32)src.size(),
                                       dec.data(), (U32)dec.size(), 6, overflow);
    ASSERT_EQ(dec_size, (U32)0) << "not zero-coded: decode returns 0";
    EXPECT_FALSE(overflow) << "not zero-coded: no overflow";
}

// encode() refuses to write into an undersized destination buffer.
TEST(LLZeroCode, EncodeRejectsUndersizedDestination)
{
    std::vector<U8> body(50, 0);
    std::vector<U8> src = makeBuffer(1, 0, body);
    std::vector<U8> enc(src.size(), 0); // smaller than the required 2 * src_size
    S32 r = LLZeroCode::encode(src.data(), (U32)src.size(), enc.data(), (U32)enc.size(), 1);
    EXPECT_LT(r, 0) << "encode: capacity guard rejects undersized dst";
}

// decode() reports overflow (rather than writing out of bounds) when dst is too small,
// whether the destination is smaller than a single byte's worth of headroom...
TEST(LLZeroCode, DecodeOverflowMinimalCapacity)
{
    std::vector<U8> body(500, 0);
    std::vector<U8> src = makeBuffer(1, 0, body);
    std::vector<U8> enc(2 * src.size() + 16, 0);
    S32 enc_size = LLZeroCode::encode(src.data(), (U32)src.size(), enc.data(), (U32)enc.size(), 1);
    ASSERT_GE(enc_size, 0) << "decode overflow setup: encode succeeded";

    std::vector<U8> dec(1, 0); // capacity == header_size exactly
    bool overflow = false;
    U32 dec_size = LLZeroCode::decode(enc.data(), (U32)enc_size,
                                       dec.data(), (U32)dec.size(), 1, overflow);
    ASSERT_TRUE(overflow) << "decode overflow (minimal capacity): overflow flagged";
    EXPECT_LE(dec_size, dec.size()) << "decode overflow (minimal capacity): size bounded by capacity";
}

// ...or comfortably larger than 256 bytes but still short of the true decoded size.
TEST(LLZeroCode, DecodeOverflowInsufficientCapacity)
{
    std::vector<U8> body(500, 0);
    std::vector<U8> src = makeBuffer(1, 0, body);
    std::vector<U8> enc(2 * src.size() + 16, 0);
    S32 enc_size = LLZeroCode::encode(src.data(), (U32)src.size(), enc.data(), (U32)enc.size(), 1);
    ASSERT_GE(enc_size, 0) << "decode overflow setup: encode succeeded";

    std::vector<U8> dec(300, 0); // > 256, but less than the true decoded size (~501)
    bool overflow = false;
    U32 dec_size = LLZeroCode::decode(enc.data(), (U32)enc_size,
                                       dec.data(), (U32)dec.size(), 1, overflow);
    ASSERT_TRUE(overflow) << "decode overflow (insufficient capacity): overflow flagged";
    EXPECT_LE(dec_size, dec.size()) << "decode overflow (insufficient capacity): size bounded by capacity";
}

// A pathological alternating zero/non-zero pattern grows under zero-coding
// (every isolated zero costs 2 output bytes for 1 input byte), so encode
// must refuse it and leave the original buffer in use.
TEST(LLZeroCode, AlternatingPatternNotCompressed)
{
    std::vector<U8> body;
    for (int i = 0; i < 200; ++i)
    {
        body.push_back(0);
        body.push_back((U8)(i + 1));
    }
    ASSERT_TRUE(roundTrip("alternating pattern", 1, 0x00, body, false));
}
