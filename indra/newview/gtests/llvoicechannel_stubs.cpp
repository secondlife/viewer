/**
 * @file llvoicechannel_stubs.cpp
 * @brief Stand-ins for the viewer code llvoicechannel.cpp depends on.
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

// Only llcommon, llxml (for a real gSavedSettings) and llmath are linked into
// the test; each definition below replaces the viewer's own.  Where a test
// needs to see or steer a call, the stub forwards to the mocks in
// llvoicechannel_mocks.h.

#include "llvoicechannel_mocks.h"

#include "llagent.h"
#include "llcorehttputil.h"
#include "llimview.h"
#include "llinstantmessage.h"
#include "llnotifications.h"
#include "llnotificationsutil.h"
#include "llproxy.h"
#include "llrecentpeople.h"
#include "llviewercontrol.h"
#include "llviewerregion.h"
#include "llvoiceclient.h"
#include "llwind.h"
#include "lleventcoro.h"
#include "workqueue.h"

namespace llvoicechannel_test
{
    testing::NiceMock<MockVoiceClient>*    gVoiceClient = nullptr;
    testing::NiceMock<MockViewer>*         gViewer      = nullptr;
    std::set<LLVoiceClientStatusObserver*> gStatusObservers;
    const std::string                      NOTIFICATION_MESSAGE("stub notification message");
}

using namespace llvoicechannel_test;

namespace
{
    // In the viewer these lock LLMutexes, which assert if locked from a
    // coroutine (e.g. from voiceCallCapCoro()), so check every call is made
    // on the main coroutine.
    void expectMainCoro(const char* function)
    {
        EXPECT_TRUE(LLCoros::on_main_coro()) << function << " called from a coroutine";
    }
}

//
// Settings
//
LLControlGroup gSavedSettings("Global");
LLControlGroup gSavedPerAccountSettings("PerAccount");

//
// LLVoiceClient
//
LLVoiceClient::LLVoiceClient(LLPumpIO*) :
    mSpatialVoiceModule(nullptr),
    mNonSpatialVoiceModule(nullptr),
    m_servicePump(nullptr),
    mVoiceEffectEnabled(gSavedSettings, "VoiceMorphingEnabled", false),
    mVoiceEffectDefault(gSavedPerAccountSettings, "VoiceEffectDefault", "00000000-0000-0000-0000-000000000000"),
    mVoiceEffectSupportNotified(false),
    mPTTDirty(true),
    mPTT(true),
    mUsePTT(true),
    mPTTMouseButton(0),
    mPTTKey(0),
    mPTTIsToggle(false),
    mUserPTTState(false),
    mMuteMic(false),
    mDisableMic(false)
{
}

LLVoiceClient::~LLVoiceClient() {}

bool LLVoiceClient::compareChannels(const LLSD& info1, const LLSD& info2) { return gVoiceClient->compareChannels(info1, info2); }
bool LLVoiceClient::isCurrentChannel(const LLSD& info) { return gVoiceClient->isCurrentChannel(info); }
bool LLVoiceClient::inProximalChannel() { return gVoiceClient->inProximalChannel(); }
void LLVoiceClient::setNonSpatialChannel(const LLSD& info, bool notify_on_first_join, bool hangup_on_last_leave)
{
    expectMainCoro("LLVoiceClient::setNonSpatialChannel");
    gVoiceClient->setNonSpatialChannel(info, notify_on_first_join, hangup_on_last_leave);
}
void LLVoiceClient::leaveNonSpatialChannel()
{
    expectMainCoro("LLVoiceClient::leaveNonSpatialChannel");
    gVoiceClient->leaveNonSpatialChannel();
}
void LLVoiceClient::activateSpatialChannel(bool activate)
{
    expectMainCoro("LLVoiceClient::activateSpatialChannel");
    gVoiceClient->activateSpatialChannel(activate);
}
bool LLVoiceClient::voiceEnabled() { return gVoiceClient->voiceEnabled(); }
bool LLVoiceClient::isVoiceWorking() const { return gVoiceClient->isVoiceWorking(); }
void LLVoiceClient::setUserPTTState(bool ptt)
{
    expectMainCoro("LLVoiceClient::setUserPTTState");
    gVoiceClient->setUserPTTState(ptt);
}
bool LLVoiceClient::getUserPTTState() { return gVoiceClient->getUserPTTState(); }
bool LLVoiceClient::getPTTIsToggle() { return gVoiceClient->getPTTIsToggle(); }
void LLVoiceClient::inputUserControlState(bool down) { gVoiceClient->inputUserControlState(down); }
LLSD LLVoiceClient::getP2PChannelInfoTemplate(const LLUUID& id) const { return gVoiceClient->getP2PChannelInfoTemplate(id); }
LLVoiceP2PIncomingCallInterfacePtr LLVoiceClient::getIncomingCallInterface(const LLSD& info)
{
    return gVoiceClient->getIncomingCallInterface(info);
}
const LLVoiceVersionInfo LLVoiceClient::getVersion() { return gVoiceClient->getVersion(); }

void LLVoiceClient::addObserver(LLVoiceClientStatusObserver* observer) { gStatusObservers.insert(observer); }
void LLVoiceClient::removeObserver(LLVoiceClientStatusObserver* observer) { gStatusObservers.erase(observer); }

std::string LLVoiceClientStatusObserver::status2string(LLVoiceClientStatusObserver::EStatusType status)
{
    return std::to_string(static_cast<int>(status));
}

//
// Notifications
//
LLNotification::LLNotification(const LLSDParamAdapter<Params>&) :
    mTimestamp(LLDate::now()),
    mCancelled(false),
    mRespondedTo(false),
    mIgnored(false),
    mPriority(NOTIFICATION_PRIORITY_NORMAL),
    mResponderObj(nullptr),
    mOfferFromAgent(false),
    mIsDND(false),
    mTemporaryResponder(false)
{
}

std::string LLNotification::getMessage() const { return NOTIFICATION_MESSAGE; }

// Used by LLNotification::Params.
void NotificationPriorityValues::declareValues() {}

LLNotificationPtr LLNotificationsUtil::add(const std::string& name, const LLSD& substitutions)
{
    expectMainCoro("LLNotificationsUtil::add");
    gViewer->notify(name, substitutions);
    return std::make_shared<LLNotification>(LLNotification::Params().name(name));
}

//
// IM
//
const std::string SYSTEM_FROM("Second Life");

LLIMMgr* gIMMgr = nullptr;

LLIMMgr::LLIMMgr() {}

void LLIMMgr::addMessage(const LLUUID& session_id, const LLUUID& target_id, const std::string& from, const std::string& msg,
                         bool, const std::string&, EInstantMessage, U32, const LLUUID&, const LLVector3&, bool, U32, LLUUID,
                         std::string_view, const LLSD&)
{
    expectMainCoro("LLIMMgr::addMessage");
    gViewer->imAddMessage(session_id, target_id, from, msg);
}

LLIMModel::LLIMModel() {}

LLIMModel::LLIMSession* LLIMModel::findIMSession(const LLUUID& session_id) const { return gViewer->findIMSession(session_id); }

void LLIMModel::addSpeakersToRecent(const LLUUID& session_id)
{
    expectMainCoro("LLIMModel::addSpeakersToRecent");
    gViewer->addSpeakersToRecent(session_id);
}

LLIMModel::LLIMSession::LLIMSession(const LLUUID& session_id, const std::string& name, const EInstantMessage& type,
                                    const LLUUID& other_participant_id, const LLSD&, const uuid_vec_t& ids, bool has_offline_msg) :
    mSessionID(session_id),
    mName(name),
    mType(type),
    mSessionType(NONE_SESSION),
    mOtherParticipantID(other_participant_id),
    mInitialTargetIDs(ids),
    mParticipantUnreadMessageCount(0),
    mNumUnread(0),
    mVoiceChannel(nullptr),
    mSpeakers(nullptr),
    mP2PAsAdhocCall(false),
    mSessionInitialized(false),
    mCallBackEnabled(true),
    mTextIMPossible(true),
    mStartCallOnInitialize(false),
    mStartedAsIMCall(false),
    mHasOfflineMessage(has_offline_msg),
    mIsDNDsend(false)
{
}

LLIMModel::LLIMSession::~LLIMSession() {}

// Same as the real one in llimview.cpp.
bool LLIMModel::LLIMSession::isOutgoingAdHoc() const { return IM_SESSION_CONFERENCE_START == mType; }

//
// Recent people
//
bool LLRecentPeople::add(const LLUUID& id, const LLSD&)
{
    expectMainCoro("LLRecentPeople::add");
    gViewer->addRecentPerson(id);
    return true;
}

bool LLRecentPeople::handleEvent(LLPointer<LLOldEvents::LLEvent>, const LLSD&) { return true; }

//
// Agent
//
LLUUID  gAgentID;
LLAgent gAgent;

LLAgent::LLAgent() : mAgentAccess(nullptr) {}
LLAgent::~LLAgent() {}

bool LLAgent::isInGroup(const LLUUID& group_id, bool) const { return gViewer->isInGroup(group_id); }

LLViewerRegion* LLAgent::getRegion() const { return gAgentRegion; }

//
// Region
//
LLViewerRegion*                    llvoicechannel_test::gAgentRegion = nullptr;
std::map<std::string, std::string> llvoicechannel_test::gCapabilities;

LLViewerRegion* llvoicechannel_test::fakeRegion()
{
    // Never destroyed: the constructor is a stub, and nothing in the region
    // is used beyond getCapability().
    static LLViewerRegion* region = new LLViewerRegion(0, LLHost(), 0, 0, 256.f);
    return region;
}

LLViewerRegion::LLViewerRegion(const U64&, const LLHost&, const U32, const U32, const F32) :
    mImpl(nullptr),
    mRegionFlags(0)
{
}

LLViewerRegion::~LLViewerRegion() {}

std::string LLViewerRegion::getCapability(std::string_view name) const
{
    auto found = gCapabilities.find(std::string(name));
    return found == gCapabilities.end() ? std::string() : found->second;
}

const LLHost& LLViewerRegion::getHost() const
{
    static const LLHost host;
    return host;
}

std::string LLViewerRegion::getDescription() const { return std::string(); }

// A member of LLViewerRegion.
LLWind::LLWind() {}
LLWind::~LLWind() {}

//
// HTTP: posts wait for the test to respond().
//
std::vector<std::shared_ptr<HttpPost>> llvoicechannel_test::gHttpPosts;

void llvoicechannel_test::pumpCoroutines()
{
    // Each suspend lets every ready coroutine run up to its next suspend, and
    // the main loop work queue then runs what they posted to it.
    LL::WorkQueue::ptr_t main_queue = LL::WorkQueue::getInstance("mainloop");
    for (int i = 0; i < 4; ++i)
    {
        llcoro::suspend();
        if (main_queue)
        {
            main_queue->runPending();
        }
    }
}

void llvoicechannel_test::respond(const std::shared_ptr<HttpPost>& post, int http_status, const LLSD& body)
{
    post->mResult = body;
    post->mResult[LLCoreHttpUtil::HttpCoroutineAdapter::HTTP_RESULTS][LLCoreHttpUtil::HttpCoroutineAdapter::HTTP_RESULTS_STATUS] =
        http_status;
    post->mCompleted = true;
    pumpCoroutines();
}

// Referenced by llcorehttp's request operations, which never run here (the
// service's worker thread is never started).
void LLProxy::applyProxySettings(CURL*) {}

namespace LLCoreHttpUtil
{
    const std::string HttpCoroutineAdapter::HTTP_RESULTS("http_result");
    const std::string HttpCoroutineAdapter::HTTP_RESULTS_SUCCESS("success");
    const std::string HttpCoroutineAdapter::HTTP_RESULTS_TYPE("type");
    const std::string HttpCoroutineAdapter::HTTP_RESULTS_STATUS("status");
    const std::string HttpCoroutineAdapter::HTTP_RESULTS_MESSAGE("message");
    const std::string HttpCoroutineAdapter::HTTP_RESULTS_URL("url");
    const std::string HttpCoroutineAdapter::HTTP_RESULTS_HEADERS("headers");
    const std::string HttpCoroutineAdapter::HTTP_RESULTS_CONTENT("content");
    const std::string HttpCoroutineAdapter::HTTP_RESULTS_RAW("raw");

    HttpCoroutineAdapter::HttpCoroutineAdapter(std::string name, LLCore::HttpRequest::policy_t policy_id) :
        mAdapterName(name),
        mPolicyId(policy_id)
    {
    }

    HttpCoroutineAdapter::~HttpCoroutineAdapter() {}

    LLSD HttpCoroutineAdapter::postAndSuspend(LLCore::HttpRequest::ptr_t, const std::string& url, const LLSD& body,
                                              LLCore::HttpOptions::ptr_t, LLCore::HttpHeaders::ptr_t)
    {
        auto post   = std::make_shared<HttpPost>();
        post->mUrl  = url;
        post->mBody = body;
        gHttpPosts.push_back(post);
        while (!post->mCompleted)
        {
            llcoro::suspend();
        }
        return post->mResult;
    }

    LLCore::HttpStatus HttpCoroutineAdapter::getStatusFromLLSD(const LLSD& http_results)
    {
        return LLCore::HttpStatus(http_results[HTTP_RESULTS_STATUS].asInteger());
    }
}
