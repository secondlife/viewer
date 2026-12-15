/**
 * @file   apply_test.cpp
 * @author Nat Goodspeed
 * @date   2022-12-19
 * @brief  Test for apply.
 *
 * $LicenseInfo:firstyear=2022&license=viewerlgpl$
 * Copyright (c) 2022, Linden Research, Inc.
 * $/LicenseInfo$
 */

// Precompiled header
#include "linden_common.h"
// associated header
#include "apply.h"
// STL headers
// std headers
// external library headers
// other Linden headers
#include "llsd.h"
#include "llsdutil.h"
#include "support/llcommontest.h"
#include <array>
#include <string>
#include <vector>

namespace statics
{
    /*------------------------------ data ------------------------------*/
    // Although we're using types from the LLSD namespace, we're not
    // constructing LLSD values, but rather instances of the C++ types
    // supported by LLSD.
    static LLSD::Boolean b{true};
    static LLSD::Integer i{17};
    static LLSD::Real    f{3.14};
    static LLSD::String  s{ "hello" };
    static LLSD::UUID    uu{ "baadf00d-dead-beef-baad-feedb0ef" };
    static LLSD::Date    dt{ "2022-12-19" };
    static LLSD::URI     uri{ "http://secondlife.com" };
    static LLSD::Binary  bin{ 0x01, 0x02, 0x03, 0x04, 0x05 };

    static std::vector<LLSD::String> quick
    {
        "The", "quick", "brown", "fox", "etc."
    };

    static std::array<int, 5> fibs
    {
        0, 1, 1, 2, 3
    };

    // ensure that apply() actually reaches the target method --
    // lack of EXPECT_EQ() failure could be due to no-op apply()
    bool called{ false };
    // capture calls from collect()
    std::vector<std::string> collected;

    /*------------------------- test functions -------------------------*/
    void various(LLSD::Boolean b, LLSD::Integer i, LLSD::Real f, const LLSD::String& s,
                 const LLSD::UUID& uu, const LLSD::Date& dt,
                 const LLSD::URI& uri, const LLSD::Binary& bin)
    {
        called = true;
        EXPECT_EQ(b,   statics::b)   << "b mismatch";
        EXPECT_EQ(i,   statics::i)   << "i mismatch";
        EXPECT_EQ(f,   statics::f)   << "f mismatch";
        EXPECT_EQ(s,   statics::s)   << "s mismatch";
        EXPECT_EQ(uu,  statics::uu)  << "uu mismatch";
        EXPECT_EQ(dt,  statics::dt)  << "dt mismatch";
        EXPECT_EQ(uri.asString(), statics::uri.asString()) << "uri mismatch";
        EXPECT_EQ(bin, statics::bin) << "bin mismatch";
    }

    void strings(std::string s0, std::string s1, std::string s2, std::string s3, std::string s4)
    {
        called = true;
        EXPECT_EQ(s0, statics::quick[0]) << "s0 mismatch";
        EXPECT_EQ(s1, statics::quick[1]) << "s1 mismatch";
        EXPECT_EQ(s2, statics::quick[2]) << "s2 mismatch";
        EXPECT_EQ(s3, statics::quick[3]) << "s3 mismatch";
        EXPECT_EQ(s4, statics::quick[4]) << "s4 mismatch";
    }

    void ints(int i0, int i1, int i2, int i3, int i4)
    {
        called = true;
        EXPECT_EQ(i0, statics::fibs[0]) << "i0 mismatch";
        EXPECT_EQ(i1, statics::fibs[1]) << "i1 mismatch";
        EXPECT_EQ(i2, statics::fibs[2]) << "i2 mismatch";
        EXPECT_EQ(i3, statics::fibs[3]) << "i3 mismatch";
        EXPECT_EQ(i4, statics::fibs[4]) << "i4 mismatch";
    }

    void sdfunc(const LLSD& sd)
    {
        called = true;
        EXPECT_EQ(sd.asInteger(), statics::i) << "sd mismatch";
    }

    void intfunc(int i)
    {
        called = true;
        EXPECT_EQ(i, statics::i) << "i mismatch";
    }

    void voidfunc()
    {
        called = true;
    }

    // recursion tail
    void collect()
    {
        called = true;
    }

    // collect(arbitrary)
    template <typename... ARGS>
    void collect(const std::string& first, ARGS&&... rest)
    {
        statics::collected.push_back(first);
        collect(std::forward<ARGS>(rest)...);
    }
} // namespace statics

class Apply : public ::testing::Test
{
protected:
    Apply()
    {
        // reset called before each test
        statics::called = false;
        statics::collected.clear();
    }
};

TEST_F(Apply, Tuple)
{
    LL::apply(statics::various,
              std::make_tuple(statics::b, statics::i, statics::f, statics::s,
                              statics::uu, statics::dt, statics::uri, statics::bin));
    EXPECT_TRUE(statics::called) << "apply(tuple) failed";
}

TEST_F(Apply, Array)
{
    LL::apply(statics::ints, statics::fibs);
    EXPECT_TRUE(statics::called) << "apply(array) failed";
}

TEST_F(Apply, Vector)
{
    LL::apply(statics::strings, statics::quick);
    EXPECT_TRUE(statics::called) << "apply(vector) failed";
}

// The various apply(LLSD) tests exercise only the success cases because
// the failure cases trigger assert() fail, which is hard to catch.
TEST_F(Apply, EmptyLLSD)
{
    LL::apply(statics::voidfunc, LLSD());
    EXPECT_TRUE(statics::called) << "apply(LLSD()) failed";
}

TEST_F(Apply, IntFuncLLSDScalar)
{
    LL::apply(statics::intfunc, LLSD(statics::i));
    EXPECT_TRUE(statics::called) << "apply(fn(int), LLSD scalar) failed";
}

TEST_F(Apply, LLSDFuncLLSDScalar)
{
    // This test verifies that LLSDParam<LLSD> doesn't send the compiler
    // into infinite recursion when the target is itself LLSD.
    LL::apply(statics::sdfunc, LLSD(statics::i));
    EXPECT_TRUE(statics::called) << "apply(fn(LLSD), LLSD scalar) failed";
}

TEST_F(Apply, LLSDArray)
{
    LL::apply(statics::various,
              llsd::array(statics::b, statics::i, statics::f, statics::s,
                          statics::uu, statics::dt, statics::uri, statics::bin));
    EXPECT_TRUE(statics::called) << "apply(LLSD array) failed";
}

TEST_F(Apply, VAPPLY)
{
    // Make a std::array<std::string> from statics::quick. We can't call a
    // variadic function with a data structure of dynamic length.
    std::array<std::string, 5> strray;
    for (size_t i = 0; i < strray.size(); ++i)
        strray[i] = statics::quick[i];
    // This doesn't work: the compiler doesn't know which overload of
    // collect() to pass to LL::apply().
    // LL::apply(statics::collect, strray);
    // That's what VAPPLY() is for.
    VAPPLY(statics::collect, strray);
    ASSERT_TRUE(statics::called) << "VAPPLY() failed";
    EXPECT_EQ(statics::collected, statics::quick) << "collected mismatch";
}
