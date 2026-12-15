/**
 * @file llimageworker_test.cpp
 * @brief Unit tests of LLImageDecodeThread (llimageworker.cpp).
 *
 * $LicenseInfo:firstyear=2006&license=viewerlgpl$
 * Second Life Viewer Source Code
 * Copyright (C) 2010-2026, Linden Research, Inc.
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

// These tests decode null images: the decode thread completes them without
// touching LLImageFormatted or LLImageRaw (whose llimage.cpp isn't built in),
// so they test the queueing, request ids and responder calls on their own.

#include "linden_common.h"

#include "llgtest.h"

#include "llimageworker.h"

#include <chrono>
#include <memory>
#include <mutex>
#include <set>
#include <string>
#include <thread>
#include <vector>

namespace
{

// What a responder was told, on the decode thread.
struct Completion
{
    bool        success;
    std::string error;
    bool        has_raw;
    bool        has_aux;
    U32         request_id;
};

// Collects completions from every responder in a test.
class Completions
{
public:
    void add(const Completion& completion)
    {
        {
            std::lock_guard<std::mutex> lock(mMutex);
            mCompletions.push_back(completion);
        }
        mCount.increment();
    }

    bool waitFor(int count) { return mCount.waitFor(count); }
    int count() const { return mCount.count(); }

    std::vector<Completion> get() const
    {
        std::lock_guard<std::mutex> lock(mMutex);
        return mCompletions;
    }

private:
    mutable std::mutex      mMutex;
    std::vector<Completion> mCompletions;
    llgtest::AsyncCounter   mCount;
};

// Responders are ref counted and deleted with their request, so this one
// only reports to a Completions that outlives the decode thread.
class TestResponder : public LLImageDecodeThread::Responder
{
public:
    explicit TestResponder(Completions& completions) : mCompletions(completions) {}

    void completed(bool success, const std::string& error_message, LLImageRaw* raw, LLImageRaw* aux, U32 request_id) override
    {
        mCompletions.add({ success, error_message, raw != nullptr, aux != nullptr, request_id });
    }

private:
    Completions& mCompletions;
};

class LLImageDecodeThreadTest : public ::testing::Test
{
protected:
    LLImageDecodeThread::handle_t decodeNull(bool needs_aux = false)
    {
        return mThread->decodeImage(nullptr, 0, needs_aux, new TestResponder(mCompletions));
    }

    // Declared first, so it outlives the decode thread's requests.
    Completions                          mCompletions;
    std::unique_ptr<LLImageDecodeThread> mThread{ std::make_unique<LLImageDecodeThread>() };
};

} // namespace

// There's no image to decode, so the request completes, unsuccessfully, with
// no images.
TEST_F(LLImageDecodeThreadTest, NullImageCompletesUnsuccessfully)
{
    LLImageDecodeThread::handle_t handle = decodeNull();
    EXPECT_NE(handle, 0u) << "a posted request has a handle";

    ASSERT_TRUE(mCompletions.waitFor(1)) << "the responder wasn't called";
    Completion completion = mCompletions.get()[0];
    EXPECT_FALSE(completion.success);
    EXPECT_EQ(completion.error, "");
    EXPECT_FALSE(completion.has_raw);
    EXPECT_FALSE(completion.has_aux);
    EXPECT_EQ(completion.request_id, handle) << "the responder is told which request completed";
}

TEST_F(LLImageDecodeThreadTest, NullImageNeedingAuxCompletesUnsuccessfully)
{
    decodeNull(true);
    ASSERT_TRUE(mCompletions.waitFor(1));
    EXPECT_FALSE(mCompletions.get()[0].success);
    EXPECT_FALSE(mCompletions.get()[0].has_aux);
}

TEST_F(LLImageDecodeThreadTest, HandlesAreDistinctAndCounted)
{
    EXPECT_EQ(mThread->getTotalDecodeCount(), 0);
    LLImageDecodeThread::handle_t first  = decodeNull();
    LLImageDecodeThread::handle_t second = decodeNull();
    EXPECT_NE(first, second);
    EXPECT_EQ(mThread->getTotalDecodeCount(), 2);
    ASSERT_TRUE(mCompletions.waitFor(2));
}

// The decode thread is a pool of threads: every request completes once,
// whatever order they finish in.
TEST_F(LLImageDecodeThreadTest, EveryRequestCompletesOnce)
{
    const int REQUESTS = 200;
    std::multiset<U32> handles;
    for (int i = 0; i < REQUESTS; ++i)
    {
        handles.insert(decodeNull());
    }
    ASSERT_TRUE(mCompletions.waitFor(REQUESTS)) << "only " << mCompletions.count() << " of " << REQUESTS << " completed";
    EXPECT_EQ(handles.count(0), 0u);

    std::multiset<U32> completed;
    for (const Completion& completion : mCompletions.get())
    {
        completed.insert(completion.request_id);
    }
    EXPECT_EQ(completed, handles);

    // Nothing more trickles in.
    std::this_thread::sleep_for(std::chrono::milliseconds(50));
    EXPECT_EQ(mCompletions.count(), REQUESTS);
}

// A request needn't have a responder.
TEST_F(LLImageDecodeThreadTest, RequestWithoutResponder)
{
    EXPECT_NE(mThread->decodeImage(nullptr, 0, false, nullptr), 0u);
    decodeNull();
    ASSERT_TRUE(mCompletions.waitFor(1));
}

TEST_F(LLImageDecodeThreadTest, NothingPendingOnceAllComplete)
{
    for (int i = 0; i < 20; ++i)
    {
        decodeNull();
    }
    ASSERT_TRUE(mCompletions.waitFor(20));
    EXPECT_EQ(mThread->getPending(), 0u);
    EXPECT_EQ(mThread->update(1.f), 0u);
}

// After shutdown(), requests are refused: no handle, and no responder call.
TEST_F(LLImageDecodeThreadTest, NoRequestsAfterShutdown)
{
    mThread->shutdown();
    EXPECT_EQ(decodeNull(), 0u);
    std::this_thread::sleep_for(std::chrono::milliseconds(50));
    EXPECT_EQ(mCompletions.count(), 0);
}
