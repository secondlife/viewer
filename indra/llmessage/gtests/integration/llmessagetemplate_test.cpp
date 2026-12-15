/**
 * @file llmessagetemplate_test.cpp
 * @brief LLMessageTemplate counter and timing statistics tests.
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


#include "linden_common.h"

#include "support/llcommontest.h"

#include "llmessagetemplate.h"

#include <thread>
#include <vector>

class LLMessageTemplateTest : public ::testing::Test
{
protected:
    LLMessageTemplate mTemplate{ "TestMessage", 1, MFT_HIGH };
};

// Receive counters start at zero and accumulate.
TEST_F(LLMessageTemplateTest, ReceiveCounters)
{
    EXPECT_EQ(mTemplate.getReceiveCount(), (U32)0) << "initial receive count";
    EXPECT_EQ(mTemplate.getReceiveBytes(), (U32)0) << "initial receive bytes";
    EXPECT_EQ(mTemplate.getReceiveInvalid(), (U32)0) << "initial invalid count";

    mTemplate.recordReceive();
    EXPECT_EQ(mTemplate.getReceiveCount(), (U32)1) << "receive count";

    mTemplate.recordReceiveCount(100, false);
    mTemplate.recordReceiveCount(50, true);
    EXPECT_EQ(mTemplate.getReceiveCount(), (U32)3) << "receive count";
    EXPECT_EQ(mTemplate.getReceiveBytes(), (U32)150) << "receive bytes";
    EXPECT_EQ(mTemplate.getReceiveInvalid(), (U32)1) << "invalid count";

    mTemplate.resetReceiveCounts();
    EXPECT_EQ(mTemplate.getReceiveCount(), (U32)0) << "reset receive count";
    EXPECT_EQ(mTemplate.getReceiveBytes(), (U32)0) << "reset receive bytes";
    EXPECT_EQ(mTemplate.getReceiveInvalid(), (U32)0) << "reset invalid count";
}

// Decode timing statistics accumulate and track the maximum.
TEST_F(LLMessageTemplateTest, DecodeTimingStatistics)
{
    EXPECT_EQ(mTemplate.getTotalDecoded(), (U32)0) << "initial decoded";
    EXPECT_EQ(mTemplate.getTotalDecodeTime(), 0.f) << "initial decode time";
    EXPECT_EQ(mTemplate.getMaxDecodeTimePerMsg(), 0.f) << "initial max decode time";

    mTemplate.recordDecodeTime(1.f);
    mTemplate.recordDecodeTime(3.f);
    mTemplate.recordDecodeTime(2.f);

    EXPECT_EQ(mTemplate.getTotalDecoded(), (U32)3) << "decoded";
    EXPECT_EQ(mTemplate.getTotalDecodeTime(), 6.f) << "total decode time";
    EXPECT_EQ(mTemplate.getMaxDecodeTimePerMsg(), 3.f) << "max decode time";

    mTemplate.resetDecodeStats();
    EXPECT_EQ(mTemplate.getTotalDecoded(), (U32)0) << "reset decoded";
    EXPECT_EQ(mTemplate.getTotalDecodeTime(), 0.f) << "reset decode time";
    EXPECT_EQ(mTemplate.getMaxDecodeTimePerMsg(), 0.f) << "reset max decode time";
}

// Counters are updated by the UDP receiver thread while the main thread
// reports on them: concurrent updates must not lose any counts.
TEST_F(LLMessageTemplateTest, ConcurrentUpdates)
{
    const int thread_count = 4;
    const int per_thread = 1000;

    std::vector<std::thread> threads;
    for (int i = 0; i < thread_count; ++i)
    {
        threads.emplace_back([this]()
        {
            for (int j = 0; j < per_thread; ++j)
            {
                mTemplate.recordReceiveCount(10, (j % 2) == 0);
                mTemplate.recordDecodeTime(1.f);
            }
        });
    }
    for (auto& thread : threads)
    {
        thread.join();
    }

    EXPECT_EQ(mTemplate.getReceiveCount(), (U32)(thread_count * per_thread)) << "receive count";
    EXPECT_EQ(mTemplate.getReceiveBytes(), (U32)(thread_count * per_thread * 10)) << "receive bytes";
    EXPECT_EQ(mTemplate.getReceiveInvalid(), (U32)(thread_count * per_thread / 2)) << "invalid count";
    EXPECT_EQ(mTemplate.getTotalDecoded(), (U32)(thread_count * per_thread)) << "decoded";
    EXPECT_EQ(mTemplate.getTotalDecodeTime(), (F32)(thread_count * per_thread)) << "total decode time";
    EXPECT_EQ(mTemplate.getMaxDecodeTimePerMsg(), 1.f) << "max decode time";
}

// Copying a template carries the counters over, so that the explicit copy
// operations stay in sync with the atomic members.
TEST_F(LLMessageTemplateTest, CopyCarriesCounters)
{
    mTemplate.recordReceiveCount(42, true);
    mTemplate.recordDecodeTime(0.5f);

    LLMessageTemplate copied(mTemplate);
    EXPECT_EQ(copied.getReceiveCount(), (U32)1) << "copied receive count";
    EXPECT_EQ(copied.getReceiveBytes(), (U32)42) << "copied receive bytes";
    EXPECT_EQ(copied.getReceiveInvalid(), (U32)1) << "copied invalid count";
    EXPECT_EQ(copied.getTotalDecoded(), (U32)1) << "copied decoded";
    EXPECT_EQ(copied.getTotalDecodeTime(), 0.5f) << "copied decode time";
    EXPECT_EQ(copied.getMaxDecodeTimePerMsg(), 0.5f) << "copied max decode time";

    LLMessageTemplate assigned("OtherTestMessage", 2, MFT_HIGH);
    assigned = mTemplate;
    EXPECT_EQ(assigned.getReceiveCount(), (U32)1) << "assigned receive count";
    EXPECT_EQ(assigned.getTotalDecoded(), (U32)1) << "assigned decoded";
    EXPECT_EQ(std::string(assigned.mName), std::string("TestMessage")) << "assigned name";
}
