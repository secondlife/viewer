/**
 * @file llconversationlog_test.cpp
 * @brief Unit tests of LLConversationLog (llconversationlog.cpp): service conversations.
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

// LLConversationLog is reached here without a live IM session: the stubs
// below stand in for the viewer services it touches, as having no sessions,
// no IM floaters and no friends.

#include "llviewerprecompiledheaders.h"

// X11 (via the precompiled header) defines None and Bool as macros, which
// collide with gtest's internal::None type and testing::Bool() generator.
#ifdef None
#undef None
#endif
#ifdef Bool
#undef Bool
#endif

#include "llgtest.h"
#include "newview_stub.h"

#include "llconversationlog.h"

#include "llcontrol.h"
#include "llsingleton.h"

LLControlGroup gSavedSettings("test settings");
LLControlGroup gSavedPerAccountSettings("test per-account settings");
LLUUID         gAgentID("00000000-0000-0000-0000-000000000001");

/*------------------------- viewer services (stubs) ------------------------*/

// No IM sessions.
LLIMModel::LLIMModel() {}
LLIMModel::LLIMSession* LLIMModel::findIMSession(const LLUUID&) const { return nullptr; }

// Only reached with a session, and there are none.
bool LLIMModel::LLIMSession::isOutgoingAdHoc() const
{
    LL_UNIT_STUB("llimview", "LLIMSession::isOutgoingAdHoc()");
    return false;
}

LLUUID LLIMModel::LLIMSession::generateOutgoingAdHocHash() const
{
    LL_UNIT_STUB("llimview", "LLIMSession::generateOutgoingAdHocHash()");
    return mSessionID;
}

// The log registers as an observer of IM sessions and friends.
LLIMMgr::LLIMMgr() {}
void LLIMMgr::addSessionObserver(LLIMSessionObserver*) {}
void LLIMMgr::removeSessionObserver(LLIMSessionObserver*) {}

LLAvatarTracker LLAvatarTracker::sInstance;

LLAvatarTracker::LLAvatarTracker() :
    mTrackingData(nullptr),
    mTrackedAgentValid(false),
    mModifyMask(0),
    mIsNotifyObservers(false)
{
}

LLAvatarTracker::~LLAvatarTracker() {}
void LLAvatarTracker::addObserver(LLFriendObserver*) {}
void LLAvatarTracker::removeObserver(LLFriendObserver*) {}

// Only renaming a conversation's transcript gets here.
void LLLogChat::renameLogFile(const std::string&, const std::string&)
{
    LL_UNIT_STUB("lllogchat", "LLLogChat::renameLogFile()");
}

// A conversation with offline messages watches for its IM floater, which is
// never open.
LLFloaterIMSession* LLFloaterIMSession::findInstance(const LLUUID&) { return nullptr; }

boost::signals2::connection LLFloaterIMSession::setIMFloaterShowedCallback(const floater_showed_signal_t::slot_type&)
{
    return boost::signals2::connection();
}

/*--------------------------------- tests ----------------------------------*/

// Reaches LLConversationLog's private state, so tests don't depend on what
// earlier tests left in the singleton (or on the settings that set it up).
struct LLConversationLogTestAccess
{
    static void reset(bool logging_enabled)
    {
        LLConversationLog& log = LLConversationLog::instance();
        log.mConversations.clear();
        log.mLoggingEnabled = logging_enabled;
    }

    static void setOfflineMessages(const LLUUID& session_id, bool has_offline_messages)
    {
        for (LLConversation& conversation : LLConversationLog::instance().mConversations)
        {
            if (conversation.getSessionID() == session_id)
            {
                conversation.setOfflineMessages(has_offline_messages);
                return;
            }
        }
        ADD_FAILURE() << "no conversation " << session_id;
    }
};

namespace
{

// Records both kinds of observer notification.
struct ConversationLogObserver : public LLConversationLogObserver
{
    void changed() override { ++mRefreshes; }

    void changed(const LLUUID& session_id, U32 mask) override
    {
        ++mParticularChanges;
        mSessionID = session_id;
        mMask      = mask;
    }

    S32    mRefreshes = 0;
    S32    mParticularChanges = 0;
    LLUUID mSessionID;
    U32    mMask = 0;
};

const LLUUID RESIDENT_ID("00000000-0000-0000-0000-000000000002");
const LLUUID OTHER_RESIDENT_ID("00000000-0000-0000-0000-000000000003");

U64Seconds seconds(F64 value)
{
    return U64Seconds(LLUnits::Seconds::fromValue(value));
}

class LLConversationLogTest : public ::testing::Test
{
protected:
    // Another device: no conversation metadata created locally.
    void SetUp() override { LLConversationLogTestAccess::reset(true); }
    void TearDown() override { LLConversationLogTestAccess::reset(false); }

