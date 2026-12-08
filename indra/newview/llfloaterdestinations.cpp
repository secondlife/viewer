/**
 * @file llfloaterdestinations.h
 * @author Leyla Farazha
 * @brief floater for the destinations guide
 *
 * $LicenseInfo:firstyear=2011&license=viewerlgpl$
 * Second Life Viewer Source Code
 * Copyright (C) 2011, Linden Research, Inc.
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

#include "llfloaterdestinations.h"
#include "llcallbacklist.h"
#include "llmediactrl.h"
#include "llpluginclassmedia.h"
#include "llviewercontrol.h"
#include "llviewermedia.h"

// Detect web sign-in completion to end the hidden browser's temporary priority boost.
// If this path changes, the boost ends at the background-loading timeout instead.
static const std::string WEB_SIGN_IN_RETURN_PATH = "/oid_return.php";
static const F32 BACKGROUND_LOAD_TIMEOUT_SEC = 20.f;

LLFloaterDestinations::LLFloaterDestinations(const LLSD& key)
    :   LLFloater(key)
{
}

LLFloaterDestinations::~LLFloaterDestinations()
{
}

bool LLFloaterDestinations::postBuild()
{
    mBrowser = getChild<LLMediaCtrl>("destination_guide_contents");
    mBrowser->addObserver(this);
    mBrowser->setErrorPageURL(gSavedSettings.getString("GenericErrorPageURL"));

    // Preloaded before the cookie arrives: let the guide sign itself in without viewer reloads.
    navigateToGuide(LLViewerMedia::getInstance()->hasOpenIDCookie());

    // If cookie is there, will set it now. Otherwise will have to wait for login completion
    // which will also update destinations instance if it already exists.
    LLViewerMedia::getInstance()->getOpenIDCookie(mBrowser);

    // Hidden plugin otherwise sleeps between updates, delaying web sign-in.
    setBackgroundLoading(true);
    LLHandle<LLFloater> handle = getHandle();
    doAfterInterval([handle]()
        {
            if (LLFloaterDestinations* self = static_cast<LLFloaterDestinations*>(handle.get()))
            {
                LLViewerMediaImpl* media = LLViewerMedia::getInstance()->getMediaImplFromTextureID(self->mBrowser->getTextureID());
                if (media && media->getBackgroundLoading())
                {
                    LL_WARNS() << "Destinations background sign-in loading timed out" << LL_ENDL;
                    media->setBackgroundLoading(false);
                }
            }
        },
        BACKGROUND_LOAD_TIMEOUT_SEC);
    return true;
}

void LLFloaterDestinations::setBackgroundLoading(bool loading)
{
    LLViewerMediaImpl* media = LLViewerMedia::getInstance()->getMediaImplFromTextureID(mBrowser->getTextureID());
    if (media)
    {
        media->setBackgroundLoading(loading);
    }
}

void LLFloaterDestinations::navigateToGuide(bool sign_in)
{
    std::string url = gSavedSettings.getString("DestinationGuideURL");
    std::string sign_in_url = gSavedSettings.getString("DestinationGuideSignInURL");
    if (sign_in && !sign_in_url.empty())
    {
        url = sign_in_url + LLURI::escape(url);
    }

    mBrowser->navigateTo(url, HTTP_CONTENT_TEXT_HTML);
}

void LLFloaterDestinations::handleMediaEvent(LLPluginClassMedia* self, EMediaEvent event)
{
    switch (event)
    {
    case MEDIA_EVENT_LOCATION_CHANGED:
        if (self->getLocation().find(WEB_SIGN_IN_RETURN_PATH) != std::string::npos)
        {
            mWebSignedIn = true;
        }
        break;
    case MEDIA_EVENT_NAVIGATE_COMPLETE:
        if (mWebSignedIn && self->getNavigateURI().find(WEB_SIGN_IN_RETURN_PATH) == std::string::npos)
        {
            setBackgroundLoading(false);
        }
        break;
    case MEDIA_EVENT_NAVIGATE_ERROR_PAGE:
    case MEDIA_EVENT_PLUGIN_FAILED:
    case MEDIA_EVENT_PLUGIN_FAILED_LAUNCH:
        setBackgroundLoading(false);
        break;
    default:
        break;
    }
}
