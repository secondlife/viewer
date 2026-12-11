/**
 * @file   threadsafeschedule_test.cpp
 * @author Nat Goodspeed
 * @date   2021-10-04
 * @brief  Test for threadsafeschedule.
 *
 * $LicenseInfo:firstyear=2021&license=viewerlgpl$
 * Copyright (c) 2021, Linden Research, Inc.
 * $/LicenseInfo$
 */

// Precompiled header
#include "linden_common.h"
// associated header
#include "threadsafeschedule.h"
// STL headers
// std headers
#include <chrono>
// external library headers
// other Linden headers
#include "support/llcommontest.h"

using namespace std::literals::chrono_literals; // ms suffix
using namespace std::literals::string_literals; // s suffix
using Queue = LL::ThreadSafeSchedule<std::string>;

class ThreadSafeSchedule : public ::testing::Test
{
protected:
    Queue queue;
};

TEST_F(ThreadSafeSchedule, Push)
{
    // Simply calling push() a few times might result in indeterminate
    // delivery order if the resolution of steady_clock is coarser than
    // the real time required for each push() call. Explicitly increment
    // the timestamp for each one -- but since we're passing explicit
    // timestamps, make the queue reorder them.
    auto now{ Queue::Clock::now() };
    queue.push(Queue::TimeTuple(now + 200ms, "ghi"s));
    // Given the various push() overloads, you have to match the type
    // exactly: conversions are ambiguous.
    queue.push(now, "abc"s);
    queue.push(now + 100ms, "def"s);
    queue.close();
    auto entry = queue.pop();
    ASSERT_EQ(std::get<0>(entry), "abc"s) << "failed to pop first";
    entry = queue.pop();
    ASSERT_EQ(std::get<0>(entry), "def"s) << "failed to pop second";
    ASSERT_TRUE(queue.isClosed()) << "queue not closed";
    ASSERT_FALSE(queue.done()) << "queue prematurely done";
    std::string s;
    bool popped = queue.tryPopFor(1s, s);
    ASSERT_TRUE(popped) << "failed to pop third";
    ASSERT_EQ(s, "ghi"s) << "third is wrong";
    popped = queue.tryPop(s);
    ASSERT_FALSE(popped) << "queue not empty";
    ASSERT_TRUE(queue.done()) << "queue not done";
}