    LLConversationLog& log() { return LLConversationLog::instance(); }

    const LLUUID mSessionID = gAgentID ^ RESIDENT_ID;
};

} // namespace

// A service archive has the resident's details but no live IM session; it
// still makes one P2P row, however often it's published.
TEST_F(LLConversationLogTest, ServiceConversationIsDiscoverable)
{
    const U64Seconds archived = seconds(1787756400.0);
    log().addServiceConversation(mSessionID, "Bridie Linden", "bridie.linden", RESIDENT_ID, archived);
    log().addServiceConversation(mSessionID, "Bridie Linden", "bridie.linden", RESIDENT_ID, archived);

    ASSERT_EQ(log().getConversations().size(), 1u) << "published twice, but one row";
    const LLConversation* conversation = log().getConversation(mSessionID);
    ASSERT_NE(conversation, nullptr);
    EXPECT_EQ(conversation->getConversationType(), LLIMModel::LLIMSession::P2P_SESSION);
    EXPECT_TRUE(conversation->getTime() == archived);
    EXPECT_EQ(conversation->getParticipantID(), RESIDENT_ID);
    EXPECT_EQ(conversation->getConversationName(), "Bridie Linden");
    EXPECT_EQ(conversation->getHistoryFileName(), "bridie.linden");
    EXPECT_FALSE(conversation->hasOfflineMessages());
}

// A new row refreshes observers' whole view.
TEST_F(LLConversationLogTest, NewServiceConversationRefreshesObservers)
{
    ConversationLogObserver observer;
    log().addObserver(&observer);
    log().addServiceConversation(mSessionID, "Bridie Linden", "bridie.linden", RESIDENT_ID, seconds(1787756400.0));
    log().removeObserver(&observer);

    EXPECT_EQ(observer.mRefreshes, 1);
    EXPECT_EQ(observer.mParticularChanges, 0);
}

// A newer archive advances only the row's time, and tells observers about
// that one row; equal and older archives change nothing, so stale service
// data can't move the row back or replace its details.
TEST_F(LLConversationLogTest, NewerServiceArchiveOnlyAdvancesTheTime)
{
    const U64Seconds original = seconds(1787756400.0);
    const U64Seconds newer    = seconds(1787929200.0);
    const U64Seconds older    = seconds(1787666400.0);

    log().addServiceConversation(mSessionID, "Bridie Linden", "bridie.linden", RESIDENT_ID, original);
    LLConversationLogTestAccess::setOfflineMessages(mSessionID, true);

    ConversationLogObserver observer;
    log().addObserver(&observer);
    log().addServiceConversation(mSessionID, "Changed Name", "changed.filename", OTHER_RESIDENT_ID, newer);
    log().addServiceConversation(mSessionID, "Changed Again", "changed.again", OTHER_RESIDENT_ID, newer);
    log().addServiceConversation(mSessionID, "Older Name", "older.filename", OTHER_RESIDENT_ID, older);
    log().removeObserver(&observer);

    ASSERT_EQ(log().getConversations().size(), 1u);
    const LLConversation* conversation = log().getConversation(mSessionID);
    ASSERT_NE(conversation, nullptr);
    EXPECT_TRUE(conversation->getTime() == newer) << "the newer time is applied, and not undone";
    EXPECT_EQ(conversation->getTimestamp(), LLConversation::createTimestamp(newer)) << "the shown time follows";
    EXPECT_EQ(conversation->getParticipantID(), RESIDENT_ID);
    EXPECT_EQ(conversation->getConversationName(), "Bridie Linden");
    EXPECT_EQ(conversation->getHistoryFileName(), "bridie.linden");
    EXPECT_TRUE(conversation->hasOfflineMessages()) << "offline messages are kept";

    EXPECT_EQ(observer.mRefreshes, 0) << "a new time doesn't refresh everything";
    EXPECT_EQ(observer.mParticularChanges, 1) << "only the newer time notifies";
    EXPECT_EQ(observer.mSessionID, mSessionID);
    EXPECT_EQ(observer.mMask, U32(LLConversationLogObserver::CHANGED_TIME));
}

// With the Conversation Log turned off (for privacy), service history makes
// no rows.
TEST_F(LLConversationLogTest, DisabledLogStaysEmpty)
{
    LLConversationLogTestAccess::reset(false);
    log().addServiceConversation(mSessionID, "Bridie Linden", "bridie.linden", RESIDENT_ID, seconds(1787756400.0));
    EXPECT_TRUE(log().isLogEmpty());
}
