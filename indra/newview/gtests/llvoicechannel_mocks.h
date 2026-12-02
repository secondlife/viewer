/**
 * @file llvoicechannel_mocks.h
 * @brief Mocks standing in for the viewer services LLVoiceChannel uses.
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

#ifndef LL_LLVOICECHANNEL_MOCKS_H
#define LL_LLVOICECHANNEL_MOCKS_H

// llvoicechannel.cpp is compiled into the test unchanged.  Everything it calls
// outside llcommon/llxml is defined in llvoicechannel_stubs.cpp, which
// forwards to the mocks below so tests can set expectations on them.

#include "linden_common.h"

#include "llgtest.h"

#include "llimview.h"
#include "llvoiceclient.h"

#include <map>
#include <memory>
#include <set>
#include <string>
#include <vector>

class LLViewerRegion;

// LLVoiceClient's non-virtual methods, as used by the voice channels.
class MockVoiceClient
{
public:
    MOCK_METHOD(bool, compareChannels, (const LLSD& info1, const LLSD& info2));
    MOCK_METHOD(bool, isCurrentChannel, (const LLSD& info));
    MOCK_METHOD(bool, inProximalChannel, ());
    MOCK_METHOD(void, setNonSpatialChannel, (const LLSD& info, bool notify_on_first_join, bool hangup_on_last_leave));
    MOCK_METHOD(void, leaveNonSpatialChannel, ());
    MOCK_METHOD(void, activateSpatialChannel, (bool activate));
    MOCK_METHOD(bool, voiceEnabled, ());
    MOCK_METHOD(bool, isVoiceWorking, ());
    MOCK_METHOD(void, setUserPTTState, (bool ptt));
    MOCK_METHOD(bool, getUserPTTState, ());
    MOCK_METHOD(bool, getPTTIsToggle, ());
    MOCK_METHOD(void, inputUserControlState, (bool down));
    MOCK_METHOD(LLSD, getP2PChannelInfoTemplate, (const LLUUID& id));
    MOCK_METHOD(LLVoiceP2PIncomingCallInterfacePtr, getIncomingCallInterface, (const LLSD& info));
    MOCK_METHOD(LLVoiceVersionInfo, getVersion, ());
};

// Everything else: notifications, IM, recent people and the agent.
class MockViewer
{
public:
    MOCK_METHOD(void, notify, (const std::string& name, const LLSD& args));
    MOCK_METHOD(void, imAddMessage, (const LLUUID& session_id, const LLUUID& target_id, const std::string& from, const std::string& msg));
    MOCK_METHOD(void, addRecentPerson, (const LLUUID& id));
    MOCK_METHOD(void, addSpeakersToRecent, (const LLUUID& session_id));
    MOCK_METHOD(bool, isInGroup, (const LLUUID& group_id));
    MOCK_METHOD(LLIMModel::LLIMSession*, findIMSession, (const LLUUID& session_id));
};

class MockOutgoingCall : public LLVoiceP2POutgoingCallInterface
{
public:
    MOCK_METHOD(void, callUser, (const LLUUID& agent_id), (override));
    MOCK_METHOD(void, hangup, (), (override));
};

class MockIncomingCall : public LLVoiceP2PIncomingCallInterface
{
public:
    MOCK_METHOD(bool, answerInvite, (), (override));
    MOCK_METHOD(void, declineInvite, (), (override));
};

namespace llvoicechannel_test
{
    // Set by the test fixture for the duration of each test.
    extern testing::NiceMock<MockVoiceClient>* gVoiceClient;
    extern testing::NiceMock<MockViewer>*      gViewer;

    // Observers currently registered through LLVoiceClient::addObserver().
    extern std::set<LLVoiceClientStatusObserver*> gStatusObservers;

    // Message returned by every stub LLNotification::getMessage().
    extern const std::string NOTIFICATION_MESSAGE;

    // The agent's region (gAgent.getRegion()): null, or fakeRegion(), whose
    // getCapability() answers from gCapabilities.
    extern LLViewerRegion*                    gAgentRegion;
    extern std::map<std::string, std::string> gCapabilities;
    LLViewerRegion*                           fakeRegion();

    // A POST made through LLCoreHttpUtil::HttpCoroutineAdapter.  The posting
    // coroutine stays suspended until the test calls respond().
    struct HttpPost
    {
        std::string mUrl;
        LLSD        mBody;
        LLSD        mResult;
        bool        mCompleted = false;
    };
    extern std::vector<std::shared_ptr<HttpPost>> gHttpPosts;

    // Completes a post with the given HTTP status and body, then lets the
    // posting coroutine run.
    void respond(const std::shared_ptr<HttpPost>& post, int http_status, const LLSD& body = LLSD::emptyMap());

    // Lets every ready coroutine run up to its next suspend.
    void pumpCoroutines();
}

#endif // LL_LLVOICECHANNEL_MOCKS_H
