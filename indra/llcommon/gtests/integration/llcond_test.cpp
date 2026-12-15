/**
 * @file   llcond_test.cpp
 * @author Nat Goodspeed
 * @date   2019-07-18
 * @brief  Test for llcond.
 *
 * $LicenseInfo:firstyear=2019&license=viewerlgpl$
 * Copyright (c) 2019, Linden Research, Inc.
 * $/LicenseInfo$
 */

// Precompiled header
#include "linden_common.h"
// associated header
#include "llcond.h"
// STL headers
// std headers
// external library headers
// other Linden headers
#include "support/llcommontest.h"
#include "llcoros.h"

class LLCondTest : public ::testing::Test
{
protected:
    LLScalarCond<int> cond{0};
};

TEST_F(LLCondTest, ImmediateGratification)
{
    cond.set_one(1);
    EXPECT_TRUE(cond.wait_for_equal(F32Milliseconds(1), 1)) << "wait_for_equal() failed";
    EXPECT_FALSE(cond.wait_for_unequal(F32Milliseconds(1), 1))
        << "wait_for_unequal() should have failed";
}

TEST_F(LLCondTest, SimpleTwoCoroutineTest)
{
    LLCoros::instance().launch(
        "test<2>",
        [this]()
        {
            // Lambda immediately entered -- control comes here first.
            EXPECT_EQ(cond.get(), 0);
            cond.set_all(1);
            cond.wait_equal(2);
            EXPECT_EQ(cond.get(), 2);
            cond.set_all(3);
        });
    // Main coroutine is resumed only when the lambda waits.
    EXPECT_EQ(cond.get(), 1);
    cond.set_all(2);
    cond.wait_equal(3);
}
