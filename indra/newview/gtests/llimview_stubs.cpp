/**
 * @file llimview_stubs.cpp
 * @brief Stand-ins for the parts of the viewer llimview.cpp uses.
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

// llimview.cpp links against the real llui and llmessage, so only the rest of
// the viewer is stubbed here -- except for three small llui/llmessage files
// replaced whole, so tests can see what was done through them:
// llinstantmessage.cpp (IMs sent), llnotificationsutil.cpp (notifications)
// and llfloaterreg.cpp (floaters shown).  Every symbol each of those defines
// is defined here, so the linker never pulls in the original.

#include "llviewerprecompiledheaders.h"

#include "llimview_test_world.h"

#include "llagent.h"
#include "llagentui.h"
#include "llappviewer.h"
#include "llavataractions.h"
#include "llavatariconctrl.h"
#include "llcallingcard.h"
#include "llchatservicehistory.h"
#include "llconversationlog.h"
#include "llfloaterimcontainer.h"
#include "llfloaterimnearbychat.h"
#include "llfloaterimsession.h"
#include "llfloaterimsessiontab.h"
#include "llfloaterreg.h"
#include "llgroupiconctrl.h"
#include "llgroupmgr.h"
#include "llimview.h"
#include "llinstantmessage.h"
#include "lllogchat.h"
#include "llmutelist.h"
#include "llnotificationsutil.h"
#include "llrecentpeople.h"
#include "llspeakers.h"
#include "lltoolbarview.h"
#include "lltranslate.h"
#include "llviewercontrol.h"
#include "llviewermessage.h"
#include "llviewerparcelmgr.h"
#include "llvoicechannel.h"
#include "llvoiceclient.h"
#include "message.h"

#include <algorithm>

using namespace llimview_test;

//============================================================================
// The test world
//============================================================================

TestWorld& TestWorld::get()
{
    static TestWorld sWorld;
    return sWorld;
}

void TestWorld::reset()
{
    *this = TestWorld();
}

void TestWorld::addBuddy(const LLUUID& id, bool online)
{
    mBuddies.erase(id);
    mBuddies.emplace(id, LLRelationship(LLRelationship::GRANT_ONLINE_STATUS, LLRelationship::GRANT_ONLINE_STATUS, online));
}

VoiceChannelRecordPtr TestWorld::recordFor(const LLVoiceChannel* channel) const
{
    for (auto& record : mVoiceChannels)
    {
        if (record->mChannel == channel)
        {
            return record;
        }
    }
    return nullptr;
}

VoiceChannelRecordPtr TestWorld::liveChannelFor(const LLUUID& session_id) const
{
    for (auto it = mVoiceChannels.rbegin(); it != mVoiceChannels.rend(); ++it)
    {
        if ((*it)->mChannel && (*it)->mChannel->getSessionID() == session_id)
        {
            return *it;
        }
    }
    return nullptr;
}

SpeakerMgrRecordPtr TestWorld::recordFor(const LLIMSpeakerMgr* speaker_mgr) const
{
    for (auto& record : mSpeakerMgrs)
    {
        if (record->mSpeakerMgr == speaker_mgr)
        {
            return record;
        }
    }
    return nullptr;
}

namespace
{
    // LLVoiceChannel::doSetState() is protected; a member pointer taken
    // through a derived class reaches it.
    struct ChannelStateAccess : public LLVoiceChannel
    {
        static void set(LLVoiceChannel* channel, EState state)
        {
            void (LLVoiceChannel::*do_set_state)(const EState&) = &ChannelStateAccess::doSetState;
            (channel->*do_set_state)(state);
        }
    };
}

void TestWorld::setChannelState(LLVoiceChannel* channel, LLVoiceChannel::EState state)
{
    ChannelStateAccess::set(channel, state);
}

std::vector<Notification> TestWorld::notificationsNamed(const std::string& name) const
{
    std::vector<Notification> result;
    std::copy_if(mNotifications.begin(), mNotifications.end(), std::back_inserter(result),
                 [&](const Notification& n) { return n.mName == name; });
    return result;
}

std::vector<LLSD> TestWorld::floatersShown(const std::string& name) const
{
    std::vector<LLSD> result;
    for (auto& shown : mFloatersShown)
    {
        if (shown.first == name)
        {
            result.push_back(shown.second);
        }
    }
    return result;
}

//============================================================================
// Globals
//============================================================================

LLControlGroup gSavedSettings("Global");
LLControlGroup gSavedPerAccountSettings("PerAccount");

LLUUID         gAgentID;
LLUUID         gAgentSessionID;
LLAgent        gAgent;
LLToolBarView* gToolBarView = nullptr;
LLAppViewer*   LLAppViewer::sInstance = nullptr;

//============================================================================
// llinstantmessage.cpp, replaced whole
//============================================================================

const U8          IM_ONLINE                = 0;
const U8          IM_OFFLINE               = 1;
const char        EMPTY_BINARY_BUCKET[]    = "";
const S32         EMPTY_BINARY_BUCKET_SIZE = 1;
const U32         NO_TIMESTAMP             = 0;
const std::string SYSTEM_FROM("Second Life");
const std::string INTERACTIVE_SYSTEM_FROM("F387446C-37C4-45f2-A438-D99CBDBB563B");
const S32         IM_TTL = 1;

void pack_instant_message(LLMessageSystem*, const LLUUID&, bool, const LLUUID&, const LLUUID& to_id, const std::string& name,
                          const std::string& message, U8 offline, EInstantMessage dialog, const LLUUID& id, U32, const LLUUID&,
                          const LLVector3&, U32, const U8*, S32)
{
    SentIM im;
    im.mToID      = to_id;
    im.mFromName  = name;
    im.mMessage   = message;
    im.mOffline   = offline;
    im.mDialog    = dialog;
    im.mSessionID = id;
    world().mSentIMs.push_back(im);
}

void pack_instant_message_block(LLMessageSystem*, const LLUUID&, bool, const LLUUID&, const LLUUID&, const std::string&,
                                const std::string&, U8, EInstantMessage, const LLUUID&, U32, const LLUUID&, const LLVector3&,
                                U32, const U8*, S32)
{
}

//============================================================================
// llnotificationsutil.cpp, replaced whole
//============================================================================

namespace
{
    LLNotificationPtr recordNotification(const std::string& name, const LLSD& substitutions, const LLSD& payload,
                                         std::function<void(const LLSD&, const LLSD&)> functor)
    {
        world().mNotifications.push_back({ name, substitutions, payload, functor });
        return LLNotificationPtr();
    }
}

LLNotificationPtr LLNotificationsUtil::add(const std::string& name) { return recordNotification(name, LLSD(), LLSD(), nullptr); }
LLNotificationPtr LLNotificationsUtil::add(const std::string& name, const LLSD& substitutions)
{
    return recordNotification(name, substitutions, LLSD(), nullptr);
}
LLNotificationPtr LLNotificationsUtil::add(const std::string& name, const LLSD& substitutions, const LLSD& payload)
{
    return recordNotification(name, substitutions, payload, nullptr);
}
LLNotificationPtr LLNotificationsUtil::add(const std::string& name, const LLSD& substitutions, const LLSD& payload,
                                           const std::string&)
{
    return recordNotification(name, substitutions, payload, nullptr);
}
LLNotificationPtr LLNotificationsUtil::add(const std::string& name, const LLSD& substitutions, const LLSD& payload,
                                           std::function<void(const LLSD&, const LLSD&)> functor)
{
    return recordNotification(name, substitutions, payload, functor);
}
S32 LLNotificationsUtil::getSelectedOption(const LLSD& notification, const LLSD& response)
{
    return LLNotification::getSelectedOption(notification, response);
}
void              LLNotificationsUtil::cancel(LLNotificationPtr) {}
LLNotificationPtr LLNotificationsUtil::find(LLUUID) { return LLNotificationPtr(); }

//============================================================================
// llfloaterreg.cpp, replaced whole: no floater is ever built, and showing
// one is only recorded.
//============================================================================

LLFloaterReg::instance_list_t   LLFloaterReg::sNullInstanceList;
LLFloaterReg::instance_map_t    LLFloaterReg::sInstanceMap;
LLFloaterReg::build_map_t       LLFloaterReg::sBuildMap;
LLFloaterReg::group_map_t       LLFloaterReg::sGroupMap;
bool                            LLFloaterReg::sBlockShowFloaters = false;
LLFloaterReg::always_showable_t LLFloaterReg::sAlwaysShowableList;

void       LLFloaterReg::add(const std::string&, const std::string&, const LLFloaterBuildFunc&, const std::string&) {}
bool       LLFloaterReg::isRegistered(std::string_view) { return false; }
LLFloater* LLFloaterReg::getLastFloaterInGroup(std::string_view) { return nullptr; }
LLFloater* LLFloaterReg::getLastFloaterCascading() { return nullptr; }
LLFloater* LLFloaterReg::findInstance(std::string_view, const LLSD&) { return nullptr; }
LLFloater* LLFloaterReg::getInstance(std::string_view, const LLSD&) { return nullptr; }
LLFloater* LLFloaterReg::removeInstance(std::string_view, const LLSD&) { return nullptr; }
void       LLFloaterReg::removeInstance(LLFloater*) {}
bool       LLFloaterReg::destroyInstance(std::string_view, const LLSD&) { return false; }
LLFloaterReg::const_instance_list_t& LLFloaterReg::getFloaterList(std::string_view) { return sNullInstanceList; }
LLFloater* LLFloaterReg::showInstance(std::string_view name, const LLSD& key, bool)
{
    world().mFloatersShown.emplace_back(std::string(name), key);
    return nullptr;
}
bool        LLFloaterReg::hideInstance(std::string_view, const LLSD&) { return false; }
bool        LLFloaterReg::toggleInstance(std::string_view, const LLSD&) { return false; }
bool        LLFloaterReg::instanceVisible(std::string_view, const LLSD&) { return false; }
void        LLFloaterReg::showInitialVisibleInstances() {}
void        LLFloaterReg::hideVisibleInstances(const std::set<std::string>&) {}
void        LLFloaterReg::restoreVisibleInstances() {}
std::string LLFloaterReg::getRectControlName(const std::string& name) { return name + "Rect"; }
std::string LLFloaterReg::declareRectControl(const std::string& name) { return getRectControlName(name); }
std::string LLFloaterReg::declarePosXControl(const std::string& name) { return name + "PosX"; }
std::string LLFloaterReg::declarePosYControl(const std::string& name) { return name + "PosY"; }
std::string LLFloaterReg::getVisibilityControlName(const std::string& name) { return name + "Visible"; }
std::string LLFloaterReg::getBaseControlName(const std::string& name) { return name; }
std::string LLFloaterReg::declareVisibilityControl(const std::string& name) { return getVisibilityControlName(name); }
std::string LLFloaterReg::declareDockStateControl(const std::string& name) { return getDockStateControlName(name); }
std::string LLFloaterReg::getDockStateControlName(const std::string& name) { return name + "Dock"; }
void        LLFloaterReg::registerControlVariables() {}
void        LLFloaterReg::toggleInstanceOrBringToFront(const LLSD&, const LLSD&) {}
void        LLFloaterReg::showInstanceOrBringToFront(const LLSD&, const LLSD&) {}
U32         LLFloaterReg::getVisibleFloaterInstanceCount() { return 0; }

//============================================================================
// The agent
//============================================================================

LLAgent::LLAgent() : mAgentAccess(nullptr) {}
LLAgent::~LLAgent() {}

bool LLAgent::isInGroup(const LLUUID& group_id, bool) const { return world().mGroups.count(group_id) > 0; }

bool LLAgent::getGroupData(const LLUUID& group_id, LLGroupData& data) const
{
    auto found = world().mGroups.find(group_id);
    if (found == world().mGroups.end())
    {
        return false;
    }
    data       = LLGroupData();
    data.mID   = group_id;
    data.mName = found->second;
    return true;
}

bool LLAgent::isDoNotDisturb() const { return world().mDoNotDisturb; }
bool LLAgent::isGodlike() const { return world().mGodlike; }

// The agent is never in a region.  Everything llimview.cpp asks a region for
// leads to an HTTP request through the real llmessage, which can't be
// answered here, so the tests take the region-less paths.
LLViewerRegion* LLAgent::getRegion() const { return nullptr; }
std::string     LLAgent::getRegionCapability(const std::string&) { return std::string(); }

const LLVector3& LLAgent::getPositionAgent()
{
    static const LLVector3 position;
    return position;
}

void LLAgent::sendReliableMessage()
{
    ++world().mReliableMessagesSent;
    if (gMessageSystem)
    {
        gMessageSystem->clearMessage();
    }
}

void LLAgentUI::buildFullname(std::string& name) { name = world().mAgentName; }

void LLAvatarActions::startIM(const LLUUID& id) { world().mIMsStarted.push_back(id); }

void send_do_not_disturb_message(LLMessageSystem*, const LLUUID& from_id, const LLUUID& session_id)
{
    world().mDoNotDisturbReplies.emplace_back(from_id, session_id);
}

std::string formatted_time(const time_t& the_time) { return std::to_string(static_cast<long long>(the_time)); }

//============================================================================
// Friends, groups and the mute list
//============================================================================

LLAvatarTracker LLAvatarTracker::sInstance;

LLAvatarTracker::LLAvatarTracker() :
    mTrackingData(nullptr),
    mTrackedAgentValid(false),
    mModifyMask(0x0),
    mIsNotifyObservers(false)
{
}

LLAvatarTracker::~LLAvatarTracker() {}

bool LLAvatarTracker::isBuddy(const LLUUID& id) const { return world().mBuddies.count(id) > 0; }

const LLRelationship* LLAvatarTracker::getBuddyInfo(const LLUUID& id) const
{
    auto found = world().mBuddies.find(id);
    return found == world().mBuddies.end() ? nullptr : &found->second;
}

LLGroupMgr::LLGroupMgr() {}
LLGroupMgr::~LLGroupMgr() {}

LLGroupMgrGroupData* LLGroupMgr::getGroupData(const LLUUID& group_id)
{
    // llimview.cpp only compares the result with null, so any non-null
    // pointer stands for a known group.
    static char sGroupDataStandIn;
    return world().mGroups.count(group_id) ? reinterpret_cast<LLGroupMgrGroupData*>(&sGroupDataStandIn) : nullptr;
}

LLMuteList::LLMuteList() {}
LLMuteList::~LLMuteList() {}
void LLMuteList::cleanupSingleton() {}

bool LLMuteList::isMuted(const LLUUID& id, const std::string&, U32 flags) const
{
    auto found = world().mMuted.find(id);
    if (found == world().mMuted.end())
    {
        return false;
    }
    // As LLMuteList: flags name what the caller asks about, and a mute's
    // own flags name what it lets through.
    return !(flags & found->second);
}

// As the real one: a Linden is anyone whose last name is "Linden".
bool LLMuteList::isLinden(const std::string& name)
{
    std::string username = name;
    std::replace(username.begin(), username.end(), '.', ' ');
    auto space = username.rfind(' ');
    if (space == std::string::npos)
    {
        return false;
    }
    std::string last_name = username.substr(space + 1);
    LLStringUtil::toLower(last_name);
    return last_name == "linden";
}

bool LLMuteList::autoRemove(const LLUUID& agent_id, const EAutoReason reason)
{
    world().mAutoRemovedMutes.emplace_back(agent_id, static_cast<int>(reason));
    return false;
}

bool LLRecentPeople::add(const LLUUID& id, const LLSD&)
{
    world().mRecentPeople.push_back(id);
    return true;
}

bool LLRecentPeople::handleEvent(LLPointer<LLOldEvents::LLEvent>, const LLSD&) { return true; }

//============================================================================
// Conversation logs and chat history
//============================================================================

const std::string LL_IM_TIME("time");
const std::string LL_IM_DATE_TIME("datetime");
const std::string LL_IM_TEXT("message");
const std::string LL_IM_FROM("from");
const std::string LL_IM_FROM_ID("from_id");
const std::string GROUP_CHAT_SUFFIX(" (group)");

// Unlike the real one, this doesn't format the time: the tests check which
// timestamp was used, so it's given as is, prefixed by "date " when the date
// was asked for.
std::string LLLogChat::timestamp2LogString(U32 timestamp, bool withdate)
{
    return (withdate ? "date " : "") + std::to_string(timestamp ? timestamp : static_cast<U32>(time_corrected()));
}

void LLLogChat::saveHistory(const std::string& filename, const std::string& from, const LLUUID&, const std::string& line)
{
    world().mLoggedLines.emplace_back(filename, from + ": " + line);
}

void LLLogChat::loadChatHistory(const std::string& file_name, std::list<LLSD>&, const LLSD&, bool)
{
    world().mHistoryLoads.push_back(file_name);
}

LLConversationLog::LLConversationLog() {}
LLConversationLog::~LLConversationLog() {}
void LLConversationLog::sessionAdded(const LLUUID&, const std::string&, const LLUUID&, bool) {}
void LLConversationLog::cache() { ++world().mConversationLogCaches; }
void LLConversationLog::verifyFilename(const LLUUID&, const std::string&, const std::string&) {}

LLConversation::~LLConversation() {}
const std::string LLConversation::createTimestamp(const U64Seconds& utc_time) { return std::to_string(utc_time.value()); }

// The direct-IM history service.  The wrappers llimview.cpp calls forward to
// the real llchatservicehistorycore.cpp, as the viewer's do, and direct
// history loads wait for a test to publish them (mDirectHistoryLoads).
bool LLChatServiceHistory::isPersistedDirectDialog(EInstantMessage dialog)
{
    return LLChatServiceHistoryCore::persistedDirectDialog(static_cast<S32>(dialog));
}

void LLChatServiceHistory::prioritizeResident(const LLUUID& resident_id, bool)
{
    world().mPrioritizedResidents.push_back(resident_id);
}

void LLChatServiceHistory::noteDirectMessageActivity(const LLUUID& resident_id)
{
    world().mDirectMessageActivity.push_back(resident_id);
}

bool LLChatServiceHistory::replaceHistory(Messages& current, const Messages& history, bool direct)
{
    return LLChatServiceHistoryCore::replaceHistory(current, history, direct);
}

LLSD LLChatServiceHistory::prepareLiveMessage(const std::string& text, U32& timestamp, const LLSD& context)
{
    return LLChatServiceHistoryCore::captureLiveMessage(text, timestamp, context, static_cast<U32>(time_corrected()));
}

void LLChatServiceHistory::recordLiveMessage(LLSD& message, const LLSD& context)
{
    LLChatServiceHistoryCore::recordLiveMessage(message, context, static_cast<U32>(time_corrected()));
}

void LLChatServiceHistory::History::load(const LLUUID& resident_id, const std::string& legacy_stem, U32 limit,
                                         const callback_t& callback, const LLUUID& session_id)
{
    mResidentID = resident_id;
    mSessionID  = session_id;
    mLegacyStem = legacy_stem;
    mLimit      = limit;
    mCallback   = callback;
    mLoading    = true;

    LLHandle<History> handle = getHandle();
    world().mDirectHistoryLoads[resident_id] = [handle](const std::list<LLSD>& messages)
    {
        if (History* history = handle.get())
        {
            history->mLoading = false;
            if (history->mCallback)
            {
                history->mCallback(messages);
            }
        }
    };
}

void LLChatServiceHistory::History::clear() { mLoading = false; }

void LLChatServiceHistory::History::stop()
{
    mLoading = false;
    mCallback.clear();
}

LLSD LLChatServiceHistory::History::outgoingContext(const LLUUID&) const { return LLSD(); }

//============================================================================
// Translation, used only when TranslateChat is on
//============================================================================

std::string LLTranslate::getTranslateLanguage() { return "en"; }
std::string LLTranslate::removeNoTranslateTags(std::string mesg) { return mesg; }
void        LLTranslate::translateMessage(const std::string&, const std::string&, const std::string& mesg,
                                          TranslationSuccess_fn success, TranslationFailure_fn)
{
    success("traduit " + mesg, "fr");
}

//============================================================================
// Floaters, toolbars and controls: none ever exist.
//============================================================================

LLFloaterIMSession* LLFloaterIMSession::findInstance(const LLUUID&) { return nullptr; }
void                LLFloaterIMSession::newIMCallback(const LLSD&) {}
void                LLFloaterIMSession::sRemoveTypingIndicator(const LLSD&) {}
void                LLFloaterIMSession::initIMSession(const LLUUID&) {}
void                LLFloaterIMSession::sessionInitReplyReceived(const LLUUID&) {}
void                LLFloaterIMSession::reloadMessages(bool) {}
void                LLFloaterIMSession::processIMTyping(const LLUUID&, bool) {}
void                LLFloaterIMSession::processAgentListUpdates(const LLSD&) {}
void                LLFloaterIMSession::processSessionUpdate(const LLSD&) {}

LLFloaterIMSessionTab* LLFloaterIMSessionTab::getConversation(const LLUUID&) { return nullptr; }

LLFloaterIMContainer* LLFloaterIMContainer::getInstance() { return nullptr; }
void                  LLFloaterIMContainer::showConversation(const LLUUID&) {}
void                  LLFloaterIMContainer::collapseMessagesPane(bool) {}
void                  LLFloaterIMContainer::flashConversationItemWidget(const LLUUID&, bool, bool) {}
void                  LLFloaterIMContainer::highlightConversationItemWidget(const LLUUID&, bool) {}

LLFloaterIMNearbyChat* LLFloaterIMNearbyChat::findInstance() { return nullptr; }
void LLFloaterIMNearbyChat::addMessage(const LLChat&, bool, const LLSD&) {}

S32 LLToolBarView::hasCommand(const LLCommandId&) const { return 0; }
S32 LLToolBarView::flashCommand(const LLCommandId&, bool, bool) { return 0; }

// Built only by the call dialogs, which are never shown.
LLAvatarIconCtrl::Params::Params() {}
LLAvatarIconCtrl::LLAvatarIconCtrl(const Params& p) : LLIconCtrl(p), mDrawTooltip(false) {}
LLAvatarIconCtrl::~LLAvatarIconCtrl() {}
void LLAvatarIconCtrl::setValue(const LLSD&) {}
void LLAvatarIconCtrl::processProperties(void*, EAvatarProcessorType) {}
void LLInitParam::TypeValues<LLAvatarIconCtrlEnums::ESymbolPos>::declareValues() {}

LLGroupIconCtrl::Params::Params() {}
LLGroupIconCtrl::LLGroupIconCtrl(const Params& p) : LLIconCtrl(p), mDrawTooltip(false) {}
LLGroupIconCtrl::~LLGroupIconCtrl() {}
void LLGroupIconCtrl::setValue(const LLSD&) {}
void LLGroupIconCtrl::changed(LLGroupChange) {}

LLViewerParcelMgr::LLViewerParcelMgr() {}
LLViewerParcelMgr::~LLViewerParcelMgr() {}
bool LLViewerParcelMgr::allowAgentVoice() const { return true; }

//============================================================================
// The voice client
//============================================================================

namespace
{
    class FakeIncomingCall : public LLVoiceP2PIncomingCallInterface
    {
    public:
        bool answerInvite() override { return true; }
        void declineInvite() override { ++world().mDeclinedIncomingCalls; }
    };
}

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

// Channels are the same if they have the same channel URI.
bool LLVoiceClient::compareChannels(const LLSD& info1, const LLSD& info2)
{
    return info1.isMap() && info2.isMap() && info1["channel_uri"].asString() == info2["channel_uri"].asString();
}

bool LLVoiceClient::isParticipantAvatar(const LLUUID&) { return true; }
bool LLVoiceClient::isSessionCallBackPossible(const LLUUID&) { return world().mSessionCallBackPossible; }
bool LLVoiceClient::isSessionTextIMPossible(const LLUUID&) { return world().mSessionTextIMPossible; }
bool LLVoiceClient::isVoiceWorking() const { return world().mVoiceWorking; }
bool LLVoiceClient::voiceEnabled() { return world().mVoiceEnabled; }

LLVoiceP2POutgoingCallInterface* LLVoiceClient::getOutgoingCallInterface(const LLSD&) { return world().mOutgoingCallInterface; }

LLVoiceP2PIncomingCallInterfacePtr LLVoiceClient::getIncomingCallInterface(const LLSD&)
{
    if (!world().mHasIncomingCallInterface)
    {
        return nullptr;
    }
    return std::make_shared<FakeIncomingCall>();
}

const LLVoiceVersionInfo LLVoiceClient::getVersion() { return LLVoiceVersionInfo(); }

//============================================================================
// Voice channels record what's done to them.  Tests move them between
// states with TestWorld::setChannelState().
//============================================================================

LLVoiceChannel::channel_changed_signal_t LLVoiceChannel::sCurrentVoiceChannelChangedSignal;
LLVoiceChannel::voice_channel_map_t      LLVoiceChannel::sVoiceChannelMap;
LLVoiceChannel*                          LLVoiceChannel::sProximalVoiceChannel  = nullptr;
LLVoiceChannel*                          LLVoiceChannel::sCurrentVoiceChannel   = nullptr;
LLVoiceChannel*                          LLVoiceChannel::sSuspendedVoiceChannel = nullptr;
bool                                     LLVoiceChannel::sSuspended             = false;

LLVoiceChannel::LLVoiceChannel(const LLUUID& session_id, const std::string& session_name) :
    mCallDirection(OUTGOING_CALL),
    mSessionID(session_id),
    mState(STATE_NO_CHANNEL_INFO),
    mSessionName(session_name),
    mCallEndedByAgent(false),
    mIgnoreNextSessionLeave(false)
{
    // As the real one: an existing channel for the session keeps its entry.
    sVoiceChannelMap.emplace(session_id, this);

    auto record        = std::make_shared<VoiceChannelRecord>();
    record->mChannel   = this;
    record->mSessionID = session_id;
    record->mName      = session_name;
    world().mVoiceChannels.push_back(record);
}

LLVoiceChannel::~LLVoiceChannel()
{
    if (sCurrentVoiceChannel == this)
    {
        sCurrentVoiceChannel = nullptr;
    }
    auto found = sVoiceChannelMap.find(mSessionID);
    if (found != sVoiceChannelMap.end() && found->second == this)
    {
        sVoiceChannelMap.erase(found);
    }
    if (auto record = world().recordFor(this))
    {
        record->mChannel = nullptr;
    }
}

void LLVoiceChannel::onChange(EStatusType, const LLSD&, bool) {}
void LLVoiceChannel::handleStatusChange(EStatusType) {}
void LLVoiceChannel::handleError(EStatusType) {}

void LLVoiceChannel::activate()
{
    ++world().recordFor(this)->mActivations;
    sCurrentVoiceChannel = this;
    sCurrentVoiceChannelChangedSignal(mSessionID);
}

void LLVoiceChannel::deactivate()
{
    ++world().recordFor(this)->mDeactivations;
    if (sCurrentVoiceChannel == this)
    {
        sCurrentVoiceChannel = nullptr;
    }
}

void LLVoiceChannel::setChannelInfo(const LLSD& channel_info)
{
    world().recordFor(this)->mChannelInfos.push_back(channel_info);
    mChannelInfo = channel_info;
}

void LLVoiceChannel::resetChannelInfo()
{
    ++world().recordFor(this)->mChannelInfoResets;
    mChannelInfo = LLSD();
}

void LLVoiceChannel::requestChannelInfo() {}
bool LLVoiceChannel::isActive() const { return sCurrentVoiceChannel == this; }
bool LLVoiceChannel::callStarted() const { return mState >= STATE_CALL_STARTED; }
void LLVoiceChannel::setState(EState state) { doSetState(state); }

void LLVoiceChannel::doSetState(const EState& new_state)
{
    EState old_state = mState;
    mState           = new_state;
    mStateChangedCallback(old_state, mState, mCallDirection, mCallEndedByAgent, mSessionID);
}

void LLVoiceChannel::updateSessionID(const LLUUID& new_session_id)
{
    auto found = sVoiceChannelMap.find(mSessionID);
    if (found != sVoiceChannelMap.end() && found->second == this)
    {
        sVoiceChannelMap.erase(found);
    }
    mSessionID = new_session_id;
    sVoiceChannelMap.emplace(mSessionID, this);
    world().recordFor(this)->mSessionIDUpdates.push_back(new_session_id);
}

LLVoiceChannel* LLVoiceChannel::getChannelByID(const LLUUID& session_id)
{
    auto found = sVoiceChannelMap.find(session_id);
    return found == sVoiceChannelMap.end() ? nullptr : found->second;
}

LLVoiceChannel* LLVoiceChannel::getCurrentVoiceChannel() { return sCurrentVoiceChannel; }

boost::signals2::connection LLVoiceChannel::setCurrentVoiceChannelChangedCallback(channel_changed_callback_t cb, bool at_front)
{
    return sCurrentVoiceChannelChangedSignal.connect(cb, at_front ? boost::signals2::at_front : boost::signals2::at_back);
}

LLVoiceChannelGroup::LLVoiceChannelGroup(const LLUUID& session_id, const std::string& session_name, bool is_p2p) :
    LLVoiceChannel(session_id, session_name),
    mRetries(0),
    mIsRetrying(false),
    mIsP2P(is_p2p)
{
    world().recordFor(this)->mGroupIsP2P = is_p2p;
}

void LLVoiceChannelGroup::handleStatusChange(EStatusType status) { LLVoiceChannel::handleStatusChange(status); }
void LLVoiceChannelGroup::handleError(EStatusType status) { LLVoiceChannel::handleError(status); }
void LLVoiceChannelGroup::activate() { LLVoiceChannel::activate(); }
void LLVoiceChannelGroup::deactivate() { LLVoiceChannel::deactivate(); }
void LLVoiceChannelGroup::setChannelInfo(const LLSD& channel_info) { LLVoiceChannel::setChannelInfo(channel_info); }
void LLVoiceChannelGroup::requestChannelInfo() {}
void LLVoiceChannelGroup::setState(EState state) { LLVoiceChannel::setState(state); }

LLVoiceChannelP2P::LLVoiceChannelP2P(const LLUUID& session_id, const std::string& session_name, const LLUUID& other_user_id,
                                     LLVoiceP2POutgoingCallInterface* outgoing_call_interface) :
    LLVoiceChannelGroup(session_id, session_name, true),
    mOtherUserID(other_user_id),
    mReceivedCall(false),
    mOutgoingCallInterface(outgoing_call_interface)
{
    auto record                    = world().recordFor(this);
    record->mIsP2PChannel          = true;
    record->mOtherUserID           = other_user_id;
    record->mOutgoingCallInterface = outgoing_call_interface;
}

void LLVoiceChannelP2P::handleStatusChange(EStatusType status) { LLVoiceChannel::handleStatusChange(status); }
void LLVoiceChannelP2P::handleError(EStatusType status) { LLVoiceChannel::handleError(status); }
void LLVoiceChannelP2P::activate() { LLVoiceChannel::activate(); }
void LLVoiceChannelP2P::requestChannelInfo() {}
void LLVoiceChannelP2P::deactivate() { LLVoiceChannel::deactivate(); }
void LLVoiceChannelP2P::setChannelInfo(const LLSD& channel_info) { LLVoiceChannel::setChannelInfo(channel_info); }
void LLVoiceChannelP2P::resetChannelInfo() { LLVoiceChannel::resetChannelInfo(); }
void LLVoiceChannelP2P::setState(EState state) { LLVoiceChannel::setState(state); }

//============================================================================
// Speakers
//============================================================================

LLSpeaker::LLSpeaker(const LLUUID& id, const std::string& name, const ESpeakerType type) :
    mStatus(LLSpeaker::STATUS_TEXT_ONLY),
    mLastSpokeTime(0.f),
    mSpeechVolume(0.f),
    mDisplayName(name),
    mHasSpoken(false),
    mHasLeftCurrentCall(false),
    mDotColor(LLColor4::white),
    mID(id),
    mTyping(false),
    mSortIndex(0),
    mType(type),
    mIsModerator(false),
    mModeratorMutedVoice(false),
    mModeratorMutedText(false)
{
}

namespace
{
    SpeakerMgrRecordPtr speakerRecord(const LLSpeakerMgr* speaker_mgr)
    {
        for (auto& record : world().mSpeakerMgrs)
        {
            if (record->mSpeakerMgr && static_cast<const LLSpeakerMgr*>(record->mSpeakerMgr) == speaker_mgr)
            {
                return record;
            }
        }
        return std::make_shared<SpeakerMgrRecord>(); // not an LLIMSpeakerMgr: nothing to record
    }
}

LLSpeakerMgr::LLSpeakerMgr(LLVoiceChannel* channelp) :
    mSpeakerListUpdated(false),
    mVoiceChannel(channelp),
    mSpeakerDelayRemover(nullptr),
    mVoiceModerated(false),
    mModerateModeHandledFirstTime(false)
{
}

LLSpeakerMgr::~LLSpeakerMgr() { speakerRecord(this)->mSpeakerMgr = nullptr; }

void LLSpeakerMgr::update(bool resort_ok) { speakerRecord(this)->mUpdates.push_back(resort_ok); }
void LLSpeakerMgr::setSpeakerTyping(const LLUUID& speaker_id, bool typing) { speakerRecord(this)->mTyping.emplace_back(speaker_id, typing); }
void LLSpeakerMgr::speakerChatted(const LLUUID& speaker_id) { speakerRecord(this)->mChatted.push_back(speaker_id); }
void LLSpeakerMgr::updateSpeakerList() {}

void LLSpeakerMgr::getSpeakerList(speaker_list_t* speaker_list, bool)
{
    for (const LLUUID& id : world().mSpeakerList)
    {
        speaker_list->push_back(new LLSpeaker(id, "speaker"));
    }
}

LLIMSpeakerMgr::LLIMSpeakerMgr(LLVoiceChannel* channel) : LLSpeakerMgr(channel)
{
    auto record           = std::make_shared<SpeakerMgrRecord>();
    record->mSpeakerMgr   = this;
    record->mVoiceChannel = channel;
    world().mSpeakerMgrs.push_back(record);
}

void LLIMSpeakerMgr::updateSpeakerList() {}
void LLIMSpeakerMgr::updateSpeakers(const LLSD& update) { speakerRecord(this)->mUpdateSpeakers.push_back(update); }
void LLIMSpeakerMgr::setSpeakers(const LLSD& speakers) { speakerRecord(this)->mSetSpeakers.push_back(speakers); }
void LLIMSpeakerMgr::processSessionUpdate(const LLSD& session_update)
{
    speakerRecord(this)->mSessionUpdates.push_back(session_update);
}
