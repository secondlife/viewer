/**
 * @file llremoteparcelrequest_test.cpp
 * @brief Unit tests of LLRemoteParcelInfoProcessor (llremoteparcelrequest.cpp).
 *
 * $LicenseInfo:firstyear=2010&license=viewerlgpl$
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

#include "linden_common.h"

#include "llgtest.h"
#include "newview_stub.h"

// llremoteparcelrequest.h doesn't include what it uses (LLVector3 and so on):
// llagent.h brings it in.
#include "llagent.h"
#include "llpounceable.h"
#include "llurlentry.h"
#include "message.h"

#include "llremoteparcelrequest.h"

#include <memory>
#include <string>
#include <vector>

/*------------------------- message system (doubles) -----------------------*/

// The ParcelInfoReply being read: every UUID in it reads as sReplyParcelID.
// The processor calls these through gMessageSystem, which is never set: none
// of them use 'this'.
namespace
{
LLUUID sReplyParcelID;

// What's been sent.
struct Sent
{
    std::string message;
    LLUUID      parcel_id;
};
std::vector<Sent> sSent;

// What LLUrlEntryParcel was told.
std::vector<LLUUID> sUrlEntryParcels;
} // namespace

void LLMessageSystem::getF32(const char*, const char*, F32&, S32) {}
void LLMessageSystem::getU8(const char*, const char*, U8&, S32) {}
void LLMessageSystem::getS32(const char*, const char*, S32&, S32) {}
void LLMessageSystem::getString(const char*, const char*, std::string&, S32) {}
void LLMessageSystem::getUUID(const char*, const char*, LLUUID& out_id, S32) { out_id = sReplyParcelID; }

void LLMessageSystem::newMessage(const char* name) { sSent.push_back({ name, LLUUID::null }); }
void LLMessageSystem::nextBlock(const char*) {}
void LLMessageSystem::nextBlockFast(const char*) {}
void LLMessageSystem::addUUIDFast(const char*, const LLUUID&) {}
void LLMessageSystem::addUUID(const char* name, const LLUUID& id)
{
    if (std::string(name) == "ParcelID" && !sSent.empty())
    {
        sSent.back().parcel_id = id;
    }
}

LLPounceable<LLMessageSystem*, LLPounceableStatic> gMessageSystem;
const char* const _PREHASH_AgentID   = nullptr; // only passed to the doubles above
const char* const _PREHASH_AgentData = nullptr;

/*----------------------------- viewer (stubs) -----------------------------*/

LLAgent gAgent;
LLAgent::LLAgent() : mAgentAccess(nullptr) {}
LLAgent::~LLAgent() {}
void LLAgent::sendReliableMessage() {}
LLUUID gAgentSessionID;
LLUUID gAgentID;

// Constructed with the globals above.
LLUIColor::LLUIColor() {}
LLControlGroup::LLControlGroup(const std::string& name) : LLInstanceTracker<LLControlGroup, std::string>(name) {}
LLControlGroup::~LLControlGroup() {}

void LLUrlEntryParcel::processParcelInfo(const LLUrlEntryParcel::LLParcelData& parcel_data)
{
    sUrlEntryParcels.push_back(parcel_data.parcel_id);
}

/*--------------------------------- tests ----------------------------------*/

namespace
{

const LLUUID TEST_PARCEL_ID("11111111-1111-1111-1111-111111111111");
const LLUUID OTHER_PARCEL_ID("22222222-2222-2222-2222-222222222222");

struct TestObserver : public LLRemoteParcelInfoObserver
{
    void processParcelInfo(const LLParcelData& parcel_data) override
    {
        mProcessed.push_back(parcel_data.parcel_id);
        if (mRemoveSelf)
        {
            LLRemoteParcelInfoProcessor::instance().removeObserver(parcel_data.parcel_id, this);
        }
    }
    void setParcelID(const LLUUID&) override {}
    void setErrorStatus(S32, const std::string&) override {}

    std::vector<LLUUID> mProcessed;
    bool                mRemoveSelf{ false };
};

class LLRemoteParcelRequestTest : public ::testing::Test
{
protected:
    void SetUp() override
    {
        sReplyParcelID = TEST_PARCEL_ID;
        sSent.clear();
        sUrlEntryParcels.clear();
    }

    // The processor is a singleton: don't leave live observers registered.
    void TearDown() override
    {
        for (TestObserver* observer : { &mObserver, &mOther })
        {
            processor().removeObserver(TEST_PARCEL_ID, observer);
            processor().removeObserver(OTHER_PARCEL_ID, observer);
        }
    }

