/**
* @file llpersistentnotificationstorage.cpp
* @brief Implementation of llpersistentnotificationstorage
* @author Stinson@lindenlab.com
*
* $LicenseInfo:firstyear=2012&license=viewerlgpl$
* Second Life Viewer Source Code
* Copyright (C) 2012, Linden Research, Inc.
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


#include "llviewerprecompiledheaders.h"

#include "llpersistentnotificationstorage.h"

#include "llchannelmanager.h"
#include "llnotificationstorage.h"
#include "llscreenchannel.h"
#include "llscriptfloater.h"
#include "llviewermessage.h"
#include "llviewernetwork.h"

#include <algorithm>

LLPersistentNotificationStorage::LLPersistentNotificationStorage():
      LLNotificationStorage("")
    , mLoaded(false)
{
    initialize();
}

LLPersistentNotificationStorage::~LLPersistentNotificationStorage()
{
}

void LLPersistentNotificationStorage::saveNotifications()
{
    LL_PROFILE_ZONE_SCOPED;

    auto history_channel = boost::dynamic_pointer_cast<LLPersistentNotificationChannel>(
        LLNotifications::instance().getChannel("Persistent"));
    if (!history_channel)
    {
        return;
    }

    const S32 max_to_save = llmax(1, gSavedSettings.getS32("MaxPersistentNotifications"));
    std::vector<LLNotificationPtr> selected_notifications;
    selected_notifications.reserve(std::min<size_t>(static_cast<size_t>(max_to_save), history_channel->size()));

    for (auto history_it = history_channel->rBeginHistory(), history_end = history_channel->rEndHistory();
        history_it != history_end;
        ++history_it)
    {
        LLNotificationPtr notification = *history_it;

        // After a notification was placed in Persist channel, it can become
        // responded, expired or canceled - in this case we should not save it
        if (notification->isRespondedTo() || notification->isCancelled() || notification->isExpired())
        {
            continue;
        }

        if (static_cast<S32>(selected_notifications.size()) < max_to_save)
        {
            selected_notifications.push_back(notification);
        }
        else
        {
            LL_WARNS() << "Too many persistent notifications."
                    << " Saved the " << selected_notifications.size() << " newest notifications;"
                    << " older notifications were omitted."
                    << LL_ENDL;
            break;
        }
    }

    // History is saved oldest-to-newest so loadNotifications() retains its existing processing order.
    std::reverse(selected_notifications.begin(), selected_notifications.end());

    LLSD data = LLSD::emptyArray();
    for (const LLNotificationPtr& notification : selected_notifications)
    {
        data.append(notification->asLLSD(true));
    }

    LLSD output = LLSD::emptyMap();
    output["data"] = data;
    writeNotifications(output);
}

void LLPersistentNotificationStorage::loadNotifications()
{
    LL_PROFILE_ZONE_SCOPED;

    LL_INFOS("LLPersistentNotificationStorage") << "start loading notifications" << LL_ENDL;

    if (mLoaded)
    {
        LL_INFOS("LLPersistentNotificationStorage") << "notifications already loaded, exiting" << LL_ENDL;
        return;
    }

    mLoaded = true;
    LLSD input;
    if (!readNotifications(input) ||input.isUndefined())
    {
        return;
    }

    LLSD& data = input["data"];
    if (data.isUndefined())
    {
        return;
    }

    using namespace LLNotificationsUI;
    LLScreenChannel* notification_channel = dynamic_cast<LLScreenChannel*>(LLChannelManager::getInstance()->
        findChannelByID(LLNotificationsUI::NOTIFICATION_CHANNEL_UUID));

    LLNotifications& instance = LLNotifications::instance();
    S32 processed_notifications = 0;
    std::vector<LLSD> notifications_array;
    for (LLSD::reverse_array_iterator notification_it = data.rbeginArray();
        notification_it != data.rendArray();
        ++notification_it)
    {
        LLSD notification_params = *notification_it;
        notifications_array.push_back(notification_params);

        ++processed_notifications;
        if (processed_notifications >= gSavedSettings.getS32("MaxPersistentNotifications"))
        {
            LL_WARNS() << "Too many persistent notifications."
                    << " Processed " << gSavedSettings.getS32("MaxPersistentNotifications") << " of " << data.size() << " persistent notifications." << LL_ENDL;
            break;
        }
    }

    for (LLSD::reverse_array_iterator notification_it = notifications_array.rbegin();
            notification_it != notifications_array.rend();
            ++notification_it)
    {
        LLSD notification_params = *notification_it;
        if (notification_params["name"].asString() == "GroupNotice" && notification_params["payload"].has("inventory_offer"))
        {
            notification_params["payload"]["inventory_offer"]["sender"] = "";
        }
        LLNotificationPtr notification = std::make_shared<LLNotification>(notification_params);

        LLNotificationResponderPtr responder(createResponder(notification_params["name"], notification_params["responder"]));
        notification->setResponseFunctor(responder);

        instance.load(notification);

        // hide script floaters so they don't confuse the user and don't overlap startup toast
        LLScriptFloaterManager::getInstance()->setFloaterVisible(notification->getID(), false);

        if(notification_channel)
        {
            // hide saved toasts so they don't confuse the user
            notification_channel->hideToast(notification->getID());
        }
    }

    LLNotifications::instance().getChannel("Persistent")->
            connectChanged(boost::bind(&LLPersistentNotificationStorage::onPersistentChannelChanged, this, _1));
    LL_INFOS("LLPersistentNotificationStorage") << "finished loading notifications" << LL_ENDL;
}

void LLPersistentNotificationStorage::reset()
{
    std::string file_name = "open_notifications_" + LLGridManager::getInstance()->getGrid() + ".xml";
    setFileName(gDirUtilp->getExpandedFilename(LL_PATH_PER_SL_ACCOUNT, file_name));
    setOldFileName(gDirUtilp->getExpandedFilename(LL_PATH_PER_SL_ACCOUNT, "open_notifications.xml"));
}

void LLPersistentNotificationStorage::initialize()
{
    reset();
    LLNotifications::instance().getChannel("Persistent")->
        connectChanged(boost::bind(&LLPersistentNotificationStorage::onPersistentChannelChanged, this, _1));
}

bool LLPersistentNotificationStorage::onPersistentChannelChanged(const LLSD& payload)
{
    // In case we received channel changed signal but haven't yet loaded notifications, do it
    if (!mLoaded)
    {
        loadNotifications();
    }
    // we ignore "load" messages, but rewrite the persistence file on any other
    const std::string sigtype = payload["sigtype"].asString();
    if ("load" != sigtype)
    {
        saveNotifications();
    }
    return false;
}

// EOF
