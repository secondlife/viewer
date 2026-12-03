/**
 * @file llvoicechannel_test.cpp
 * @brief Unit tests for LLVoiceChannel and its subclasses.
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

#include "llvoicechannel_mocks.h"

#include "llagent.h"
#include "llapp.h"
#include "llcorehttputil.h"
#include "llerrorcontrol.h"
#include "llinstantmessage.h"
#include "llsdutil.h"
#include "llviewercontrol.h"
#include "llvoicechannel.h"
#include "workqueue.h"

#include <memory>
#include <vector>

using namespace llvoicechannel_test;
using testing::_;
using testing::Invoke;
using testing::InSequence;
using testing::Return;
using testing::StrictMock;

namespace
{

using EState     = LLVoiceChannel::EState;
using EDirection = LLVoiceChannel::EDirection;

// Reaches the channel class's static bookkeeping, so each test can start
// from a clean slate.
class VoiceChannelStatics : public LLVoiceChannel
{
public:
    static LLVoiceChannel* suspendedChannel() { return sSuspendedVoiceChannel; }

    static void reset()
    {
        sCurrentVoiceChannel   = nullptr;
        sSuspendedVoiceChannel = nullptr;
        sSuspended             = false;
    }
};

LLSD makeChannelInfo(const std::string& channel_id)
{
    LLSD info;
    info["channel_id"]        = channel_id;
    info["voice_server_type"] = "webrtc";
    return info;
}

// Records every state change a channel reports.
struct StateChange
{
    EState     oldState;
    EState     newState;
    EDirection direction;
    bool       endedByAgent;
    LLUUID     sessionID;
};

class StateRecorder
{
public:
    explicit StateRecorder(LLVoiceChannel& channel)
    {
        mConnection = channel.setStateChangedCallback(
            [this](const EState& old_state, const EState& new_state, const EDirection& direction, bool ended_by_agent, const LLUUID& session_id)
            {
                mChanges.push_back({ old_state, new_state, direction, ended_by_agent, session_id });
            });
    }

    ~StateRecorder() { mConnection.disconnect(); }

    const std::vector<StateChange>& changes() const { return mChanges; }

    std::vector<EState> newStates() const
    {
        std::vector<EState> states;
        for (const StateChange& change : mChanges)
        {
            states.push_back(change.newState);
        }
        return states;
    }

    void clear() { mChanges.clear(); }

private:
    boost::signals2::connection mConnection;
    std::vector<StateChange>    mChanges;
};

// Records the session ids passed to LLVoiceChannel's current-channel-changed signal.
class ChannelChangedRecorder
{
public:
    explicit ChannelChangedRecorder(bool at_front = false)
    {
        mConnection = LLVoiceChannel::setCurrentVoiceChannelChangedCallback(
            [this](const LLUUID& session_id) { mSessions.push_back(session_id); }, at_front);
    }

    ~ChannelChangedRecorder() { mConnection.disconnect(); }

    const std::vector<LLUUID>& sessions() const { return mSessions; }

private:
    boost::signals2::connection mConnection;
    std::vector<LLUUID>         mSessions;
};

void declareSetting(const std::string& name, bool value)
{
    if (!gSavedSettings.controlExists(name))
    {
        gSavedSettings.declareBOOL(name, value, "", LLControlVariable::PERSIST_NO);
    }
    gSavedSettings.setBOOL(name, value);
}

// Process-wide setup.
class VoiceChannelEnvironment : public testing::Environment
{
    // Coroutines stop at their next suspend unless the app is running, as
    // they do when the viewer quits.
    class RunningApp : public LLApp
    {
    public:
        RunningApp() { setStatus(APP_STATUS_RUNNING); }
        bool init() override { return true; }
        bool cleanup() override { return true; }
        bool frame() override { return true; }
    };

public:
    void SetUp() override
    {
        mApp = std::make_unique<RunningApp>();

        LLError::initForApplication(".", ".", true);
        LLError::setDefaultLevel(LLError::LEVEL_WARN);
        // Each test deletes the proximal channel singleton, and the next
        // one's warned about recreating it.
        LLError::setTagLevel("LLSingleton", LLError::LEVEL_ERROR);

        // The ChatSessionRequest coroutine constructs an LLCore::HttpRequest
        // (the post itself goes to the stub adapter), which needs the
        // service's request queue.  Its worker thread is never started.
        LLCore::HttpRequest::createService();

        // The viewer's gMainloopWork, which coroutines post work back to;
        // pumpCoroutines() runs it.
        mMainloopWork = std::make_unique<LL::WorkQueue>("mainloop");
    }

    void TearDown() override
    {
        mMainloopWork.reset();
        LLCore::HttpRequest::destroyService();
        mApp.reset();
    }

private:
    std::unique_ptr<RunningApp>    mApp;
    std::unique_ptr<LL::WorkQueue> mMainloopWork;
};

testing::Environment* const sEnvironment = testing::AddGlobalTestEnvironment(new VoiceChannelEnvironment);

} // anonymous namespace

//
// Fixture shared by all the tests: fresh mocks, a fresh LLVoiceClient, and the
// proximal channel installed as the current channel the way the viewer does
// at startup.
//
class VoiceChannelTest : public testing::Test
{
protected:
    void SetUp() override
    {
        declareSetting("AutoDisengageMic", false);
        declareSetting("PTTCurrentlyEnabled", false);
        if (!gSavedSettings.controlExists("VoiceServerType"))
        {
            gSavedSettings.declareString("VoiceServerType", "", "", LLControlVariable::PERSIST_NO);
        }
        gSavedSettings.setString("VoiceServerType", "");

        gVoiceClient = new testing::NiceMock<MockVoiceClient>();
        gViewer      = new testing::NiceMock<MockViewer>();

        // Channels match when their channel_id matches.
        ON_CALL(*gVoiceClient, compareChannels(_, _))
            .WillByDefault([](const LLSD& info1, const LLSD& info2)
                           { return info1["channel_id"].asString() == info2["channel_id"].asString(); });
        ON_CALL(*gVoiceClient, voiceEnabled()).WillByDefault(Return(true));
        ON_CALL(*gVoiceClient, getP2PChannelInfoTemplate(_))
            .WillByDefault([](const LLUUID& id) { return makeChannelInfo("p2p-" + id.asString()); });

        // LLParamSingleton can't be initialized again once deleted, so the
        // (stateless) stub voice client lives for the whole run.
        if (!LLVoiceClient::instanceExists())
        {
            LLVoiceClient::initParamSingleton(nullptr);
        }
        gIMMgr = LLIMMgr::getInstance();
        LLVoiceChannel::initClass();
        mProximal = LLVoiceChannelProximal::getInstance();
    }

    void TearDown() override
    {
        // Let any ChatSessionRequest coroutine still waiting on its reply
        // finish while its channel exists.
        for (const auto& post : gHttpPosts)
        {
            if (!post->mCompleted)
            {
                respond(post, 500);
            }
        }
        gHttpPosts.clear();
        gAgentRegion = nullptr;
        gCapabilities.clear();

        mChannels.clear();

        VoiceChannelStatics::reset();
        LLVoiceChannelProximal::deleteSingleton();
        gStatusObservers.clear();

        delete gVoiceClient;
        gVoiceClient = nullptr;
        delete gViewer;
        gViewer = nullptr;
    }

    template <typename CHANNEL, typename... ARGS>
    CHANNEL* make(ARGS&&... args)
    {
        auto channel = std::make_unique<CHANNEL>(std::forward<ARGS>(args)...);
        CHANNEL* raw = channel.get();
        mChannels.push_back(std::move(channel));
        return raw;
    }

    LLVoiceChannel* makeChannel(const LLUUID& session_id = LLUUID::generateNewID(), const std::string& name = "Test Channel")
    {
        return make<LLVoiceChannel>(session_id, name);
    }

    // Destroys a channel made by make() before the end of the test.
    void destroy(LLVoiceChannel* channel)
    {
        for (auto it = mChannels.begin(); it != mChannels.end(); ++it)
        {
            if (it->get() == channel)
            {
                mChannels.erase(it);
                return;
            }
        }
        FAIL() << "channel was not made by this fixture";
    }

    // A channel holding channel info, waiting to be activated.
    LLVoiceChannel* makeReadyChannel(const LLUUID& session_id = LLUUID::generateNewID())
    {
        LLVoiceChannel* channel = makeChannel(session_id);
        channel->setChannelInfo(makeChannelInfo(session_id.asString()));
        EXPECT_EQ(LLVoiceChannel::STATE_READY, channel->getState());
        return channel;
    }

    static bool isObserver(LLVoiceClientStatusObserver* observer) { return gStatusObservers.count(observer) != 0; }

    LLVoiceChannelProximal*                      mProximal = nullptr;
    std::vector<std::unique_ptr<LLVoiceChannel>> mChannels;
};

//
// LLVoiceChannel
//

TEST_F(VoiceChannelTest, ConstructorSetsDefaultsAndRegistersChannel)
{
    const LLUUID    session_id = LLUUID::generateNewID();
    LLVoiceChannel* channel    = makeChannel(session_id, "Friends Chat");

    EXPECT_EQ(LLVoiceChannel::STATE_NO_CHANNEL_INFO, channel->getState());
    EXPECT_EQ(session_id, channel->getSessionID());
    EXPECT_EQ("Friends Chat", channel->getSessionName());
    EXPECT_EQ("Friends Chat", channel->getNotifyArgs()["VOICE_CHANNEL_NAME"].asString());
    EXPECT_EQ(LLVoiceChannel::OUTGOING_CALL, channel->getCallDirection());
    EXPECT_FALSE(channel->callStarted());
    EXPECT_EQ(channel, LLVoiceChannel::getChannelByID(session_id));
}

TEST_F(VoiceChannelTest, GetChannelByIDReturnsNullForUnknownSession)
{
    makeChannel();
    EXPECT_EQ(nullptr, LLVoiceChannel::getChannelByID(LLUUID::generateNewID()));
}

TEST_F(VoiceChannelTest, DestructorUnregistersChannel)
{
    const LLUUID    session_id = LLUUID::generateNewID();
    LLVoiceChannel* channel    = makeReadyChannel(session_id);
    channel->activate();
    ASSERT_TRUE(isObserver(channel));

    destroy(channel);

    EXPECT_EQ(nullptr, LLVoiceChannel::getChannelByID(session_id));
    EXPECT_FALSE(isObserver(channel));
}

TEST_F(VoiceChannelTest, DestroyingCurrentChannelClearsCurrentChannel)
{
    LLVoiceChannel* channel = makeReadyChannel();
    channel->activate();
    ASSERT_EQ(channel, LLVoiceChannel::getCurrentVoiceChannel());

    destroy(channel);

    EXPECT_EQ(nullptr, LLVoiceChannel::getCurrentVoiceChannel());
}

TEST_F(VoiceChannelTest, DuplicateSessionIDKeepsFirstChannelRegistered)
{
    const LLUUID    session_id = LLUUID::generateNewID();
    LLVoiceChannel* first      = makeChannel(session_id);
    makeChannel(session_id);

    EXPECT_EQ(first, LLVoiceChannel::getChannelByID(session_id));
}

TEST_F(VoiceChannelTest, DestroyingDuplicateChannelKeepsFirstChannelRegistered)
{
    const LLUUID    session_id = LLUUID::generateNewID();
    LLVoiceChannel* first      = makeChannel(session_id);
    LLVoiceChannel* duplicate  = makeChannel(session_id);

    destroy(duplicate);

    EXPECT_EQ(first, LLVoiceChannel::getChannelByID(session_id));
}

TEST_F(VoiceChannelTest, UpdatingDuplicateChannelSessionIDKeepsFirstChannelRegistered)
{
    const LLUUID    session_id = LLUUID::generateNewID();
    const LLUUID    new_id     = LLUUID::generateNewID();
    LLVoiceChannel* first      = makeChannel(session_id);
    LLVoiceChannel* duplicate  = makeChannel(session_id);

    duplicate->updateSessionID(new_id);

    EXPECT_EQ(first, LLVoiceChannel::getChannelByID(session_id));
    EXPECT_EQ(duplicate, LLVoiceChannel::getChannelByID(new_id));
}

TEST_F(VoiceChannelTest, UpdateSessionIDOfUnregisteredChannelRegistersIt)
{
    const LLUUID    session_id = LLUUID::generateNewID();
    const LLUUID    new_id     = LLUUID::generateNewID();
    LLVoiceChannel* first      = makeChannel(session_id);
    LLVoiceChannel* duplicate  = makeChannel(session_id);
    destroy(first);
    ASSERT_EQ(nullptr, LLVoiceChannel::getChannelByID(session_id));

    // The duplicate's id isn't in the map at all.
    duplicate->updateSessionID(new_id);

    EXPECT_EQ(duplicate, LLVoiceChannel::getChannelByID(new_id));
}

TEST_F(VoiceChannelTest, UpdateSessionIDMovesRegistration)
{
    const LLUUID    old_id  = LLUUID::generateNewID();
    const LLUUID    new_id  = LLUUID::generateNewID();
    LLVoiceChannel* channel = makeChannel(old_id);

    channel->updateSessionID(new_id);

    EXPECT_EQ(new_id, channel->getSessionID());
    EXPECT_EQ(nullptr, LLVoiceChannel::getChannelByID(old_id));
    EXPECT_EQ(channel, LLVoiceChannel::getChannelByID(new_id));
}

TEST_F(VoiceChannelTest, SetChannelInfoMovesToReady)
{
    LLVoiceChannel* channel = makeChannel();
    StateRecorder   recorder(*channel);
    const LLSD      info = makeChannelInfo("channel");

    channel->setChannelInfo(info);

    EXPECT_EQ(LLVoiceChannel::STATE_READY, channel->getState());
    EXPECT_TRUE(channel->isThisVoiceChannel(info));
    ASSERT_EQ(1u, recorder.changes().size());
    EXPECT_EQ(LLVoiceChannel::STATE_NO_CHANNEL_INFO, recorder.changes()[0].oldState);
    EXPECT_EQ(LLVoiceChannel::STATE_READY, recorder.changes()[0].newState);
    // Not the current channel, so it is not activated.
    EXPECT_FALSE(channel->callStarted());
    EXPECT_NE(channel, LLVoiceChannel::getCurrentVoiceChannel());
}

TEST_F(VoiceChannelTest, SetChannelInfoWithEmptyMapNotifiesJoinFailed)
{
    LLVoiceChannel* channel = makeChannel(LLUUID::generateNewID(), "Empty");
    EXPECT_CALL(*gViewer, notify("VoiceChannelJoinFailed", _))
        .WillOnce([](const std::string&, const LLSD& args) { EXPECT_EQ("Empty", args["VOICE_CHANNEL_NAME"].asString()); });

    channel->setChannelInfo(LLSD::emptyMap());

    EXPECT_EQ(LLVoiceChannel::STATE_NO_CHANNEL_INFO, channel->getState());
}

TEST_F(VoiceChannelTest, SetChannelInfoWithUndefinedInfoNotifiesJoinFailed)
{
    LLVoiceChannel* channel = makeChannel();
    EXPECT_CALL(*gViewer, notify("VoiceChannelJoinFailed", _));

    channel->setChannelInfo(LLSD());

    EXPECT_EQ(LLVoiceChannel::STATE_NO_CHANNEL_INFO, channel->getState());
}

TEST_F(VoiceChannelTest, SetChannelInfoAfterReadyOnlyReplacesInfo)
{
    LLVoiceChannel* channel = makeReadyChannel();
    StateRecorder   recorder(*channel);
    const LLSD      new_info = makeChannelInfo("replacement");

    channel->setChannelInfo(new_info);

    EXPECT_EQ(LLVoiceChannel::STATE_READY, channel->getState());
    EXPECT_TRUE(channel->isThisVoiceChannel(new_info));
    EXPECT_TRUE(recorder.changes().empty());
}

TEST_F(VoiceChannelTest, ResetChannelInfoReturnsToNoChannelInfoWithoutSignal)
{
    LLVoiceChannel* channel = makeReadyChannel();
    StateRecorder   recorder(*channel);

    channel->resetChannelInfo();

    EXPECT_EQ(LLVoiceChannel::STATE_NO_CHANNEL_INFO, channel->getState());
    EXPECT_FALSE(channel->isThisVoiceChannel(makeChannelInfo(channel->getSessionID().asString())));
    EXPECT_TRUE(recorder.changes().empty());
}

TEST_F(VoiceChannelTest, ActivateStartsCallAndBecomesCurrent)
{
    LLVoiceChannel*        channel = makeReadyChannel();
    StateRecorder          recorder(*channel);
    ChannelChangedRecorder changed;

    channel->activate();

    EXPECT_EQ(LLVoiceChannel::STATE_CALL_STARTED, channel->getState());
    EXPECT_TRUE(channel->callStarted());
    EXPECT_EQ(channel, LLVoiceChannel::getCurrentVoiceChannel());
    EXPECT_TRUE(isObserver(channel));
    EXPECT_EQ(std::vector<EState>{ LLVoiceChannel::STATE_CALL_STARTED }, recorder.newStates());
    EXPECT_EQ(std::vector<LLUUID>{ channel->getSessionID() }, changed.sessions());
}

TEST_F(VoiceChannelTest, ActivateWithoutChannelInfoStartsCall)
{
    // The base class has no channel info to request, so it just starts.
    LLVoiceChannel* channel = makeChannel();

    channel->activate();

    EXPECT_EQ(LLVoiceChannel::STATE_CALL_STARTED, channel->getState());
    EXPECT_EQ(channel, LLVoiceChannel::getCurrentVoiceChannel());
}

TEST_F(VoiceChannelTest, ActivateWhenCallStartedDoesNothing)
{
    LLVoiceChannel* channel = makeReadyChannel();
    channel->activate();
    StateRecorder          recorder(*channel);
    ChannelChangedRecorder changed;

    channel->activate();

    EXPECT_TRUE(recorder.changes().empty());
    EXPECT_TRUE(changed.sessions().empty());
}

TEST_F(VoiceChannelTest, ActivateHangsUpPreviousChannelWithoutRestartingProximal)
{
    LLVoiceChannel* first  = makeReadyChannel();
    LLVoiceChannel* second = makeReadyChannel();
    first->activate();

    EXPECT_CALL(*gVoiceClient, activateSpatialChannel(true)).Times(0);
    second->activate();

    EXPECT_EQ(LLVoiceChannel::STATE_HUNG_UP, first->getState());
    EXPECT_FALSE(isObserver(first));
    EXPECT_EQ(LLVoiceChannel::STATE_CALL_STARTED, second->getState());
    EXPECT_EQ(second, LLVoiceChannel::getCurrentVoiceChannel());
    EXPECT_FALSE(mProximal->callStarted());
}

TEST_F(VoiceChannelTest, ActivateLeavesProximalChannel)
{
    mProximal->activate();
    ASSERT_TRUE(mProximal->callStarted());
    LLVoiceChannel* channel = makeReadyChannel();

    EXPECT_CALL(*gVoiceClient, activateSpatialChannel(false));
    channel->activate();

    EXPECT_EQ(LLVoiceChannel::STATE_HUNG_UP, mProximal->getState());
    EXPECT_EQ(channel, LLVoiceChannel::getCurrentVoiceChannel());
}

TEST_F(VoiceChannelTest, DeactivatingCurrentChannelFallsBackToProximal)
{
    LLVoiceChannel* channel = makeReadyChannel();
    channel->activate();
    ChannelChangedRecorder changed;

    EXPECT_CALL(*gVoiceClient, activateSpatialChannel(true));
    channel->deactivate();

    EXPECT_EQ(LLVoiceChannel::STATE_HUNG_UP, channel->getState());
    EXPECT_FALSE(isObserver(channel));
    EXPECT_EQ(mProximal, LLVoiceChannel::getCurrentVoiceChannel());
    EXPECT_EQ(LLVoiceChannel::STATE_CALL_STARTED, mProximal->getState());
    EXPECT_EQ(std::vector<LLUUID>{ LLUUID::null }, changed.sessions());
}

TEST_F(VoiceChannelTest, DeactivatingChannelThatIsNotCurrentLeavesCurrentAlone)
{
    LLVoiceChannel* active = makeReadyChannel();
    LLVoiceChannel* other  = makeReadyChannel();
    active->activate();

    EXPECT_CALL(*gVoiceClient, activateSpatialChannel(_)).Times(0);
    other->deactivate();

    EXPECT_EQ(LLVoiceChannel::STATE_READY, other->getState());
    EXPECT_EQ(active, LLVoiceChannel::getCurrentVoiceChannel());
    EXPECT_TRUE(active->callStarted());
}

TEST_F(VoiceChannelTest, DeactivateWithAutoDisengageMicTurnsMicOff)
{
    gSavedSettings.setBOOL("AutoDisengageMic", true);
    LLVoiceChannel* channel = makeReadyChannel();
    channel->activate();
    ON_CALL(*gVoiceClient, getUserPTTState()).WillByDefault(Return(true));

    EXPECT_CALL(*gVoiceClient, setUserPTTState(false));
    channel->deactivate();

    EXPECT_TRUE(gSavedSettings.getBOOL("PTTCurrentlyEnabled"));
}

TEST_F(VoiceChannelTest, DeactivateWithoutAutoDisengageMicLeavesMicAlone)
{
    gSavedSettings.setBOOL("AutoDisengageMic", false);
    LLVoiceChannel* channel = makeReadyChannel();
    channel->activate();
    ON_CALL(*gVoiceClient, getUserPTTState()).WillByDefault(Return(true));

    EXPECT_CALL(*gVoiceClient, setUserPTTState(_)).Times(0);
    channel->deactivate();

    EXPECT_FALSE(gSavedSettings.getBOOL("PTTCurrentlyEnabled"));
}

TEST_F(VoiceChannelTest, DeactivateBeforeCallStartedDoesNotChangeState)
{
    LLVoiceChannel* channel = makeReadyChannel();
    StateRecorder   recorder(*channel);

    channel->deactivate();

    EXPECT_EQ(LLVoiceChannel::STATE_READY, channel->getState());
    EXPECT_TRUE(recorder.changes().empty());
}

TEST_F(VoiceChannelTest, JoiningThenJoinedConnectsCall)
{
    LLVoiceChannel* channel = makeReadyChannel();
    channel->activate();

    channel->handleStatusChange(LLVoiceClientStatusObserver::STATUS_JOINING);
    EXPECT_EQ(LLVoiceChannel::STATE_RINGING, channel->getState());

    channel->handleStatusChange(LLVoiceClientStatusObserver::STATUS_JOINED);
    EXPECT_EQ(LLVoiceChannel::STATE_CONNECTED, channel->getState());
}

TEST_F(VoiceChannelTest, StatusChangesBeforeCallStartedAreIgnored)
{
    LLVoiceChannel* channel = makeReadyChannel();

    channel->handleStatusChange(LLVoiceClientStatusObserver::STATUS_JOINING);
    channel->handleStatusChange(LLVoiceClientStatusObserver::STATUS_JOINED);
    channel->handleStatusChange(LLVoiceClientStatusObserver::STATUS_LEFT_CHANNEL);

    EXPECT_EQ(LLVoiceChannel::STATE_READY, channel->getState());
}

TEST_F(VoiceChannelTest, LeftChannelHangsUpCall)
{
    LLVoiceChannel* channel = makeReadyChannel();
    channel->activate();
    channel->handleStatusChange(LLVoiceClientStatusObserver::STATUS_JOINED);

    channel->handleStatusChange(LLVoiceClientStatusObserver::STATUS_LEFT_CHANNEL);

    EXPECT_EQ(LLVoiceChannel::STATE_HUNG_UP, channel->getState());
    EXPECT_EQ(mProximal, LLVoiceChannel::getCurrentVoiceChannel());
}

TEST_F(VoiceChannelTest, LeftChannelWhileSuspendedKeepsCall)
{
    LLVoiceChannel* channel = makeReadyChannel();
    channel->activate();
    LLVoiceChannel::suspend();

    channel->handleStatusChange(LLVoiceClientStatusObserver::STATUS_LEFT_CHANNEL);

    EXPECT_EQ(LLVoiceChannel::STATE_CALL_STARTED, channel->getState());
    EXPECT_EQ(channel, LLVoiceChannel::getCurrentVoiceChannel());
}

TEST_F(VoiceChannelTest, HandleErrorHangsUpAndEntersErrorState)
{
    LLVoiceChannel* channel = makeReadyChannel();
    channel->activate();
    StateRecorder recorder(*channel);

    channel->handleError(LLVoiceClientStatusObserver::ERROR_UNKNOWN);

    EXPECT_EQ((std::vector<EState>{ LLVoiceChannel::STATE_HUNG_UP, LLVoiceChannel::STATE_ERROR }), recorder.newStates());
    EXPECT_EQ(mProximal, LLVoiceChannel::getCurrentVoiceChannel());
}

TEST_F(VoiceChannelTest, OnChangeForOtherChannelIsIgnored)
{
    LLVoiceChannel* channel = makeReadyChannel();
    channel->activate();

    channel->onChange(LLVoiceClientStatusObserver::STATUS_JOINED, makeChannelInfo("some other channel"), false);
    channel->onChange(LLVoiceClientStatusObserver::ERROR_UNKNOWN, makeChannelInfo("some other channel"), false);

    EXPECT_EQ(LLVoiceChannel::STATE_CALL_STARTED, channel->getState());
}

TEST_F(VoiceChannelTest, OnChangeRoutesStatusAndErrors)
{
    const LLUUID    session_id = LLUUID::generateNewID();
    const LLSD      info       = makeChannelInfo(session_id.asString());
    LLVoiceChannel* channel    = makeReadyChannel(session_id);
    channel->activate();

    channel->onChange(LLVoiceClientStatusObserver::STATUS_JOINED, info, false);
    EXPECT_EQ(LLVoiceChannel::STATE_CONNECTED, channel->getState());

    channel->onChange(LLVoiceClientStatusObserver::ERROR_UNKNOWN, info, false);
    EXPECT_EQ(LLVoiceChannel::STATE_ERROR, channel->getState());
}

TEST_F(VoiceChannelTest, OnChangeAdoptsChannelInfoWhenChannelHasNone)
{
    LLVoiceChannel* channel = makeChannel();
    const LLSD      info    = makeChannelInfo("adopted");

    channel->onChange(LLVoiceClientStatusObserver::STATUS_LOGGED_IN, info, false);

    EXPECT_TRUE(channel->isThisVoiceChannel(info));
}

TEST_F(VoiceChannelTest, IsActiveRequiresStartedCallInCurrentVoiceChannel)
{
    LLVoiceChannel* channel = makeReadyChannel();
    ON_CALL(*gVoiceClient, isCurrentChannel(_)).WillByDefault(Return(true));
    EXPECT_FALSE(channel->isActive());

    channel->activate();
    EXPECT_TRUE(channel->isActive());

    ON_CALL(*gVoiceClient, isCurrentChannel(_)).WillByDefault(Return(false));
    EXPECT_FALSE(channel->isActive());
}

TEST_F(VoiceChannelTest, StateChangedCallbackReportsDirectionAndSession)
{
    const LLUUID    session_id = LLUUID::generateNewID();
    LLVoiceChannel* channel    = makeReadyChannel(session_id);
    channel->setCallDirection(LLVoiceChannel::INCOMING_CALL);
    StateRecorder recorder(*channel);

    channel->activate();

    ASSERT_EQ(1u, recorder.changes().size());
    const StateChange& change = recorder.changes()[0];
    EXPECT_EQ(LLVoiceChannel::STATE_READY, change.oldState);
    EXPECT_EQ(LLVoiceChannel::STATE_CALL_STARTED, change.newState);
    EXPECT_EQ(LLVoiceChannel::INCOMING_CALL, change.direction);
    EXPECT_FALSE(change.endedByAgent);
    EXPECT_EQ(session_id, change.sessionID);
}

TEST_F(VoiceChannelTest, CurrentChannelChangedCallbackCanBeAddedAtFront)
{
    std::vector<std::string> order;
    boost::signals2::scoped_connection back =
        LLVoiceChannel::setCurrentVoiceChannelChangedCallback([&order](const LLUUID&) { order.push_back("back"); });
    boost::signals2::scoped_connection front =
        LLVoiceChannel::setCurrentVoiceChannelChangedCallback([&order](const LLUUID&) { order.push_back("front"); }, true);

    makeReadyChannel()->activate();

    EXPECT_EQ((std::vector<std::string>{ "front", "back" }), order);
}

//
// Suspend / resume
//

TEST_F(VoiceChannelTest, SuspendRemembersCurrentChannelAndSignals)
{
    LLVoiceChannel* channel = makeReadyChannel();
    channel->activate();
    ChannelChangedRecorder changed;

    LLVoiceChannel::suspend();

    EXPECT_TRUE(LLVoiceChannel::isSuspended());
    EXPECT_EQ(channel, VoiceChannelStatics::suspendedChannel());
    EXPECT_EQ(std::vector<LLUUID>{ channel->getSessionID() }, changed.sessions());

    // A second suspend does nothing.
    LLVoiceChannel::suspend();
    EXPECT_EQ(1u, changed.sessions().size());
}

TEST_F(VoiceChannelTest, SuspendWithNoCurrentChannel)
{
    LLVoiceChannel* channel = makeReadyChannel();
    channel->activate();
    destroy(channel);
    ASSERT_EQ(nullptr, LLVoiceChannel::getCurrentVoiceChannel());
    ChannelChangedRecorder changed;

    LLVoiceChannel::suspend();

    EXPECT_TRUE(LLVoiceChannel::isSuspended());
    EXPECT_EQ(nullptr, VoiceChannelStatics::suspendedChannel());
    EXPECT_EQ(std::vector<LLUUID>{ LLUUID::null }, changed.sessions());

    // Resuming falls back to the proximal channel.
    EXPECT_CALL(*gVoiceClient, activateSpatialChannel(true));
    LLVoiceChannel::resume();

    EXPECT_EQ(mProximal, LLVoiceChannel::getCurrentVoiceChannel());
    EXPECT_TRUE(mProximal->callStarted());
}

TEST_F(VoiceChannelTest, ResumeRestartsSuspendedCall)
{
    LLVoiceChannel* channel = makeReadyChannel();
    channel->activate();
    channel->handleStatusChange(LLVoiceClientStatusObserver::STATUS_JOINED);
    LLVoiceChannel::suspend();
    StateRecorder recorder(*channel);

    LLVoiceChannel::resume();

    EXPECT_FALSE(LLVoiceChannel::isSuspended());
    EXPECT_EQ((std::vector<EState>{ LLVoiceChannel::STATE_READY, LLVoiceChannel::STATE_CALL_STARTED }), recorder.newStates());
    EXPECT_EQ(channel, LLVoiceChannel::getCurrentVoiceChannel());
}

TEST_F(VoiceChannelTest, ResumeWithVoiceDisabledOnlyClearsSuspension)
{
    LLVoiceChannel* channel = makeReadyChannel();
    channel->activate();
    LLVoiceChannel::suspend();
    StateRecorder recorder(*channel);
    ON_CALL(*gVoiceClient, voiceEnabled()).WillByDefault(Return(false));

    LLVoiceChannel::resume();

    EXPECT_FALSE(LLVoiceChannel::isSuspended());
    EXPECT_TRUE(recorder.changes().empty());
}

TEST_F(VoiceChannelTest, ResumeWithoutSuspendDoesNothing)
{
    EXPECT_CALL(*gVoiceClient, voiceEnabled()).Times(0);
    EXPECT_CALL(*gVoiceClient, activateSpatialChannel(_)).Times(0);

    LLVoiceChannel::resume();

    EXPECT_FALSE(LLVoiceChannel::isSuspended());
}

TEST_F(VoiceChannelTest, ResumeAfterSuspendedChannelDestroyedActivatesProximal)
{
    LLVoiceChannel* channel = makeReadyChannel();
    channel->activate();
    LLVoiceChannel::suspend();
    destroy(channel);
    ASSERT_EQ(nullptr, VoiceChannelStatics::suspendedChannel());

    EXPECT_CALL(*gVoiceClient, activateSpatialChannel(true));
    LLVoiceChannel::resume();

    EXPECT_EQ(mProximal, LLVoiceChannel::getCurrentVoiceChannel());
    EXPECT_TRUE(mProximal->callStarted());
}

//
// LLVoiceChannelGroup
//

class VoiceChannelGroupTest : public VoiceChannelTest
{
protected:
    LLVoiceChannelGroup* makeGroup(bool is_p2p = false, const LLUUID& session_id = LLUUID::generateNewID())
    {
        return make<LLVoiceChannelGroup>(session_id, "Group", is_p2p);
    }

    LLVoiceChannelGroup* makeReadyGroup(bool is_p2p = false, const LLUUID& session_id = LLUUID::generateNewID())
    {
        LLVoiceChannelGroup* channel = makeGroup(is_p2p, session_id);
        channel->setChannelInfo(makeChannelInfo(session_id.asString()));
        EXPECT_EQ(LLVoiceChannel::STATE_READY, channel->getState());
        return channel;
    }

    LLVoiceChannelGroup* makeStartedGroup(bool is_p2p = false, const LLUUID& session_id = LLUUID::generateNewID())
    {
        LLVoiceChannelGroup* channel = makeReadyGroup(is_p2p, session_id);
        channel->activate();
        EXPECT_EQ(LLVoiceChannel::STATE_CALL_STARTED, channel->getState());
        return channel;
    }
};

TEST_F(VoiceChannelGroupTest, ActivateGroupChannelJoinsNonSpatialChannel)
{
    const LLUUID session_id = LLUUID::generateNewID();
    LLVoiceChannelGroup* channel = makeReadyGroup(false, session_id);
    ON_CALL(*gViewer, isInGroup(session_id)).WillByDefault(Return(true));

    EXPECT_CALL(*gVoiceClient, setNonSpatialChannel(makeChannelInfo(session_id.asString()), false, false))
        .WillOnce([](const LLSD& info, bool, bool) { EXPECT_EQ("webrtc", info["voice_server_type"].asString()); });
    EXPECT_CALL(*gViewer, addRecentPerson(_)).Times(0);
    EXPECT_CALL(*gViewer, addSpeakersToRecent(_)).Times(0);
    channel->activate();

    EXPECT_FALSE(channel->isP2P());
    EXPECT_EQ(LLVoiceChannel::STATE_CALL_STARTED, channel->getState());
    EXPECT_EQ(channel, LLVoiceChannel::getCurrentVoiceChannel());
}

TEST_F(VoiceChannelGroupTest, ActivateOutgoingP2PAdHocCallNotifiesAndHangsUpOnLastLeave)
{
    const LLUUID session_id = LLUUID::generateNewID();
    LLVoiceChannelGroup* channel = makeReadyGroup(true, session_id);

    EXPECT_CALL(*gVoiceClient, setNonSpatialChannel(_, true, true));
    EXPECT_CALL(*gViewer, addSpeakersToRecent(session_id));
    channel->activate();

    EXPECT_TRUE(channel->isP2P());
}

TEST_F(VoiceChannelGroupTest, ActivateIncomingP2PAdHocCallDoesNotNotifyOnFirstJoin)
{
    LLVoiceChannelGroup* channel = makeReadyGroup(true);
    channel->setCallDirection(LLVoiceChannel::INCOMING_CALL);

    EXPECT_CALL(*gVoiceClient, setNonSpatialChannel(_, false, true));
    channel->activate();
}

TEST_F(VoiceChannelGroupTest, ActivateOutgoingAdHocCallAddsInviteesToRecentPeople)
{
    const LLUUID session_id = LLUUID::generateNewID();
    const LLUUID invitee1   = LLUUID::generateNewID();
    const LLUUID invitee2   = LLUUID::generateNewID();
    LLIMModel::LLIMSession session(session_id, "Ad-hoc", IM_SESSION_CONFERENCE_START, LLUUID::null, LLSD(),
                                   uuid_vec_t{ invitee1, invitee2 }, false);
    LLVoiceChannelGroup* channel = makeReadyGroup(false, session_id);
    ON_CALL(*gViewer, isInGroup(_)).WillByDefault(Return(false));
    ON_CALL(*gViewer, findIMSession(session_id)).WillByDefault(Return(&session));

    EXPECT_CALL(*gViewer, addRecentPerson(invitee1));
    EXPECT_CALL(*gViewer, addRecentPerson(invitee2));
    EXPECT_CALL(*gViewer, addSpeakersToRecent(_)).Times(0);
    channel->activate();
}

TEST_F(VoiceChannelGroupTest, ActivateIncomingAdHocCallAddsSpeakersToRecentPeople)
{
    const LLUUID session_id = LLUUID::generateNewID();
    LLIMModel::LLIMSession session(session_id, "Ad-hoc", IM_SESSION_INVITE, LLUUID::null, LLSD(),
                                   uuid_vec_t{ LLUUID::generateNewID() }, false);
    LLVoiceChannelGroup* channel = makeReadyGroup(false, session_id);
    ON_CALL(*gViewer, isInGroup(_)).WillByDefault(Return(false));
    ON_CALL(*gViewer, findIMSession(session_id)).WillByDefault(Return(&session));

    EXPECT_CALL(*gViewer, addRecentPerson(_)).Times(0);
    EXPECT_CALL(*gViewer, addSpeakersToRecent(session_id));
    channel->activate();
}

TEST_F(VoiceChannelGroupTest, ActivateAdHocCallWithoutIMSessionAddsSpeakersToRecentPeople)
{
    const LLUUID session_id = LLUUID::generateNewID();
    LLVoiceChannelGroup* channel = makeReadyGroup(false, session_id);
    ON_CALL(*gViewer, isInGroup(_)).WillByDefault(Return(false));
    ON_CALL(*gViewer, findIMSession(_)).WillByDefault(Return(nullptr));

    EXPECT_CALL(*gViewer, addSpeakersToRecent(session_id));
    channel->activate();
}

TEST_F(VoiceChannelGroupTest, ActivateWithoutChannelInfoWaitsForIt)
{
    const LLUUID session_id = LLUUID::generateNewID();
    LLVoiceChannelGroup* channel = makeGroup(false, session_id);

    EXPECT_CALL(*gVoiceClient, setNonSpatialChannel(_, _, _)).Times(0);
    channel->activate();

    // Current, but waiting for channel info.  (With no region there is no
    // ChatSessionRequest; see VoiceChannelGroupRequestTest for that.)
    pumpCoroutines();
    EXPECT_TRUE(gHttpPosts.empty());
    EXPECT_EQ(LLVoiceChannel::STATE_NO_CHANNEL_INFO, channel->getState());
    EXPECT_EQ(channel, LLVoiceChannel::getCurrentVoiceChannel());
    EXPECT_TRUE(isObserver(channel));
    testing::Mock::VerifyAndClearExpectations(gVoiceClient);

    // The reply arrives: the call starts.
    const LLSD info = makeChannelInfo(session_id.asString());
    EXPECT_CALL(*gVoiceClient, setNonSpatialChannel(info, false, false));
    channel->setChannelInfo(info);

    EXPECT_EQ(LLVoiceChannel::STATE_CALL_STARTED, channel->getState());
}

TEST_F(VoiceChannelGroupTest, InvalidChannelInfoDeactivatesWithoutNotification)
{
    LLVoiceChannelGroup* channel = makeGroup();
    channel->activate();

    EXPECT_CALL(*gViewer, notify(_, _)).Times(0);
    channel->setChannelInfo(LLSD("not a map"));

    EXPECT_EQ(LLVoiceChannel::STATE_NO_CHANNEL_INFO, channel->getState());
    EXPECT_EQ(mProximal, LLVoiceChannel::getCurrentVoiceChannel());
}

TEST_F(VoiceChannelGroupTest, ChannelInfoWhileRetryingRejoinsChannel)
{
    LLVoiceChannelGroup* channel  = makeStartedGroup();
    const LLSD           new_info = makeChannelInfo("retry");
    channel->handleError(LLVoiceClientStatusObserver::ERROR_NOT_AVAILABLE);

    // Joins the same way as the first time: a group call reports JOINED as
    // soon as we're in, rather than waiting for someone else to join.
    EXPECT_CALL(*gVoiceClient, setNonSpatialChannel(new_info, false, false));
    channel->setChannelInfo(new_info);

    EXPECT_EQ(LLVoiceChannel::STATE_CALL_STARTED, channel->getState());
}

TEST_F(VoiceChannelGroupTest, OutgoingP2PAdHocRetryRejoinsLikeFirstJoin)
{
    LLVoiceChannelGroup* channel  = makeStartedGroup(true);
    const LLSD           new_info = makeChannelInfo("retry");
    channel->handleError(LLVoiceClientStatusObserver::ERROR_NOT_AVAILABLE);

    EXPECT_CALL(*gVoiceClient, setNonSpatialChannel(new_info, true, true));
    channel->setChannelInfo(new_info);
}

TEST_F(VoiceChannelGroupTest, IncomingP2PAdHocRetryRejoinsLikeFirstJoin)
{
    LLVoiceChannelGroup* channel = makeReadyGroup(true);
    channel->setCallDirection(LLVoiceChannel::INCOMING_CALL);
    channel->activate();
    const LLSD new_info = makeChannelInfo("retry");
    channel->handleError(LLVoiceClientStatusObserver::ERROR_NOT_AVAILABLE);

    EXPECT_CALL(*gVoiceClient, setNonSpatialChannel(new_info, false, true));
    channel->setChannelInfo(new_info);
}

TEST_F(VoiceChannelGroupTest, SwitchingToProximalLeavesNonSpatialChannelOnce)
{
    LLVoiceChannelGroup* channel = makeStartedGroup();
    channel->handleStatusChange(LLVoiceClientStatusObserver::STATUS_JOINED);
    ASSERT_EQ(LLVoiceChannel::STATE_CONNECTED, channel->getState());

    EXPECT_CALL(*gVoiceClient, leaveNonSpatialChannel()).Times(1);
    EXPECT_CALL(*gVoiceClient, activateSpatialChannel(true));
    mProximal->activate();

    EXPECT_EQ(LLVoiceChannel::STATE_HUNG_UP, channel->getState());
    EXPECT_EQ(mProximal, LLVoiceChannel::getCurrentVoiceChannel());
    EXPECT_TRUE(mProximal->callStarted());
}

TEST_F(VoiceChannelGroupTest, ChannelInfoWhenNotRetryingOnlyReplacesInfo)
{
    LLVoiceChannelGroup* channel  = makeStartedGroup();
    const LLSD           new_info = makeChannelInfo("replacement");

    EXPECT_CALL(*gVoiceClient, setNonSpatialChannel(_, _, _)).Times(0);
    channel->setChannelInfo(new_info);

    EXPECT_TRUE(channel->isThisVoiceChannel(new_info));
}

TEST_F(VoiceChannelGroupTest, DeactivateLeavesNonSpatialChannel)
{
    LLVoiceChannelGroup* channel = makeStartedGroup();

    EXPECT_CALL(*gVoiceClient, leaveNonSpatialChannel());
    channel->deactivate();

    EXPECT_EQ(LLVoiceChannel::STATE_HUNG_UP, channel->getState());
    EXPECT_EQ(mProximal, LLVoiceChannel::getCurrentVoiceChannel());
}

TEST_F(VoiceChannelGroupTest, DeactivateBeforeCallStartedDoesNotLeaveNonSpatialChannel)
{
    LLVoiceChannelGroup* channel = makeReadyGroup();

    EXPECT_CALL(*gVoiceClient, leaveNonSpatialChannel()).Times(0);
    channel->deactivate();

    EXPECT_EQ(LLVoiceChannel::STATE_READY, channel->getState());
}

TEST_F(VoiceChannelGroupTest, DeactivateP2PAdHocCallDiscardsChannelInfo)
{
    LLVoiceChannelGroup* channel = makeStartedGroup(true);
    StateRecorder        recorder(*channel);

    channel->deactivate();

    EXPECT_EQ((std::vector<EState>{ LLVoiceChannel::STATE_HUNG_UP, LLVoiceChannel::STATE_NO_CHANNEL_INFO }), recorder.newStates());
}

TEST_F(VoiceChannelGroupTest, JoinedTurnsMicOffForGroupCall)
{
    LLVoiceChannelGroup* channel = makeStartedGroup(false);

    EXPECT_CALL(*gVoiceClient, setUserPTTState(false));
    channel->handleStatusChange(LLVoiceClientStatusObserver::STATUS_JOINED);

    EXPECT_EQ(LLVoiceChannel::STATE_CONNECTED, channel->getState());
}

TEST_F(VoiceChannelGroupTest, JoinedTurnsMicOnForP2PAdHocCall)
{
    LLVoiceChannelGroup* channel = makeStartedGroup(true);

    EXPECT_CALL(*gVoiceClient, setUserPTTState(true));
    channel->handleStatusChange(LLVoiceClientStatusObserver::STATUS_JOINED);

    EXPECT_EQ(LLVoiceChannel::STATE_CONNECTED, channel->getState());
}

TEST_F(VoiceChannelGroupTest, JoiningRingsGroupCall)
{
    LLVoiceChannelGroup* channel = makeStartedGroup();

    channel->handleStatusChange(LLVoiceClientStatusObserver::STATUS_JOINING);

    EXPECT_EQ(LLVoiceChannel::STATE_RINGING, channel->getState());
}

TEST_F(VoiceChannelGroupTest, ChannelFullNotifiesAndEchoesToIMSession)
{
    const LLUUID session_id = LLUUID::generateNewID();
    LLVoiceChannelGroup* channel = makeStartedGroup(false, session_id);

    EXPECT_CALL(*gViewer, notify("VoiceChannelFull", _));
    EXPECT_CALL(*gViewer, imAddMessage(session_id, LLUUID::null, SYSTEM_FROM, NOTIFICATION_MESSAGE));
    channel->handleError(LLVoiceClientStatusObserver::ERROR_CHANNEL_FULL);

    EXPECT_EQ(LLVoiceChannel::STATE_ERROR, channel->getState());
    EXPECT_EQ(mProximal, LLVoiceChannel::getCurrentVoiceChannel());
}

TEST_F(VoiceChannelGroupTest, ChannelLockedIsReportedAsFull)
{
    LLVoiceChannelGroup* channel = makeStartedGroup();

    EXPECT_CALL(*gViewer, notify("VoiceChannelFull", _));
    EXPECT_CALL(*gViewer, imAddMessage(_, _, _, _));
    channel->handleError(LLVoiceClientStatusObserver::ERROR_CHANNEL_LOCKED);

    EXPECT_EQ(LLVoiceChannel::STATE_ERROR, channel->getState());
}

TEST_F(VoiceChannelGroupTest, UnknownErrorFailsWithoutNotification)
{
    LLVoiceChannelGroup* channel = makeStartedGroup();

    EXPECT_CALL(*gViewer, notify(_, _)).Times(0);
    EXPECT_CALL(*gViewer, imAddMessage(_, _, _, _)).Times(0);
    channel->handleError(LLVoiceClientStatusObserver::ERROR_UNKNOWN);

    EXPECT_EQ(LLVoiceChannel::STATE_ERROR, channel->getState());
}

TEST_F(VoiceChannelGroupTest, NotAvailableRetriesThreeTimesThenFails)
{
    LLVoiceChannelGroup* channel = makeStartedGroup();

    {
        EXPECT_CALL(*gViewer, notify(_, _)).Times(0);
        for (int retry = 0; retry < 3; ++retry)
        {
            channel->handleError(LLVoiceClientStatusObserver::ERROR_NOT_AVAILABLE);
            EXPECT_EQ(LLVoiceChannel::STATE_CALL_STARTED, channel->getState()) << "retry " << retry;
        }
        testing::Mock::VerifyAndClearExpectations(gViewer);
    }

    EXPECT_CALL(*gViewer, notify("VoiceChannelJoinFailed", _));
    EXPECT_CALL(*gViewer, imAddMessage(channel->getSessionID(), _, _, _));
    channel->handleError(LLVoiceClientStatusObserver::ERROR_NOT_AVAILABLE);

    EXPECT_EQ(LLVoiceChannel::STATE_ERROR, channel->getState());
}

TEST_F(VoiceChannelGroupTest, RetryCountIsRestoredAfterFailure)
{
    LLVoiceChannelGroup* channel = makeStartedGroup();
    for (int attempt = 0; attempt < 4; ++attempt)
    {
        channel->handleError(LLVoiceClientStatusObserver::ERROR_NOT_AVAILABLE);
    }
    ASSERT_EQ(LLVoiceChannel::STATE_ERROR, channel->getState());

    channel->activate();
    ASSERT_EQ(LLVoiceChannel::STATE_CALL_STARTED, channel->getState());

    EXPECT_CALL(*gViewer, notify(_, _)).Times(0);
    for (int retry = 0; retry < 3; ++retry)
    {
        channel->handleError(LLVoiceClientStatusObserver::ERROR_NOT_AVAILABLE);
    }
    EXPECT_EQ(LLVoiceChannel::STATE_CALL_STARTED, channel->getState());
}

TEST_F(VoiceChannelGroupTest, JoinedRestoresRetryCount)
{
    LLVoiceChannelGroup* channel = makeStartedGroup();
    channel->handleError(LLVoiceClientStatusObserver::ERROR_NOT_AVAILABLE);
    channel->handleError(LLVoiceClientStatusObserver::ERROR_NOT_AVAILABLE);

    channel->handleStatusChange(LLVoiceClientStatusObserver::STATUS_JOINED);

    EXPECT_CALL(*gViewer, notify(_, _)).Times(0);
    for (int retry = 0; retry < 3; ++retry)
    {
        channel->handleError(LLVoiceClientStatusObserver::ERROR_NOT_AVAILABLE);
    }
    EXPECT_EQ(LLVoiceChannel::STATE_CONNECTED, channel->getState());
}

TEST_F(VoiceChannelGroupTest, JoinedEndsRetryingSoNewChannelInfoIsNotRejoined)
{
    LLVoiceChannelGroup* channel = makeStartedGroup();
    channel->handleError(LLVoiceClientStatusObserver::ERROR_NOT_AVAILABLE);
    channel->handleStatusChange(LLVoiceClientStatusObserver::STATUS_JOINED);

    EXPECT_CALL(*gVoiceClient, setNonSpatialChannel(_, _, _)).Times(0);
    channel->setChannelInfo(makeChannelInfo("late reply"));
}

//
// LLVoiceChannelGroup: requesting channel info with the ChatSessionRequest capability
//

class VoiceChannelGroupRequestTest : public VoiceChannelGroupTest
{
protected:
    void SetUp() override
    {
        VoiceChannelGroupTest::SetUp();
        gCapabilities["ChatSessionRequest"] = CAP_URL;
        gAgentRegion                        = fakeRegion();
    }

    // Activates a group channel without channel info, which requests it.
    LLVoiceChannelGroup* makeRequestingGroup(const LLUUID& session_id = LLUUID::generateNewID())
    {
        LLVoiceChannelGroup* channel = makeGroup(false, session_id);
        channel->activate();
        pumpCoroutines();
        return channel;
    }

    std::shared_ptr<HttpPost> lastPost(size_t expected_count = 1)
    {
        EXPECT_EQ(expected_count, gHttpPosts.size());
        return gHttpPosts.empty() ? std::make_shared<HttpPost>() : gHttpPosts.back();
    }

    static LLSD credentials(const LLSD& info)
    {
        LLSD body;
        body["voice_credentials"] = info;
        return body;
    }

    static const std::string CAP_URL;
};

const std::string VoiceChannelGroupRequestTest::CAP_URL("https://simulator.example/cap/chat-session-request");

TEST_F(VoiceChannelGroupRequestTest, ActivatePostsChatSessionRequest)
{
    const LLUUID session_id = LLUUID::generateNewID();
    gSavedSettings.setString("VoiceServerType", "webrtc");

    makeRequestingGroup(session_id);

    std::shared_ptr<HttpPost> post = lastPost();
    EXPECT_EQ(CAP_URL, post->mUrl);
    EXPECT_EQ("call", post->mBody["method"].asString());
    EXPECT_EQ(session_id, post->mBody["session-id"].asUUID());
    EXPECT_EQ("webrtc", post->mBody["alt_params"]["preferred_voice_server_type"].asString());
}

TEST_F(VoiceChannelGroupRequestTest, PreferredVoiceServerTypeDefaultsToCurrentVoiceServer)
{
    LLVoiceVersionInfo version{};
    version.internalVoiceServerType = "vivox";
    ON_CALL(*gVoiceClient, getVersion()).WillByDefault(Return(version));

    makeRequestingGroup();

    EXPECT_EQ("vivox", lastPost()->mBody["alt_params"]["preferred_voice_server_type"].asString());
}

TEST_F(VoiceChannelGroupRequestTest, CredentialsInReplyStartCall)
{
    const LLUUID         session_id = LLUUID::generateNewID();
    const LLSD           info       = makeChannelInfo(session_id.asString());
    LLVoiceChannelGroup* channel    = makeRequestingGroup(session_id);
    ASSERT_EQ(LLVoiceChannel::STATE_NO_CHANNEL_INFO, channel->getState());

    EXPECT_CALL(*gVoiceClient, setNonSpatialChannel(info, false, false));
    respond(lastPost(), 200, credentials(info));

    EXPECT_EQ(LLVoiceChannel::STATE_CALL_STARTED, channel->getState());
    EXPECT_EQ(channel, LLVoiceChannel::getCurrentVoiceChannel());
}

TEST_F(VoiceChannelGroupRequestTest, CredentialsInReplyStartP2PAdHocCall)
{
    // WebRTC P2P calls are ad-hoc group channels, so get their credentials
    // this way; the stubs check the call is started on the main coroutine.
    const LLUUID         session_id = LLUUID::generateNewID();
    const LLSD           info       = makeChannelInfo(session_id.asString());
    LLVoiceChannelGroup* channel    = makeGroup(true, session_id);
    channel->activate();
    pumpCoroutines();

    EXPECT_CALL(*gVoiceClient, setNonSpatialChannel(info, true, true));
    EXPECT_CALL(*gViewer, addSpeakersToRecent(session_id));
    respond(lastPost(), 200, credentials(info));

    EXPECT_EQ(LLVoiceChannel::STATE_CALL_STARTED, channel->getState());
}

TEST_F(VoiceChannelGroupRequestTest, ForbiddenReplyNotifiesVoiceNotAllowed)
{
    LLVoiceChannelGroup* channel = makeRequestingGroup();

    EXPECT_CALL(*gViewer, notify("VoiceNotAllowed", _));
    EXPECT_CALL(*gVoiceClient, setNonSpatialChannel(_, _, _)).Times(0);
    respond(lastPost(), 403);

    EXPECT_EQ(LLVoiceChannel::STATE_NO_CHANNEL_INFO, channel->getState());
    EXPECT_EQ(mProximal, LLVoiceChannel::getCurrentVoiceChannel());
}

TEST_F(VoiceChannelGroupRequestTest, ErrorReplyNotifiesGenericError)
{
    LLVoiceChannelGroup* channel = makeRequestingGroup();

    EXPECT_CALL(*gViewer, notify("VoiceCallGenericError", _));
    respond(lastPost(), 500);

    EXPECT_EQ(LLVoiceChannel::STATE_NO_CHANNEL_INFO, channel->getState());
    EXPECT_EQ(mProximal, LLVoiceChannel::getCurrentVoiceChannel());
}

TEST_F(VoiceChannelGroupRequestTest, ReplyWithoutCredentialsEndsCall)
{
    LLVoiceChannelGroup* channel = makeRequestingGroup();

    EXPECT_CALL(*gVoiceClient, setNonSpatialChannel(_, _, _)).Times(0);
    respond(lastPost(), 200);

    EXPECT_EQ(LLVoiceChannel::STATE_NO_CHANNEL_INFO, channel->getState());
    EXPECT_EQ(mProximal, LLVoiceChannel::getCurrentVoiceChannel());
}

TEST_F(VoiceChannelGroupRequestTest, NotAvailableRetryRequestsNewChannelInfo)
{
    const LLUUID         session_id = LLUUID::generateNewID();
    LLVoiceChannelGroup* channel    = makeRequestingGroup(session_id);
    respond(lastPost(), 200, credentials(makeChannelInfo(session_id.asString())));
    ASSERT_EQ(LLVoiceChannel::STATE_CALL_STARTED, channel->getState());

    channel->handleError(LLVoiceClientStatusObserver::ERROR_NOT_AVAILABLE);
    pumpCoroutines();
    std::shared_ptr<HttpPost> retry = lastPost(2);
    EXPECT_EQ(session_id, retry->mBody["session-id"].asUUID());

    const LLSD new_info = makeChannelInfo("new channel");
    EXPECT_CALL(*gVoiceClient, setNonSpatialChannel(new_info, false, false));
    respond(retry, 200, credentials(new_info));

    EXPECT_EQ(LLVoiceChannel::STATE_CALL_STARTED, channel->getState());
}

TEST_F(VoiceChannelGroupRequestTest, ReplyForDestroyedChannelIsDropped)
{
    const LLUUID         session_id = LLUUID::generateNewID();
    LLVoiceChannelGroup* channel    = makeRequestingGroup(session_id);
    std::shared_ptr<HttpPost> post  = lastPost();
    destroy(channel);

    EXPECT_CALL(*gVoiceClient, setNonSpatialChannel(_, _, _)).Times(0);
    EXPECT_CALL(*gViewer, notify(_, _)).Times(0);
    respond(post, 200, credentials(makeChannelInfo(session_id.asString())));
}

TEST_F(VoiceChannelGroupRequestTest, ErrorReplyForDestroyedChannelIsDropped)
{
    LLVoiceChannelGroup*      channel = makeRequestingGroup();
    std::shared_ptr<HttpPost> post    = lastPost();
    destroy(channel);

    EXPECT_CALL(*gViewer, notify(_, _)).Times(0);
    respond(post, 403);
}

TEST_F(VoiceChannelGroupRequestTest, ReplyForDestroyedChannelIsNotGivenToNewChannelForSameSession)
{
    const LLUUID              session_id = LLUUID::generateNewID();
    LLVoiceChannelGroup*      channel    = makeRequestingGroup(session_id);
    std::shared_ptr<HttpPost> post       = lastPost();
    destroy(channel);
    LLVoiceChannelGroup* replacement = makeGroup(false, session_id);

    respond(post, 200, credentials(makeChannelInfo(session_id.asString())));

    EXPECT_EQ(LLVoiceChannel::STATE_NO_CHANNEL_INFO, replacement->getState());
}

TEST_F(VoiceChannelGroupRequestTest, ReplyReachesChannelWhoseSessionIDChanged)
{
    // Ad-hoc sessions can get a new id from the server while the request is out.
    const LLUUID         old_id  = LLUUID::generateNewID();
    const LLUUID         new_id  = LLUUID::generateNewID();
    LLVoiceChannelGroup* channel = makeRequestingGroup(old_id);
    EXPECT_EQ(old_id, lastPost()->mBody["session-id"].asUUID());
    channel->updateSessionID(new_id);

    const LLSD info = makeChannelInfo("adhoc");
    EXPECT_CALL(*gVoiceClient, setNonSpatialChannel(info, _, _));
    respond(lastPost(), 200, credentials(info));

    EXPECT_EQ(LLVoiceChannel::STATE_CALL_STARTED, channel->getState());
}

TEST_F(VoiceChannelGroupRequestTest, P2PChannelDoesNotRequestChannelInfo)
{
    StrictMock<MockOutgoingCall> outgoing;
    LLVoiceChannelP2P* channel = make<LLVoiceChannelP2P>(LLUUID::generateNewID(), "Other User", LLUUID::generateNewID(), &outgoing);

    channel->requestChannelInfo();
    pumpCoroutines();

    EXPECT_TRUE(gHttpPosts.empty());
}

//
// LLVoiceChannelProximal
//

class VoiceChannelProximalTest : public VoiceChannelTest
{
};

TEST_F(VoiceChannelProximalTest, IsTheInitialCurrentChannel)
{
    EXPECT_EQ(mProximal, LLVoiceChannel::getCurrentVoiceChannel());
    EXPECT_EQ(LLUUID::null, mProximal->getSessionID());
    EXPECT_EQ("", mProximal->getSessionName());
    EXPECT_EQ(mProximal, LLVoiceChannel::getChannelByID(LLUUID::null));
}

TEST_F(VoiceChannelProximalTest, ActivateJoinsSpatialChannel)
{
    ChannelChangedRecorder changed;

    EXPECT_CALL(*gVoiceClient, activateSpatialChannel(true));
    mProximal->activate();

    EXPECT_EQ(LLVoiceChannel::STATE_CALL_STARTED, mProximal->getState());
    EXPECT_TRUE(isObserver(mProximal));
    EXPECT_EQ(std::vector<LLUUID>{ LLUUID::null }, changed.sessions());
}

TEST_F(VoiceChannelProximalTest, ActivateWhenCallStartedDoesNothing)
{
    mProximal->activate();

    EXPECT_CALL(*gVoiceClient, activateSpatialChannel(_)).Times(0);
    mProximal->activate();
}

TEST_F(VoiceChannelProximalTest, DeactivateLeavesSpatialChannel)
{
    mProximal->activate();

    EXPECT_CALL(*gVoiceClient, activateSpatialChannel(false));
    mProximal->deactivate();

    EXPECT_EQ(LLVoiceChannel::STATE_HUNG_UP, mProximal->getState());
    EXPECT_FALSE(isObserver(mProximal));
    // Proximal is the fallback; deactivating it doesn't pick another channel.
    EXPECT_EQ(mProximal, LLVoiceChannel::getCurrentVoiceChannel());
}

TEST_F(VoiceChannelProximalTest, NonProximalChangesAreIgnored)
{
    mProximal->activate();

    mProximal->onChange(LLVoiceClientStatusObserver::STATUS_JOINED, LLSD(), false);
    mProximal->onChange(LLVoiceClientStatusObserver::ERROR_CHANNEL_FULL, LLSD(), false);

    EXPECT_EQ(LLVoiceChannel::STATE_CALL_STARTED, mProximal->getState());
}

TEST_F(VoiceChannelProximalTest, ProximalJoiningThenJoinedConnects)
{
    mProximal->activate();

    mProximal->onChange(LLVoiceClientStatusObserver::STATUS_JOINING, LLSD(), true);
    EXPECT_EQ(LLVoiceChannel::STATE_RINGING, mProximal->getState());

    mProximal->onChange(LLVoiceClientStatusObserver::STATUS_JOINED, LLSD(), true);
    EXPECT_EQ(LLVoiceChannel::STATE_CONNECTED, mProximal->getState());
}

TEST_F(VoiceChannelProximalTest, LeftChannelIsIgnored)
{
    mProximal->activate();
    mProximal->onChange(LLVoiceClientStatusObserver::STATUS_JOINED, LLSD(), true);

    mProximal->onChange(LLVoiceClientStatusObserver::STATUS_LEFT_CHANNEL, LLSD(), true);

    EXPECT_EQ(LLVoiceChannel::STATE_CONNECTED, mProximal->getState());
}

TEST_F(VoiceChannelProximalTest, VoiceDisabledTurnsMicOffAndDisconnectsAgent)
{
    mProximal->activate();
    gAgent.setVoiceConnected(true);

    EXPECT_CALL(*gVoiceClient, setUserPTTState(false));
    mProximal->onChange(LLVoiceClientStatusObserver::STATUS_VOICE_DISABLED, LLSD(), true);

    EXPECT_FALSE(gAgent.isVoiceConnected());
    EXPECT_EQ(LLVoiceChannel::STATE_CALL_STARTED, mProximal->getState());
}

TEST_F(VoiceChannelProximalTest, ChannelFullNotifiesButStaysUp)
{
    mProximal->activate();

    EXPECT_CALL(*gViewer, notify("ProximalVoiceChannelFull", _));
    mProximal->onChange(LLVoiceClientStatusObserver::ERROR_CHANNEL_FULL, LLSD(), true);

    EXPECT_EQ(LLVoiceChannel::STATE_CALL_STARTED, mProximal->getState());
    EXPECT_TRUE(isObserver(mProximal));
}

TEST_F(VoiceChannelProximalTest, ChannelLockedIsReportedAsFull)
{
    mProximal->activate();

    EXPECT_CALL(*gViewer, notify("ProximalVoiceChannelFull", _));
    mProximal->handleError(LLVoiceClientStatusObserver::ERROR_CHANNEL_LOCKED);
}

TEST_F(VoiceChannelProximalTest, OtherErrorsAreSilent)
{
    mProximal->activate();

    EXPECT_CALL(*gViewer, notify(_, _)).Times(0);
    mProximal->handleError(LLVoiceClientStatusObserver::ERROR_NOT_AVAILABLE);
    mProximal->handleError(LLVoiceClientStatusObserver::ERROR_UNKNOWN);

    EXPECT_EQ(LLVoiceChannel::STATE_CALL_STARTED, mProximal->getState());
}

TEST_F(VoiceChannelProximalTest, IsActiveRequiresProximalChannel)
{
    ON_CALL(*gVoiceClient, inProximalChannel()).WillByDefault(Return(true));
    EXPECT_FALSE(mProximal->isActive());

    mProximal->activate();
    EXPECT_TRUE(mProximal->isActive());

    ON_CALL(*gVoiceClient, inProximalChannel()).WillByDefault(Return(false));
    EXPECT_FALSE(mProximal->isActive());
}

//
// LLVoiceChannelP2P
//

class VoiceChannelP2PTest : public VoiceChannelTest
{
protected:
    void SetUp() override
    {
        VoiceChannelTest::SetUp();
        gAgentID = AGENT_ID;
    }

    void TearDown() override
    {
        VoiceChannelTest::TearDown();
        gAgentID.setNull();
    }

    LLVoiceChannelP2P* makeP2P(const LLUUID& other_user_id = OTHER_USER_ID)
    {
        return make<LLVoiceChannelP2P>(LLUUID::generateNewID(), "Other User", other_user_id, &mOutgoing);
    }

    // An incoming call: the channel has received the other user's invite.
    std::shared_ptr<testing::NiceMock<MockIncomingCall>> receiveCall(LLVoiceChannelP2P* channel)
    {
        auto       incoming = std::make_shared<testing::NiceMock<MockIncomingCall>>();
        const LLSD info     = makeChannelInfo("incoming");
        EXPECT_CALL(*gVoiceClient, getIncomingCallInterface(info)).WillOnce(Return(incoming));
        channel->setChannelInfo(info);
        return incoming;
    }

    static const LLUUID AGENT_ID;
    static const LLUUID OTHER_USER_ID;
    static const LLUUID LOWER_USER_ID;
    static const LLUUID HIGHER_USER_ID;

    testing::NiceMock<MockOutgoingCall> mOutgoing;
};

const LLUUID VoiceChannelP2PTest::AGENT_ID("88888888-8888-8888-8888-888888888888");
const LLUUID VoiceChannelP2PTest::OTHER_USER_ID("44444444-4444-4444-4444-444444444444");
const LLUUID VoiceChannelP2PTest::LOWER_USER_ID("11111111-1111-1111-1111-111111111111");
const LLUUID VoiceChannelP2PTest::HIGHER_USER_ID("ffffffff-ffff-ffff-ffff-ffffffffffff");

TEST_F(VoiceChannelP2PTest, ConstructorUsesP2PChannelInfoTemplate)
{
    LLVoiceChannelP2P* channel = makeP2P();

    EXPECT_TRUE(channel->isP2P());
    EXPECT_EQ(LLVoiceChannel::STATE_NO_CHANNEL_INFO, channel->getState());
    EXPECT_TRUE(channel->isThisVoiceChannel(makeChannelInfo("p2p-" + OTHER_USER_ID.asString())));
}

TEST_F(VoiceChannelP2PTest, ActivateCallsOtherUser)
{
    LLVoiceChannelP2P* channel = makeP2P();
    StateRecorder      recorder(*channel);

    EXPECT_CALL(mOutgoing, callUser(OTHER_USER_ID));
    EXPECT_CALL(*gViewer, addRecentPerson(OTHER_USER_ID));
    channel->activate();

    EXPECT_EQ(LLVoiceChannel::STATE_CALL_STARTED, channel->getState());
    EXPECT_EQ(channel, LLVoiceChannel::getCurrentVoiceChannel());
    ASSERT_EQ(1u, recorder.changes().size());
    EXPECT_TRUE(recorder.changes()[0].endedByAgent);
}

TEST_F(VoiceChannelP2PTest, ActivateOpensMicWhenPushToTalkToggles)
{
    LLVoiceChannelP2P* channel = makeP2P();
    ON_CALL(*gVoiceClient, getUserPTTState()).WillByDefault(Return(false));
    ON_CALL(*gVoiceClient, getPTTIsToggle()).WillByDefault(Return(true));

    EXPECT_CALL(*gVoiceClient, inputUserControlState(true));
    channel->activate();
}

TEST_F(VoiceChannelP2PTest, ActivateLeavesMicAloneWhenAlreadyOpen)
{
    LLVoiceChannelP2P* channel = makeP2P();
    ON_CALL(*gVoiceClient, getUserPTTState()).WillByDefault(Return(true));
    ON_CALL(*gVoiceClient, getPTTIsToggle()).WillByDefault(Return(true));

    EXPECT_CALL(*gVoiceClient, inputUserControlState(_)).Times(0);
    channel->activate();
}

TEST_F(VoiceChannelP2PTest, ActivateLeavesMicAloneWithoutToggle)
{
    LLVoiceChannelP2P* channel = makeP2P();
    ON_CALL(*gVoiceClient, getUserPTTState()).WillByDefault(Return(false));
    ON_CALL(*gVoiceClient, getPTTIsToggle()).WillByDefault(Return(false));

    EXPECT_CALL(*gVoiceClient, inputUserControlState(_)).Times(0);
    channel->activate();
}

TEST_F(VoiceChannelP2PTest, ActivateAnswersIncomingCall)
{
    LLVoiceChannelP2P* channel  = makeP2P();
    auto               incoming = receiveCall(channel);

    EXPECT_CALL(*incoming, answerInvite()).WillOnce(Return(true));
    EXPECT_CALL(mOutgoing, callUser(_)).Times(0);
    EXPECT_CALL(*gViewer, addRecentPerson(OTHER_USER_ID));
    channel->activate();

    EXPECT_EQ(LLVoiceChannel::STATE_CALL_STARTED, channel->getState());
}

TEST_F(VoiceChannelP2PTest, FailedAnswerEndsCallInError)
{
    LLVoiceChannelP2P* channel  = makeP2P();
    auto               incoming = receiveCall(channel);
    StateRecorder      recorder(*channel);

    EXPECT_CALL(*incoming, answerInvite()).WillOnce(Return(false));
    EXPECT_CALL(*gViewer, addRecentPerson(_)).Times(0);
    channel->activate();

    EXPECT_EQ(LLVoiceChannel::STATE_ERROR, channel->getState());
    EXPECT_EQ(mProximal, LLVoiceChannel::getCurrentVoiceChannel());
    ASSERT_FALSE(recorder.changes().empty());
    EXPECT_FALSE(recorder.changes().back().endedByAgent);
}

TEST_F(VoiceChannelP2PTest, IncomingCallInterfaceIsUsedOnlyOnce)
{
    LLVoiceChannelP2P* channel  = makeP2P();
    auto               incoming = receiveCall(channel);
    EXPECT_CALL(*incoming, answerInvite()).WillOnce(Return(true));
    channel->activate();
    channel->deactivate();

    // Calling back: a new outgoing call rather than answering the old invite again.
    EXPECT_CALL(mOutgoing, callUser(OTHER_USER_ID));
    channel->activate();
}

TEST_F(VoiceChannelP2PTest, ChannelInfoThatIsNotAMapGivesNoIncomingCall)
{
    LLVoiceChannelP2P* channel = makeP2P();

    EXPECT_CALL(*gVoiceClient, getIncomingCallInterface(_)).Times(0);
    channel->setChannelInfo(LLSD());

    // So activating places an outgoing call.
    EXPECT_CALL(mOutgoing, callUser(OTHER_USER_ID));
    channel->activate();
}

TEST_F(VoiceChannelP2PTest, DeactivateHangsUp)
{
    LLVoiceChannelP2P* channel = makeP2P();
    channel->activate();

    EXPECT_CALL(mOutgoing, hangup());
    // P2P calls hang up through the call interface, not the non-spatial channel.
    EXPECT_CALL(*gVoiceClient, leaveNonSpatialChannel()).Times(0);
    channel->deactivate();

    EXPECT_EQ(LLVoiceChannel::STATE_HUNG_UP, channel->getState());
    EXPECT_EQ(mProximal, LLVoiceChannel::getCurrentVoiceChannel());
}

TEST_F(VoiceChannelP2PTest, DeactivateBeforeCallStartedDoesNotHangUp)
{
    LLVoiceChannelP2P* channel = makeP2P();

    EXPECT_CALL(mOutgoing, hangup()).Times(0);
    channel->deactivate();
}

TEST_F(VoiceChannelP2PTest, CanCallAgainAfterHangingUp)
{
    LLVoiceChannelP2P* channel = makeP2P();
    channel->activate();
    channel->deactivate();

    EXPECT_CALL(mOutgoing, callUser(OTHER_USER_ID));
    channel->activate();

    EXPECT_EQ(LLVoiceChannel::STATE_CALL_STARTED, channel->getState());
}

TEST_F(VoiceChannelP2PTest, LeftChannelWhileRingingMeansCallDeclined)
{
    LLVoiceChannelP2P* channel = makeP2P();
    channel->activate();
    channel->handleStatusChange(LLVoiceClientStatusObserver::STATUS_JOINING);
    ASSERT_EQ(LLVoiceChannel::STATE_RINGING, channel->getState());

    EXPECT_CALL(*gViewer, notify("P2PCallDeclined", _));
    EXPECT_CALL(mOutgoing, hangup());
    channel->handleStatusChange(LLVoiceClientStatusObserver::STATUS_LEFT_CHANNEL);

    EXPECT_EQ(LLVoiceChannel::STATE_HUNG_UP, channel->getState());
}

TEST_F(VoiceChannelP2PTest, LeftChannelWhileConnectedMeansOtherUserHungUp)
{
    LLVoiceChannelP2P* channel = makeP2P();
    channel->activate();
    channel->handleStatusChange(LLVoiceClientStatusObserver::STATUS_JOINING);
    channel->handleStatusChange(LLVoiceClientStatusObserver::STATUS_JOINED);
    ASSERT_EQ(LLVoiceChannel::STATE_CONNECTED, channel->getState());
    StateRecorder recorder(*channel);

    EXPECT_CALL(*gViewer, notify(_, _)).Times(0);
    channel->handleStatusChange(LLVoiceClientStatusObserver::STATUS_LEFT_CHANNEL);

    EXPECT_EQ(LLVoiceChannel::STATE_HUNG_UP, channel->getState());
    ASSERT_FALSE(recorder.changes().empty());
    EXPECT_FALSE(recorder.changes().back().endedByAgent);
}

TEST_F(VoiceChannelP2PTest, AgentHangingUpIsReportedAsEndedByAgent)
{
    LLVoiceChannelP2P* channel = makeP2P();
    channel->activate();
    channel->handleStatusChange(LLVoiceClientStatusObserver::STATUS_JOINED);
    StateRecorder recorder(*channel);

    channel->deactivate();

    ASSERT_FALSE(recorder.changes().empty());
    EXPECT_EQ(LLVoiceChannel::STATE_HUNG_UP, recorder.changes().back().newState);
    EXPECT_TRUE(recorder.changes().back().endedByAgent);
}

TEST_F(VoiceChannelP2PTest, LeftChannelFromPreviousCallIsIgnoredAfterCallingAgain)
{
    LLVoiceChannelP2P* channel = makeP2P();
    channel->activate();
    channel->handleStatusChange(LLVoiceClientStatusObserver::STATUS_JOINING);
    channel->deactivate();
    channel->activate();

    // The old session's leave event arrives after the new call started.
    channel->handleStatusChange(LLVoiceClientStatusObserver::STATUS_LEFT_CHANNEL);
    EXPECT_EQ(LLVoiceChannel::STATE_CALL_STARTED, channel->getState());

    // Only the one event is ignored.
    channel->handleStatusChange(LLVoiceClientStatusObserver::STATUS_LEFT_CHANNEL);
    EXPECT_EQ(LLVoiceChannel::STATE_HUNG_UP, channel->getState());
}

TEST_F(VoiceChannelP2PTest, JoiningReenablesLeftChannelHandling)
{
    LLVoiceChannelP2P* channel = makeP2P();
    channel->activate();
    channel->handleStatusChange(LLVoiceClientStatusObserver::STATUS_JOINING);
    channel->deactivate();
    channel->activate();

    // Joining the new session means its leave event must be handled.
    channel->handleStatusChange(LLVoiceClientStatusObserver::STATUS_JOINING);
    channel->handleStatusChange(LLVoiceClientStatusObserver::STATUS_LEFT_CHANNEL);

    EXPECT_EQ(LLVoiceChannel::STATE_HUNG_UP, channel->getState());
}

TEST_F(VoiceChannelP2PTest, LeftChannelWhileSuspendedIsIgnored)
{
    LLVoiceChannelP2P* channel = makeP2P();
    channel->activate();
    channel->handleStatusChange(LLVoiceClientStatusObserver::STATUS_JOINED);
    LLVoiceChannel::suspend();

    EXPECT_CALL(mOutgoing, hangup()).Times(0);
    channel->handleStatusChange(LLVoiceClientStatusObserver::STATUS_LEFT_CHANNEL);

    EXPECT_EQ(LLVoiceChannel::STATE_CONNECTED, channel->getState());
}

TEST_F(VoiceChannelP2PTest, NotAvailableMeansNoAnswerWithoutRetrying)
{
    LLVoiceChannelP2P* channel = makeP2P();
    channel->activate();

    EXPECT_CALL(*gViewer, notify("P2PCallNoAnswer", _));
    channel->handleError(LLVoiceClientStatusObserver::ERROR_NOT_AVAILABLE);

    EXPECT_EQ(LLVoiceChannel::STATE_ERROR, channel->getState());
}

TEST_F(VoiceChannelP2PTest, OtherErrorsEndCallWithoutNotification)
{
    LLVoiceChannelP2P* channel = makeP2P();
    channel->activate();

    EXPECT_CALL(*gViewer, notify(_, _)).Times(0);
    EXPECT_CALL(mOutgoing, hangup());
    channel->handleError(LLVoiceClientStatusObserver::ERROR_CHANNEL_FULL);

    EXPECT_EQ(LLVoiceChannel::STATE_ERROR, channel->getState());
}

TEST_F(VoiceChannelP2PTest, SimultaneousCallsLowerIDAgentAnswersOtherUsersCall)
{
    // The other user's id is lower than ours, so their session wins.
    LLVoiceChannelP2P* channel = makeP2P(LOWER_USER_ID);
    channel->activate();

    InSequence sequence;
    auto       incoming = std::make_shared<testing::NiceMock<MockIncomingCall>>();
    EXPECT_CALL(mOutgoing, hangup());
    EXPECT_CALL(*gVoiceClient, getIncomingCallInterface(_)).WillOnce(Return(incoming));
    EXPECT_CALL(*incoming, answerInvite()).WillOnce(Return(true));
    channel->setChannelInfo(makeChannelInfo("their session"));

    EXPECT_EQ(LLVoiceChannel::STATE_CALL_STARTED, channel->getState());
    EXPECT_EQ(channel, LLVoiceChannel::getCurrentVoiceChannel());
}

TEST_F(VoiceChannelP2PTest, SimultaneousCallsHigherIDInvitesOtherUserAgain)
{
    // Our id is lower, so our session wins: invite them to it again.
    LLVoiceChannelP2P* channel = makeP2P(HIGHER_USER_ID);
    channel->activate();
    StateRecorder recorder(*channel);

    EXPECT_CALL(mOutgoing, callUser(HIGHER_USER_ID));
    EXPECT_CALL(mOutgoing, hangup()).Times(0);
    EXPECT_CALL(*gVoiceClient, getIncomingCallInterface(_)).Times(0);
    channel->setChannelInfo(makeChannelInfo("their session"));

    EXPECT_EQ(LLVoiceChannel::STATE_CALL_STARTED, channel->getState());
    EXPECT_TRUE(recorder.changes().empty());
}

TEST_F(VoiceChannelP2PTest, ResetChannelInfoRestoresTemplate)
{
    LLVoiceChannelP2P* channel = makeP2P();
    channel->setChannelInfo(makeChannelInfo("incoming"));
    ASSERT_FALSE(channel->isThisVoiceChannel(makeChannelInfo("p2p-" + OTHER_USER_ID.asString())));

    channel->resetChannelInfo();

    EXPECT_EQ(LLVoiceChannel::STATE_NO_CHANNEL_INFO, channel->getState());
    EXPECT_TRUE(channel->isThisVoiceChannel(makeChannelInfo("p2p-" + OTHER_USER_ID.asString())));
}

TEST_F(VoiceChannelP2PTest, IncomingCallRings)
{
    LLVoiceChannelP2P* channel  = makeP2P();
    auto               incoming = receiveCall(channel);
    ON_CALL(*incoming, answerInvite()).WillByDefault(Return(true));
    channel->activate();

    channel->handleStatusChange(LLVoiceClientStatusObserver::STATUS_JOINING);

    EXPECT_EQ(LLVoiceChannel::STATE_RINGING, channel->getState());
}
