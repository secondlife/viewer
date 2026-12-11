/**
 * @file   llmainthreadtask_test.cpp
 * @author Nat Goodspeed
 * @date   2019-12-05
 * @brief  Test for llmainthreadtask.
 *
 * $LicenseInfo:firstyear=2019&license=viewerlgpl$
 * Copyright (c) 2019, Linden Research, Inc.
 * $/LicenseInfo$
 */

// Precompiled header
#include "linden_common.h"
// associated header
#include "llmainthreadtask.h"
// STL headers
// std headers
#include <atomic>
#include <future>
#include <thread>
// external library headers
// other Linden headers
#include "support/llcommontest.h"
#include "support/sync.h"
#include "llthread.h"               // on_main_thread()
#include "lleventtimer.h"
#include "lockstatic.h"

class LLMainThreadTaskTest : public ::testing::Test
{
protected:
    // 5-second timeout
    Sync mSync{F32Milliseconds(5000.0f)};

    LLMainThreadTaskTest()
    {
        // we're not testing the result; this is just to cache the
        // initial thread as the main thread.
        on_main_thread();
    }
};

TEST_F(LLMainThreadTaskTest, Inline)
{
    bool ran = false;
    bool result = LLMainThreadTask::dispatch(
        [&ran]()->bool{
            ran = true;
            return true;
        });
    EXPECT_TRUE(ran) << "didn't run lambda";
    EXPECT_TRUE(result) << "didn't return result";
}

namespace
{
struct StaticData
{
    std::mutex mMutex;          // LockStatic looks for mMutex
    bool ran{false};
};
typedef llthread::LockStatic<StaticData> LockStatic;
} // anonymous namespace

TEST_F(LLMainThreadTaskTest, CrossThread)
{
    GTEST_SKIP() << "This test is prone to build-time hangs";
    std::atomic_bool result(false);
    // wrapping our thread lambda in a packaged_task will catch any
    // exceptions it might throw and deliver them via future
    std::packaged_task<void()> thread_work(
        [this, &result](){
            // unblock the test body's yield_until(1)
            mSync.set(1);
            // dispatch work to main thread -- should block here
            bool on_main(
                LLMainThreadTask::dispatch(
                    []()->bool{
                        // have to lock static mutex to set static data
                        LockStatic()->ran = true;
                        // indicate whether task was run on the main thread
                        return on_main_thread();
                    }));
            // wait for the test body to unblock us again
            mSync.yield_until(3);
            result = on_main;
        });
    auto thread_result = thread_work.get_future();
    std::thread thread;
    // ASSERT_* only returns from the lambda; we check HasFatalFailure()
    // afterwards so we can still detach 'thread' as tut's catch clause did.
    auto body = [&]()
    {
        // run thread_work
        thread = std::thread(std::move(thread_work));
        // wait for thread to set(1)
        mSync.yield_until(1);
        // try to acquire the lock, should block because thread has it
        LockStatic lk;
        // wake up when dispatch() unlocks the static mutex
        ASSERT_FALSE(lk->ran) << "shouldn't have run yet";
        ASSERT_FALSE(result) << "shouldn't have returned yet";
        // unlock so the task can acquire the lock
        lk.unlock();
        // run the task -- should unblock thread, which will immediately block
        // on mSync
        LLEventTimer::updateClass();
        // 'lk', having unlocked, can no longer be used to access; relock with
        // a new LockStatic instance
        ASSERT_TRUE(LockStatic()->ran) << "should now have run";
        ASSERT_FALSE(result) << "returned too early";
        // okay, let thread perform the assignment
        mSync.set(3);
    };
    try
    {
        body();
    }
    catch (...)
    {
        // A test failure exception anywhere in the try block can cause
        // the test program to terminate without explanation when
        // ~thread() finds that 'thread' is still joinable. We could
        // either join() or detach() it -- but since it might be blocked
        // waiting for something from the main thread that now can never
        // happen, it's safer to detach it.
        thread.detach();
        throw;
    }
    if (HasFatalFailure())
    {
        // same reasoning as above
        thread.detach();
        return;
    }
    // 'thread' should be all done now
    thread.join();
    // deliver any exception thrown by thread_work
    thread_result.get();
    EXPECT_TRUE(LockStatic()->ran) << "ran changed";
    EXPECT_TRUE(result) << "didn't run on main thread";
}
