/**
 * @file llimview_test_world.h
 * @brief The viewer state seen by llimview.cpp under test.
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

// llimview.cpp is built into the test unchanged, with the real llui and
// llmessage.  The rest of the viewer it uses -- the agent, friends, the mute
// list, voice channels and the voice client, speaker managers, IM floaters,
// chat logs, translation -- comes from gtests/llimview_stubs.cpp, which reads
// and records through the TestWorld below.  So do sent IMs, notifications
// and floaters shown: the stubs replace llui's and llmessage's own
// definitions of those.  Tests set the world up, act on LLIMModel/LLIMMgr,
// and inspect what happened.

#ifndef LLIMVIEW_TEST_WORLD_H
#define LLIMVIEW_TEST_WORLD_H

#include "llinstantmessage.h"
#include "llsd.h"
#include "lluserrelations.h"
#include "lluuid.h"
#include "llvoicechannel.h"

#include <functional>
#include <map>
#include <memory>
#include <set>
#include <string>
#include <vector>

class LLIMSpeakerMgr;

namespace llimview_test
{

// An instant message packed with pack_instant_message().
struct SentIM
{
    LLUUID          mToID;
    std::string     mFromName;
    std::string     mMessage;
    U8              mOffline{ 0 };
    EInstantMessage mDialog{ IM_NOTHING_SPECIAL };
    LLUUID          mSessionID;
};

// A call to LLNotificationsUtil::add().
struct Notification
{
    std::string mName;
    LLSD        mSubstitutions;
    LLSD        mPayload;
    std::function<void(const LLSD&, const LLSD&)> mFunctor;
};

// An LLVoiceChannel created by llimview.cpp, and what was done to it.
struct VoiceChannelRecord
{
    LLVoiceChannel*                  mChannel{ nullptr }; // null once destroyed
    bool                             mIsP2PChannel{ false }; // an LLVoiceChannelP2P
    bool                             mGroupIsP2P{ false };   // LLVoiceChannelGroup's is_p2p
    LLUUID                           mSessionID;
    std::string                      mName;
    LLUUID                           mOtherUserID;
    LLVoiceP2POutgoingCallInterface* mOutgoingCallInterface{ nullptr };
    int                              mActivations{ 0 };
    int                              mDeactivations{ 0 };
    int                              mChannelInfoResets{ 0 };
    std::vector<LLSD>                mChannelInfos; // setChannelInfo()
    std::vector<LLUUID>              mSessionIDUpdates;
};
using VoiceChannelRecordPtr = std::shared_ptr<VoiceChannelRecord>;

// An LLIMSpeakerMgr, and what was done to it.
struct SpeakerMgrRecord
{
    LLIMSpeakerMgr*                   mSpeakerMgr{ nullptr }; // null once destroyed
    LLVoiceChannel*                   mVoiceChannel{ nullptr };
    std::vector<LLUUID>               mChatted;
    std::vector<std::pair<LLUUID, bool>> mTyping;
    std::vector<bool>                 mUpdates; // update(resort_ok)
    std::vector<LLSD>                 mSetSpeakers;
    std::vector<LLSD>                 mUpdateSpeakers;
    std::vector<LLSD>                 mSessionUpdates;
};
using SpeakerMgrRecordPtr = std::shared_ptr<SpeakerMgrRecord>;

class TestWorld
{
public:
    static TestWorld& get();

    // Back to an empty world, with nothing recorded.
    void reset();

    //------------------------------------------------------------------
    // The agent.
    std::string                mAgentName{ "Test Resident" }; // LLAgentUI::buildFullname()
    std::map<LLUUID, std::string> mGroups;                    // group id -> name
    bool                       mDoNotDisturb{ false };
    bool                       mGodlike{ false };

    //------------------------------------------------------------------
    // Friends (LLAvatarTracker), and the mute list.
    std::map<LLUUID, LLRelationship> mBuddies;
    // Muted residents, each with the LLMute flags of what is *not* muted
    // (as in LLMute::mFlags): 0 mutes everything.
    std::map<LLUUID, U32>      mMuted;
    std::vector<std::pair<LLUUID, int>> mAutoRemovedMutes; // LLMuteList::autoRemove()

    void addBuddy(const LLUUID& id, bool online = true);

    //------------------------------------------------------------------
    // Voice: what LLVoiceClient answers, and the channels created.
    bool                             mVoiceEnabled{ true };
    bool                             mVoiceWorking{ true };
    bool                             mSessionCallBackPossible{ true };
    bool                             mSessionTextIMPossible{ true };
    // Returned by getOutgoingCallInterface(): non-null means the voice
    // module relays P2P calls itself (LLVoiceChannelP2P); null means P2P
    // calls go over an ad-hoc channel.
    LLVoiceP2POutgoingCallInterface* mOutgoingCallInterface{ nullptr };
    // Returned by getIncomingCallInterface(); records declineInvite().
    int                              mDeclinedIncomingCalls{ 0 };
    bool                             mHasIncomingCallInterface{ false };

    std::vector<VoiceChannelRecordPtr> mVoiceChannels;
    VoiceChannelRecordPtr              recordFor(const LLVoiceChannel* channel) const;
    VoiceChannelRecordPtr              liveChannelFor(const LLUUID& session_id) const;

    // Moves a channel to a state as the voice module would, which signals
    // its state change callbacks.
    static void setChannelState(LLVoiceChannel* channel, LLVoiceChannel::EState state);

    //------------------------------------------------------------------
    // Speakers.
    std::vector<SpeakerMgrRecordPtr> mSpeakerMgrs;
    SpeakerMgrRecordPtr              recordFor(const LLIMSpeakerMgr* speaker_mgr) const;
    // Who LLSpeakerMgr::getSpeakerList() returns, for every manager.
    std::vector<LLUUID>              mSpeakerList;

    //------------------------------------------------------------------
    // What the viewer was asked to do.
    std::vector<SentIM>         mSentIMs;
    int                         mReliableMessagesSent{ 0 }; // LLAgent::sendReliableMessage()
    std::vector<Notification>   mNotifications;
    std::vector<std::pair<std::string, LLSD>> mFloatersShown; // LLFloaterReg::showInstance()
    std::vector<LLUUID>         mRecentPeople;
    std::vector<LLUUID>         mIMsStarted; // LLAvatarActions::startIM()
    std::vector<std::pair<LLUUID, LLUUID>> mDoNotDisturbReplies; // to, session
    std::vector<std::pair<std::string, std::string>> mLoggedLines; // LLLogChat::saveHistory(): file, line
    std::vector<std::string>    mHistoryLoads; // LLLogChat::loadChatHistory() file names
    std::vector<LLUUID>         mPrioritizedResidents; // LLChatServiceHistory
    std::vector<LLUUID>         mDirectMessageActivity;
    int                         mConversationLogCaches{ 0 };

    // Direct (P2P) history loads waiting to be published, by resident.
    std::map<LLUUID, std::function<void(const std::list<LLSD>&)>> mDirectHistoryLoads;

    std::vector<Notification> notificationsNamed(const std::string& name) const;
    std::vector<LLSD>         floatersShown(const std::string& name) const;

private:
    TestWorld() = default;
};

inline TestWorld& world() { return TestWorld::get(); }

} // namespace llimview_test

#endif // LLIMVIEW_TEST_WORLD_H
