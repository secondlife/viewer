/**
 * @file llframetimer_test.cpp
 * @date 2006-07-23
 * @brief Tests the timers.
 *
 * $LicenseInfo:firstyear=2006&license=viewerlgpl$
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

#include "../llframetimer.h"
#include "../llsd.h"

#include "support/llcommontest.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <thread>
#include <vector>

class LLFrameTimerTest : public ::testing::Test
{
protected:
    LLFrameTimerTest()
    {
        LLFrameTimer::updateFrameTime();
    }
};

TEST_F(LLFrameTimerTest, SetExpiryAt)
{
    F64 seconds_since_epoch = LLFrameTimer::getTotalSeconds();
    LLFrameTimer timer;
    timer.setExpiryAt(seconds_since_epoch);
    F64 expires_at = timer.expiresAt();
    EXPECT_NEAR(
        expires_at,
        seconds_since_epoch,
        0.001) << "set expiry matches get expiry";
}

TEST_F(LLFrameTimerTest, SetExpiryAtRepeatedly)
{
    F64 seconds_since_epoch = LLFrameTimer::getTotalSeconds();
    seconds_since_epoch += 10.0;
    LLFrameTimer timer;
    timer.setExpiryAt(seconds_since_epoch);
    F64 expires_at = timer.expiresAt();
    ASSERT_NEAR(
        expires_at,
        seconds_since_epoch,
        0.001) << "set expiry matches get expiry 1";
    seconds_since_epoch += 10.0;
    timer.setExpiryAt(seconds_since_epoch);
    expires_at = timer.expiresAt();
    EXPECT_NEAR(
        expires_at,
        seconds_since_epoch,
        0.001) << "set expiry matches get expiry 2";
}

TEST_F(LLFrameTimerTest, HasExpired)
{
    clock_t t1 = clock();
    ms_sleep(200);
    clock_t t2 = clock();
    clock_t elapsed = t2 - t1 + 1;
    std::cout << "Note: using clock(), ms_sleep() actually took " << (long)elapsed << "ms" << std::endl;

    F64 seconds_since_epoch = LLFrameTimer::getTotalSeconds();
    seconds_since_epoch += 2.0;
    LLFrameTimer timer;
    timer.setExpiryAt(seconds_since_epoch);
    /*
     * Note that the ms_sleep(200) below is only guaranteed to return
     * in 200ms _or_more_, so it should be true that by the 10th
     * iteration we've gotten to the 2 seconds requested above
     * and the timer should expire, but it can expire in fewer iterations
     * if one or more of the ms_sleep calls takes longer.
     * (as it did when we moved to Mac OS X 10.10)
     */
    int iterations_until_expiration = 0;
    while ( !timer.hasExpired() )
    {
        ms_sleep(200);
        LLFrameTimer::updateFrameTime();
        iterations_until_expiration++;
    }
    EXPECT_TRUE(iterations_until_expiration <= 10) << "timer took too long to expire";
}

TEST_F(LLFrameTimerTest, TotalTimeIsUnixMicroseconds)
{
    const auto before = std::chrono::duration_cast<std::chrono::microseconds>(
        std::chrono::system_clock::now().time_since_epoch()).count();
    const U64 current = totalTime();
    const auto after = std::chrono::duration_cast<std::chrono::microseconds>(
        std::chrono::system_clock::now().time_since_epoch()).count();
    EXPECT_TRUE(current >= U64(std::min(before, after)) && current <= U64(std::max(before, after)))
        << "totalTime is current Unix time in microseconds";
}

TEST_F(LLFrameTimerTest, ConcurrentTotalTime)
{
    std::atomic<bool> current_wall_time{true};
    std::vector<std::thread> threads;
    for (int i = 0; i < 8; ++i)
    {
        threads.emplace_back([&current_wall_time]()
        {
            for (int sample = 0; sample < 10000; ++sample)
            {
                const auto before = std::chrono::duration_cast<std::chrono::microseconds>(
                    std::chrono::system_clock::now().time_since_epoch()).count();
                const U64 current = totalTime();
                const auto after = std::chrono::duration_cast<std::chrono::microseconds>(
                    std::chrono::system_clock::now().time_since_epoch()).count();
                if (current < U64(std::min(before, after)) || current > U64(std::max(before, after)))
                {
                    current_wall_time = false;
                }
            }
        });
    }
    for (auto& thread : threads)
    {
        thread.join();
    }
    EXPECT_TRUE(current_wall_time.load()) << "Concurrent totalTime calls return current wall time";
}