    static LLRemoteParcelInfoProcessor& processor() { return LLRemoteParcelInfoProcessor::instance(); }
    static void reply() { LLRemoteParcelInfoProcessor::processParcelInfoReply(gMessageSystem, nullptr); }

    TestObserver mObserver;
    TestObserver mOther;
};

} // namespace

// A reply goes to the observers of its parcel, and to LLUrlEntryParcel (to
// show the parcel's name in URLs).
TEST_F(LLRemoteParcelRequestTest, ReplyGoesToTheParcelsObservers)
{
    processor().addObserver(TEST_PARCEL_ID, &mObserver);
    processor().addObserver(OTHER_PARCEL_ID, &mOther);
    reply();

    EXPECT_EQ(mObserver.mProcessed, std::vector<LLUUID>{ TEST_PARCEL_ID });
    EXPECT_TRUE(mOther.mProcessed.empty()) << "another parcel's observer was told";
    EXPECT_EQ(sUrlEntryParcels, std::vector<LLUUID>{ TEST_PARCEL_ID });
}

// Adding an observer again doesn't tell it twice.
TEST_F(LLRemoteParcelRequestTest, ObserverAddedTwiceIsToldOnce)
{
    processor().addObserver(TEST_PARCEL_ID, &mObserver);
    processor().addObserver(TEST_PARCEL_ID, &mObserver);
    reply();
    EXPECT_EQ(mObserver.mProcessed.size(), 1u);
}

TEST_F(LLRemoteParcelRequestTest, RemovedObserverIsntTold)
{
    processor().addObserver(TEST_PARCEL_ID, &mObserver);
    processor().removeObserver(TEST_PARCEL_ID, &mObserver);
    reply();
    EXPECT_TRUE(mObserver.mProcessed.empty());
}

// Observers stay registered: each reply tells them.
TEST_F(LLRemoteParcelRequestTest, ObserversHearEveryReply)
{
    processor().addObserver(TEST_PARCEL_ID, &mObserver);
    reply();
    reply();
    EXPECT_EQ(mObserver.mProcessed.size(), 2u);
}

// CHOP-220: an observer deleted without removing itself is skipped (and
// forgotten), and the parcel's other observers are still told.
TEST_F(LLRemoteParcelRequestTest, DeletedObserverIsSkipped)
{
    auto deleted = std::make_unique<TestObserver>();
    processor().addObserver(TEST_PARCEL_ID, deleted.get());
    processor().addObserver(TEST_PARCEL_ID, &mObserver);
    deleted.reset();

    reply();
    EXPECT_EQ(mObserver.mProcessed.size(), 1u);
}

// An observer may remove itself when it's told, without upsetting the rest.
TEST_F(LLRemoteParcelRequestTest, ObserverCanRemoveItself)
{
    mObserver.mRemoveSelf = true;
    processor().addObserver(TEST_PARCEL_ID, &mObserver);
    processor().addObserver(TEST_PARCEL_ID, &mOther);

    reply();
    EXPECT_EQ(mObserver.mProcessed.size(), 1u);
    EXPECT_EQ(mOther.mProcessed.size(), 1u);

    reply();
    EXPECT_EQ(mObserver.mProcessed.size(), 1u) << "removed itself";
    EXPECT_EQ(mOther.mProcessed.size(), 2u);
}

TEST_F(LLRemoteParcelRequestTest, RequestSendsParcelInfoRequest)
{
    processor().sendParcelInfoRequest(OTHER_PARCEL_ID);
    ASSERT_EQ(sSent.size(), 1u);
    EXPECT_EQ(sSent[0].message, "ParcelInfoRequest");
    EXPECT_EQ(sSent[0].parcel_id, OTHER_PARCEL_ID);

    // Clear the pending request, for other tests.
    sReplyParcelID = OTHER_PARCEL_ID;
    reply();
}

// A request for a parcel already being requested isn't sent again (for a
// while); once the reply comes, it can be.
TEST_F(LLRemoteParcelRequestTest, DuplicateRequestIsntSent)
{
    processor().sendParcelInfoRequest(TEST_PARCEL_ID);
    processor().sendParcelInfoRequest(TEST_PARCEL_ID);
    EXPECT_EQ(sSent.size(), 1u) << "sent twice";

    processor().sendParcelInfoRequest(OTHER_PARCEL_ID);
    EXPECT_EQ(sSent.size(), 2u) << "another parcel is a different request";

    reply(); // TEST_PARCEL_ID
    processor().sendParcelInfoRequest(TEST_PARCEL_ID);
    EXPECT_EQ(sSent.size(), 3u) << "not sent after the reply";

    // Clear the pending requests, for other tests.
    reply();
    sReplyParcelID = OTHER_PARCEL_ID;
    reply();
}
