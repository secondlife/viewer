/**
 * @file llimview_test.cpp
 * @brief Unit tests for LLIMModel, LLIMMgr and the ChatterBox message handlers.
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

// The tests drive llimview.cpp through LLIMModel and LLIMMgr (and the
// /message/ChatterBox* HTTP nodes it registers), against the stubbed viewer
// in llimview_stubs.cpp.  See llimview_test_world.h.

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

#include "llimview_test_world.h"

#include "llagent.h"
#include "llapr.h"
#include "llavatarname.h"
#include "llavatarnamecache.h"
#include "llerrorcontrol.h"
#include "httprequest.h"
#include "llhttpnode.h"
#include "llimview.h"
#include "llinstantmessage.h"
#include "llmutelist.h"
#include "llspeakers.h"
#include "llviewercontrol.h"
#include "llvoicechannel.h"
#include "llvoiceclient.h"
#include "message.h"

#include <algorithm>
#include <memory>
#include <string>
#include <vector>

using namespace llimview_test;

namespace
{

using EState     = LLVoiceChannel::EState;
using EDirection = LLVoiceChannel::EDirection;
using Session    = LLIMModel::LLIMSession;

const LLUUID AGENT_ID("a0000000-0000-0000-0000-00000000000a");
const LLUUID ALICE_ID("a11ce000-0000-0000-0000-000000000001");
const LLUUID BOB_ID("b0b00000-0000-0000-0000-000000000002");
const LLUUID CAROL_ID("ca401000-0000-0000-0000-000000000003");
const LLUUID GROUP_ID("90000000-0000-0000-0000-000000000009");

// What LLTrans gives for strings that were never loaded, as here.
std::string missing(const std::string& name) { return "MissingString(" + name + ")"; }

LLSD channelInfo(const std::string& uri)
{
    LLSD info;
    info["channel_uri"]       = uri;
    info["voice_server_type"] = "webrtc";
    return info;
}

// Reaches the channel class's static bookkeeping, so each test starts clean.
class VoiceChannelStatics : public LLVoiceChannel
{
public:
    static void reset()
    {
        sCurrentVoiceChannel   = nullptr;
        sSuspendedVoiceChannel = nullptr;
        sProximalVoiceChannel  = nullptr;
        sSuspended             = false;
        sVoiceChannelMap.clear();
    }
};

// Records what LLIMMgr tells its session observers.
struct ObserverEvent
{
    std::string mWhat;
    LLUUID      mSessionID;
    std::string mName;
    LLUUID      mOtherID;
    LLUUID      mNewSessionID;
    bool        mHasOfflineMsg{ false };
};

class RecordingObserver : public LLIMSessionObserver
{
public:
    void sessionAdded(const LLUUID& session_id, const std::string& name, const LLUUID& other_id, bool has_offline_msg) override
    {
        mEvents.push_back({ "added", session_id, name, other_id, LLUUID::null, has_offline_msg });
    }
    void sessionActivated(const LLUUID& session_id, const std::string& name, const LLUUID& other_id) override
    {
        mEvents.push_back({ "activated", session_id, name, other_id });
    }
    void sessionVoiceOrIMStarted(const LLUUID& session_id) override { mEvents.push_back({ "started", session_id }); }
    void sessionRemoved(const LLUUID& session_id) override { mEvents.push_back({ "removed", session_id }); }
    void sessionIDUpdated(const LLUUID& old_id, const LLUUID& new_id) override
    {
        mEvents.push_back({ "id_updated", old_id, "", LLUUID::null, new_id });
    }

    std::vector<std::string> what() const
    {
        std::vector<std::string> result;
        for (const auto& event : mEvents)
        {
            result.push_back(event.mWhat);
        }
        return result;
    }

    std::vector<ObserverEvent> mEvents;
};

void declareBool(LLControlGroup& group, const std::string& name)
{
    if (!group.controlExists(name))
    {
        group.declareBOOL(name, false, "", LLControlVariable::PERSIST_NO);
    }
}

// Process-wide setup: logging, the message system, the voice client, the
// name cache, the settings llimview.cpp reads, and the HTTP node tree.
class IMViewEnvironment : public testing::Environment
{
public:
    void SetUp() override
    {
        LLError::initForApplication(".", ".", true);
        LLError::setDefaultLevel(LLError::LEVEL_ERROR);

        ll_init_apr();

        // Starting group and conference sessions builds
        // ImprovedInstantMessage messages in the real message system.  It's
        // built directly, not with start_messaging_system(), which would
        // also start its UDP thread and the transfer manager.
        gMessageSystem = new LLMessageSystem(LLIMVIEW_TEST_MESSAGE_TEMPLATE, 0, 1, 0, 0, false, 5.f, 100.f);
        ASSERT_TRUE(gMessageSystem->isOK());

        // LLParamSingleton can't be initialized again once deleted, so the
        // (stateless) stub voice client lives for the whole run.
        LLVoiceClient::initParamSingleton(nullptr);

        // The name cache constructs an LLCore::HttpRequest, which needs the
        // service's request queue.  Its worker thread is never started.
        LLCore::HttpRequest::createService();

        // The name cache answers lookups only once it has run.
        LLAvatarNameCache::getInstance()->idle();

        declareBool(gSavedSettings, "TranslateChat");
        declareBool(gSavedSettings, "PlaySoundNewConversation");
        declareBool(gSavedSettings, "PlaySoundChatMention");
        declareBool(gSavedSettings, "VoiceCallsRejectGroup");
        declareBool(gSavedPerAccountSettings, "VoiceCallsFriendsOnly");
        declareBool(gSavedPerAccountSettings, "LogShowHistory");
        if (!gSavedPerAccountSettings.controlExists("KeepConversationLogTranscripts"))
        {
            gSavedPerAccountSettings.declareS32("KeepConversationLogTranscripts", 2, "", LLControlVariable::PERSIST_NO);
        }
        if (!gSavedSettings.controlExists("VoiceServerType"))
        {
            gSavedSettings.declareString("VoiceServerType", "", "", LLControlVariable::PERSIST_NO);
        }

        LLHTTPRegistrar::buildAllServices(sHttpRoot);
    }

    static LLHTTPNode sHttpRoot;
};

LLHTTPNode IMViewEnvironment::sHttpRoot;

testing::Environment* const sEnvironment = testing::AddGlobalTestEnvironment(new IMViewEnvironment);

} // anonymous namespace

//
// Fixture shared by all tests: an empty world, fresh LLIMMgr/LLIMModel
// singletons with the floater callbacks disconnected, and recorders for the
// model's signals and the manager's observers.
//
class IMViewTest : public testing::Test
{
protected:
    void SetUp() override
    {
        world().reset();
        VoiceChannelStatics::reset();

        // Declines are recorded instead of posted.
        mRealPostDecline                   = LLIncomingCallDialog::sPostDecline;
        mRealStartP2PVoice                 = LLIMModel::sStartP2PVoice;
        LLIMModel::sStartP2PVoice = [](const std::string& url, const LLUUID& session_id, const LLUUID&)
        { world().mP2PVoiceStarts.emplace_back(url, session_id); };
        LLIncomingCallDialog::sPostDecline = [](const std::string& url, const LLSD& body, const std::string&, const std::string&)
        { world().mHttpPosts.push_back({ url, body }); };

        gAgentID        = AGENT_ID;
        gAgentSessionID = LLUUID("5e550000-0000-0000-0000-00000000005e");

        gSavedSettings.setBOOL("TranslateChat", false);
        gSavedSettings.setBOOL("PlaySoundNewConversation", false);
        gSavedSettings.setBOOL("PlaySoundChatMention", false);
        gSavedSettings.setBOOL("VoiceCallsRejectGroup", false);
        gSavedSettings.setString("VoiceServerType", "");
        gSavedPerAccountSettings.setBOOL("VoiceCallsFriendsOnly", false);
        gSavedPerAccountSettings.setBOOL("LogShowHistory", true);
        gSavedPerAccountSettings.setS32("KeepConversationLogTranscripts", 2);
        gDisconnected = false;

        gIMMgr = LLIMMgr::getInstance();

        // The model's own new-message callbacks pop up floaters and toasts,
        // none of which exist here.
        model().mNewMsgSignal.disconnect_all_slots();
        model().mNewMsgSignal.connect([this](const LLSD& msg) { mNewMessages.push_back(msg); });
        model().mNoUnreadMsgsSignal.connect([this](const LLSD& msg) { mNoUnreadMessages.push_back(msg); });

        gIMMgr->addSessionObserver(&mObserver);
    }

    void TearDown() override
    {
        gIMMgr->removeSessionObserver(&mObserver);

        std::vector<LLUUID> session_ids;
        for (const auto& entry : model().mId2SessionMap)
        {
            session_ids.push_back(entry.first);
        }
        for (const LLUUID& session_id : session_ids)
        {
            model().clearSession(session_id);
        }

        // Session initialization timers outlive their sessions.
        std::vector<LLEventTimer*> timers;
        for (auto& timer : LLEventTimer::instance_snapshot())
        {
            if (dynamic_cast<LLSessionTimeoutTimer*>(&timer) || dynamic_cast<LLSessionStartRetryTimer*>(&timer))
            {
                timers.push_back(&timer);
            }
        }
        for (LLEventTimer* timer : timers)
        {
            delete timer;
        }

        LLIMMgr::deleteSingleton();
        LLIMModel::deleteSingleton();
        LLCallDialogManager::deleteSingleton();
        gIMMgr = nullptr;

        LLVoiceChannel::sCurrentVoiceChannelChangedSignal.disconnect_all_slots();
        VoiceChannelStatics::reset();

        for (const LLUUID& id : mNames)
        {
            LLAvatarNameCache::getInstance()->erase(id);
        }
        gDisconnected = false;
        LLIncomingCallDialog::sPostDecline = mRealPostDecline;
        LLIMModel::sStartP2PVoice          = mRealStartP2PVoice;
    }

    //------------------------------------------------------------------------
    // Helpers

    static LLIMModel& model() { return LLIMModel::instance(); }
    static Session*   session(const LLUUID& session_id) { return model().findIMSession(session_id); }

    // Puts a resident in the name cache.  "Resident" last names are hidden,
    // as for any older account.
    void addName(const LLUUID& id, const std::string& first, const std::string& last, const std::string& display_name = "")
    {
        std::string username = (last == "Resident") ? first : first + "." + last;
        LLStringUtil::toLower(username);

        LLSD sd;
        sd["username"]                = username;
        sd["display_name"]            = display_name.empty() ? first + " " + last : display_name;
        sd["legacy_first_name"]       = first;
        sd["legacy_last_name"]        = last;
        sd["is_display_name_default"] = display_name.empty();
        sd["display_name_expires"]    = LLDate(LLDate::now().secondsSinceEpoch() + 3600.0);

        LLAvatarName name;
        name.fromLLSD(sd);
        LLAvatarNameCache::getInstance()->insert(id, name);
        mNames.push_back(id);
    }

    static LLUUID startP2P(const LLUUID& other_id, const std::string& name = "Alice Tester", const LLSD& info = LLSD())
    {
        return gIMMgr->addSession(name, IM_NOTHING_SPECIAL, other_id, info);
    }

    static LLUUID startGroup(const LLUUID& group_id = GROUP_ID, const std::string& name = "Builders")
    {
        world().mGroups[group_id] = name;
        return gIMMgr->addSession(name, IM_SESSION_GROUP_START, group_id);
    }

    static LLUUID startConference(const std::vector<LLUUID>& ids, const std::string& name = "Alice Tester Conference")
    {
        return gIMMgr->addSession(name, IM_SESSION_CONFERENCE_START, ids.front(), ids);
    }

    // A session's messages, newest first.
    static std::vector<LLSD> messages(const LLUUID& session_id)
    {
        Session* s = session(session_id);
        return s ? std::vector<LLSD>(s->mMsgs.begin(), s->mMsgs.end()) : std::vector<LLSD>();
    }

    static std::vector<std::string> texts(const LLUUID& session_id)
    {
        std::vector<std::string> result;
        for (const LLSD& msg : messages(session_id))
        {
            result.push_back(msg["message"].asString());
        }
        return result;
    }

    static LLVoiceChannel* channel(const LLUUID& session_id) { return model().getVoiceChannel(session_id); }

    static VoiceChannelRecordPtr channelRecord(const LLUUID& session_id) { return world().recordFor(channel(session_id)); }

    static SpeakerMgrRecordPtr speakerRecord(const LLUUID& session_id)
    {
        return world().recordFor(model().getSpeakerManager(session_id));
    }

    static std::vector<LLSessionTimeoutTimer*> sessionTimers()
    {
        std::vector<LLSessionTimeoutTimer*> result;
        for (auto& timer : LLEventTimer::instance_snapshot())
        {
            if (auto* session_timer = dynamic_cast<LLSessionTimeoutTimer*>(&timer))
            {
                result.push_back(session_timer);
            }
        }
        return result;
    }

    static std::vector<LLSessionStartRetryTimer*> startRetryTimers()
    {
        std::vector<LLSessionStartRetryTimer*> result;
        for (auto& timer : LLEventTimer::instance_snapshot())
        {
            if (auto* retry_timer = dynamic_cast<LLSessionStartRetryTimer*>(&timer))
            {
                result.push_back(retry_timer);
            }
        }
        return result;
    }

    static std::vector<SentIM> sentIMs(EInstantMessage dialog)
    {
        std::vector<SentIM> result;
        std::copy_if(world().mSentIMs.begin(), world().mSentIMs.end(), std::back_inserter(result),
                     [dialog](const SentIM& im) { return im.mDialog == dialog; });
        return result;
    }

    // Posts a message to one of the /message/ChatterBox* nodes, as the
    // event poll does.
    static void postMessage(const std::string& name, const LLSD& body)
    {
        LLSD              context;
        const LLHTTPNode* node = IMViewEnvironment::sHttpRoot.traverse("/message/" + name, context);
        if (!node)
        {
            ADD_FAILURE() << "no node for /message/" << name;
            return;
        }
        LLSD input;
        input["body"] = body;
        node->post(LLSimpleResponse::create(), context, input);
    }

    RecordingObserver   mObserver;
    std::vector<LLSD>   mNewMessages;
    std::vector<LLSD>   mNoUnreadMessages;
    std::vector<LLUUID> mNames;
    LLIncomingCallDialog::post_decline_fn_t mRealPostDecline{ nullptr };
    LLIMModel::start_p2p_voice_fn_t         mRealStartP2PVoice{ nullptr };
};

//============================================================================
// computeSessionID()
//============================================================================

TEST_F(IMViewTest, GroupSessionIDIsTheGroupID)
{
    EXPECT_EQ(LLIMMgr::computeSessionID(IM_SESSION_GROUP_START, GROUP_ID), GROUP_ID);
}

TEST_F(IMViewTest, InvitationSessionIDIsTheOneGiven)
{
    EXPECT_EQ(LLIMMgr::computeSessionID(IM_SESSION_INVITE, CAROL_ID), CAROL_ID);
}

TEST_F(IMViewTest, P2PSessionIDIsTheAgentXorTheOtherResident)
{
    EXPECT_EQ(LLIMMgr::computeSessionID(IM_NOTHING_SPECIAL, ALICE_ID), ALICE_ID ^ AGENT_ID);
    EXPECT_EQ(LLIMMgr::computeSessionID(IM_SESSION_P2P_INVITE, ALICE_ID), ALICE_ID ^ AGENT_ID);
}

TEST_F(IMViewTest, P2PSessionWithYourselfIsYourID)
{
    EXPECT_EQ(LLIMMgr::computeSessionID(IM_NOTHING_SPECIAL, AGENT_ID), AGENT_ID);
}

TEST_F(IMViewTest, EachConferenceGetsANewSessionID)
{
    LLUUID first  = LLIMMgr::computeSessionID(IM_SESSION_CONFERENCE_START, ALICE_ID);
    LLUUID second = LLIMMgr::computeSessionID(IM_SESSION_CONFERENCE_START, ALICE_ID);
    EXPECT_TRUE(first.notNull());
    EXPECT_NE(first, second);
    EXPECT_NE(first, ALICE_ID);
}

//============================================================================
// Creating sessions
//============================================================================

TEST_F(IMViewTest, P2PSessionUsesAnAdHocChannel)
{
    LLUUID session_id = startP2P(ALICE_ID);

    Session* s = session(session_id);
    ASSERT_NE(s, nullptr);
    EXPECT_EQ(session_id, ALICE_ID ^ AGENT_ID);
    EXPECT_EQ(s->mSessionType, Session::P2P_SESSION);
    EXPECT_TRUE(s->isP2P());

    VoiceChannelRecordPtr record = channelRecord(session_id);
    ASSERT_NE(record, nullptr);
    EXPECT_TRUE(record->mGroupIsP2P);
    EXPECT_EQ(record->mName, "Alice Tester");

    // The speakers follow the session's voice channel.
    SpeakerMgrRecordPtr speakers = speakerRecord(session_id);
    ASSERT_NE(speakers, nullptr);
    EXPECT_EQ(speakers->mVoiceChannel, channel(session_id));
}

TEST_F(IMViewTest, P2PSessionTellsTheServerAndWaitsForIt)
{
    world().mAgentRegion = TestWorld::fakeRegion();
    world().mCapabilities["ChatSessionRequest"] = "https://sim.test/ChatSessionRequest";
    LLUUID session_id = startP2P(ALICE_ID);

    // An ad-hoc P2P channel is set up by the server ("start p2p voice"), so
    // the session waits for it -- or for the timeout.
    ASSERT_EQ(world().mP2PVoiceStarts.size(), 1u);
    EXPECT_EQ(world().mP2PVoiceStarts[0].first, "https://sim.test/ChatSessionRequest");
    EXPECT_EQ(world().mP2PVoiceStarts[0].second, session_id);
    EXPECT_FALSE(session(session_id)->mSessionInitialized);
    EXPECT_EQ(sessionTimers().size(), 1u);
    EXPECT_TRUE(startRetryTimers().empty());
}

// Without a region, or before the region has its capabilities (just after
// login, or a teleport), the server can't be told about a P2P session yet.
// It's told once it can be, and only then is there a reply to wait for.
TEST_F(IMViewTest, P2PSessionWithoutARegionTellsTheServerOnceItCan)
{
    LLUUID session_id = startP2P(ALICE_ID);
    EXPECT_TRUE(world().mP2PVoiceStarts.empty());
    EXPECT_FALSE(session(session_id)->mSessionInitialized) << "no calls until the server knows the session";
    EXPECT_TRUE(sessionTimers().empty()) << "nothing was asked, so nothing can time out";
    auto retries = startRetryTimers();
    ASSERT_EQ(retries.size(), 1u);

    EXPECT_FALSE(retries[0]->tick()) << "still no region";

    world().mAgentRegion = TestWorld::fakeRegion();
    EXPECT_FALSE(retries[0]->tick()) << "the region has no ChatSessionRequest capability yet";
    EXPECT_TRUE(world().mP2PVoiceStarts.empty());

    world().mCapabilities["ChatSessionRequest"] = "https://sim.test/ChatSessionRequest";
    EXPECT_TRUE(retries[0]->tick());
    ASSERT_EQ(world().mP2PVoiceStarts.size(), 1u);
    EXPECT_EQ(world().mP2PVoiceStarts[0].second, session_id);
    EXPECT_EQ(sessionTimers().size(), 1u);
    EXPECT_FALSE(session(session_id)->mSessionInitialized);

    model().processSessionInitializedReply(session_id, session_id);
    EXPECT_TRUE(session(session_id)->mSessionInitialized);
}

TEST_F(IMViewTest, P2PSessionStartRetryStopsWithTheSession)
{
    LLUUID session_id = startP2P(ALICE_ID);
    ASSERT_EQ(startRetryTimers().size(), 1u);

    model().clearSession(session_id);
    EXPECT_TRUE(startRetryTimers().empty());
}

// Closing a P2P IM that's waiting to be started and opening it again gives a
// new session with the same id: only that one's retry may tell the server, or
// it's asked to start the session twice.
TEST_F(IMViewTest, ReopenedP2PSessionIsStartedOnce)
{
    LLUUID session_id = startP2P(ALICE_ID);
    model().clearSession(session_id);
    ASSERT_EQ(startP2P(ALICE_ID), session_id);

    auto retries = startRetryTimers();
    ASSERT_EQ(retries.size(), 1u);
    EXPECT_EQ(session(session_id)->mStartRetryTimer, retries[0]);

    world().mAgentRegion = TestWorld::fakeRegion();
    world().mCapabilities["ChatSessionRequest"] = "https://sim.test/ChatSessionRequest";
    EXPECT_TRUE(retries[0]->tick());
    delete retries[0]; // as LLEventTimer::updateClass() does when tick() returns true
    EXPECT_EQ(session(session_id)->mStartRetryTimer, nullptr);
    ASSERT_EQ(world().mP2PVoiceStarts.size(), 1u);
    EXPECT_EQ(world().mP2PVoiceStarts[0].second, session_id);

    // Closing the session now doesn't touch the retry that's gone.
    model().clearSession(session_id);
    EXPECT_TRUE(startRetryTimers().empty());
}

// If the server can't be told about a P2P session for as long as a sent
// request would wait for its reply, it's reported as timed out like one.  But
// the session isn't closed -- it may hold messages, typed text, or a call --
// and it's still started, if less eagerly, once it can be.
TEST_F(IMViewTest, P2PSessionThatCantBeStartedTimesOutButKeepsTrying)
{
    LLUUID session_id = startP2P(ALICE_ID);
    auto   retries    = startRetryTimers();
    ASSERT_EQ(retries.size(), 1u);
    EXPECT_EQ(retries[0]->getPeriod(), LLSessionStartRetryTimer::RETRY_PERIOD);

    world().mAgentRegion = TestWorld::fakeRegion(); // but no ChatSessionRequest capability
    for (S32 i = 1; i < LLSessionStartRetryTimer::ATTEMPTS_BEFORE_ERROR; ++i)
    {
        ASSERT_FALSE(retries[0]->tick()) << "attempt " << i;
    }
    EXPECT_TRUE(world().notificationsNamed("ChatterBoxSessionStartError").empty());

    int messages_sent = world().mReliableMessagesSent;
    EXPECT_FALSE(retries[0]->tick());
    auto errors = world().notificationsNamed("ChatterBoxSessionStartError");
    ASSERT_EQ(errors.size(), 1u);
    EXPECT_EQ(errors[0].mSubstitutions["REASON"].asString(), missing("session_initialization_timed_out_error"));
    EXPECT_EQ(errors[0].mSubstitutions["RECIPIENT"].asString(), "Alice Tester");
    EXPECT_EQ(errors[0].mPayload["session_id"].asUUID(), session_id);

    // The session stays, and so does its retry, now slower.
    ASSERT_NE(session(session_id), nullptr);
    EXPECT_FALSE(session(session_id)->mSessionInitialized);
    EXPECT_EQ(session(session_id)->mStartRetryTimer, retries[0]);
    EXPECT_EQ(retries[0]->getPeriod(), LLSessionStartRetryTimer::SLOW_RETRY_PERIOD);
    EXPECT_EQ(world().mReliableMessagesSent, messages_sent);

    // The error is only shown once.
    for (S32 i = 0; i < 5; ++i)
    {
        ASSERT_FALSE(retries[0]->tick());
    }
    EXPECT_EQ(world().notificationsNamed("ChatterBoxSessionStartError").size(), 1u);
    EXPECT_TRUE(world().mP2PVoiceStarts.empty());

    // The capability turns up: the session is started.
    world().mCapabilities["ChatSessionRequest"] = "https://sim.test/ChatSessionRequest";
    EXPECT_TRUE(retries[0]->tick());
    delete retries[0]; // as LLEventTimer::updateClass() does when tick() returns true
    EXPECT_EQ(session(session_id)->mStartRetryTimer, nullptr);
    ASSERT_EQ(world().mP2PVoiceStarts.size(), 1u);
    EXPECT_EQ(world().mP2PVoiceStarts[0].second, session_id);
    EXPECT_EQ(sessionTimers().size(), 1u) << "now waiting for the server's reply";
}

TEST_F(IMViewTest, GroupSessionSendsAStartMessageAndWaitsForTheServer)
{
    LLUUID session_id = startGroup();

    EXPECT_EQ(session_id, GROUP_ID);
    Session* s = session(session_id);
    ASSERT_NE(s, nullptr);
    EXPECT_EQ(s->mSessionType, Session::GROUP_SESSION);
    EXPECT_TRUE(s->isGroupChat());
    EXPECT_FALSE(s->isP2P());
    EXPECT_FALSE(s->isAdHoc());

    VoiceChannelRecordPtr record = channelRecord(session_id);
    ASSERT_NE(record, nullptr);
    EXPECT_FALSE(record->mGroupIsP2P);

    EXPECT_EQ(world().mReliableMessagesSent, 1); // ImprovedInstantMessage, IM_SESSION_GROUP_START
    EXPECT_FALSE(s->mSessionInitialized);
    EXPECT_EQ(sessionTimers().size(), 1u);

    EXPECT_EQ(s->mHistoryFileName, "Builders (group)");
}

TEST_F(IMViewTest, ConferenceSessionStartsTheOldWayWithoutARegion)
{
    LLUUID session_id = startConference({ ALICE_ID, BOB_ID });

    Session* s = session(session_id);
    ASSERT_NE(s, nullptr);
    EXPECT_NE(session_id, ALICE_ID);
    EXPECT_EQ(s->mSessionType, Session::ADHOC_SESSION);
    EXPECT_TRUE(s->isAdHoc());
    EXPECT_TRUE(s->isOutgoingAdHoc());
    EXPECT_FALSE(s->isGroupChat());

    EXPECT_EQ(world().mReliableMessagesSent, 1); // IM_SESSION_CONFERENCE_START
    EXPECT_FALSE(s->mSessionInitialized);
    EXPECT_EQ(sessionTimers().size(), 1u);
}

TEST_F(IMViewTest, OutgoingConferenceHistoryIsNamedByAHashOfItsParticipants)
{
    LLUUID first  = startConference({ ALICE_ID, BOB_ID }, "One");
    LLUUID second = gIMMgr->addSession("Two", IM_SESSION_CONFERENCE_START, CAROL_ID, std::vector<LLUUID>{ CAROL_ID, BOB_ID });
    ASSERT_NE(session(first), nullptr);
    ASSERT_NE(session(second), nullptr);

    LLUUID hash = session(first)->generateOutgoingAdHocHash();
    EXPECT_TRUE(hash.notNull());
    EXPECT_EQ(session(first)->mHistoryFileName, "One hash" + hash.asString());
    EXPECT_NE(session(second)->generateOutgoingAdHocHash(), hash);
}

TEST_F(IMViewTest, ConferenceHashDoesNotDependOnParticipantOrder)
{
    uuid_vec_t forward{ ALICE_ID, BOB_ID, CAROL_ID };
    uuid_vec_t backward{ CAROL_ID, BOB_ID, ALICE_ID };
    ASSERT_TRUE(model().newSession(LLUUID::generateNewID(), "A", IM_SESSION_CONFERENCE_START, ALICE_ID, forward));
    ASSERT_TRUE(model().newSession(LLUUID::generateNewID(), "B", IM_SESSION_CONFERENCE_START, CAROL_ID, backward));

    std::vector<LLUUID> hashes;
    for (const auto& entry : model().mId2SessionMap)
    {
        hashes.push_back(entry.second->generateOutgoingAdHocHash());
    }
    ASSERT_EQ(hashes.size(), 2u);
    EXPECT_EQ(hashes[0], hashes[1]);
}

TEST_F(IMViewTest, IncomingConferenceHistoryIsNamedByDateAndSessionID)
{
    LLUUID session_id("c0f00000-0000-0000-0000-00000000000c");
    ASSERT_TRUE(model().newSession(session_id, "Bob Conference", IM_SESSION_INVITE, BOB_ID, uuid_vec_t()));

    Session* s = session(session_id);
    ASSERT_NE(s, nullptr);
    EXPECT_EQ(s->mSessionType, Session::ADHOC_SESSION);
    EXPECT_FALSE(s->isOutgoingAdHoc());
    EXPECT_TRUE(s->isAdHoc());

    // "<name> <date> <first four of the session id>"
    const std::string& file_name = s->mHistoryFileName;
    EXPECT_EQ(file_name.rfind("Bob Conference date ", 0), 0u) << file_name;
    EXPECT_EQ(file_name.substr(file_name.size() - 5), " c0f0") << file_name;
}

TEST_F(IMViewTest, InvitationToAGroupIsAGroupSession)
{
    world().mGroups[GROUP_ID] = "Builders";
    ASSERT_TRUE(model().newSession(GROUP_ID, "Builders", IM_SESSION_INVITE, BOB_ID));

    Session* s = session(GROUP_ID);
    ASSERT_NE(s, nullptr);
    EXPECT_EQ(s->mSessionType, Session::GROUP_SESSION);
    EXPECT_TRUE(s->isGroupChat());
    EXPECT_FALSE(s->isAdHoc());
    EXPECT_EQ(s->mHistoryFileName, "Builders (group)");
    // Accepting an invitation needs no start message.
    EXPECT_TRUE(s->mSessionInitialized);
}

TEST_F(IMViewTest, P2PHistoryIsNamedByTheResidentsUsername)
{
    addName(ALICE_ID, "Alice", "Tester", "Ali");
    Session* s = session(startP2P(ALICE_ID, "Ali"));
    ASSERT_NE(s, nullptr);
    EXPECT_EQ(s->mHistoryFileName, "alice.tester");
}

TEST_F(IMViewTest, P2PHistoryForAnUnknownResidentIsNamedFromTheSessionName)
{
    Session* s = session(startP2P(BOB_ID, "Bob Builder"));
    ASSERT_NE(s, nullptr);
    EXPECT_EQ(s->mHistoryFileName, "bob.builder");
}

TEST_F(IMViewTest, NewSessionNeedsANameAndANewID)
{
    LLUUID session_id = LLUUID::generateNewID();
    EXPECT_FALSE(model().newSession(session_id, "", IM_NOTHING_SPECIAL, ALICE_ID));
    EXPECT_EQ(session(session_id), nullptr);

    EXPECT_TRUE(model().newSession(session_id, "Alice", IM_NOTHING_SPECIAL, ALICE_ID));
    Session* first = session(session_id);
    EXPECT_FALSE(model().newSession(session_id, "Alice again", IM_NOTHING_SPECIAL, ALICE_ID));
    EXPECT_EQ(session(session_id), first);
    EXPECT_EQ(first->mName, "Alice");
}

TEST_F(IMViewTest, NewSessionTellsObserversAndPrioritizesDirectHistory)
{
    LLUUID session_id = LLUUID::generateNewID();
    ASSERT_TRUE(model().newSession(session_id, "Alice", IM_NOTHING_SPECIAL, ALICE_ID, LLSD(), true));

    ASSERT_EQ(mObserver.mEvents.size(), 1u);
    EXPECT_EQ(mObserver.mEvents[0].mWhat, "added");
    EXPECT_EQ(mObserver.mEvents[0].mSessionID, session_id);
    EXPECT_EQ(mObserver.mEvents[0].mName, "Alice");
    EXPECT_EQ(mObserver.mEvents[0].mOtherID, ALICE_ID);
    EXPECT_TRUE(mObserver.mEvents[0].mHasOfflineMsg);
    EXPECT_EQ(world().mPrioritizedResidents, std::vector<LLUUID>{ ALICE_ID });

    startGroup();
    EXPECT_EQ(world().mPrioritizedResidents, std::vector<LLUUID>{ ALICE_ID });
}

TEST_F(IMViewTest, SessionStartedWithVoiceInfoIsAVoiceCall)
{
    LLUUID im_session    = startP2P(ALICE_ID);
    LLUUID voice_session = startP2P(BOB_ID, "Bob", channelInfo("sip:bob"));
    EXPECT_FALSE(gIMMgr->isVoiceCall(im_session));
    EXPECT_TRUE(gIMMgr->isVoiceCall(voice_session));
    EXPECT_FALSE(gIMMgr->isVoiceCall(LLUUID::generateNewID()));
}

TEST_F(IMViewTest, UnknownSessionLookupsReturnDefaults)
{
    LLUUID nobody = LLUUID::generateNewID();
    EXPECT_EQ(model().getName(nobody), missing("no_session_message"));
    EXPECT_EQ(model().getNumUnread(nobody), -1);
    EXPECT_EQ(model().getOtherParticipantID(nobody), LLUUID::null);
    EXPECT_EQ(model().getType(nobody), IM_COUNT);
    EXPECT_EQ(model().getVoiceChannel(nobody), nullptr);
    EXPECT_EQ(model().getSpeakerManager(nobody), nullptr);
    EXPECT_EQ(model().getHistoryFileName(nobody), "");
    EXPECT_FALSE(model().clearSession(nobody));
}

//============================================================================
// LLIMMgr::addSession()
//============================================================================

TEST_F(IMViewTest, AddSessionTellsObserversItWasAddedAndStarted)
{
    LLUUID session_id = startP2P(ALICE_ID);
    EXPECT_EQ(mObserver.what(), (std::vector<std::string>{ "added", "started" }));
    EXPECT_EQ(mObserver.mEvents[1].mSessionID, session_id);
}

TEST_F(IMViewTest, AddSessionNeedsANameAndParticipants)
{
    EXPECT_EQ(gIMMgr->addSession("", IM_NOTHING_SPECIAL, ALICE_ID), LLUUID::null);
    EXPECT_EQ(gIMMgr->addSession("Alice", IM_NOTHING_SPECIAL, ALICE_ID, std::vector<LLUUID>()), LLUUID::null);
    EXPECT_TRUE(model().mId2SessionMap.empty());
    EXPECT_TRUE(mObserver.mEvents.empty());
}

TEST_F(IMViewTest, AddingAnExistingSessionActivatesIt)
{
    LLUUID session_id = startP2P(ALICE_ID);
    Session* s        = session(session_id);
    mObserver.mEvents.clear();

    EXPECT_EQ(startP2P(ALICE_ID, "Another name"), session_id);
    EXPECT_EQ(session(session_id), s);
    ASSERT_EQ(mObserver.what(), std::vector<std::string>{ "activated" });
    EXPECT_EQ(mObserver.mEvents[0].mName, "Alice Tester");
}

TEST_F(IMViewTest, AddingAnExistingSessionWithNewChannelInfoReplacesItsChannel)
{
    LLUUID          session_id = startP2P(ALICE_ID, "Alice", channelInfo("sip:one"));
    LLVoiceChannel* old_channel = channel(session_id);
    VoiceChannelRecordPtr old_record = world().recordFor(old_channel);

    startP2P(ALICE_ID, "Alice", channelInfo("sip:two"));

    EXPECT_EQ(old_record->mDeactivations, 1);
    EXPECT_EQ(old_record->mChannel, nullptr); // destroyed
    VoiceChannelRecordPtr new_record = channelRecord(session_id);
    ASSERT_NE(new_record, nullptr);
    EXPECT_NE(new_record, old_record);
    // The speaker manager moves to the new channel.
    EXPECT_EQ(world().mSpeakerMgrs.size(), 1u);
}

TEST_F(IMViewTest, AddingAnExistingSessionWithTheSameChannelInfoKeepsItsChannel)
{
    LLUUID session_id = startP2P(ALICE_ID, "Alice");
    LLVoiceChannel* original = channel(session_id);
    original->setChannelInfo(channelInfo("sip:one"));

    startP2P(ALICE_ID, "Alice", channelInfo("sip:one"));

    EXPECT_EQ(channel(session_id), original);
    EXPECT_EQ(world().recordFor(original)->mDeactivations, 0);
}

TEST_F(IMViewTest, AddingAnExistingSessionWithoutChannelInfoRebuildsAnIdleChannel)
{
    LLUUID session_id = startP2P(ALICE_ID, "Alice");
    VoiceChannelRecordPtr original = channelRecord(session_id);

    startP2P(ALICE_ID, "Alice");

    EXPECT_EQ(original->mDeactivations, 1);
    EXPECT_EQ(original->mChannel, nullptr);
    EXPECT_NE(channel(session_id), nullptr);
}

// Auto-accepting an invite for a call already started re-adds the session
// with no channel info.  Rebuilding its channel would start a new call,
// whose request re-invites the other party -- who then does the same.
TEST_F(IMViewTest, AddingAnExistingSessionWithoutChannelInfoKeepsAStartedCall)
{
    LLUUID session_id = startP2P(ALICE_ID, "Alice");
    LLVoiceChannel* original = channel(session_id);
    TestWorld::setChannelState(original, LLVoiceChannel::STATE_CALL_STARTED);

    startP2P(ALICE_ID, "Alice");

    EXPECT_EQ(channel(session_id), original);
    EXPECT_EQ(world().recordFor(original)->mDeactivations, 0);
}

TEST_F(IMViewTest, AddingAnOutgoingConferenceWithTheSameParticipantsReusesIt)
{
    LLUUID first = startConference({ ALICE_ID, BOB_ID });
    mObserver.mEvents.clear();

    LLUUID second = gIMMgr->addSession("Again", IM_SESSION_CONFERENCE_START, BOB_ID, std::vector<LLUUID>{ BOB_ID, ALICE_ID });

    EXPECT_EQ(second, first);
    EXPECT_EQ(model().mId2SessionMap.size(), 1u);
    EXPECT_EQ(mObserver.what(), std::vector<std::string>{ "activated" });
}

TEST_F(IMViewTest, FindAdHocSessionNeedsExactlyTheSameParticipants)
{
    LLUUID session_id = startConference({ ALICE_ID, BOB_ID });

    EXPECT_EQ(model().findAdHocIMSession({ BOB_ID, ALICE_ID }), session(session_id));
    EXPECT_EQ(model().findAdHocIMSession({ ALICE_ID }), nullptr);
    EXPECT_EQ(model().findAdHocIMSession({ ALICE_ID, BOB_ID, CAROL_ID }), nullptr);
    EXPECT_EQ(model().findAdHocIMSession({ ALICE_ID, CAROL_ID }), nullptr);
    EXPECT_EQ(model().findAdHocIMSession({}), nullptr);
}

TEST_F(IMViewTest, FindAdHocSessionIgnoresOtherSessionTypes)
{
    startP2P(ALICE_ID);
    startGroup();
    EXPECT_EQ(model().findAdHocIMSession({ ALICE_ID }), nullptr);
    EXPECT_EQ(model().findAdHocIMSession({ GROUP_ID }), nullptr);
}

TEST_F(IMViewTest, StartingAP2PSessionWithAMutedResidentSaysSo)
{
    world().mMuted[ALICE_ID] = 0;
    LLUUID session_id = startP2P(ALICE_ID);
    EXPECT_EQ(texts(session_id), std::vector<std::string>{ missing("muted_message") });

    LLUUID group_session = startGroup();
    EXPECT_TRUE(texts(group_session).empty());
}

//============================================================================
// Leaving sessions
//============================================================================

TEST_F(IMViewTest, LeavingASessionTellsTheServerAndRemovesIt)
{
    LLUUID session_id = startP2P(ALICE_ID);
    VoiceChannelRecordPtr channel_record = channelRecord(session_id);
    SpeakerMgrRecordPtr   speaker_record = speakerRecord(session_id);
    gIMMgr->addPendingAgentListUpdates(session_id, LLSD().with("updates", LLSD().with(BOB_ID.asString(), "ENTER")));
    mObserver.mEvents.clear();

    EXPECT_TRUE(gIMMgr->leaveSession(session_id));

    auto leaves = sentIMs(IM_SESSION_LEAVE);
    ASSERT_EQ(leaves.size(), 1u);
    EXPECT_EQ(leaves[0].mToID, ALICE_ID);
    EXPECT_EQ(leaves[0].mSessionID, session_id);
    EXPECT_EQ(leaves[0].mFromName, "Test Resident");

    EXPECT_FALSE(gIMMgr->hasSession(session_id));
    EXPECT_EQ(mObserver.what(), std::vector<std::string>{ "removed" });
    EXPECT_EQ(channel_record->mDeactivations, 1);
    EXPECT_EQ(channel_record->mChannel, nullptr);
    EXPECT_EQ(speaker_record->mSpeakerMgr, nullptr);
    EXPECT_TRUE(gIMMgr->getPendingAgentListUpdates(session_id).isUndefined());
}

TEST_F(IMViewTest, LeavingAnUnknownSessionDoesNothing)
{
    EXPECT_FALSE(gIMMgr->leaveSession(LLUUID::generateNewID()));
    EXPECT_TRUE(world().mSentIMs.empty());
}

TEST_F(IMViewTest, LeaveMessageNeedsASessionID)
{
    LLIMModel::sendLeaveSession(LLUUID::null, ALICE_ID);
    EXPECT_TRUE(world().mSentIMs.empty());
    EXPECT_EQ(world().mReliableMessagesSent, 0);
}

//============================================================================
// Messages in the model
//============================================================================

TEST_F(IMViewTest, MessageFromAParticipantIsStoredCountedLoggedAndSignalled)
{
    LLUUID session_id = startP2P(ALICE_ID);
    model().addMessage(session_id, "Alice Tester", ALICE_ID, "hello", true, false, 1234);

    auto msgs = messages(session_id);
    ASSERT_EQ(msgs.size(), 1u);
    EXPECT_EQ(msgs[0]["from"].asString(), "Alice Tester");
    EXPECT_EQ(msgs[0]["from_id"].asUUID(), ALICE_ID);
    EXPECT_EQ(msgs[0]["message"].asString(), "hello");
    EXPECT_EQ(msgs[0]["timestamp"].asInteger(), 1234);
    EXPECT_EQ(msgs[0]["time"].asString(), "1234"); // the time without the date
    EXPECT_EQ(msgs[0]["index"].asInteger(), 0);
    EXPECT_FALSE(msgs[0]["is_history"].asBoolean());
    EXPECT_FALSE(msgs[0]["is_region_msg"].asBoolean());

    EXPECT_EQ(model().getNumUnread(session_id), 1);
    EXPECT_EQ(session(session_id)->mParticipantUnreadMessageCount, 1);

    ASSERT_EQ(world().mLoggedLines.size(), 1u);
    EXPECT_EQ(world().mLoggedLines[0].first, "alice.tester");
    EXPECT_EQ(world().mLoggedLines[0].second, "Alice Tester: hello");
    EXPECT_EQ(world().mConversationLogCaches, 1);

    EXPECT_EQ(world().mRecentPeople, std::vector<LLUUID>{ ALICE_ID });

    ASSERT_EQ(mNewMessages.size(), 1u);
    const LLSD& signalled = mNewMessages[0];
    EXPECT_EQ(signalled["session_id"].asUUID(), session_id);
    EXPECT_EQ(signalled["num_unread"].asInteger(), 1);
    EXPECT_EQ(signalled["participant_unread"].asInteger(), 1);
    EXPECT_EQ(signalled["message"].asString(), "hello");
    EXPECT_EQ(signalled["from"].asString(), "Alice Tester");
    EXPECT_EQ(signalled["from_id"].asUUID(), ALICE_ID);
    EXPECT_EQ(signalled["time"].asString(), "date 1234");
    EXPECT_EQ(signalled["session_type"].asInteger(), Session::P2P_SESSION);
}

TEST_F(IMViewTest, MessageTellsTheSpeakerManagerWhoChatted)
{
    LLUUID session_id = startP2P(ALICE_ID);
    model().addMessage(session_id, "Alice", ALICE_ID, "hi");
    model().addMessage(session_id, SYSTEM_FROM, LLUUID::null, "system");

    SpeakerMgrRecordPtr speakers = speakerRecord(session_id);
    EXPECT_EQ(speakers->mChatted, std::vector<LLUUID>{ ALICE_ID });
    ASSERT_EQ(speakers->mTyping.size(), 1u);
    EXPECT_EQ(speakers->mTyping[0], std::make_pair(ALICE_ID, false));
}

TEST_F(IMViewTest, MessagesAreKeptNewestFirst)
{
    LLUUID session_id = startGroup();
    model().addMessage(session_id, "Alice", ALICE_ID, "one");
    model().addMessage(session_id, "Bob", BOB_ID, "two");
    model().addMessage(session_id, "Alice", ALICE_ID, "three");

    EXPECT_EQ(texts(session_id), (std::vector<std::string>{ "three", "two", "one" }));
    auto msgs = messages(session_id);
    EXPECT_EQ(msgs[0]["index"].asInteger(), 2);
    EXPECT_EQ(msgs[2]["index"].asInteger(), 0);
}

TEST_F(IMViewTest, SystemAndOwnMessagesAreNotParticipantUnread)
{
    LLUUID session_id = startP2P(ALICE_ID);
    model().addMessage(session_id, SYSTEM_FROM, LLUUID::null, "system");
    model().addMessage(session_id, "Test Resident", AGENT_ID, "mine");
    model().addMessage(session_id, "Somebody", LLUUID::null, "no id");

    EXPECT_EQ(model().getNumUnread(session_id), 3);
    EXPECT_EQ(session(session_id)->mParticipantUnreadMessageCount, 0);
}

TEST_F(IMViewTest, InteractiveSystemMessageIsFromTheSystemButCountsAsParticipantUnread)
{
    LLUUID session_id = startP2P(ALICE_ID);
    model().addMessage(session_id, INTERACTIVE_SYSTEM_FROM, LLUUID::null, "click me");

    EXPECT_EQ(messages(session_id)[0]["from"].asString(), SYSTEM_FROM);
    EXPECT_EQ(session(session_id)->mParticipantUnreadMessageCount, 1);
}

TEST_F(IMViewTest, MessageIsNotLoggedWhenAskedNotTo)
{
    LLUUID session_id = startP2P(ALICE_ID);
    model().addMessage(session_id, "Alice", ALICE_ID, "secret", false);
    EXPECT_TRUE(world().mLoggedLines.empty());
    EXPECT_EQ(texts(session_id), std::vector<std::string>{ "secret" });
}

TEST_F(IMViewTest, MessageIsNotLoggedWhenTranscriptsAreOff)
{
    gSavedPerAccountSettings.setS32("KeepConversationLogTranscripts", 1);
    LLUUID session_id = startP2P(ALICE_ID);
    model().addMessage(session_id, "Alice", ALICE_ID, "hi");
    EXPECT_TRUE(world().mLoggedLines.empty());
    // The conversation log still hears of it.
    EXPECT_EQ(world().mConversationLogCaches, 1);
}

TEST_F(IMViewTest, LoggedMessageUsesTheSendersCompleteNameIfTheyHaveADisplayName)
{
    addName(BOB_ID, "Bob", "Builder", "Bobby");
    addName(CAROL_ID, "Carol", "Resident");
    LLUUID session_id = startGroup();

    model().addMessage(session_id, "Bob Builder", BOB_ID, "one");
    model().addMessage(session_id, "Carol Resident", CAROL_ID, "two");

    ASSERT_EQ(world().mLoggedLines.size(), 2u);
    EXPECT_EQ(world().mLoggedLines[0].second, "Bobby (bob.builder): one");
    EXPECT_EQ(world().mLoggedLines[1].second, "Carol Resident: two");
}

TEST_F(IMViewTest, MessageToAnUnknownSessionIsDropped)
{
    model().addMessage(LLUUID::generateNewID(), "Alice", ALICE_ID, "hello");
    EXPECT_TRUE(mNewMessages.empty());
    EXPECT_TRUE(world().mLoggedLines.empty());
    EXPECT_EQ(model().addMessageSilently(LLUUID::generateNewID(), "Alice", ALICE_ID, "hello"), nullptr);
}

TEST_F(IMViewTest, SilentMessageIsNotSignalled)
{
    LLUUID session_id = startP2P(ALICE_ID);
    EXPECT_EQ(model().addMessageSilently(session_id, "Alice", ALICE_ID, "psst"), session(session_id));
    EXPECT_EQ(texts(session_id), std::vector<std::string>{ "psst" });
    EXPECT_EQ(model().getNumUnread(session_id), 1);
    EXPECT_TRUE(mNewMessages.empty());
    EXPECT_TRUE(world().mRecentPeople.empty());
}

TEST_F(IMViewTest, ParticipantsInGroupChatsAreNotRecentPeople)
{
    LLUUID group_session = startGroup();
    model().addMessage(group_session, "Bob", BOB_ID, "hi");
    EXPECT_TRUE(world().mRecentPeople.empty());

    LLUUID conference = startConference({ ALICE_ID, BOB_ID });
    model().addMessage(conference, "Bob", BOB_ID, "hi");
    EXPECT_EQ(world().mRecentPeople, std::vector<LLUUID>{ BOB_ID });
}

TEST_F(IMViewTest, DirectMessageWithoutATimestampIsStampedNow)
{
    LLUUID session_id = startP2P(ALICE_ID);
    U32    before     = static_cast<U32>(time_corrected());
    model().addMessage(session_id, "Alice", ALICE_ID, "now");

    LLSD msg = messages(session_id)[0];
    EXPECT_GE(static_cast<U32>(msg["timestamp"].asInteger()), before);
    EXPECT_EQ(msg["chat_service_time_source"].asString(), "local");
    EXPECT_EQ(msg["chat_service_original_text"].asString(), "now");
}

TEST_F(IMViewTest, DirectMessageWithATimestampKeepsIt)
{
    LLUUID session_id = startP2P(ALICE_ID);
    model().addMessage(session_id, "Alice", ALICE_ID, "then", true, false, 1000);

    LLSD msg = messages(session_id)[0];
    EXPECT_EQ(msg["timestamp"].asInteger(), 1000);
    EXPECT_EQ(msg["chat_service_time_source"].asString(), "sent");
}

TEST_F(IMViewTest, GroupMessageWithoutATimestampIsNotStamped)
{
    LLUUID session_id = startGroup();
    model().addMessage(session_id, "Bob", BOB_ID, "whenever");

    LLSD msg = messages(session_id)[0];
    EXPECT_EQ(msg["timestamp"].asInteger(), 0);
    EXPECT_FALSE(msg.has("chat_service_time_source"));
}

TEST_F(IMViewTest, TranslatedMessageCarriesTheTranslation)
{
    gSavedSettings.setBOOL("TranslateChat", true);
    LLUUID session_id = startP2P(ALICE_ID);

    model().addMessage(session_id, "Alice", ALICE_ID, "hello", true, false, 77);
    model().addMessage(session_id, SYSTEM_FROM, LLUUID::null, "system text");

    EXPECT_EQ(texts(session_id), (std::vector<std::string>{ "system text", "hello (traduit hello)" }));
    // The original text is what the history service matches on.
    EXPECT_EQ(messages(session_id)[1]["chat_service_original_text"].asString(), "hello");
    EXPECT_EQ(messages(session_id)[1]["timestamp"].asInteger(), 77);
    ASSERT_EQ(world().mLoggedLines.size(), 2u);
    EXPECT_EQ(world().mLoggedLines[0].second, "Alice: hello (traduit hello)");
}

TEST_F(IMViewTest, GettingMessagesMarksThemRead)
{
    LLUUID session_id = startP2P(ALICE_ID);
    model().addMessage(session_id, "Alice", ALICE_ID, "one");
    model().addMessage(session_id, "Alice", ALICE_ID, "two");
    model().addMessage(session_id, "Alice", ALICE_ID, "three");

    std::list<LLSD> got;
    model().getMessages(session_id, got, 1);
    ASSERT_EQ(got.size(), 2u);
    EXPECT_EQ(got.front()["message"].asString(), "three");
    EXPECT_EQ(got.back()["message"].asString(), "two");

    EXPECT_EQ(model().getNumUnread(session_id), 0);
    EXPECT_EQ(session(session_id)->mParticipantUnreadMessageCount, 0);
    ASSERT_EQ(mNoUnreadMessages.size(), 1u);
    EXPECT_EQ(mNoUnreadMessages[0]["session_id"].asUUID(), session_id);
    EXPECT_EQ(mNoUnreadMessages[0]["num_unread"].asInteger(), 0);
}

TEST_F(IMViewTest, GettingMessagesSilentlyLeavesThemUnread)
{
    LLUUID session_id = startP2P(ALICE_ID);
    model().addMessage(session_id, "Alice", ALICE_ID, "one");

    std::list<LLSD> got;
    model().getMessages(session_id, got, 0, false);
    EXPECT_EQ(got.size(), 1u);
    EXPECT_EQ(model().getNumUnread(session_id), 1);
    EXPECT_TRUE(mNoUnreadMessages.empty());
}

TEST_F(IMViewTest, UnreadTotalsAddUpEverySession)
{
    LLUUID p2p   = startP2P(ALICE_ID);
    LLUUID group = startGroup();
    model().addMessage(p2p, "Alice", ALICE_ID, "one");
    model().addMessage(p2p, SYSTEM_FROM, LLUUID::null, "two");
    model().addMessage(group, "Bob", BOB_ID, "three");

    EXPECT_EQ(gIMMgr->getNumberOfUnreadIM(), 3);
    EXPECT_EQ(gIMMgr->getNumberOfUnreadParticipantMessages(), 2);
}

TEST_F(IMViewTest, ClearingForHistoryDeletionEmptiesTheSession)
{
    LLUUID session_id = startP2P(ALICE_ID);
    model().addMessage(session_id, "Alice", ALICE_ID, "one");
    session(session_id)->mHasOfflineMessage = true;

    session(session_id)->clearForHistoryDeletion();

    EXPECT_TRUE(messages(session_id).empty());
    EXPECT_EQ(model().getNumUnread(session_id), 0);
    EXPECT_EQ(session(session_id)->mParticipantUnreadMessageCount, 0);
    EXPECT_FALSE(session(session_id)->mHasOfflineMessage);
}

//============================================================================
// Sending
//============================================================================

TEST_F(IMViewTest, SendingAP2PMessagePacksItAndEchoesItLocally)
{
    world().addBuddy(ALICE_ID, true);
    LLUUID session_id = startP2P(ALICE_ID);

    LLIMModel::sendMessage("hi there", session_id, ALICE_ID, IM_NOTHING_SPECIAL);

    ASSERT_EQ(world().mSentIMs.size(), 1u);
    const SentIM& im = world().mSentIMs[0];
    EXPECT_EQ(im.mToID, ALICE_ID);
    EXPECT_EQ(im.mFromName, "Test Resident");
    EXPECT_EQ(im.mMessage, "hi there");
    EXPECT_EQ(im.mOffline, IM_ONLINE);
    EXPECT_EQ(im.mDialog, IM_NOTHING_SPECIAL);
    EXPECT_EQ(im.mSessionID, session_id);
    EXPECT_EQ(world().mReliableMessagesSent, 1);

    auto msgs = messages(session_id);
    ASSERT_EQ(msgs.size(), 1u);
    EXPECT_EQ(msgs[0]["from"].asString(), "Test Resident");
    EXPECT_EQ(msgs[0]["from_id"].asUUID(), AGENT_ID);
    EXPECT_EQ(msgs[0]["message"].asString(), "hi there");
    EXPECT_EQ(session(session_id)->mParticipantUnreadMessageCount, 0);

    EXPECT_EQ(world().mDirectMessageActivity, std::vector<LLUUID>{ ALICE_ID });
    ASSERT_EQ(world().mAutoRemovedMutes.size(), 1u);
    EXPECT_EQ(world().mAutoRemovedMutes[0].first, ALICE_ID);
    EXPECT_EQ(world().mAutoRemovedMutes[0].second, static_cast<int>(LLMuteList::AR_IM));

    SpeakerMgrRecordPtr speakers = speakerRecord(session_id);
    EXPECT_EQ(std::count(speakers->mChatted.begin(), speakers->mChatted.end(), AGENT_ID), 2); // the echo and the send
    EXPECT_EQ(std::count(world().mRecentPeople.begin(), world().mRecentPeople.end(), ALICE_ID), 1);
}

TEST_F(IMViewTest, SendingToAnOfflineFriendSendsAnOfflineMessage)
{
    world().addBuddy(ALICE_ID, false);
    LLUUID session_id = startP2P(ALICE_ID);
    LLIMModel::sendMessage("later", session_id, ALICE_ID, IM_NOTHING_SPECIAL);
    ASSERT_EQ(world().mSentIMs.size(), 1u);
    EXPECT_EQ(world().mSentIMs[0].mOffline, IM_OFFLINE);
}

TEST_F(IMViewTest, SendingToAGroupSendsASessionMessageWithoutAnEcho)
{
    LLUUID session_id = startGroup();
    world().mReliableMessagesSent = 0;

    LLIMModel::sendMessage("hello all", session_id, GROUP_ID, IM_SESSION_GROUP_START);

    ASSERT_EQ(world().mSentIMs.size(), 1u);
    EXPECT_EQ(world().mSentIMs[0].mDialog, IM_SESSION_SEND);
    EXPECT_EQ(world().mSentIMs[0].mToID, GROUP_ID);
    // The server echoes group chat back.
    EXPECT_TRUE(messages(session_id).empty());
    EXPECT_TRUE(world().mAutoRemovedMutes.empty());
    EXPECT_TRUE(world().mRecentPeople.empty());
    EXPECT_TRUE(world().mDirectMessageActivity.empty());
}

TEST_F(IMViewTest, SendingToAConferenceAddsItsSpeakersToRecentPeople)
{
    LLUUID session_id = startConference({ ALICE_ID, BOB_ID });
    world().mSpeakerList = { ALICE_ID, BOB_ID, CAROL_ID };

    LLIMModel::sendMessage("hello", session_id, ALICE_ID, IM_SESSION_CONFERENCE_START);

    EXPECT_EQ(world().mSentIMs.back().mDialog, IM_SESSION_SEND);
    EXPECT_EQ(world().mRecentPeople, (std::vector<LLUUID>{ ALICE_ID, BOB_ID, CAROL_ID }));
}

TEST_F(IMViewTest, ReplyingToAnInvitationAddsNoRecentPeople)
{
    LLUUID session_id("c0f00000-0000-0000-0000-00000000000c");
    ASSERT_TRUE(model().newSession(session_id, "Conference", IM_SESSION_INVITE, session_id));

    LLIMModel::sendMessage("hello", session_id, session_id, IM_SESSION_INVITE);

    EXPECT_EQ(world().mSentIMs.back().mDialog, IM_SESSION_SEND);
    EXPECT_TRUE(world().mRecentPeople.empty());
}

TEST_F(IMViewTest, SendingWithoutASessionAddsTheRecipientToRecentPeople)
{
    LLIMModel::sendMessage("hi", LLUUID::generateNewID(), BOB_ID, IM_NOTHING_SPECIAL);
    EXPECT_EQ(world().mRecentPeople, std::vector<LLUUID>{ BOB_ID });
}

TEST_F(IMViewTest, TypingStateIsSentAsATypingIM)
{
    LLUUID session_id = startP2P(ALICE_ID);
    LLIMModel::sendTypingState(session_id, ALICE_ID, true);
    LLIMModel::sendTypingState(session_id, ALICE_ID, false);

    ASSERT_EQ(world().mSentIMs.size(), 2u);
    EXPECT_EQ(world().mSentIMs[0].mDialog, IM_TYPING_START);
    EXPECT_EQ(world().mSentIMs[1].mDialog, IM_TYPING_STOP);
    EXPECT_EQ(world().mSentIMs[0].mMessage, "typing");
    EXPECT_EQ(world().mSentIMs[0].mToID, ALICE_ID);
    EXPECT_EQ(world().mSentIMs[0].mSessionID, session_id);
}

//============================================================================
// History
//============================================================================

TEST_F(IMViewTest, GroupHistoryIsLoadedFromTheLegacyLog)
{
    startGroup();
    EXPECT_EQ(world().mHistoryLoads, std::vector<std::string>{ "Builders (group)" });
    EXPECT_TRUE(world().mDirectHistoryLoads.empty());
}

TEST_F(IMViewTest, HistoryIsNotLoadedWhenItIsHidden)
{
    gSavedPerAccountSettings.setBOOL("LogShowHistory", false);
    startGroup();
    startP2P(ALICE_ID);
    EXPECT_TRUE(world().mHistoryLoads.empty());
    EXPECT_TRUE(world().mDirectHistoryLoads.empty());
}

TEST_F(IMViewTest, DirectHistoryIsPublishedAroundLiveMessages)
{
    LLUUID session_id = startP2P(ALICE_ID);
    ASSERT_EQ(world().mDirectHistoryLoads.count(ALICE_ID), 1u);
    EXPECT_TRUE(session(session_id)->isChatHistoryLoading());
    EXPECT_TRUE(world().mHistoryLoads.empty());

    model().addMessage(session_id, "Alice", ALICE_ID, "live", true, false, 3000);

    LLSD older;
    older["from"]      = "Alice";
    older["from_id"]   = ALICE_ID;
    older["message"]   = "old";
    older["timestamp"] = 1000;
    world().mDirectHistoryLoads[ALICE_ID]({ older });

    EXPECT_FALSE(session(session_id)->isChatHistoryLoading());
    auto msgs = messages(session_id);
    ASSERT_EQ(msgs.size(), 2u);
    EXPECT_EQ(msgs[0]["message"].asString(), "live");
    EXPECT_FALSE(msgs[0]["is_history"].asBoolean());
    EXPECT_EQ(msgs[0]["index"].asInteger(), 1);
    EXPECT_EQ(msgs[1]["message"].asString(), "old");
    EXPECT_TRUE(msgs[1]["is_history"].asBoolean());
    EXPECT_EQ(msgs[1]["index"].asInteger(), 0);
}

TEST_F(IMViewTest, DirectHistoryPublishedAfterHistoryIsHiddenIsIgnored)
{
    LLUUID session_id = startP2P(ALICE_ID);
    gSavedPerAccountSettings.setBOOL("LogShowHistory", false);

    LLSD older;
    older["message"]   = "old";
    older["timestamp"] = 1000;
    world().mDirectHistoryLoads[ALICE_ID]({ older });

    EXPECT_TRUE(messages(session_id).empty());
}

TEST_F(IMViewTest, HidingHistoryDropsHistoricalRowsButKeepsLiveOnes)
{
    LLUUID session_id = startP2P(ALICE_ID);
    model().addMessage(session_id, "Alice", ALICE_ID, "live", true, false, 3000);
    LLSD older;
    older["message"]   = "old";
    older["timestamp"] = 1000;
    world().mDirectHistoryLoads[ALICE_ID]({ older });
    ASSERT_EQ(messages(session_id).size(), 2u);

    gSavedPerAccountSettings.setBOOL("LogShowHistory", false);
    session(session_id)->loadHistory();

    EXPECT_EQ(texts(session_id), std::vector<std::string>{ "live" });
}

TEST_F(IMViewTest, ReloadingDirectHistoriesReloadsOnlyP2PSessions)
{
    startP2P(ALICE_ID);
    startGroup();
    world().mDirectHistoryLoads.clear();
    world().mHistoryLoads.clear();

    model().reloadDirectHistories();

    EXPECT_EQ(world().mDirectHistoryLoads.count(ALICE_ID), 1u);
    EXPECT_TRUE(world().mHistoryLoads.empty());
}

TEST_F(IMViewTest, LocalHistoryCacheRowsAreAddedAsHistory)
{
    LLUUID session_id = startGroup();

    LLSD row;
    row[LL_IM_FROM]      = "Bob";
    row[LL_IM_FROM_ID]   = BOB_ID;
    row[LL_IM_TEXT]      = "cached";
    row[LL_IM_TIME]      = "10:00";
    row[LL_IM_DATE_TIME] = "2026/01/01 10:00";
    session(session_id)->addMessagesFromHistoryCache({ row });

    auto msgs = messages(session_id);
    ASSERT_EQ(msgs.size(), 1u);
    EXPECT_EQ(msgs[0]["from"].asString(), "Bob");
    EXPECT_EQ(msgs[0]["from_id"].asUUID(), BOB_ID);
    EXPECT_EQ(msgs[0]["message"].asString(), "cached");
    EXPECT_EQ(msgs[0]["time"].asString(), "10:00");
    EXPECT_TRUE(msgs[0]["is_history"].asBoolean());
    EXPECT_EQ(session(session_id)->mLastHistoryCacheDateTime, "2026/01/01 10:00");
    EXPECT_EQ(session(session_id)->mLastHistoryCacheMsgs.size(), 1u);
}

namespace
{
    LLSD serverRow(const std::string& from, const LLUUID& from_id, const std::string& text, S32 timestamp,
                   const std::string& datetime = "")
    {
        LLSD row;
        row[LL_IM_FROM]    = from;
        row[LL_IM_FROM_ID] = from_id;
        row[LL_IM_TEXT]    = text;
        row[LL_IM_TIME]    = timestamp;
        if (!datetime.empty())
        {
            row[LL_IM_DATE_TIME] = datetime;
        }
        return row;
    }
}

TEST_F(IMViewTest, ServerHistoryThatIsNotAnArrayOrIsEmptyIsIgnored)
{
    LLUUID session_id = startGroup();
    session(session_id)->addMessagesFromServerHistory(LLSD("nope"), "", "", 0);
    session(session_id)->addMessagesFromServerHistory(LLSD::emptyArray(), "", "", 0);
    EXPECT_TRUE(messages(session_id).empty());
}

TEST_F(IMViewTest, ServerHistoryOfJustTheMessageThatOpenedTheChatIsIgnored)
{
    LLUUID session_id = startGroup();
    model().addMessage(session_id, "Bob", BOB_ID, "latest", true, false, 1000);

    LLSD history = LLSD::emptyArray();
    history.append(serverRow("Bob", BOB_ID, "latest", 1000));
    session(session_id)->addMessagesFromServerHistory(history, "Bob", "latest", 1000);

    EXPECT_EQ(texts(session_id), std::vector<std::string>{ "latest" });
}

TEST_F(IMViewTest, ServerHistoryForAnOpenedChatIsAddedAndLogged)
{
    LLUUID session_id = startGroup();
    world().mLoggedLines.clear();

    LLSD history = LLSD::emptyArray();
    history.append(serverRow("Alice", ALICE_ID, "first", 900));
    history.append(serverRow("Bob", BOB_ID, "second", 950));
    session(session_id)->addMessagesFromServerHistory(history, "", "", 0);

    auto msgs = messages(session_id);
    ASSERT_EQ(msgs.size(), 2u);
    EXPECT_EQ(msgs[0]["message"].asString(), "second");
    EXPECT_EQ(msgs[0]["from_id"].asUUID(), BOB_ID);
    EXPECT_EQ(msgs[0]["timestamp"].asInteger(), 950);
    EXPECT_EQ(msgs[0]["time"].asString(), "950");
    EXPECT_TRUE(msgs[0]["is_history"].asBoolean());
    EXPECT_EQ(msgs[1]["message"].asString(), "first");

    ASSERT_EQ(world().mLoggedLines.size(), 2u);
    EXPECT_EQ(world().mLoggedLines[0], std::make_pair(std::string("Builders (group)"), std::string("Alice: first")));
}

TEST_F(IMViewTest, ServerHistoryGoesBeforeTheMessageThatOpenedTheChat)
{
    LLUUID session_id = startGroup();
    model().addMessage(session_id, "Bob", BOB_ID, "latest", true, false, 1000);
    world().mLoggedLines.clear();

    LLSD history = LLSD::emptyArray();
    history.append(serverRow("Alice", ALICE_ID, "a", 900));
    history.append(serverRow("Bob", BOB_ID, "b", 950));
    history.append(serverRow("Bob", BOB_ID, "latest", 1000));
    session(session_id)->addMessagesFromServerHistory(history, "Bob", "latest", 1000);

    EXPECT_EQ(texts(session_id), (std::vector<std::string>{ "latest", "b", "a" }));
    auto msgs = messages(session_id);
    EXPECT_EQ(msgs[0]["index"].asInteger(), 2);
    EXPECT_FALSE(msgs[0]["is_history"].asBoolean());
    // Messages that opened the chat were already logged as they arrived.
    EXPECT_TRUE(world().mLoggedLines.empty());
}

TEST_F(IMViewTest, ServerHistoryAlreadyInTheLocalCacheIsNotDuplicated)
{
    LLUUID session_id = startGroup();

    LLSD cached;
    cached[LL_IM_FROM]      = "Bob";
    cached[LL_IM_FROM_ID]   = BOB_ID;
    cached[LL_IM_TEXT]      = "bonjour (hello)"; // translated when it arrived
    cached[LL_IM_TIME]      = "10:00";
    cached[LL_IM_DATE_TIME] = "2026/01/01 10:00";
    LLSD cached_plain       = cached;
    cached_plain[LL_IM_TEXT] = "same minute";
    session(session_id)->addMessagesFromHistoryCache({ cached, cached_plain });

    LLSD history = LLSD::emptyArray();
    history.append(serverRow("Bob", BOB_ID, "older", 100, "2026/01/01 09:59"));
    history.append(serverRow("Bob", BOB_ID, "bonjour", 200, "2026/01/01 10:00"));
    history.append(serverRow("Bob", BOB_ID, "same minute", 210, "2026/01/01 10:00"));
    history.append(serverRow("Bob", BOB_ID, "new in that minute", 220, "2026/01/01 10:00"));
    history.append(serverRow("Bob", BOB_ID, "newer", 300, "2026/01/01 10:01"));
    session(session_id)->addMessagesFromServerHistory(history, "", "", 0);

    EXPECT_EQ(texts(session_id),
              (std::vector<std::string>{ "newer", "new in that minute", "same minute", "bonjour (hello)" }));
    EXPECT_TRUE(session(session_id)->mLastHistoryCacheDateTime.empty());
    EXPECT_TRUE(session(session_id)->mLastHistoryCacheMsgs.empty());
}

TEST_F(IMViewTest, ServerHistoryFromMutedResidentsIsSkipped)
{
    world().mMuted[BOB_ID] = 0;
    LLUUID session_id = startGroup();

    LLSD history = LLSD::emptyArray();
    history.append(serverRow("Bob", BOB_ID, "muted", 900));
    history.append(serverRow("Alice", ALICE_ID, "heard", 950));
    session(session_id)->addMessagesFromServerHistory(history, "", "", 0);

    EXPECT_EQ(texts(session_id), std::vector<std::string>{ "heard" });
}

//============================================================================
// Session initialization
//============================================================================

TEST_F(IMViewTest, SessionInitializedWithANewIDMovesTheSession)
{
    LLUUID temp_id = startConference({ ALICE_ID, BOB_ID });
    Session* s     = session(temp_id);
    LLUUID new_id  = LLUUID::generateNewID();
    mObserver.mEvents.clear();

    model().processSessionInitializedReply(temp_id, new_id);

    EXPECT_EQ(session(temp_id), nullptr);
    EXPECT_EQ(session(new_id), s);
    EXPECT_EQ(s->mSessionID, new_id);
    EXPECT_TRUE(s->mSessionInitialized);
    EXPECT_EQ(world().recordFor(s->mVoiceChannel)->mSessionIDUpdates, std::vector<LLUUID>{ new_id });
    EXPECT_EQ(LLVoiceChannel::getChannelByID(new_id), s->mVoiceChannel);

    ASSERT_EQ(mObserver.what(), std::vector<std::string>{ "id_updated" });
    EXPECT_EQ(mObserver.mEvents[0].mSessionID, temp_id);
    EXPECT_EQ(mObserver.mEvents[0].mNewSessionID, new_id);
}

TEST_F(IMViewTest, SessionInitializedWithTheSameIDJustInitializesIt)
{
    LLUUID session_id = startGroup();
    mObserver.mEvents.clear();

    model().processSessionInitializedReply(session_id, session_id);

    EXPECT_TRUE(session(session_id)->mSessionInitialized);
    EXPECT_TRUE(channelRecord(session_id)->mSessionIDUpdates.empty());
    EXPECT_TRUE(mObserver.mEvents.empty());
}

TEST_F(IMViewTest, SessionInitializedForAnUnknownSessionDoesNothing)
{
    model().processSessionInitializedReply(LLUUID::generateNewID(), LLUUID::generateNewID());
    EXPECT_TRUE(mObserver.mEvents.empty());
}

TEST_F(IMViewTest, CallAutoStartedOnStartupWaitsForInitialization)
{
    LLUUID session_id = startGroup();
    gIMMgr->autoStartCallOnStartup(session_id);
    EXPECT_EQ(channelRecord(session_id)->mActivations, 0);

    model().processSessionInitializedReply(session_id, session_id);
    EXPECT_EQ(channelRecord(session_id)->mActivations, 1);
}

TEST_F(IMViewTest, CallAutoStartedOnStartupOfAnInitializedSessionStartsNow)
{
    // Joining a group chat by invitation needs nothing from the server.
    world().mGroups[GROUP_ID] = "Builders";
    LLUUID session_id         = GROUP_ID;
    ASSERT_TRUE(model().newSession(session_id, "Builders", IM_SESSION_INVITE, BOB_ID));
    ASSERT_TRUE(session(session_id)->mSessionInitialized);

    gIMMgr->autoStartCallOnStartup(session_id);
    EXPECT_EQ(channelRecord(session_id)->mActivations, 1);
}

TEST_F(IMViewTest, SessionInitializationTimeoutShowsAnError)
{
    LLUUID session_id = startGroup();
    auto   timers     = sessionTimers();
    ASSERT_EQ(timers.size(), 1u);

    EXPECT_TRUE(timers[0]->tick());

    auto errors = world().notificationsNamed("ChatterBoxSessionStartError");
    ASSERT_EQ(errors.size(), 1u);
    EXPECT_EQ(errors[0].mSubstitutions["REASON"].asString(), missing("session_initialization_timed_out_error"));
    EXPECT_EQ(errors[0].mSubstitutions["RECIPIENT"].asString(), "Builders");
    EXPECT_EQ(errors[0].mPayload["session_id"].asUUID(), session_id);
}

TEST_F(IMViewTest, SessionInitializationTimeoutIsQuietOnceInitialized)
{
    LLUUID session_id = startGroup();
    model().processSessionInitializedReply(session_id, session_id);

    EXPECT_TRUE(sessionTimers()[0]->tick());
    EXPECT_TRUE(world().mNotifications.empty());
}

//============================================================================
// Calls
//============================================================================

TEST_F(IMViewTest, StartingACallWithChannelInfoUsesIt)
{
    LLUUID session_id = startP2P(ALICE_ID);
    EXPECT_TRUE(gIMMgr->startCall(session_id, LLVoiceChannel::INCOMING_CALL, channelInfo("sip:x")));

    VoiceChannelRecordPtr record = channelRecord(session_id);
    ASSERT_EQ(record->mChannelInfos.size(), 1u);
    EXPECT_EQ(record->mChannelInfos[0]["channel_uri"].asString(), "sip:x");
    EXPECT_EQ(record->mChannelInfoResets, 0);
    EXPECT_EQ(record->mActivations, 1);
    EXPECT_EQ(channel(session_id)->getCallDirection(), LLVoiceChannel::INCOMING_CALL);
    EXPECT_EQ(LLVoiceChannel::getCurrentVoiceChannel(), channel(session_id));
}

TEST_F(IMViewTest, StartingACallAfterAnErrorResetsTheChannelInfo)
{
    LLUUID session_id = startP2P(ALICE_ID);
    TestWorld::setChannelState(channel(session_id), LLVoiceChannel::STATE_HUNG_UP);

    EXPECT_TRUE(gIMMgr->startCall(session_id));

    VoiceChannelRecordPtr record = channelRecord(session_id);
    EXPECT_EQ(record->mChannelInfoResets, 1);
    EXPECT_EQ(record->mActivations, 1);
    EXPECT_EQ(channel(session_id)->getCallDirection(), LLVoiceChannel::OUTGOING_CALL);
}

TEST_F(IMViewTest, StartingACallOnAReadyChannelKeepsItsInfo)
{
    LLUUID session_id = startP2P(ALICE_ID);
    TestWorld::setChannelState(channel(session_id), LLVoiceChannel::STATE_READY);

    EXPECT_TRUE(gIMMgr->startCall(session_id));
    EXPECT_EQ(channelRecord(session_id)->mChannelInfoResets, 0);
    EXPECT_EQ(channelRecord(session_id)->mActivations, 1);
}

TEST_F(IMViewTest, EndingACallDeactivatesItAndUpdatesSpeakers)
{
    LLUUID session_id = startP2P(ALICE_ID);
    gIMMgr->startCall(session_id);

    EXPECT_TRUE(gIMMgr->endCall(session_id));

    EXPECT_EQ(channelRecord(session_id)->mDeactivations, 1);
    EXPECT_EQ(speakerRecord(session_id)->mUpdates, std::vector<bool>{ false });
}

TEST_F(IMViewTest, CallsNeedASession)
{
    EXPECT_FALSE(gIMMgr->startCall(LLUUID::generateNewID()));
    EXPECT_FALSE(gIMMgr->endCall(LLUUID::generateNewID()));
}

TEST_F(IMViewTest, OutgoingP2PCallSaysYouStartedAndTheyAnswered)
{
    LLUUID          session_id = startP2P(ALICE_ID);
    LLVoiceChannel* voice      = channel(session_id);
    voice->setCallDirection(LLVoiceChannel::OUTGOING_CALL);

    TestWorld::setChannelState(voice, LLVoiceChannel::STATE_CALL_STARTED);
    TestWorld::setChannelState(voice, LLVoiceChannel::STATE_RINGING);
    TestWorld::setChannelState(voice, LLVoiceChannel::STATE_CONNECTED);

    EXPECT_EQ(texts(session_id), (std::vector<std::string>{ missing("answered_call"), missing("you_started_call") }));
    EXPECT_EQ(messages(session_id)[0]["from"].asString(), SYSTEM_FROM);
    EXPECT_EQ(speakerRecord(session_id)->mUpdates, std::vector<bool>{ true });
}

TEST_F(IMViewTest, IncomingP2PCallSaysTheyStartedAndYouJoined)
{
    addName(ALICE_ID, "Alice", "Tester");
    LLUUID          session_id = startP2P(ALICE_ID);
    LLVoiceChannel* voice      = channel(session_id);
    voice->setCallDirection(LLVoiceChannel::INCOMING_CALL);

    TestWorld::setChannelState(voice, LLVoiceChannel::STATE_CALL_STARTED);
    TestWorld::setChannelState(voice, LLVoiceChannel::STATE_CONNECTED);

    EXPECT_EQ(texts(session_id), (std::vector<std::string>{ missing("you_joined_call"), missing("name_started_call") }));
}

TEST_F(IMViewTest, OutgoingGroupCallSaysYouStarted)
{
    LLUUID          session_id = startGroup();
    LLVoiceChannel* voice      = channel(session_id);
    voice->setCallDirection(LLVoiceChannel::OUTGOING_CALL);

    TestWorld::setChannelState(voice, LLVoiceChannel::STATE_CALL_STARTED);
    TestWorld::setChannelState(voice, LLVoiceChannel::STATE_CONNECTED);

    EXPECT_EQ(texts(session_id), std::vector<std::string>{ missing("you_started_call") });
    EXPECT_EQ(speakerRecord(session_id)->mUpdates, std::vector<bool>{ true });
}

TEST_F(IMViewTest, IncomingConferenceCallSaysYouJoined)
{
    LLUUID          session_id = startConference({ ALICE_ID, BOB_ID });
    LLVoiceChannel* voice      = channel(session_id);
    voice->setCallDirection(LLVoiceChannel::INCOMING_CALL);

    TestWorld::setChannelState(voice, LLVoiceChannel::STATE_CALL_STARTED);
    TestWorld::setChannelState(voice, LLVoiceChannel::STATE_CONNECTED);

    EXPECT_EQ(texts(session_id), std::vector<std::string>{ missing("you_joined_call") });
}

//============================================================================
// LLIMMgr::addMessage(): incoming IMs
//============================================================================

TEST_F(IMViewTest, IncomingIMStartsASessionNamedForTheSender)
{
    gIMMgr->addMessage(LLUUID::null, BOB_ID, "Bob Builder", "hey");

    LLUUID session_id = BOB_ID ^ AGENT_ID;
    ASSERT_TRUE(gIMMgr->hasSession(session_id));
    EXPECT_EQ(model().getName(session_id), "Bob Builder");
    EXPECT_EQ(model().getType(session_id), IM_NOTHING_SPECIAL);
    EXPECT_EQ(model().getOtherParticipantID(session_id), BOB_ID);

    auto msgs = messages(session_id);
    ASSERT_EQ(msgs.size(), 1u);
    EXPECT_EQ(msgs[0]["from"].asString(), "Bob Builder");
    EXPECT_EQ(msgs[0]["from_id"].asUUID(), BOB_ID);
    EXPECT_EQ(msgs[0]["message"].asString(), "hey");
    // An online IM is timed by its receipt.
    EXPECT_EQ(msgs[0]["chat_service_time_source"].asString(), "receipt");

    EXPECT_EQ(world().mDirectMessageActivity, std::vector<LLUUID>{ BOB_ID });
    EXPECT_TRUE(world().floatersShown("im_container").empty());
    EXPECT_EQ(mObserver.what(), std::vector<std::string>{ "added" });
}

TEST_F(IMViewTest, IncomingIMSessionIsNamedByTheSendersDisplayName)
{
    addName(BOB_ID, "Bob", "Builder", "Bobby");
    gIMMgr->addMessage(LLUUID::null, BOB_ID, "Bob Builder", "hey");
    EXPECT_EQ(model().getName(BOB_ID ^ AGENT_ID), "Bobby");
}

TEST_F(IMViewTest, IncomingIMSessionNameGivenWins)
{
    addName(BOB_ID, "Bob", "Builder", "Bobby");
    gIMMgr->addMessage(LLUUID::null, BOB_ID, "Bob Builder", "hey", false, "Named");
    EXPECT_EQ(model().getName(BOB_ID ^ AGENT_ID), "Named");
}

TEST_F(IMViewTest, IncomingIMGoesToAnExistingSession)
{
    LLUUID session_id = startP2P(BOB_ID, "Bob");
    mObserver.mEvents.clear();

    gIMMgr->addMessage(session_id, BOB_ID, "Bob Builder", "again");

    EXPECT_EQ(texts(session_id), std::vector<std::string>{ "again" });
    EXPECT_TRUE(mObserver.mEvents.empty());
    EXPECT_EQ(model().mId2SessionMap.size(), 1u);
}

TEST_F(IMViewTest, IncomingIMFromAMutedResidentLeavesTheSession)
{
    world().mMuted[BOB_ID] = 0;
    gIMMgr->addMessage(LLUUID::null, BOB_ID, "Bob Builder", "spam");

    LLUUID session_id = BOB_ID ^ AGENT_ID;
    EXPECT_FALSE(gIMMgr->hasSession(session_id));
    auto leaves = sentIMs(IM_SESSION_LEAVE);
    ASSERT_EQ(leaves.size(), 1u);
    EXPECT_EQ(leaves[0].mSessionID, session_id);
    EXPECT_EQ(mObserver.what(), (std::vector<std::string>{ "added", "removed" }));
}

TEST_F(IMViewTest, IncomingIMFromAMutedLindenIsKept)
{
    world().mMuted[BOB_ID] = 0;
    gIMMgr->addMessage(LLUUID::null, BOB_ID, "Bob Linden", "official");

    LLUUID session_id = BOB_ID ^ AGENT_ID;
    ASSERT_TRUE(gIMMgr->hasSession(session_id));
    EXPECT_TRUE(sentIMs(IM_SESSION_LEAVE).empty());
    // The message itself is still muted.
    EXPECT_TRUE(messages(session_id).empty());
}

TEST_F(IMViewTest, GroupInvitationFromAMutedResidentStartsNoSession)
{
    world().mGroups[GROUP_ID] = "Builders";
    world().mMuted[BOB_ID]    = 0;

    gIMMgr->addMessage(GROUP_ID, BOB_ID, "Bob Builder", "join us", false, "Builders", IM_SESSION_INVITE);

    EXPECT_FALSE(gIMMgr->hasSession(GROUP_ID));
    // Nothing is left, so the group's other messages still arrive.
    EXPECT_TRUE(world().mSentIMs.empty());
}

TEST_F(IMViewTest, IncomingIMFromANonFriendIsDroppedWhenOnlyFriendsMayIM)
{
    gSavedPerAccountSettings.setBOOL("VoiceCallsFriendsOnly", true);
    gIMMgr->addMessage(LLUUID::null, BOB_ID, "Bob Builder", "hello stranger");

    LLUUID session_id = BOB_ID ^ AGENT_ID;
    EXPECT_FALSE(gIMMgr->hasSession(session_id));
    EXPECT_EQ(sentIMs(IM_SESSION_LEAVE).size(), 1u);
}

TEST_F(IMViewTest, IncomingIMFromAFriendIsKeptWhenOnlyFriendsMayIM)
{
    gSavedPerAccountSettings.setBOOL("VoiceCallsFriendsOnly", true);
    world().addBuddy(BOB_ID);
    gIMMgr->addMessage(LLUUID::null, BOB_ID, "Bob Builder", "hello friend");

    EXPECT_EQ(texts(BOB_ID ^ AGENT_ID), std::vector<std::string>{ "hello friend" });
}

TEST_F(IMViewTest, IncomingIMFromALindenIsKeptWhenOnlyFriendsMayIM)
{
    gSavedPerAccountSettings.setBOOL("VoiceCallsFriendsOnly", true);
    gIMMgr->addMessage(LLUUID::null, BOB_ID, "Bob Linden", "hello from LL");

    EXPECT_EQ(texts(BOB_ID ^ AGENT_ID), std::vector<std::string>{ "hello from LL" });
}

TEST_F(IMViewTest, GroupChatFromANonFriendIsKeptWhenOnlyFriendsMayIM)
{
    gSavedPerAccountSettings.setBOOL("VoiceCallsFriendsOnly", true);
    world().mGroups[GROUP_ID] = "Builders";

    gIMMgr->addMessage(GROUP_ID, BOB_ID, "Bob Builder", "group news", false, "Builders", IM_SESSION_INVITE);

    EXPECT_EQ(texts(GROUP_ID), std::vector<std::string>{ "group news" });
    EXPECT_TRUE(sentIMs(IM_SESSION_LEAVE).empty());
}

TEST_F(IMViewTest, GodsSeeWhereANewIMCameFrom)
{
    world().mGodlike = true;
    gIMMgr->addMessage(LLUUID::null, BOB_ID, "Bob Builder", "help", false, "", IM_NOTHING_SPECIAL, 1);

    std::string estate_info = missing("***") + " " + missing("IMParentEstate") + ": 1," + missing("IMMainland");
    EXPECT_EQ(texts(BOB_ID ^ AGENT_ID), (std::vector<std::string>{ "help", estate_info }));
}

TEST_F(IMViewTest, IncomingSystemNoticeHasNoSender)
{
    gIMMgr->addMessage(LLUUID::null, BOB_ID, SYSTEM_FROM, "notice");

    auto msgs = messages(BOB_ID ^ AGENT_ID);
    ASSERT_EQ(msgs.size(), 1u);
    EXPECT_EQ(msgs[0]["from_id"].asUUID(), LLUUID::null);
    EXPECT_EQ(msgs[0]["from"].asString(), SYSTEM_FROM);
    EXPECT_TRUE(world().mDirectMessageActivity.empty());
}

TEST_F(IMViewTest, IncomingIMCanBeShownAsFromSomeoneElse)
{
    gIMMgr->addMessage(LLUUID::null, BOB_ID, "Bob Builder", "relayed", false, "", IM_NOTHING_SPECIAL, 0, LLUUID::null,
                       LLVector3::zero, false, 0, CAROL_ID, "Carol");

    auto msgs = messages(BOB_ID ^ AGENT_ID);
    ASSERT_EQ(msgs.size(), 1u);
    EXPECT_EQ(msgs[0]["from"].asString(), "Carol");
    EXPECT_EQ(msgs[0]["from_id"].asUUID(), CAROL_ID);
}

//============================================================================
// System messages
//============================================================================

TEST_F(IMViewTest, SystemMessageToASessionIsAddedToIt)
{
    LLUUID session_id = startP2P(ALICE_ID);
    gIMMgr->addSystemMessage(session_id, "inventory_item_offered", LLSD());

    auto msgs = messages(session_id);
    ASSERT_EQ(msgs.size(), 1u);
    EXPECT_EQ(msgs[0]["message"].asString(), missing("inventory_item_offered-im"));
    EXPECT_EQ(msgs[0]["from"].asString(), SYSTEM_FROM);
}

TEST_F(IMViewTest, SystemMessageWithoutASessionIsOnlyLogged)
{
    addName(ALICE_ID, "Alice", "Tester");
    LLSD args;
    args["user_id"] = ALICE_ID;
    gIMMgr->addSystemMessage(ALICE_ID ^ AGENT_ID, "inventory_item_offered", args);

    EXPECT_TRUE(model().mId2SessionMap.empty());
    ASSERT_EQ(world().mLoggedLines.size(), 1u);
    EXPECT_EQ(world().mLoggedLines[0].first, "alice.tester");
    EXPECT_EQ(world().mLoggedLines[0].second, SYSTEM_FROM + ": " + missing("inventory_item_offered-im"));
}

TEST_F(IMViewTest, SystemMessageForNearbyChatDoesNotTouchSessions)
{
    startP2P(ALICE_ID);
    gIMMgr->addSystemMessage(LLUUID::null, "inventory_item_offered", LLSD());
    EXPECT_TRUE(messages(ALICE_ID ^ AGENT_ID).empty());
    EXPECT_TRUE(world().mLoggedLines.empty());
}

//============================================================================
// Invitations
//============================================================================

TEST_F(IMViewTest, InvitationFromYourselfIsIgnored)
{
    gIMMgr->inviteToSession(LLUUID::generateNewID(), "Me", AGENT_ID, "Test Resident", IM_SESSION_P2P_INVITE,
                            LLIMMgr::INVITATION_TYPE_VOICE, channelInfo("sip:me"));
    EXPECT_TRUE(world().mFloatersShown.empty());
    EXPECT_TRUE(world().mRecentPeople.empty());
}

TEST_F(IMViewTest, P2PVoiceInvitationAsksTheResident)
{
    LLUUID session_id = ALICE_ID ^ AGENT_ID;
    gIMMgr->inviteToSession(session_id, "Alice Tester", ALICE_ID, "Alice Tester", IM_SESSION_P2P_INVITE,
                            LLIMMgr::INVITATION_TYPE_VOICE, channelInfo("sip:alice"));

    auto shown = world().floatersShown("incoming_call");
    ASSERT_EQ(shown.size(), 1u);
    const LLSD& payload = shown[0];
    EXPECT_EQ(payload["session_id"].asUUID(), session_id);
    EXPECT_EQ(payload["session_name"].asString(), "Alice Tester");
    EXPECT_EQ(payload["caller_id"].asUUID(), ALICE_ID);
    EXPECT_EQ(payload["caller_name"].asString(), "Alice Tester");
    EXPECT_EQ(payload["type"].asInteger(), IM_SESSION_P2P_INVITE);
    EXPECT_EQ(payload["inv_type"].asInteger(), LLIMMgr::INVITATION_TYPE_VOICE);
    EXPECT_EQ(payload["notify_box_type"].asString(), "VoiceInviteP2P");
    EXPECT_EQ(payload["question_type"].asString(), "VoiceInviteQuestionDefault");
    EXPECT_EQ(payload["voice_channel_info"]["channel_uri"].asString(), "sip:alice");

    // Even a rejected caller is someone you recently interacted with.
    EXPECT_EQ(world().mRecentPeople, std::vector<LLUUID>{ ALICE_ID });
}

TEST_F(IMViewTest, RepeatedInvitationIsAskedOnceUntilAnswered)
{
    LLUUID session_id = ALICE_ID ^ AGENT_ID;
    for (int i = 0; i < 2; ++i)
    {
        gIMMgr->inviteToSession(session_id, "Alice", ALICE_ID, "Alice", IM_SESSION_P2P_INVITE, LLIMMgr::INVITATION_TYPE_VOICE,
                                channelInfo("sip:alice"));
    }
    EXPECT_EQ(world().floatersShown("incoming_call").size(), 1u);

    gIMMgr->clearPendingInvitation(session_id);
    gIMMgr->inviteToSession(session_id, "Alice", ALICE_ID, "Alice", IM_SESSION_P2P_INVITE, LLIMMgr::INVITATION_TYPE_VOICE,
                            channelInfo("sip:alice"));
    EXPECT_EQ(world().floatersShown("incoming_call").size(), 2u);
}

TEST_F(IMViewTest, GroupVoiceInvitationAsksTheGroupQuestion)
{
    world().mGroups[GROUP_ID] = "Builders";
    gIMMgr->inviteToSession(GROUP_ID, "Builders", BOB_ID, "Bob Builder", IM_SESSION_INVITE, LLIMMgr::INVITATION_TYPE_VOICE,
                            channelInfo("sip:group"));

    auto shown = world().floatersShown("incoming_call");
    ASSERT_EQ(shown.size(), 1u);
    EXPECT_EQ(shown[0]["notify_box_type"].asString(), "VoiceInviteGroup");
    EXPECT_EQ(shown[0]["question_type"].asString(), "VoiceInviteQuestionGroup");
    EXPECT_TRUE(world().mRecentPeople.empty());
}

TEST_F(IMViewTest, AdHocInvitationsAreVoiceOrImmediate)
{
    LLUUID voice_session = LLUUID::generateNewID();
    LLUUID text_session  = LLUUID::generateNewID();
    gIMMgr->inviteToSession(voice_session, "Talk", BOB_ID, "Bob Builder", IM_SESSION_INVITE, LLIMMgr::INVITATION_TYPE_VOICE,
                            channelInfo("sip:adhoc"));
    gIMMgr->inviteToSession(text_session, "Chat", BOB_ID, "Bob Builder", IM_SESSION_INVITE, LLIMMgr::INVITATION_TYPE_IMMEDIATE);

    auto shown = world().floatersShown("incoming_call");
    ASSERT_EQ(shown.size(), 2u);
    EXPECT_EQ(shown[0]["notify_box_type"].asString(), "VoiceInviteAdHoc");
    EXPECT_EQ(shown[1]["notify_box_type"].asString(), "InviteAdHoc");
}

TEST_F(IMViewTest, InvitationWithoutACallerNameLooksItUp)
{
    addName(ALICE_ID, "Alice", "Tester");
    gIMMgr->inviteToSession(ALICE_ID ^ AGENT_ID, "", ALICE_ID, "", IM_SESSION_P2P_INVITE, LLIMMgr::INVITATION_TYPE_VOICE,
                            channelInfo("sip:alice"));

    auto shown = world().floatersShown("incoming_call");
    ASSERT_EQ(shown.size(), 1u);
    EXPECT_EQ(shown[0]["caller_name"].asString(), "Alice Tester");
    EXPECT_EQ(shown[0]["session_name"].asString(), "Alice Tester");
}

TEST_F(IMViewTest, VoiceInvitationFromAVoiceMutedResidentIsDeclined)
{
    world().mMuted[ALICE_ID] = LLMute::flagTextChat; // only text gets through

    gIMMgr->inviteToSession(ALICE_ID ^ AGENT_ID, "Alice", ALICE_ID, "Alice Tester", IM_SESSION_P2P_INVITE,
                            LLIMMgr::INVITATION_TYPE_VOICE, channelInfo("sip:alice"));

    EXPECT_TRUE(world().mFloatersShown.empty());
    EXPECT_FALSE(gIMMgr->hasSession(ALICE_ID ^ AGENT_ID));
}

TEST_F(IMViewTest, TextInvitationFromAMutedResidentIsIgnored)
{
    world().mMuted[BOB_ID] = LLMute::flagVoiceChat; // only voice gets through

    gIMMgr->inviteToSession(LLUUID::generateNewID(), "Chat", BOB_ID, "Bob Builder", IM_SESSION_INVITE,
                            LLIMMgr::INVITATION_TYPE_IMMEDIATE);

    EXPECT_TRUE(world().mFloatersShown.empty());
}

TEST_F(IMViewTest, InvitationFromAMutedLindenIsAsked)
{
    world().mMuted[BOB_ID] = 0;
    gIMMgr->inviteToSession(BOB_ID ^ AGENT_ID, "Bob", BOB_ID, "Bob Linden", IM_SESSION_P2P_INVITE,
                            LLIMMgr::INVITATION_TYPE_VOICE, channelInfo("sip:bob"));
    EXPECT_EQ(world().floatersShown("incoming_call").size(), 1u);
}

TEST_F(IMViewTest, GroupCallIsDeclinedWhenGroupCallsAreRejected)
{
    gSavedSettings.setBOOL("VoiceCallsRejectGroup", true);
    world().mGroups[GROUP_ID] = "Builders";

    gIMMgr->inviteToSession(GROUP_ID, "Builders", BOB_ID, "Bob Builder", IM_SESSION_INVITE, LLIMMgr::INVITATION_TYPE_VOICE,
                            channelInfo("sip:group"));

    EXPECT_TRUE(world().mFloatersShown.empty());
    EXPECT_FALSE(gIMMgr->hasSession(GROUP_ID));
}

TEST_F(IMViewTest, CallFromANonFriendIsDeclinedWhenOnlyFriendsMayCall)
{
    gSavedPerAccountSettings.setBOOL("VoiceCallsFriendsOnly", true);

    gIMMgr->inviteToSession(BOB_ID ^ AGENT_ID, "Bob", BOB_ID, "Bob Builder", IM_SESSION_P2P_INVITE,
                            LLIMMgr::INVITATION_TYPE_VOICE, channelInfo("sip:bob"));

    EXPECT_TRUE(world().mFloatersShown.empty());
    EXPECT_TRUE(world().mDoNotDisturbReplies.empty());
}

TEST_F(IMViewTest, CallWhileDoNotDisturbIsDeclinedWithAReply)
{
    world().mDoNotDisturb = true;
    addName(BOB_ID, "Bob", "Builder", "Bobby");
    LLUUID session_id = BOB_ID ^ AGENT_ID;

    gIMMgr->inviteToSession(session_id, "", BOB_ID, "Bob Builder", IM_SESSION_P2P_INVITE, LLIMMgr::INVITATION_TYPE_VOICE,
                            channelInfo("sip:bob"));

    EXPECT_TRUE(world().mFloatersShown.empty());
    ASSERT_EQ(world().mDoNotDisturbReplies.size(), 1u);
    EXPECT_EQ(world().mDoNotDisturbReplies[0], std::make_pair(BOB_ID, session_id));

    // A session tells the resident about the call they missed.
    ASSERT_TRUE(gIMMgr->hasSession(session_id));
    EXPECT_EQ(model().getName(session_id), "Bobby");
    EXPECT_EQ(texts(session_id), std::vector<std::string>{ missing("you_auto_rejected_call-im") });
}

// When both sides of a P2P call hang up and call back at once, each gets the
// other's invite for a call it has already started: it accepts without
// asking, and must keep its call rather than starting a new one -- which
// would re-invite the other side, who does the same, in a loop.
TEST_F(IMViewTest, P2PInvitationForACallAlreadyStartedJoinsItWithoutAsking)
{
    LLUUID          session_id = startP2P(ALICE_ID, "Alice");
    LLVoiceChannel* voice      = channel(session_id);
    TestWorld::setChannelState(voice, LLVoiceChannel::STATE_CALL_STARTED);
    VoiceChannelRecordPtr record = world().recordFor(voice);

    gIMMgr->inviteToSession(session_id, "Alice", ALICE_ID, "Alice Tester", IM_SESSION_P2P_INVITE,
                            LLIMMgr::INVITATION_TYPE_VOICE, channelInfo("sip:alice"));

    EXPECT_TRUE(world().mFloatersShown.empty());
    EXPECT_EQ(channel(session_id), voice);
    EXPECT_EQ(record->mDeactivations, 0);
    EXPECT_EQ(record->mActivations, 1);
    EXPECT_EQ(record->mChannelInfoResets, 0);
    EXPECT_EQ(voice->getCallDirection(), LLVoiceChannel::INCOMING_CALL);
}

TEST_F(IMViewTest, GroupInvitationForACallAlreadyStartedKeepsTheCall)
{
    LLUUID          session_id = startGroup();
    LLVoiceChannel* voice      = channel(session_id);
    TestWorld::setChannelState(voice, LLVoiceChannel::STATE_CALL_STARTED);

    gIMMgr->inviteToSession(session_id, "Builders", BOB_ID, "Bob Builder", IM_SESSION_INVITE, LLIMMgr::INVITATION_TYPE_VOICE,
                            channelInfo("sip:group"));

    EXPECT_TRUE(world().mFloatersShown.empty());
    EXPECT_EQ(channel(session_id), voice);
    EXPECT_EQ(world().recordFor(voice)->mDeactivations, 0);
    // After "you started a call", the chat's told the caller did too.
    EXPECT_EQ(texts(session_id), (std::vector<std::string>{ missing("name_started_call"), missing("you_started_call") }));
}

//============================================================================
// Answering invitations
//============================================================================

namespace
{
    LLSD invitePayload(const LLUUID& session_id, const LLUUID& caller_id, const std::string& session_name, EInstantMessage type,
                       const std::string& notify_box_type, const LLSD& voice_channel_info)
    {
        LLSD payload;
        payload["session_id"]         = session_id;
        payload["session_name"]       = session_name;
        payload["caller_id"]          = caller_id;
        payload["caller_name"]        = "Caller Name";
        payload["type"]               = type;
        payload["inv_type"]           = LLIMMgr::INVITATION_TYPE_VOICE;
        payload["notify_box_type"]    = notify_box_type;
        payload["voice_channel_info"] = voice_channel_info;
        return payload;
    }
}

TEST_F(IMViewTest, AcceptingAP2PCallStartsAnIncomingCall)
{
    LLUUID session_id = ALICE_ID ^ AGENT_ID;
    gIMMgr->addPendingAgentListUpdates(session_id, LLSD().with("updates", LLSD().with(BOB_ID.asString(), "ENTER")));

    LLIncomingCallDialog::processCallResponse(
        0, invitePayload(session_id, ALICE_ID, "Alice", IM_SESSION_P2P_INVITE, "VoiceInviteP2P", channelInfo("sip:alice")));

    ASSERT_TRUE(gIMMgr->hasSession(session_id));
    EXPECT_EQ(model().getName(session_id), "Alice");
    EXPECT_EQ(model().getType(session_id), IM_NOTHING_SPECIAL);
    EXPECT_TRUE(gIMMgr->isVoiceCall(session_id));

    VoiceChannelRecordPtr record = channelRecord(session_id);
    ASSERT_FALSE(record->mChannelInfos.empty());
    EXPECT_EQ(record->mChannelInfos.back()["channel_uri"].asString(), "sip:alice");
    EXPECT_EQ(record->mActivations, 1);
    EXPECT_EQ(channel(session_id)->getCallDirection(), LLVoiceChannel::INCOMING_CALL);

    EXPECT_TRUE(gIMMgr->getPendingAgentListUpdates(session_id).isUndefined());
}

TEST_F(IMViewTest, AcceptingAP2PCallWithoutASessionNameUsesTheCallers)
{
    LLUUID session_id = ALICE_ID ^ AGENT_ID;
    LLIncomingCallDialog::processCallResponse(
        0, invitePayload(session_id, ALICE_ID, "", IM_SESSION_P2P_INVITE, "VoiceInviteP2P", channelInfo("sip:alice")));
    EXPECT_EQ(model().getName(session_id), "Caller Name");
}

TEST_F(IMViewTest, AnsweringAP2PCallWithTextOpensAnIMAndDeclinesTheCall)
{
    LLUUID session_id = ALICE_ID ^ AGENT_ID;

    LLIncomingCallDialog::processCallResponse(
        2, invitePayload(session_id, ALICE_ID, "Alice", IM_SESSION_P2P_INVITE, "VoiceInviteP2P", channelInfo("sip:alice")));

    ASSERT_TRUE(gIMMgr->hasSession(session_id));
    EXPECT_EQ(channelRecord(session_id)->mActivations, 0);
    EXPECT_EQ(world().mIMsStarted, std::vector<LLUUID>{ ALICE_ID });
}

TEST_F(IMViewTest, DecliningAP2PCallStartsNoSession)
{
    LLUUID session_id = ALICE_ID ^ AGENT_ID;

    LLIncomingCallDialog::processCallResponse(
        1, invitePayload(session_id, ALICE_ID, "Alice", IM_SESSION_P2P_INVITE, "VoiceInviteP2P", channelInfo("sip:alice")));

    EXPECT_FALSE(gIMMgr->hasSession(session_id));
}

// LLIncomingCallDialog::onLifetimeExpired() stops the dialog's timer, calls
// declineUnanswered() and closes the floater.  The dialog itself can't be
// built here (an LLFloater needs fonts and UI images), so the tests below
// call declineUnanswered() directly.
TEST_F(IMViewTest, P2PInvitationExpiryClearsPendingStateAndDeclinesOnce)
{
    LLUUID session_id = ALICE_ID ^ AGENT_ID;
    gIMMgr->inviteToSession(session_id, "Alice", ALICE_ID, "Alice Tester", IM_SESSION_P2P_INVITE,
                            LLIMMgr::INVITATION_TYPE_VOICE, channelInfo("sip:alice"));
    auto shown = world().floatersShown("incoming_call");
    ASSERT_EQ(shown.size(), 1u);
    LLSD payload = shown.front();
    gIMMgr->addPendingAgentListUpdates(session_id, LLSD().with("updates", LLSD().with(BOB_ID.asString(), "ENTER")));

    world().mAgentRegion = TestWorld::fakeRegion();
    world().mCapabilities["ChatSessionRequest"] = "https://sim.test/ChatSessionRequest";

    LLIncomingCallDialog::declineUnanswered(payload);

    EXPECT_TRUE(gIMMgr->getPendingAgentListUpdates(session_id).isUndefined());
    EXPECT_FALSE(gIMMgr->hasSession(session_id));
    ASSERT_EQ(world().mHttpPosts.size(), 1u);
    EXPECT_EQ(world().mHttpPosts[0].mUrl, "https://sim.test/ChatSessionRequest");
    EXPECT_EQ(world().mHttpPosts[0].mBody["method"].asString(), "decline p2p voice");
    EXPECT_EQ(world().mHttpPosts[0].mBody["session-id"].asUUID(), session_id);

    gIMMgr->inviteToSession(session_id, "Alice", ALICE_ID, "Alice Tester", IM_SESSION_P2P_INVITE,
                            LLIMMgr::INVITATION_TYPE_VOICE, channelInfo("sip:alice"));
    EXPECT_EQ(world().floatersShown("incoming_call").size(), 2u);
    EXPECT_EQ(world().mHttpPosts.size(), 1u);
}

namespace
{
    // Asks the resident about a voice call, and returns the payload the
    // incoming call dialog was shown with.
    LLSD inviteToCall(const LLUUID& session_id, const LLUUID& caller_id, const std::string& caller_name,
                      EInstantMessage type, const LLSD& voice_channel_info)
    {
        gIMMgr->inviteToSession(session_id, caller_name, caller_id, caller_name, type, LLIMMgr::INVITATION_TYPE_VOICE,
                                voice_channel_info);
        auto shown = world().floatersShown("incoming_call");
        return shown.empty() ? LLSD() : shown.back();
    }
}

// (A group call's dialog doesn't expire: LLIncomingCallDialog::postBuild()
// only runs the lifetime timer for P2P invitations.)
TEST_F(IMViewTest, DecliningAGroupCallDeclinesTheInvitation)
{
    world().mGroups[GROUP_ID] = "Builders";
    LLSD payload = inviteToCall(GROUP_ID, BOB_ID, "Bob Builder", IM_SESSION_INVITE, channelInfo("sip:group"));
    ASSERT_TRUE(payload.isMap());
    world().mAgentRegion = TestWorld::fakeRegion();
    world().mCapabilities["ChatSessionRequest"] = "https://sim.test/ChatSessionRequest";

    LLIncomingCallDialog::processCallResponse(1, payload);

    EXPECT_FALSE(gIMMgr->hasSession(GROUP_ID));
    ASSERT_EQ(world().mHttpPosts.size(), 1u);
    EXPECT_EQ(world().mHttpPosts[0].mBody["method"].asString(), "decline invitation");
    EXPECT_EQ(world().mHttpPosts[0].mBody["session-id"].asUUID(), GROUP_ID);

    inviteToCall(GROUP_ID, BOB_ID, "Bob Builder", IM_SESSION_INVITE, channelInfo("sip:group"));
    EXPECT_EQ(world().floatersShown("incoming_call").size(), 2u);
}

TEST_F(IMViewTest, DecliningWithoutAChatSessionRequestCapabilityPostsNothing)
{
    LLUUID session_id = ALICE_ID ^ AGENT_ID;
    LLSD   payload    = inviteToCall(session_id, ALICE_ID, "Alice Tester", IM_SESSION_P2P_INVITE, channelInfo("sip:alice"));
    ASSERT_TRUE(payload.isMap());
    world().mAgentRegion = TestWorld::fakeRegion(); // but no capabilities yet

    LLIncomingCallDialog::processCallResponse(1, payload);

    EXPECT_TRUE(world().mHttpPosts.empty());
    EXPECT_FALSE(gIMMgr->hasSession(session_id));
    inviteToCall(session_id, ALICE_ID, "Alice Tester", IM_SESSION_P2P_INVITE, channelInfo("sip:alice"));
    EXPECT_EQ(world().floatersShown("incoming_call").size(), 2u);
}

TEST_F(IMViewTest, UnansweredCallIsForgottenEvenWhenDisconnected)
{
    LLUUID session_id = ALICE_ID ^ AGENT_ID;
    LLSD   payload    = inviteToCall(session_id, ALICE_ID, "Alice Tester", IM_SESSION_P2P_INVITE, channelInfo("sip:alice"));
    ASSERT_TRUE(payload.isMap());

    gDisconnected = true;
    LLIncomingCallDialog::declineUnanswered(payload);

    // Nothing can be declined, but the invitation is forgotten.
    EXPECT_FALSE(gIMMgr->hasSession(session_id));
    gDisconnected = false;
    inviteToCall(session_id, ALICE_ID, "Alice Tester", IM_SESSION_P2P_INVITE, channelInfo("sip:alice"));
    EXPECT_EQ(world().floatersShown("incoming_call").size(), 2u);
}

TEST_F(IMViewTest, AcceptingAGroupCallJoinsTheGroupSession)
{
    world().mGroups[GROUP_ID] = "Builders";

    LLIncomingCallDialog::processCallResponse(
        0, invitePayload(GROUP_ID, BOB_ID, "Builders", IM_SESSION_INVITE, "VoiceInviteGroup", channelInfo("sip:group")));

    ASSERT_TRUE(gIMMgr->hasSession(GROUP_ID));
    EXPECT_EQ(session(GROUP_ID)->mSessionType, Session::GROUP_SESSION);
    // Without a region, the "accept invitation" request (which starts the
    // call when answered) isn't made, but the chat is told of the call.
    EXPECT_EQ(texts(GROUP_ID), std::vector<std::string>{ missing("name_started_call") });
    EXPECT_TRUE(mNewMessages.empty());
}

TEST_F(IMViewTest, AcceptingAGroupCallWithoutASessionNameUsesTheGroupName)
{
    world().mGroups[GROUP_ID] = "Builders";
    LLIncomingCallDialog::processCallResponse(
        0, invitePayload(GROUP_ID, BOB_ID, "", IM_SESSION_INVITE, "VoiceInviteGroup", channelInfo("sip:group")));
    EXPECT_EQ(model().getName(GROUP_ID), "Builders");
}

TEST_F(IMViewTest, AcceptingAnAdHocCallWithoutASessionNameNamesItForTheCaller)
{
    addName(BOB_ID, "Bob", "Builder");
    LLUUID session_id = LLUUID::generateNewID();
    LLIncomingCallDialog::processCallResponse(
        0, invitePayload(session_id, BOB_ID, "", IM_SESSION_INVITE, "VoiceInviteAdHoc", channelInfo("sip:adhoc")));
    EXPECT_EQ(model().getName(session_id), "Bob Builder Conference");
}

TEST_F(IMViewTest, AnswersAreIgnoredOnceDisconnected)
{
    gDisconnected = true;
    LLIncomingCallDialog::processCallResponse(
        0, invitePayload(ALICE_ID ^ AGENT_ID, ALICE_ID, "Alice", IM_SESSION_P2P_INVITE, "VoiceInviteP2P", channelInfo("sip:a")));
    EXPECT_TRUE(model().mId2SessionMap.empty());
}

//============================================================================
// Agent list updates
//============================================================================

TEST_F(IMViewTest, AgentListUpdatesGoToTheSpeakerManager)
{
    LLUUID session_id = startGroup();
    LLSD   body;
    body["agent_updates"][BOB_ID.asString()]["info"]["is_moderator"] = false;

    gIMMgr->processAgentListUpdates(session_id, body);

    SpeakerMgrRecordPtr speakers = speakerRecord(session_id);
    ASSERT_EQ(speakers->mUpdateSpeakers.size(), 1u);
    EXPECT_EQ(speakers->mUpdateSpeakers[0], body);
    EXPECT_EQ(speakers->mUpdates, std::vector<bool>{ true });
    EXPECT_TRUE(gIMMgr->getPendingAgentListUpdates(session_id).isUndefined());
}

TEST_F(IMViewTest, AgentListUpdatesBeforeTheSessionAreKeptForLater)
{
    LLUUID session_id = LLUUID::generateNewID();
    LLSD   body;
    body["agent_updates"][BOB_ID.asString()]["transition"] = "ENTER";
    body["updates"][BOB_ID.asString()]                     = "ENTER";

    gIMMgr->processAgentListUpdates(session_id, body);

    LLSD pending = gIMMgr->getPendingAgentListUpdates(session_id);
    EXPECT_EQ(pending["agent_updates"][BOB_ID.asString()]["transition"].asString(), "ENTER");
    EXPECT_EQ(pending["updates"][BOB_ID.asString()].asString(), "ENTER");

    gIMMgr->clearPendingAgentListUpdates(session_id);
    EXPECT_TRUE(gIMMgr->getPendingAgentListUpdates(session_id).isUndefined());
}

TEST_F(IMViewTest, PendingAgentListUpdatesKeepTheLastUpdateForEachAgent)
{
    LLUUID session_id = LLUUID::generateNewID();

    LLSD first;
    first["agent_updates"][BOB_ID.asString()]["transition"]   = "ENTER";
    first["agent_updates"][CAROL_ID.asString()]["transition"] = "ENTER";
    first["updates"][BOB_ID.asString()]                       = "ENTER";
    gIMMgr->addPendingAgentListUpdates(session_id, first);

    LLSD second;
    second["agent_updates"][BOB_ID.asString()]["transition"] = "LEAVE";
    second["updates"][BOB_ID.asString()]                     = "LEAVE";
    gIMMgr->addPendingAgentListUpdates(session_id, second);

    // Old-school updates have only agent -> ENTER/LEAVE.
    LLSD old_school;
    old_school["updates"][ALICE_ID.asString()] = "ENTER";
    gIMMgr->addPendingAgentListUpdates(session_id, old_school);

    LLSD pending = gIMMgr->getPendingAgentListUpdates(session_id);
    EXPECT_EQ(pending["agent_updates"][BOB_ID.asString()]["transition"].asString(), "LEAVE");
    EXPECT_EQ(pending["agent_updates"][CAROL_ID.asString()]["transition"].asString(), "ENTER");
    EXPECT_EQ(pending["updates"][BOB_ID.asString()].asString(), "LEAVE");
    EXPECT_EQ(pending["updates"][ALICE_ID.asString()].asString(), "ENTER");
}

TEST_F(IMViewTest, P2PPeerDecliningVoiceEndsTheAdHocCall)
{
    LLUUID session_id = startP2P(ALICE_ID, "Alice");
    gIMMgr->startCall(session_id);

    LLSD body;
    body["agent_updates"][ALICE_ID.asString()]["info"]["can_voice_chat"] = false;
    gIMMgr->processAgentListUpdates(session_id, body);

    auto declined = world().notificationsNamed("P2PCallDeclined");
    ASSERT_EQ(declined.size(), 1u);
    EXPECT_EQ(declined[0].mSubstitutions["VOICE_CHANNEL_NAME"].asString(), "Alice");
    EXPECT_EQ(channelRecord(session_id)->mDeactivations, 1);
}

TEST_F(IMViewTest, GroupMemberWithoutVoiceDoesNotEndTheCall)
{
    LLUUID session_id = startGroup();
    gIMMgr->startCall(session_id);

    LLSD body;
    body["agent_updates"][BOB_ID.asString()]["info"]["can_voice_chat"] = false;
    gIMMgr->processAgentListUpdates(session_id, body);

    EXPECT_TRUE(world().mNotifications.empty());
    EXPECT_EQ(channelRecord(session_id)->mDeactivations, 0);
}

TEST_F(IMViewTest, LeavingAgentsAndTheAgentItselfDoNotEndTheCall)
{
    LLUUID session_id = startP2P(ALICE_ID, "Alice");
    gIMMgr->startCall(session_id);

    LLSD body;
    body["agent_updates"][ALICE_ID.asString()]["transition"]             = "LEAVE";
    body["agent_updates"][ALICE_ID.asString()]["info"]["can_voice_chat"] = false;
    body["agent_updates"][AGENT_ID.asString()]["info"]["can_voice_chat"] = false;
    gIMMgr->processAgentListUpdates(session_id, body);

    EXPECT_TRUE(world().mNotifications.empty());
    EXPECT_EQ(channelRecord(session_id)->mDeactivations, 0);
}

//============================================================================
// Do Not Disturb replies, and non-friends
//============================================================================

TEST_F(IMViewTest, DoNotDisturbRepliesAreTrackedForP2PSessions)
{
    LLUUID p2p   = startP2P(ALICE_ID);
    LLUUID group = startGroup();
    gIMMgr->setDNDMessageSent(p2p, true);
    gIMMgr->setDNDMessageSent(group, true);
    gIMMgr->setDNDMessageSent(LLUUID::generateNewID(), true);
    EXPECT_TRUE(gIMMgr->isDNDMessageSend(p2p));
    EXPECT_TRUE(gIMMgr->isDNDMessageSend(group));

    // Leaving Do Not Disturb lets P2P sessions get a fresh reply.
    gIMMgr->updateDNDMessageStatus();
    EXPECT_FALSE(gIMMgr->isDNDMessageSend(p2p));
    EXPECT_TRUE(gIMMgr->isDNDMessageSend(group));
    EXPECT_FALSE(gIMMgr->isDNDMessageSend(LLUUID::generateNewID()));
}

TEST_F(IMViewTest, NonFriendSessionsAreNotifiedOnce)
{
    LLUUID session_id = LLUUID::generateNewID();
    EXPECT_FALSE(gIMMgr->isNonFriendSessionNotified(session_id));
    gIMMgr->addNotifiedNonFriendSessionID(session_id);
    EXPECT_TRUE(gIMMgr->isNonFriendSessionNotified(session_id));
}

//============================================================================
// Session errors
//============================================================================

TEST_F(IMViewTest, SessionStartErrorIsShownForKnownSessions)
{
    LLUUID session_id = startGroup();
    gIMMgr->showSessionStartError("some_error", session_id);
    gIMMgr->showSessionStartError("some_error", LLUUID::generateNewID());

    auto errors = world().notificationsNamed("ChatterBoxSessionStartError");
    ASSERT_EQ(errors.size(), 1u);
    EXPECT_EQ(errors[0].mSubstitutions["REASON"].asString(), missing("some_error"));
    EXPECT_EQ(errors[0].mSubstitutions["RECIPIENT"].asString(), "Builders");
    ASSERT_TRUE(errors[0].mFunctor != nullptr);
    // Closing the (absent) floater is all the answer does.
    errors[0].mFunctor(LLSD().with("payload", errors[0].mPayload), LLSD());
    EXPECT_TRUE(gIMMgr->hasSession(session_id));
}

TEST_F(IMViewTest, SessionEventErrorIsShown)
{
    LLUUID session_id = startGroup();
    gIMMgr->showSessionEventError("mute", "not_allowed", session_id);

    auto errors = world().notificationsNamed("ChatterBoxSessionEventError");
    ASSERT_EQ(errors.size(), 1u);
    EXPECT_EQ(errors[0].mSubstitutions["REASON"].asString(), missing("not_allowed"));
    EXPECT_EQ(errors[0].mSubstitutions["EVENT"].asString(), missing("mute"));
}

TEST_F(IMViewTest, ForcedCloseIsShownForKnownSessions)
{
    LLUUID session_id = startGroup();
    gIMMgr->showSessionForceClose("removed", session_id);
    gIMMgr->showSessionForceClose("removed", LLUUID::generateNewID());

    auto closes = world().notificationsNamed("ForceCloseChatterBoxSession");
    ASSERT_EQ(closes.size(), 1u);
    EXPECT_EQ(closes[0].mSubstitutions["NAME"].asString(), "Builders");
    EXPECT_EQ(closes[0].mSubstitutions["REASON"].asString(), missing("removed"));
    EXPECT_EQ(closes[0].mPayload["session_id"].asUUID(), session_id);
}

//============================================================================
// The /message/ChatterBox* HTTP nodes
//============================================================================

TEST_F(IMViewTest, SessionStartReplyInitializesTheSession)
{
    LLUUID temp_id = startConference({ ALICE_ID, BOB_ID });
    LLUUID new_id  = LLUUID::generateNewID();
    LLSD   pending;
    pending["updates"][CAROL_ID.asString()] = "ENTER";
    gIMMgr->addPendingAgentListUpdates(new_id, pending);

    LLSD body;
    body["success"]         = true;
    body["temp_session_id"] = temp_id;
    body["session_id"]      = new_id;
    body["agents"][ALICE_ID.asString()]["info"]["is_moderator"] = true;
    postMessage("ChatterBoxSessionStartReply", body);

    ASSERT_TRUE(gIMMgr->hasSession(new_id));
    EXPECT_FALSE(gIMMgr->hasSession(temp_id));
    EXPECT_TRUE(session(new_id)->mSessionInitialized);

    SpeakerMgrRecordPtr speakers = speakerRecord(new_id);
    ASSERT_EQ(speakers->mSetSpeakers.size(), 1u);
    EXPECT_EQ(speakers->mSetSpeakers[0], body);
    ASSERT_EQ(speakers->mUpdateSpeakers.size(), 1u);
    EXPECT_EQ(speakers->mUpdateSpeakers[0]["updates"][CAROL_ID.asString()].asString(), "ENTER");
    EXPECT_TRUE(gIMMgr->getPendingAgentListUpdates(new_id).isUndefined());
}

TEST_F(IMViewTest, FailedSessionStartReplyShowsAnError)
{
    LLUUID session_id = startGroup();

    LLSD body;
    body["success"]         = false;
    body["temp_session_id"] = session_id;
    body["error"]           = "does_not_exist";
    postMessage("ChatterBoxSessionStartReply", body);

    auto errors = world().notificationsNamed("ChatterBoxSessionStartError");
    ASSERT_EQ(errors.size(), 1u);
    EXPECT_EQ(errors[0].mSubstitutions["REASON"].asString(), missing("does_not_exist"));
    EXPECT_FALSE(session(session_id)->mSessionInitialized);
}

TEST_F(IMViewTest, SessionStartReplyIsIgnoredOnceDisconnected)
{
    LLUUID session_id = startGroup();
    gDisconnected     = true;

    LLSD body;
    body["success"]         = true;
    body["temp_session_id"] = session_id;
    body["session_id"]      = session_id;
    postMessage("ChatterBoxSessionStartReply", body);

    EXPECT_FALSE(session(session_id)->mSessionInitialized);
}

TEST_F(IMViewTest, FailedSessionEventShowsAnError)
{
    LLUUID session_id = startGroup();

    LLSD body;
    body["success"]    = true;
    body["session_id"] = session_id;
    body["event"]      = "mute";
    body["error"]      = "not_allowed";
    postMessage("ChatterBoxSessionEventReply", body);
    EXPECT_TRUE(world().mNotifications.empty());

    body["success"] = false;
    postMessage("ChatterBoxSessionEventReply", body);
    EXPECT_EQ(world().notificationsNamed("ChatterBoxSessionEventError").size(), 1u);
}

TEST_F(IMViewTest, ForceCloseMessageShowsTheReason)
{
    LLUUID session_id = startGroup();
    postMessage("ForceCloseChatterBoxSession", LLSD().with("session_id", session_id).with("reason", "removed"));

    auto closes = world().notificationsNamed("ForceCloseChatterBoxSession");
    ASSERT_EQ(closes.size(), 1u);
    EXPECT_EQ(closes[0].mSubstitutions["REASON"].asString(), missing("removed"));
}

TEST_F(IMViewTest, AgentListUpdatesMessageUpdatesTheSpeakers)
{
    LLUUID session_id = startGroup();
    LLSD   body;
    body["session_id"]                         = session_id;
    body["agent_updates"][BOB_ID.asString()]["transition"] = "ENTER";
    postMessage("ChatterBoxSessionAgentListUpdates", body);

    ASSERT_EQ(speakerRecord(session_id)->mUpdateSpeakers.size(), 1u);
    EXPECT_EQ(speakerRecord(session_id)->mUpdateSpeakers[0], body);
}

TEST_F(IMViewTest, SessionUpdateMessageUpdatesTheSpeakers)
{
    LLUUID session_id = startGroup();
    LLSD   info;
    info["moderated_mode"]["voice"] = true;
    postMessage("ChatterBoxSessionUpdate", LLSD().with("session_id", session_id).with("info", info));

    ASSERT_EQ(speakerRecord(session_id)->mSessionUpdates.size(), 1u);
    EXPECT_EQ(speakerRecord(session_id)->mSessionUpdates[0], info);
    EXPECT_EQ(channelRecord(session_id)->mActivations, 0);
}

TEST_F(IMViewTest, SessionUpdateWithNewChannelInfoRejoinsACallInProgress)
{
    LLUUID          session_id = startGroup();
    LLVoiceChannel* old_voice  = channel(session_id);
    TestWorld::setChannelState(old_voice, LLVoiceChannel::STATE_CONNECTED);
    VoiceChannelRecordPtr old_record = world().recordFor(old_voice);

    LLSD info;
    info["voice_channel_info"] = channelInfo("sip:moved");
    postMessage("ChatterBoxSessionUpdate", LLSD().with("session_id", session_id).with("info", info));

    EXPECT_EQ(old_record->mDeactivations, 1);
    EXPECT_EQ(old_record->mChannel, nullptr);
    VoiceChannelRecordPtr new_record = channelRecord(session_id);
    ASSERT_NE(new_record, nullptr);
    EXPECT_EQ(new_record->mActivations, 1);
}

TEST_F(IMViewTest, SessionUpdateWithNewChannelInfoLeavesAnIdleChannelAlone)
{
    LLUUID          session_id = startGroup();
    LLVoiceChannel* voice      = channel(session_id);

    LLSD info;
    info["voice_channel_info"] = channelInfo("sip:moved");
    postMessage("ChatterBoxSessionUpdate", LLSD().with("session_id", session_id).with("info", info));

    EXPECT_EQ(channel(session_id), voice);
    EXPECT_EQ(world().recordFor(voice)->mActivations, 0);
}

namespace
{
    LLSD invitationIM(const LLUUID& session_id, const LLUUID& from_id, const std::string& from_name, const std::string& text,
                      const std::string& session_name)
    {
        LLSD::Binary bucket(session_name.begin(), session_name.end());
        bucket.push_back(0);

        LLSD params;
        params["message"]                = text;
        params["from_name"]              = from_name;
        params["from_id"]                = from_id;
        params["id"]                     = session_id;
        params["data"]["binary_bucket"]  = bucket;
        params["offline"]                = IM_ONLINE;
        params["timestamp"]              = 0;
        params["parent_estate_id"]       = 1;
        params["region_id"]              = LLUUID::null;
        params["position"]               = LLVector3::zero.getValue();

        LLSD body;
        body["instantmessage"]["message_params"] = params;
        return body;
    }
}

TEST_F(IMViewTest, InvitationWithAMessageJoinsTheConversation)
{
    LLUUID session_id = LLUUID::generateNewID();
    postMessage("ChatterBoxInvitation", invitationIM(session_id, BOB_ID, "Bob Builder", "join us", "Bob's chat"));

    ASSERT_TRUE(gIMMgr->hasSession(session_id));
    EXPECT_EQ(model().getName(session_id), "Bob's chat");
    EXPECT_EQ(model().getType(session_id), IM_SESSION_INVITE);
    EXPECT_EQ(session(session_id)->mSessionType, Session::ADHOC_SESSION);
    EXPECT_EQ(texts(session_id), std::vector<std::string>{ "join us" });
}

TEST_F(IMViewTest, InvitationWithAMessageIsIgnoredWhileDoNotDisturb)
{
    world().mDoNotDisturb = true;
    LLUUID session_id     = LLUUID::generateNewID();
    postMessage("ChatterBoxInvitation", invitationIM(session_id, BOB_ID, "Bob Builder", "join us", "Bob's chat"));
    EXPECT_FALSE(gIMMgr->hasSession(session_id));
}

TEST_F(IMViewTest, InvitationWithYourOwnMessageIsIgnored)
{
    LLUUID session_id = LLUUID::generateNewID();
    postMessage("ChatterBoxInvitation", invitationIM(session_id, AGENT_ID, "Test Resident", "my own", "My chat"));
    EXPECT_FALSE(gIMMgr->hasSession(session_id));
}

TEST_F(IMViewTest, VoiceInvitationIsAskedWhenVoiceWorks)
{
    LLSD voice;
    voice["invitation_type"] = 2; // P2P_CHAT_SESSION
    voice["channel_uri"]     = "sip:alice";

    LLSD body;
    body["session_id"]   = ALICE_ID ^ AGENT_ID;
    body["session_name"] = "Alice";
    body["from_id"]      = ALICE_ID;
    body["from_name"]    = "Alice Tester";
    body["voice"]        = voice;
    postMessage("ChatterBoxInvitation", body);

    auto shown = world().floatersShown("incoming_call");
    ASSERT_EQ(shown.size(), 1u);
    EXPECT_EQ(shown[0]["type"].asInteger(), IM_SESSION_P2P_INVITE);
    EXPECT_EQ(shown[0]["notify_box_type"].asString(), "VoiceInviteP2P");
    EXPECT_EQ(shown[0]["voice_channel_info"]["channel_uri"].asString(), "sip:alice");
}

TEST_F(IMViewTest, VoiceInvitationIsIgnoredWithoutVoice)
{
    LLSD body;
    body["session_id"] = LLUUID::generateNewID();
    body["from_id"]    = ALICE_ID;
    body["from_name"]  = "Alice Tester";
    body["voice"]["invitation_type"] = 1;

    world().mVoiceEnabled = false;
    postMessage("ChatterBoxInvitation", body);
    world().mVoiceEnabled = true;
    world().mVoiceWorking = false;
    postMessage("ChatterBoxInvitation", body);

    EXPECT_TRUE(world().mFloatersShown.empty());
}

TEST_F(IMViewTest, ImmediateInvitationIsAsked)
{
    LLSD body;
    body["session_id"]   = LLUUID::generateNewID();
    body["session_name"] = "Chat";
    body["from_id"]      = BOB_ID;
    body["from_name"]    = "Bob Builder";
    body["immediate"]    = true;
    postMessage("ChatterBoxInvitation", body);

    auto shown = world().floatersShown("incoming_call");
    ASSERT_EQ(shown.size(), 1u);
    EXPECT_EQ(shown[0]["notify_box_type"].asString(), "InviteAdHoc");
    EXPECT_EQ(shown[0]["type"].asInteger(), IM_SESSION_INVITE);
}
