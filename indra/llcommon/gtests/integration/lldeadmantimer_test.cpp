/**
 * @file lldeadmantimer_test.cpp
 * @brief Tests for the LLDeadmanTimer class.
 *
 * $LicenseInfo:firstyear=2013&license=viewerlgpl$
 * Second Life Viewer Source Code
 * Copyright (C) 2013, Linden Research, Inc.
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

#include "../lldeadmantimer.h"
#include "../llsd.h"
#include "../lltimer.h"

#include "support/llcommontest.h"

// Convert between floating point time deltas and U64 time deltas.
// Reflects an implementation detail inside lldeadmantimer.cpp

static LLDeadmanTimer::time_type float_time_to_u64(F64 delta)
{
    return LLDeadmanTimer::time_type(delta * get_timer_info().mClockFrequency);
}

static F64 u64_time_to_float(LLDeadmanTimer::time_type delta)
{
    return delta * get_timer_info().mClockFrequencyInv;
}


class LLDeadmanTimerTest : public ::testing::Test
{
protected:
    LLDeadmanTimerTest()
        {
            // LLTimer internals updating
            get_timer_info().update();
        }
};

// Basic construction test and isExpired() call
TEST_F(LLDeadmanTimerTest, ConstructAndIsExpired)
{
    {
        // Without cpu metrics
        F64 started(42.0), stopped(97.0);
        U64 count(U64L(8));
        LLDeadmanTimer timer(10.0, false);

        ASSERT_EQ(timer.isExpired(0, started, stopped, count), false) << "WOCM isExpired() returns false after ctor()";
        ASSERT_APPROX_FRACTION(started, F64(42.0), 2) << "WOCM t1 - isExpired() does not modify started";
        ASSERT_APPROX_FRACTION(stopped, F64(97.0), 2) << "WOCM t1 - isExpired() does not modify stopped";
        ASSERT_EQ(count, U64L(8)) << "WOCM t1 - isExpired() does not modify count";
    }

    {
        // With cpu metrics
        F64 started(42.0), stopped(97.0);
        U64 count(U64L(8)), user_cpu(29000), sys_cpu(57000);
        LLDeadmanTimer timer(10.0, true);

        ASSERT_EQ(timer.isExpired(0, started, stopped, count, user_cpu, sys_cpu), false) << "WCM isExpired() returns false after ctor()";
        ASSERT_APPROX_FRACTION(started, F64(42.0), 2) << "WCM t1 - isExpired() does not modify started";
        ASSERT_APPROX_FRACTION(stopped, F64(97.0), 2) << "WCM t1 - isExpired() does not modify stopped";
        ASSERT_EQ(count, U64L(8)) << "WCM t1 - isExpired() does not modify count";
        ASSERT_EQ(user_cpu, U64L(29000)) << "WCM t1 - isExpired() does not modify user_cpu";
        ASSERT_EQ(sys_cpu, U64L(57000)) << "WCM t1 - isExpired() does not modify sys_cpu";
    }
}


// Construct with zero horizon - not useful generally but will be useful in testing
TEST_F(LLDeadmanTimerTest, ZeroHorizonConstruct)
{
    {
        // Without cpu metrics
        F64 started(42.0), stopped(97.0);
        U64 count(U64L(8));
        LLDeadmanTimer timer(0.0, false);           // Zero is pre-expired

        ASSERT_EQ(timer.isExpired(0, started, stopped, count), false)
            << "WOCM isExpired() still returns false with 0.0 time ctor()";
    }

    {
        // With cpu metrics
        F64 started(42.0), stopped(97.0);
        U64 count(U64L(8)), user_cpu(29000), sys_cpu(57000);
        LLDeadmanTimer timer(0.0, true);            // Zero is pre-expired

        ASSERT_EQ(timer.isExpired(0, started, stopped, count, user_cpu, sys_cpu), false)
            << "WCM isExpired() still returns false with 0.0 time ctor()";
    }
}


// "pre-expired" timer - starting a timer with a 0.0 horizon will result in
// expiration on first test.
TEST_F(LLDeadmanTimerTest, PreExpiredTimer)
{
    {
        // Without cpu metrics
        F64 started(42.0), stopped(97.0);
        U64 count(U64L(8));
        LLDeadmanTimer timer(0.0, false);

        timer.start(0);
        ASSERT_EQ(timer.isExpired(0, started, stopped, count), true)
            << "WOCM isExpired() returns true with 0.0 horizon time";
        EXPECT_APPROX_FRACTION(started, stopped, 8) << "WOCM expired timer with no bell ringing has stopped == started";
    }
    {
        // With cpu metrics
        F64 started(42.0), stopped(97.0);
        U64 count(U64L(8)), user_cpu(29000), sys_cpu(57000);
        LLDeadmanTimer timer(0.0, true);

        timer.start(0);
        ASSERT_EQ(timer.isExpired(0, started, stopped, count, user_cpu, sys_cpu), true)
            << "WCM isExpired() returns true with 0.0 horizon time";
        EXPECT_APPROX_FRACTION(started, stopped, 8) << "WCM expired timer with no bell ringing has stopped == started";
    }
}


// "pre-expired" timer - bell rings are ignored as we're already expired.
TEST_F(LLDeadmanTimerTest, PreExpiredIgnoresBellRings)
{
    {
        // Without cpu metrics
        F64 started(42.0), stopped(97.0);
        U64 count(U64L(8));
        LLDeadmanTimer timer(0.0, false);

        timer.start(0);
        timer.ringBell(LLDeadmanTimer::getNow() + float_time_to_u64(1000.0), 1);
        ASSERT_EQ(timer.isExpired(0, started, stopped, count), true)
            << "WOCM isExpired() returns true with 0.0 horizon time after bell ring";
        EXPECT_APPROX_FRACTION(started, stopped, 8) << "WOCM ringBell has no impact on expired timer leaving stopped == started";
    }
    {
        // With cpu metrics
        F64 started(42.0), stopped(97.0);
        U64 count(U64L(8)), user_cpu(29000), sys_cpu(57000);
        LLDeadmanTimer timer(0.0, true);

        timer.start(0);
        timer.ringBell(LLDeadmanTimer::getNow() + float_time_to_u64(1000.0), 1);
        ASSERT_EQ(timer.isExpired(0, started, stopped, count, user_cpu, sys_cpu), true)
            << "WCM isExpired() returns true with 0.0 horizon time after bell ring";
        EXPECT_APPROX_FRACTION(started, stopped, 8) << "WCM ringBell has no impact on expired timer leaving stopped == started";
    }
}


// start(0) test - unexpired timer reports unexpired
TEST_F(LLDeadmanTimerTest, StartZeroUnexpired)
{
    {
        // Without cpu metrics
        F64 started(42.0), stopped(97.0);
        U64 count(U64L(8));
        LLDeadmanTimer timer(10.0, false);

        timer.start(0);
        ASSERT_EQ(timer.isExpired(0, started, stopped, count), false)
            << "WOCM isExpired() returns false after starting with 10.0 horizon time";
        ASSERT_APPROX_FRACTION(started, F64(42.0), 2) << "WOCM t5 - isExpired() does not modify started";
        ASSERT_APPROX_FRACTION(stopped, F64(97.0), 2) << "WOCM t5 - isExpired() does not modify stopped";
        ASSERT_EQ(count, U64L(8)) << "WOCM t5 - isExpired() does not modify count";
    }
    {
        // With cpu metrics
        F64 started(42.0), stopped(97.0);
        U64 count(U64L(8)), user_cpu(29000), sys_cpu(57000);
        LLDeadmanTimer timer(10.0, true);

        timer.start(0);
        ASSERT_EQ(timer.isExpired(0, started, stopped, count, user_cpu, sys_cpu), false)
            << "WCM isExpired() returns false after starting with 10.0 horizon time";
        ASSERT_APPROX_FRACTION(started, F64(42.0), 2) << "WCM t5 - isExpired() does not modify started";
        ASSERT_APPROX_FRACTION(stopped, F64(97.0), 2) << "WCM t5 - isExpired() does not modify stopped";
        ASSERT_EQ(count, U64L(8)) << "WCM t5 - isExpired() does not modify count";
        ASSERT_EQ(user_cpu, U64L(29000)) << "WCM t5 - isExpired() does not modify user_cpu";
        ASSERT_EQ(sys_cpu, U64L(57000)) << "WCM t5 - isExpired() does not modify sys_cpu";
    }
}


// start() test - start in the past but not beyond 1 horizon
TEST_F(LLDeadmanTimerTest, StartInPastWithinHorizon)
{
    {
        // Without cpu metrics
        F64 started(42.0), stopped(97.0);
        U64 count(U64L(8));
        LLDeadmanTimer timer(10.0, false);

        // Would like to do subtraction on current time but can't because
        // the implementation on Windows is zero-based.  We wrap around
        // the backside resulting in a large U64 number.

        LLDeadmanTimer::time_type the_past(LLDeadmanTimer::getNow());
        LLDeadmanTimer::time_type now(the_past + float_time_to_u64(5.0));
        timer.start(the_past);
        ASSERT_EQ(timer.isExpired(now, started, stopped, count), false)
            << "WOCM t6 - isExpired() returns false with 10.0 horizon time starting 5.0 in past";
        ASSERT_APPROX_FRACTION(started, F64(42.0), 2) << "WOCM t6 - isExpired() does not modify started";
        ASSERT_APPROX_FRACTION(stopped, F64(97.0), 2) << "WOCM t6 - isExpired() does not modify stopped";
        ASSERT_EQ(count, U64L(8)) << "WOCM t6 - isExpired() does not modify count";
    }
    {
        // With cpu metrics
        F64 started(42.0), stopped(97.0);
        U64 count(U64L(8)), user_cpu(29000), sys_cpu(57000);
        LLDeadmanTimer timer(10.0, true);

        // Would like to do subtraction on current time but can't because
        // the implementation on Windows is zero-based.  We wrap around
        // the backside resulting in a large U64 number.

        LLDeadmanTimer::time_type the_past(LLDeadmanTimer::getNow());
        LLDeadmanTimer::time_type now(the_past + float_time_to_u64(5.0));
        timer.start(the_past);
        ASSERT_EQ(timer.isExpired(now, started, stopped, count, user_cpu, sys_cpu), false)
            << "WCM t6 - isExpired() returns false with 10.0 horizon time starting 5.0 in past";
        ASSERT_APPROX_FRACTION(started, F64(42.0), 2) << "WCM t6 - isExpired() does not modify started";
        ASSERT_APPROX_FRACTION(stopped, F64(97.0), 2) << "WCM t6 - isExpired() does not modify stopped";
        ASSERT_EQ(count, U64L(8)) << "t6 - isExpired() does not modify count";
        ASSERT_EQ(user_cpu, U64L(29000)) << "WCM t6 - isExpired() does not modify user_cpu";
        ASSERT_EQ(sys_cpu, U64L(57000)) << "WCM t6 - isExpired() does not modify sys_cpu";
    }
}


// start() test - start in the past but well beyond 1 horizon
TEST_F(LLDeadmanTimerTest, StartInPastBeyondHorizon)
{
    {
        // Without cpu metrics
        F64 started(42.0), stopped(97.0);
        U64 count(U64L(8));
        LLDeadmanTimer timer(10.0, false);

        // Would like to do subtraction on current time but can't because
        // the implementation on Windows is zero-based.  We wrap around
        // the backside resulting in a large U64 number.

        LLDeadmanTimer::time_type the_past(LLDeadmanTimer::getNow());
        LLDeadmanTimer::time_type now(the_past + float_time_to_u64(20.0));
        timer.start(the_past);
        ASSERT_EQ(timer.isExpired(now,started, stopped, count), true)
            << "WOCM t7 - isExpired() returns true with 10.0 horizon time starting 20.0 in past";
        EXPECT_APPROX_FRACTION(started, stopped, 8) << "WOCM t7 - starting before horizon still gives equal started / stopped";
    }
    {
        // With cpu metrics
        F64 started(42.0), stopped(97.0);
        U64 count(U64L(8)), user_cpu(29000), sys_cpu(57000);
        LLDeadmanTimer timer(10.0, true);

        // Would like to do subtraction on current time but can't because
        // the implementation on Windows is zero-based.  We wrap around
        // the backside resulting in a large U64 number.

        LLDeadmanTimer::time_type the_past(LLDeadmanTimer::getNow());
        LLDeadmanTimer::time_type now(the_past + float_time_to_u64(20.0));
        timer.start(the_past);
        ASSERT_EQ(timer.isExpired(now,started, stopped, count, user_cpu, sys_cpu), true)
            << "WCM t7 - isExpired() returns true with 10.0 horizon time starting 20.0 in past";
        EXPECT_APPROX_FRACTION(started, stopped, 8) << "WOCM t7 - starting before horizon still gives equal started / stopped";
    }
}


// isExpired() test - results are read-once.  Probes after first true are false.
TEST_F(LLDeadmanTimerTest, IsExpiredReadOnce)
{
    {
        // Without cpu metrics
        F64 started(42.0), stopped(97.0);
        U64 count(U64L(8));
        LLDeadmanTimer timer(10.0, false);

        // Would like to do subtraction on current time but can't because
        // the implementation on Windows is zero-based.  We wrap around
        // the backside resulting in a large U64 number.

        LLDeadmanTimer::time_type the_past(LLDeadmanTimer::getNow());
        LLDeadmanTimer::time_type now(the_past + float_time_to_u64(20.0));
        timer.start(the_past);
        ASSERT_EQ(timer.isExpired(now, started, stopped, count), true)
            << "WOCM t8 - isExpired() returns true with 10.0 horizon time starting 20.0 in past";

        started = 42.0;
        stopped = 97.0;
        count = U64L(8);
        ASSERT_EQ(timer.isExpired(now, started, stopped, count), false)
            << "WOCM t8 - second isExpired() returns false after true";
        ASSERT_APPROX_FRACTION(started, F64(42.0), 2) << "WOCM t8 - 2nd isExpired() does not modify started";
        ASSERT_APPROX_FRACTION(stopped, F64(97.0), 2) << "WOCM t8 - 2nd isExpired() does not modify stopped";
        ASSERT_EQ(count, U64L(8)) << "WOCM t8 - 2nd isExpired() does not modify count";
    }
    {
        // With cpu metrics
        F64 started(42.0), stopped(97.0);
        U64 count(U64L(8)), user_cpu(29000), sys_cpu(57000);
        LLDeadmanTimer timer(10.0, true);

        // Would like to do subtraction on current time but can't because
        // the implementation on Windows is zero-based.  We wrap around
        // the backside resulting in a large U64 number.

        LLDeadmanTimer::time_type the_past(LLDeadmanTimer::getNow());
        LLDeadmanTimer::time_type now(the_past + float_time_to_u64(20.0));
        timer.start(the_past);
        ASSERT_EQ(timer.isExpired(now, started, stopped, count, user_cpu, sys_cpu), true)
            << "WCM t8 - isExpired() returns true with 10.0 horizon time starting 20.0 in past";

        started = 42.0;
        stopped = 97.0;
        count = U64L(8);
        user_cpu = 29000;
        sys_cpu = 57000;
        ASSERT_EQ(timer.isExpired(now, started, stopped, count), false)
            << "WCM t8 - second isExpired() returns false after true";
        ASSERT_APPROX_FRACTION(started, F64(42.0), 2) << "WCM t8 - 2nd isExpired() does not modify started";
        ASSERT_APPROX_FRACTION(stopped, F64(97.0), 2) << "WCM t8 - 2nd isExpired() does not modify stopped";
        ASSERT_EQ(count, U64L(8)) << "WCM t8 - 2nd isExpired() does not modify count";
        ASSERT_EQ(user_cpu, U64L(29000)) << "WCM t8 - 2nd isExpired() does not modify user_cpu";
        ASSERT_EQ(sys_cpu, U64L(57000)) << "WCM t8 - 2nd isExpired() does not modify sys_cpu";
    }
}


// ringBell() test - see that we can keep a timer from expiring
TEST_F(LLDeadmanTimerTest, RingBellKeepsTimerAlive)
{
    {
        // Without cpu metrics
        F64 started(42.0), stopped(97.0);
        U64 count(U64L(8));
        LLDeadmanTimer timer(5.0, false);

        LLDeadmanTimer::time_type now(LLDeadmanTimer::getNow());
        F64 real_start(u64_time_to_float(now));
        timer.start(0);

        now += float_time_to_u64(1.0);
        timer.ringBell(now, 1);
        now += float_time_to_u64(1.0);
        timer.ringBell(now, 1);
        now += float_time_to_u64(1.0);
        timer.ringBell(now, 1);
        now += float_time_to_u64(1.0);
        timer.ringBell(now, 1);
        now += float_time_to_u64(1.0);
        timer.ringBell(now, 1);
        now += float_time_to_u64(1.0);
        timer.ringBell(now, 1);
        now += float_time_to_u64(1.0);
        timer.ringBell(now, 1);
        now += float_time_to_u64(1.0);
        timer.ringBell(now, 1);
        now += float_time_to_u64(1.0);
        timer.ringBell(now, 1);
        now += float_time_to_u64(1.0);
        timer.ringBell(now, 1);
        ASSERT_EQ(timer.isExpired(now, started, stopped, count), false)
            << "WOCM t9 - 5.0 horizon timer has not timed out after 10 1-second bell rings";
        F64 last_good_ring(u64_time_to_float(now));

        // Jump forward and expire
        now += float_time_to_u64(10.0);
        ASSERT_EQ(timer.isExpired(now, started, stopped, count), true)
            << "WOCM t9 - 5.0 horizon timer expires on 10-second jump";
        EXPECT_APPROX_FRACTION(started, real_start, 4) << "WOCM t9 - started matches start() time";
        EXPECT_APPROX_FRACTION(stopped, last_good_ring, 4) << "WOCM t9 - stopped matches last ringBell() time";
        EXPECT_EQ(count, U64L(10)) << "WOCM t9 - 10 good ringBell()s";
        ASSERT_EQ(timer.isExpired(now, started, stopped, count), false) << "WOCM t9 - single read only";
    }
    {
        // With cpu metrics
        F64 started(42.0), stopped(97.0);
        U64 count(U64L(8)), user_cpu(29000), sys_cpu(57000);
        LLDeadmanTimer timer(5.0, true);

        LLDeadmanTimer::time_type now(LLDeadmanTimer::getNow());
        F64 real_start(u64_time_to_float(now));
        timer.start(0);

        now += float_time_to_u64(1.0);
        timer.ringBell(now, 1);
        now += float_time_to_u64(1.0);
        timer.ringBell(now, 1);
        now += float_time_to_u64(1.0);
        timer.ringBell(now, 1);
        now += float_time_to_u64(1.0);
        timer.ringBell(now, 1);
        now += float_time_to_u64(1.0);
        timer.ringBell(now, 1);
        now += float_time_to_u64(1.0);
        timer.ringBell(now, 1);
        now += float_time_to_u64(1.0);
        timer.ringBell(now, 1);
        now += float_time_to_u64(1.0);
        timer.ringBell(now, 1);
        now += float_time_to_u64(1.0);
        timer.ringBell(now, 1);
        now += float_time_to_u64(1.0);
        timer.ringBell(now, 1);
        ASSERT_EQ(timer.isExpired(now, started, stopped, count, user_cpu, sys_cpu), false)
            << "WCM t9 - 5.0 horizon timer has not timed out after 10 1-second bell rings";
        F64 last_good_ring(u64_time_to_float(now));

        // Jump forward and expire
        now += float_time_to_u64(10.0);
        ASSERT_EQ(timer.isExpired(now, started, stopped, count, user_cpu, sys_cpu), true)
            << "WCM t9 - 5.0 horizon timer expires on 10-second jump";
        EXPECT_APPROX_FRACTION(started, real_start, 4) << "WCM t9 - started matches start() time";
        EXPECT_APPROX_FRACTION(stopped, last_good_ring, 4) << "WCM t9 - stopped matches last ringBell() time";
        EXPECT_EQ(count, U64L(10)) << "WCM t9 - 10 good ringBell()s";
        ASSERT_EQ(timer.isExpired(now, started, stopped, count, user_cpu, sys_cpu), false) << "WCM t9 - single read only";
    }
}


// restart after expiration test - verify that restarts behave well
TEST_F(LLDeadmanTimerTest, RestartAfterExpiration)
{
    {
        // Without cpu metrics
        F64 started(42.0), stopped(97.0);
        U64 count(U64L(8));
        LLDeadmanTimer timer(5.0, false);

        LLDeadmanTimer::time_type now(LLDeadmanTimer::getNow());
        F64 real_start(u64_time_to_float(now));
        timer.start(0);

        now += float_time_to_u64(1.0);
        timer.ringBell(now, 1);
        now += float_time_to_u64(1.0);
        timer.ringBell(now, 1);
        now += float_time_to_u64(1.0);
        timer.ringBell(now, 1);
        now += float_time_to_u64(1.0);
        timer.ringBell(now, 1);
        now += float_time_to_u64(1.0);
        timer.ringBell(now, 1);
        now += float_time_to_u64(1.0);
        timer.ringBell(now, 1);
        now += float_time_to_u64(1.0);
        timer.ringBell(now, 1);
        now += float_time_to_u64(1.0);
        timer.ringBell(now, 1);
        now += float_time_to_u64(1.0);
        timer.ringBell(now, 1);
        now += float_time_to_u64(1.0);
        timer.ringBell(now, 1);
        ASSERT_EQ(timer.isExpired(now, started, stopped, count), false)
            << "WOCM t10 - 5.0 horizon timer has not timed out after 10 1-second bell rings";
        F64 last_good_ring(u64_time_to_float(now));

        // Jump forward and expire
        now += float_time_to_u64(10.0);
        ASSERT_EQ(timer.isExpired(now, started, stopped, count), true)
            << "WOCM t10 - 5.0 horizon timer expires on 10-second jump";
        EXPECT_APPROX_FRACTION(started, real_start, 4) << "WOCM t10 - started matches start() time";
        EXPECT_APPROX_FRACTION(stopped, last_good_ring, 4) << "WOCM t10 - stopped matches last ringBell() time";
        EXPECT_EQ(count, U64L(10)) << "WOCM t10 - 10 good ringBell()s";
        ASSERT_EQ(timer.isExpired(now, started, stopped, count), false) << "WOCM t10 - single read only";

        // Jump forward and restart
        now += float_time_to_u64(1.0);
        real_start = u64_time_to_float(now);
        timer.start(now);

        // Run a modified bell ring sequence
        now += float_time_to_u64(1.0);
        timer.ringBell(now, 1);
        now += float_time_to_u64(1.0);
        timer.ringBell(now, 1);
        now += float_time_to_u64(1.0);
        timer.ringBell(now, 1);
        now += float_time_to_u64(1.0);
        timer.ringBell(now, 1);
        now += float_time_to_u64(1.0);
        timer.ringBell(now, 1);
        now += float_time_to_u64(1.0);
        timer.ringBell(now, 1);
        now += float_time_to_u64(1.0);
        timer.ringBell(now, 1);
        now += float_time_to_u64(1.0);
        timer.ringBell(now, 1);
        ASSERT_EQ(timer.isExpired(now, started, stopped, count), false)
            << "WOCM t10 - 5.0 horizon timer has not timed out after 8 1-second bell rings";
        last_good_ring = u64_time_to_float(now);

        // Jump forward and expire
        now += float_time_to_u64(10.0);
        ASSERT_EQ(timer.isExpired(now, started, stopped, count), true)
            << "WOCM t10 - 5.0 horizon timer expires on 8-second jump";
        EXPECT_APPROX_FRACTION(started, real_start, 4) << "WOCM t10 - 2nd started matches start() time";
        EXPECT_APPROX_FRACTION(stopped, last_good_ring, 4) << "WOCM t10 - 2nd stopped matches last ringBell() time";
        EXPECT_EQ(count, U64L(8)) << "WOCM t10 - 8 good ringBell()s";
        ASSERT_EQ(timer.isExpired(now, started, stopped, count), false)
            << "WOCM t10 - single read only - 2nd start";
    }
    {
        // With cpu metrics
        F64 started(42.0), stopped(97.0);
        U64 count(U64L(8)), user_cpu(29000), sys_cpu(57000);

        LLDeadmanTimer timer(5.0, true);

        LLDeadmanTimer::time_type now(LLDeadmanTimer::getNow());
        F64 real_start(u64_time_to_float(now));
        timer.start(0);

        now += float_time_to_u64(1.0);
        timer.ringBell(now, 1);
        now += float_time_to_u64(1.0);
        timer.ringBell(now, 1);
        now += float_time_to_u64(1.0);
        timer.ringBell(now, 1);
        now += float_time_to_u64(1.0);
        timer.ringBell(now, 1);
        now += float_time_to_u64(1.0);
        timer.ringBell(now, 1);
        now += float_time_to_u64(1.0);
        timer.ringBell(now, 1);
        now += float_time_to_u64(1.0);
        timer.ringBell(now, 1);
        now += float_time_to_u64(1.0);
        timer.ringBell(now, 1);
        now += float_time_to_u64(1.0);
        timer.ringBell(now, 1);
        now += float_time_to_u64(1.0);
        timer.ringBell(now, 1);
        ASSERT_EQ(timer.isExpired(now, started, stopped, count, user_cpu, sys_cpu), false)
            << "WCM t10 - 5.0 horizon timer has not timed out after 10 1-second bell rings";
        F64 last_good_ring(u64_time_to_float(now));

        // Jump forward and expire
        now += float_time_to_u64(10.0);
        ASSERT_EQ(timer.isExpired(now, started, stopped, count, user_cpu, sys_cpu), true)
            << "WCM t10 - 5.0 horizon timer expires on 10-second jump";
        EXPECT_APPROX_FRACTION(started, real_start, 4) << "WCM t10 - started matches start() time";
        EXPECT_APPROX_FRACTION(stopped, last_good_ring, 4) << "WCM t10 - stopped matches last ringBell() time";
        EXPECT_EQ(count, U64L(10)) << "WCM t10 - 10 good ringBell()s";
        ASSERT_EQ(timer.isExpired(now, started, stopped, count, user_cpu, sys_cpu), false) << "WCM t10 - single read only";

        // Jump forward and restart
        now += float_time_to_u64(1.0);
        real_start = u64_time_to_float(now);
        timer.start(now);

        // Run a modified bell ring sequence
        now += float_time_to_u64(1.0);
        timer.ringBell(now, 1);
        now += float_time_to_u64(1.0);
        timer.ringBell(now, 1);
        now += float_time_to_u64(1.0);
        timer.ringBell(now, 1);
        now += float_time_to_u64(1.0);
        timer.ringBell(now, 1);
        now += float_time_to_u64(1.0);
        timer.ringBell(now, 1);
        now += float_time_to_u64(1.0);
        timer.ringBell(now, 1);
        now += float_time_to_u64(1.0);
        timer.ringBell(now, 1);
        now += float_time_to_u64(1.0);
        timer.ringBell(now, 1);
        ASSERT_EQ(timer.isExpired(now, started, stopped, count, user_cpu, sys_cpu), false)
            << "WCM t10 - 5.0 horizon timer has not timed out after 8 1-second bell rings";
        last_good_ring = u64_time_to_float(now);

        // Jump forward and expire
        now += float_time_to_u64(10.0);
        ASSERT_EQ(timer.isExpired(now, started, stopped, count, user_cpu, sys_cpu), true)
            << "WCM t10 - 5.0 horizon timer expires on 8-second jump";
        EXPECT_APPROX_FRACTION(started, real_start, 4) << "WCM t10 - 2nd started matches start() time";
        EXPECT_APPROX_FRACTION(stopped, last_good_ring, 4) << "WCM t10 - 2nd stopped matches last ringBell() time";
        EXPECT_EQ(count, U64L(8)) << "WCM t10 - 8 good ringBell()s";
        ASSERT_EQ(timer.isExpired(now, started, stopped, count, user_cpu, sys_cpu), false)
            << "WCM t10 - single read only - 2nd start";
    }
}
