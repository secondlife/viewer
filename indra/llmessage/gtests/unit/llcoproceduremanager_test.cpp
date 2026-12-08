/**
 * @file llcoproceduremanager_test.cpp
 * @brief Unit tests of LLCoprocedureManager (llcoproceduremanager.cpp).
 *
 * $LicenseInfo:firstyear=2017&license=viewerlgpl$
 * Second Life Viewer Source Code
 * Copyright (C) 2017-2026, Linden Research, Inc.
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

// Coprocedures run in their pool's coroutines, which only get to run while
// the test (main) coroutine is suspended, so the tests suspend until what
// they're waiting for has happened.
//
// LLCoprocedureManager is a singleton, and a pool can only be initialized
// once, so each test makes pools with names of its own.

#include "llwin32headers.h"

#include "linden_common.h"

#include "llgtest.h"

#include "llcoproceduremanager.h"

#include "../../../test/lltestapp.h"
#include "lleventcoro.h"

#include <chrono>
#include <algorithm>
#include <map>
#include <stdexcept>
#include <string>
#include <vector>

namespace
{

class LLCoprocedureManagerTest : public ::testing::Test
{
protected:
    void TearDown() override
    {
        // Finish any coprocedures still running before closing the pools.
        mRelease = true;
        EXPECT_TRUE(waitFor([this] { return countAll() == 0; })) << "coprocedures didn't finish";
        for (const std::string& pool : mPools)
        {
            manager().close(pool);
        }
        // Let the closed pools' coroutines finish.
        llcoro::suspend();
    }

    size_t countAll() const
    {
        size_t count = 0;
        for (const std::string& pool : mPools)
        {
            count += manager().count(pool);
        }
        return count;
    }

    // Enqueues a coprocedure that runs until mRelease is set, tracking how
    // many run at once.
    void enqueueBlocking(const std::string& pool)
    {
        manager().enqueueCoprocedure(pool, "Blocking",
            [this](Adapter&, const LLUUID&)
            {
                mMostRunning = std::max(mMostRunning, ++mRunning);
                while (!mRelease)
                {
                    llcoro::suspend();
                }
                --mRunning;
                ++mDone;
            });
    }

    static LLCoprocedureManager& manager() { return LLCoprocedureManager::instance(); }

    // Initializes a pool for this test, returning its name.
    std::string newPool(const std::string& suffix = "")
    {
        static int sPools = 0;
        std::string name = std::string(::testing::UnitTest::GetInstance()->current_test_info()->name()) + suffix +
                           std::to_string(++sPools);
        manager().initializePool(name);
        mPools.push_back(name);
        return name;
    }

    // Lets the pools' coroutines run until 'pred' holds, or 'seconds' pass.
    template <typename PRED>
    static bool waitFor(PRED pred, double seconds = 5.0)
    {
        auto start = std::chrono::steady_clock::now();
        while (!pred())
        {
            if (std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count() > seconds)
            {
                return false;
            }
            llcoro::suspend();
        }
        return true;
    }

    using Adapter = LLCoreHttpUtil::HttpCoroutineAdapter::ptr_t;

    LLTestApp                mTestApp; // coroutines need an LLApp
    std::vector<std::string> mPools;
    bool                     mRelease{ false };
    int                      mRunning{ 0 };
    int                      mMostRunning{ 0 };
    int                      mDone{ 0 };
};

} // namespace

// The coprocedure runs, and is given the id enqueueCoprocedure() returned
// and an HTTP adapter to use.
TEST_F(LLCoprocedureManagerTest, CoprocedureRuns)
{
    std::string pool = newPool();
    int         runs = 0;
    LLUUID      ran_with;
    bool        had_adapter = false;
    LLUUID      id = manager().enqueueCoprocedure(pool, "Proc",
        [&](Adapter& adapter, const LLUUID& proc_id)
        {
            ++runs;
            ran_with    = proc_id;
            had_adapter = bool(adapter);
        });
    EXPECT_FALSE(id.isNull());

    ASSERT_TRUE(waitFor([&] { return runs > 0; })) << "the coprocedure didn't run";
    EXPECT_EQ(runs, 1);
    EXPECT_EQ(ran_with, id);
    EXPECT_TRUE(had_adapter);
}

// A coprocedure is pending until one of the pool's coroutines takes it, and
// counted until it finishes.
TEST_F(LLCoprocedureManagerTest, CountsPendingAndActive)
{
    std::string pool = newPool();
    for (int i = 0; i < 3; ++i)
    {
        enqueueBlocking(pool);
    }
    // Nothing has had a chance to run yet.
    EXPECT_EQ(manager().countPending(pool), 3u);
    EXPECT_EQ(manager().countActive(pool), 0u);
    EXPECT_EQ(manager().count(pool), 3u);

    ASSERT_TRUE(waitFor([&] { return manager().countActive(pool) == 3; }));
    EXPECT_EQ(manager().countPending(pool), 0u);
    EXPECT_EQ(manager().count(pool), 3u);

    mRelease = true;
    ASSERT_TRUE(waitFor([&] { return mDone == 3; }));
    ASSERT_TRUE(waitFor([&] { return manager().count(pool) == 0; }));
}

// The totals cover every pool.
TEST_F(LLCoprocedureManagerTest, TotalsCoverEveryPool)
{
    std::string first  = newPool("A");
    std::string second = newPool("B");
    size_t      before = manager().countPending();
    manager().enqueueCoprocedure(first, "Proc", [](Adapter&, const LLUUID&) {});
    manager().enqueueCoprocedure(second, "Proc", [](Adapter&, const LLUUID&) {});
    manager().enqueueCoprocedure(second, "Proc", [](Adapter&, const LLUUID&) {});

    EXPECT_EQ(manager().countPending(first), 1u);
    EXPECT_EQ(manager().countPending(second), 2u);
    EXPECT_EQ(manager().countPending(), before + 3);
    ASSERT_TRUE(waitFor([&] { return manager().count(first) + manager().count(second) == 0; }));
}

TEST_F(LLCoprocedureManagerTest, UnknownPoolCountsNothing)
{
    EXPECT_EQ(manager().countPending("NoSuchPool"), 0u);
    EXPECT_EQ(manager().countActive("NoSuchPool"), 0u);
    EXPECT_EQ(manager().count("NoSuchPool"), 0u);
}

// A pool runs as many coprocedures at once as it has coroutines (5 by
// default); the rest wait their turn.
TEST_F(LLCoprocedureManagerTest, RunsUpToPoolSizeAtOnce)
{
    std::string pool = newPool();
    for (int i = 0; i < 8; ++i)
    {
        enqueueBlocking(pool);
    }

    ASSERT_TRUE(waitFor([&] { return manager().countActive(pool) == 5; }));
    EXPECT_EQ(manager().countPending(pool), 3u);

    mRelease = true;
    ASSERT_TRUE(waitFor([&] { return mDone == 8; }));
    EXPECT_EQ(mMostRunning, 5);
}

// A coprocedure that throws is logged, and doesn't take a coroutine out of
// the pool.
TEST_F(LLCoprocedureManagerTest, ThrowingCoprocedureDoesntDepleteThePool)
{
    std::string pool = newPool();
    for (int i = 0; i < 10; ++i)
    {
        manager().enqueueCoprocedure(pool, "Throws",
            [](Adapter&, const LLUUID&) { throw std::runtime_error("test exception"); });
    }
    int runs = 0;
    manager().enqueueCoprocedure(pool, "Runs", [&](Adapter&, const LLUUID&) { ++runs; });

    ASSERT_TRUE(waitFor([&] { return runs == 1; })) << "the pool stopped running coprocedures";
    ASSERT_TRUE(waitFor([&] { return manager().count(pool) == 0; }));
}

// Once its pool is closed, a coprocedure is refused.
TEST_F(LLCoprocedureManagerTest, ClosedPoolRefusesCoprocedures)
{
    std::string pool = newPool();
    manager().close(pool);

    bool   ran = false;
    LLUUID id  = manager().enqueueCoprocedure(pool, "Proc", [&](Adapter&, const LLUUID&) { ran = true; });
    EXPECT_TRUE(id.isNull());
    EXPECT_EQ(manager().count(pool), 0u);

    llcoro::suspend();
    EXPECT_FALSE(ran);
}

// Pool sizes come from the settings when they have one; otherwise the
// default is written back to the settings.  setPropertyMethods() also makes
// the Upload and AIS pools, which run one coprocedure at a time by default.
TEST_F(LLCoprocedureManagerTest, PoolSizesComeFromSettings)
{
    static bool sRan = false;
    if (sRan)
    {
        GTEST_SKIP() << "setPropertyMethods() can only be called once in a process";
    }
    sRan = true;

    // These outlive the test: the manager keeps the functions.
    static std::map<std::string, U32> sSettings;
    static std::map<std::string, U32> sDefined;
    const std::string pool = "SettingsSized";
    sSettings["PoolSize" + pool] = 2;
    manager().setPropertyMethods(
        [](const std::string& key) { return sSettings.count(key) ? sSettings[key] : 0; },
        [](const std::string& key, U32 value, const std::string&) { sDefined[key] = value; });
    mPools.insert(mPools.end(), { "Upload", "AIS" });

    EXPECT_EQ(sDefined["PoolSizeUpload"], 1u);
    EXPECT_EQ(sDefined["PoolSizeAIS"], 1u);

    manager().initializePool(pool);
    mPools.push_back(pool);
    EXPECT_EQ(sDefined.count("PoolSize" + pool), 0u) << "a size from the settings isn't written back";

    for (int i = 0; i < 4; ++i)
    {
        enqueueBlocking(pool);
    }
    ASSERT_TRUE(waitFor([&] { return manager().countActive(pool) == 2; }));
    EXPECT_EQ(manager().countPending(pool), 2u);
    mRelease = true;
    ASSERT_TRUE(waitFor([&] { return mDone == 4; }));
    EXPECT_EQ(mMostRunning, 2);
}
