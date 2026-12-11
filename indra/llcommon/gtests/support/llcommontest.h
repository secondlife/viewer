/**
 * @file   llcommontest.h
 * @brief  GoogleTest helpers for tests that use llcommon.
 *
 * Tests linking llcommon_gtest_support get llcommon_test_environment.cpp,
 * which sets llcommon up the way the old tut harness (indra/test/test.cpp)
 * did: APR, LLError (LL_ERRS fails the test), the master LLTrace recorder,
 * and log messages captured per test and printed only if the test fails.
 *
 * $LicenseInfo:firstyear=2026&license=viewerlgpl$
 * Second Life Viewer Source Code
 * Copyright (C) 2026, Linden Research, Inc.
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

#ifndef LL_LLCOMMONTEST_H
#define LL_LLCOMMONTEST_H

#include "llgtest.h"

#include "is_approx_equal_fraction.h"
#include "llsd.h"

#include <cmath>
#include <cstring>
#include <stdexcept>
#include <string>

namespace llgtest
{

// Thrown to end a test from a helper that can't use ASSERT_*/FAIL() (which
// only return from the function they're in), such as an LLError fatal
// function, a log search that came up empty or a Sync that timed out.
// GoogleTest reports an exception escaping a test body as a failure, with
// this message.
struct TestFailure : public std::runtime_error
{
    using std::runtime_error::runtime_error;
};

[[noreturn]] inline void fail(const std::string& message)
{
    throw TestFailure(message);
}

// Compares LLSD values structurally, as tut's ensure_equals(LLSD) did: same
// type, and same contents, recursively.  On a mismatch the message names the
// path to the first difference, e.g. "[\"key\"][2] integer".  Use through
// EXPECT_LLSD_EQ / ASSERT_LLSD_EQ.
::testing::AssertionResult LLSDEqual(const char* actual_expr, const char* expected_expr,
                                     const LLSD& actual, const LLSD& expected);

// is_approx_equal_fraction() as a GoogleTest predicate formatter: true if
// actual and expected agree in all but the low 'frac_bits' fraction bits.
template <typename T>
::testing::AssertionResult ApproxEqualFraction(const char* actual_expr, const char* expected_expr,
                                               const char* /*bits_expr*/,
                                               T actual, T expected, U32 frac_bits)
{
    if (is_approx_equal_fraction(actual, expected, frac_bits))
    {
        return ::testing::AssertionSuccess();
    }
    return ::testing::AssertionFailure()
        << actual_expr << " is " << actual << ", not approximately "
        << expected_expr << " = " << expected << " (to " << frac_bits << " fraction bits)";
}

// True if the 'actual_len' bytes at 'actual' are the 'expected_len' bytes at
// 'expected'.
inline ::testing::AssertionResult MemoryMatches(const void* actual, size_t actual_len,
                                                const void* expected, size_t expected_len)
{
    if (actual_len != expected_len)
    {
        return ::testing::AssertionFailure()
            << "length " << actual_len << " != expected " << expected_len;
    }
    if (std::memcmp(actual, expected, actual_len) != 0)
    {
        return ::testing::AssertionFailure() << "contents differ";
    }
    return ::testing::AssertionSuccess();
}

} // namespace llgtest

#define EXPECT_LLSD_EQ(actual, expected) EXPECT_PRED_FORMAT2(::llgtest::LLSDEqual, actual, expected)
#define ASSERT_LLSD_EQ(actual, expected) ASSERT_PRED_FORMAT2(::llgtest::LLSDEqual, actual, expected)

#define EXPECT_APPROX_FRACTION(actual, expected, frac_bits) \
    EXPECT_PRED_FORMAT3(::llgtest::ApproxEqualFraction, actual, expected, frac_bits)
#define ASSERT_APPROX_FRACTION(actual, expected, frac_bits) \
    ASSERT_PRED_FORMAT3(::llgtest::ApproxEqualFraction, actual, expected, frac_bits)

// For string checks use GoogleMock's matchers, which say what they wanted:
//   EXPECT_THAT(str, ::testing::HasSubstr("x"));        // ensure_contains
//   EXPECT_THAT(str, ::testing::Not(::testing::HasSubstr("x")));
//   EXPECT_THAT(str, ::testing::StartsWith("x"));       // ensure_starts_with
//   EXPECT_THAT(str, ::testing::EndsWith("x"));         // ensure_ends_with
// and EXPECT_NEAR(actual, expected, delta) for ensure_approximately_equals_range.

#endif // LL_LLCOMMONTEST_H
