/**
 * @file llviewermedia.cpp
 * @brief Client interface to the media engine
 *
 * $LicenseInfo:firstyear=2007&license=viewerlgpl$
 * Second Life Viewer Source Code
 * Copyright (C) 2010, Linden Research, Inc.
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

#include "llviewermedia.h"

#include "llagent.h"
#include "llagentcamera.h"
#include "llappviewer.h"
#include "llaudioengine.h"  // for gAudiop
#include "llcallbacklist.h"
#include "lldir.h"
#include "lldiriterator.h"
#include "llembeddedbrowser.h"
#include "lljsbridge.h"
#include "llevent.h"        // LLSimpleListener
#include "llfilepicker.h"
#include "llfloaterwebcontent.h"    // for handling window close requests and geometry change requests in media browser windows.
#include "llfocusmgr.h"
#include "llimagegl.h"
#include "llsdutil.h"
#include "llkeyboard.h"
#include "llslurl.h"
#include "lllogininstance.h"
#include "llmarketplacefunctions.h"
#include "llmediaentry.h"
#include "llmimetypes.h"
#include "llmutelist.h"
#include "llnotifications.h"
#include "llnotificationsutil.h"
#include "llavataractions.h"
#include "llparcel.h"
#include "llpluginclassmedia.h"
#include "llurldispatcher.h"
#include "lluuid.h"
#include "llversioninfo.h"
#include "llviewermediafocus.h"
#include "llviewercontrol.h"
#include "llviewermenufile.h" // LLFilePickerThread
#include "llviewernetwork.h"
#include "llviewerparcelaskplay.h"
#include "llviewerparcelmedia.h"
#include "llviewerparcelmgr.h"
#include "llviewerregion.h"
#include "llviewertexture.h"
#include "llviewercamera.h"
#include "llviewertexturelist.h"
#include "llviewerwindow.h"
#include "llvoavatar.h"
#include "llvoavatarself.h"
#include "llvovolume.h"
#include "llfloaterreg.h"
#include "llwebprofile.h"
#include "llwindow.h"
#include "llvieweraudio.h"
#include "llcorehttputil.h"

#include "llfloaterwebcontent.h"    // for handling window close requests and geometry change requests in media browser windows.

#include <boost/bind.hpp>   // for SkinFolder listener
#include <boost/signals2.hpp>

extern bool gCubeSnapshot;

// *TODO: Consider enabling mipmaps (they have been disabled for a long time). Likely has a significant performance impact for tiled/high texture repeat media. Mip generation in a shader may also be an option if necessary.
constexpr bool USE_MIPMAPS = false;
// This is only a fallback, used if MediaMaxInstances's control variable
// can't be found in gSavedSettings at all -- settings.xml's own shipped
// default (12) is what actually governs normal operation. Kept in sync with
// that value deliberately (raised from CEF's original 8 to give embedded-
// browser media enough headroom for the UI's own always-loaded floaters
// alongside in-world media).
constexpr S32 MAX_MEDIA_INSTANCES_DEFAULT = 12;
constexpr S32 MEDIA_INSTANCES_MIN_LIMIT = 6; // 4 'permanent' floaters plus reserve for dynamic ones

void init_threaded_picker_load_dialog(LLPluginClassMedia* plugin, LLFilePicker::ELoadFilter filter, bool get_multiple)
{
    (new LLMediaFilePicker(plugin, filter, get_multiple))->getFile(); // will delete itself
}

///////////////////////////////////////////////////////////////////////////////

// Move this to its own file.

LLViewerMediaEventEmitter::~LLViewerMediaEventEmitter()
{
    observerListType::iterator iter = mObservers.begin();

    while( iter != mObservers.end() )
    {
        LLViewerMediaObserver *self = *iter;
        iter++;
        remObserver(self);
    }
}

///////////////////////////////////////////////////////////////////////////////
//
bool LLViewerMediaEventEmitter::addObserver( LLViewerMediaObserver* observer )
{
    if ( ! observer )
        return false;

    if ( std::find( mObservers.begin(), mObservers.end(), observer ) != mObservers.end() )
        return false;

    mObservers.push_back( observer );
    observer->mEmitters.push_back( this );

    return true;
}

///////////////////////////////////////////////////////////////////////////////
//
bool LLViewerMediaEventEmitter::remObserver( LLViewerMediaObserver* observer )
{
    if ( ! observer )
        return false;

    mObservers.remove( observer );
    observer->mEmitters.remove(this);

    return true;
}

///////////////////////////////////////////////////////////////////////////////
//
void LLViewerMediaEventEmitter::emitEvent( LLPluginClassMedia* media, LLViewerMediaObserver::EMediaEvent event )
{
    // Broadcast the event to any observers.
    observerListType::iterator iter = mObservers.begin();
    while( iter != mObservers.end() )
    {
        LLViewerMediaObserver *self = *iter;
        ++iter;
        self->handleMediaEvent( media, event );
    }
}

// Move this to its own file.
LLViewerMediaObserver::~LLViewerMediaObserver()
{
    std::list<LLViewerMediaEventEmitter *>::iterator iter = mEmitters.begin();

    while( iter != mEmitters.end() )
    {
        LLViewerMediaEventEmitter *self = *iter;
        iter++;
        self->remObserver( this );
    }
}


static LLViewerMedia::impl_list sViewerMediaImplList;
static LLViewerMedia::impl_id_map sViewerMediaTextureIDMap;
static LLTimer sMediaCreateTimer;
static const F32 LLVIEWERMEDIA_CREATE_DELAY = 1.0f;

// How long to wait, after an embedded-browser tab reports ProducerDisconnected,
// before actually treating it as a real outage and alerting the user (see
// LLViewerMediaImpl::updateEmbeddedBrowserEvents()). A brief disconnect that
// reconnects on its own within this window (e.g. the producer wrongly
// concluding this tab's own background thread had crashed under heavy system
// load, when it was merely starved for a moment) is treated as if it never
// happened, matching what actually occurred from the user's point of view.
//
// Must comfortably exceed how long LLEmbeddedBrowser::maybeRelaunchProducer()
// can actually take to bring a killed producer back: confirmed live (macOS,
// 2026-11-06) that a producer's first post-kill relaunch attempt routinely
// dies within the same second it's spawned, so the real recovery is its
// *second* attempt -- kRelaunchBackoff (5s) later, plus however long CEF
// itself takes to come back up. The old 2s value was tuned only for the
// "briefly starved, never actually died" case this comment describes above,
// and was far too short for an actual relaunch: this tab would get marked
// mMediaSourceFailed (see isForcedUnloaded()) and permanently given up on
// several seconds before the producer it was waiting for had even finished
// its second attempt, while a brand-new tab created later would connect to
// that same now-healthy producer just fine -- exactly the asymmetry observed.
static const F32 EMBEDDED_BROWSER_DISCONNECT_GRACE_PERIOD = 20.0f;
static F32 sGlobalVolume = 1.0f;
static F32 sGlobalVolumeExcludingMaster = 1.0f;
static bool sForceUpdate = false;
static LLUUID sOnlyAudibleTextureID = LLUUID::null;
static F64 sLowestLoadableImplInterest = 0.0f;

//////////////////////////////////////////////////////////////////////////////////////////
static void add_media_impl(LLViewerMediaImpl* media)
{
    sViewerMediaImplList.push_back(media);
}

//////////////////////////////////////////////////////////////////////////////////////////
static void remove_media_impl(LLViewerMediaImpl* media)
{
    LLViewerMedia::impl_list::iterator iter = sViewerMediaImplList.begin();
    LLViewerMedia::impl_list::iterator end = sViewerMediaImplList.end();

    for(; iter != end; iter++)
    {
        if(media == *iter)
        {
            sViewerMediaImplList.erase(iter);
            return;
        }
    }
}

class LLViewerMediaMuteListObserver : public LLMuteListObserver
{
    /* virtual */ void onChange()  { LLViewerMedia::getInstance()->muteListChanged();}
};

static LLViewerMediaMuteListObserver sViewerMediaMuteListObserver;
static bool sViewerMediaMuteListObserverInitialized = false;


//////////////////////////////////////////////////////////////////////////////////////////
// LLViewerMedia
//////////////////////////////////////////////////////////////////////////////////////////

/*static*/ const char* LLViewerMedia::AUTO_PLAY_MEDIA_SETTING = "ParcelMediaAutoPlayEnable";
/*static*/ const char* LLViewerMedia::SHOW_MEDIA_ON_OTHERS_SETTING = "MediaShowOnOthers";
/*static*/ const char* LLViewerMedia::SHOW_MEDIA_WITHIN_PARCEL_SETTING = "MediaShowWithinParcel";
/*static*/ const char* LLViewerMedia::SHOW_MEDIA_OUTSIDE_PARCEL_SETTING = "MediaShowOutsideParcel";

LLViewerMedia::LLViewerMedia():
mAnyMediaShowing(false),
mAnyMediaPlaying(false),
mMaxInstances(MAX_MEDIA_INSTANCES_DEFAULT),
mSpareBrowserMediaSource(NULL)
{
}

LLViewerMedia::~LLViewerMedia()
{
    gIdleCallbacks.deleteFunction(LLViewerMedia::onIdle, NULL);
    mTeleportFinishConnection.disconnect();
    mMaxInstancesConnection.disconnect();
    if (mSpareBrowserMediaSource != NULL)
    {
        delete mSpareBrowserMediaSource;
        mSpareBrowserMediaSource = NULL;
    }
}

// static
void LLViewerMedia::initSingleton()
{
    gIdleCallbacks.addFunction(LLViewerMedia::onIdle, NULL);
    mTeleportFinishConnection = LLViewerParcelMgr::getInstance()->
        setTeleportFinishedCallback(boost::bind(&LLViewerMedia::onTeleportFinished, this));

    LLControlVariable* ctrl = gSavedSettings.getControl("MediaMaxInstances");
    if (ctrl)
    {
        setMaxInstances(ctrl->getValue().asInteger());
        mMaxInstancesConnection = ctrl->getSignal()->connect([this](LLControlVariable* control, const LLSD& new_val, const LLSD& old_val)
        {
            setMaxInstances(new_val.asInteger());
        });
    }
    else
    {
        setMaxInstances(MAX_MEDIA_INSTANCES_DEFAULT);
    }
}

void LLViewerMedia::setMaxInstances(S32 max_instances)
{
    const F32Gigabytes MIN_PHYSICAL_MEMORY(8);
    LLMemory::updateMemoryInfo();
    F32Gigabytes physical_mem = LLMemory::getMaxMemKB();
    if (MIN_PHYSICAL_MEMORY > physical_mem)
    {
        mMaxInstances = llmax(max_instances - 2, MEDIA_INSTANCES_MIN_LIMIT);
    }
    else
    {
        mMaxInstances = llmax(max_instances, MEDIA_INSTANCES_MIN_LIMIT);
    }
}

//////////////////////////////////////////////////////////////////////////////////////////
viewer_media_t LLViewerMedia::newMediaImpl(
                                             const LLUUID& texture_id,
                                             S32 media_width,
                                             S32 media_height,
                                             U8 media_auto_scale,
                                             U8 media_loop)
{
    LLViewerMediaImpl* media_impl = getMediaImplFromTextureID(texture_id);
    if(media_impl == NULL || texture_id.isNull())
    {
        // Create the media impl
        media_impl = new LLViewerMediaImpl(texture_id, media_width, media_height, media_auto_scale, media_loop);
    }
    else
    {
        media_impl->unload();
        media_impl->setTextureID(texture_id);
        media_impl->mMediaWidth = media_width;
        media_impl->mMediaHeight = media_height;
        media_impl->mMediaAutoScale = media_auto_scale;
        media_impl->mMediaLoop = media_loop;
    }

    return media_impl;
}

viewer_media_t LLViewerMedia::updateMediaImpl(LLMediaEntry* media_entry, const std::string& previous_url, bool update_from_self)
{
    llassert(!gCubeSnapshot);
    // Try to find media with the same media ID
    viewer_media_t media_impl = getMediaImplFromTextureID(media_entry->getMediaID());

    LL_DEBUGS() << "called, current URL is \"" << media_entry->getCurrentURL()
            << "\", previous URL is \"" << previous_url
            << "\", update_from_self is " << (update_from_self?"true":"false")
            << LL_ENDL;

    bool was_loaded = false;
    bool needs_navigate = false;

    if(media_impl)
    {
        // hasMedia() alone is always false for the embedded-browser backend (mMediaSource
        // is never assigned there -- see hasMedia()'s own comment on why it deliberately
        // stays that way). Without isUsingEmbeddedBrowser() here, was_loaded is always
        // false for embedded-browser media, so needs_navigate below never gets set --
        // this is why a prim's real media URL, fetched fresh from the sim on login,
        // never actually reached navigateTo(): the impl already existed (created earlier
        // with an empty URL, the normal first pass before real media data arrives) but
        // looked permanently "not loaded," and isAutoPlayable() is false unless the media
        // entry explicitly has autoplay set. Manually re-entering the same URL worked
        // because that calls navigateTo() directly, bypassing this gate entirely.
        was_loaded = media_impl->hasMedia() || media_impl->isUsingEmbeddedBrowser();

        media_impl->setHomeURL(media_entry->getHomeURL());

        media_impl->mMediaAutoScale = media_entry->getAutoScale();
        media_impl->mMediaLoop = media_entry->getAutoLoop();
        media_impl->mMediaWidth = media_entry->getWidthPixels();
        media_impl->mMediaHeight = media_entry->getHeightPixels();
        media_impl->mMediaAutoPlay = media_entry->getAutoPlay();
        media_impl->mMediaEntryURL = media_entry->getCurrentURL();
        if (media_impl->mMediaEntryURL.empty() && media_impl->isAutoPlayable())
        {
            // current_url legitimately stays empty until something actually navigates
            // within the media (or explicitly sets it) -- a media entry configured with
            // only a home_url (e.g. PRIM_MEDIA_HOME_URL from a script, or a face whose
            // media was only ever set via its Home URL field) is a normal, common setup,
            // not "no media." With autoplay on, this should still auto-load home_url,
            // the same way a real browser's home page works -- without this fallback,
            // an empty mMediaEntryURL either skips navigating entirely (existing-impl
            // branch, just below) or navigates to an empty string (new-impl branch,
            // just below), so it can never auto-play regardless of the autoplay flag.
            // Confirmed via a real prim: current_url was empty, home_url held the real
            // media URL, auto_play was true, and it silently never loaded on login --
            // manually re-entering the same URL always worked because that sets
            // mMediaURL directly, bypassing this whole path.
            media_impl->mMediaEntryURL = media_entry->getHomeURL();
        }
        if (media_impl->mMediaSource)
        {
            media_impl->mMediaSource->setAutoScale(media_impl->mMediaAutoScale);
            media_impl->mMediaSource->setLoop(media_impl->mMediaLoop);
            media_impl->mMediaSource->setSize(media_entry->getWidthPixels(), media_entry->getHeightPixels());
        }

        bool url_changed = (media_impl->mMediaEntryURL != previous_url);
        if(media_impl->mMediaEntryURL.empty())
        {
            if(url_changed)
            {
                // The current media URL is now empty.  Unload the media source.
                media_impl->unload();

                LL_DEBUGS() << "Unloading media instance (new current URL is empty)." << LL_ENDL;
            }
        }
        else
        {
            // The current media URL is not empty.
            // If (the media was already loaded OR the media was set to autoplay) AND this update didn't come from this agent,
            // do a navigate.
            bool auto_play = media_impl->isAutoPlayable();
            if((was_loaded || auto_play) && !update_from_self)
            {
                needs_navigate = url_changed;
            }

            LL_DEBUGS() << "was_loaded is " << (was_loaded?"true":"false")
                    << ", auto_play is " << (auto_play?"true":"false")
                    << ", needs_navigate is " << (needs_navigate?"true":"false") << LL_ENDL;
        }
    }
    else
    {
        media_impl = newMediaImpl(
            media_entry->getMediaID(),
            media_entry->getWidthPixels(),
            media_entry->getHeightPixels(),
            media_entry->getAutoScale(),
            media_entry->getAutoLoop());

        media_impl->setHomeURL(media_entry->getHomeURL());
        media_impl->mMediaAutoPlay = media_entry->getAutoPlay();
        media_impl->mMediaEntryURL = media_entry->getCurrentURL();
        if (media_impl->mMediaEntryURL.empty() && media_impl->isAutoPlayable())
        {
            // current_url legitimately stays empty until something actually navigates
            // within the media (or explicitly sets it) -- a media entry configured with
            // only a home_url (e.g. PRIM_MEDIA_HOME_URL from a script, or a face whose
            // media was only ever set via its Home URL field) is a normal, common setup,
            // not "no media." With autoplay on, this should still auto-load home_url,
            // the same way a real browser's home page works -- without this fallback,
            // an empty mMediaEntryURL either skips navigating entirely (existing-impl
            // branch, just below) or navigates to an empty string (new-impl branch,
            // just below), so it can never auto-play regardless of the autoplay flag.
            // Confirmed via a real prim: current_url was empty, home_url held the real
            // media URL, auto_play was true, and it silently never loaded on login --
            // manually re-entering the same URL always worked because that sets
            // mMediaURL directly, bypassing this whole path.
            media_impl->mMediaEntryURL = media_entry->getHomeURL();
        }
        if(media_impl->isAutoPlayable())
        {
            needs_navigate = true;
        }
    }

    if(media_impl)
    {
        if(needs_navigate)
        {
            media_impl->navigateTo(media_impl->mMediaEntryURL, "", true, true);
            LL_DEBUGS() << "navigating to URL " << media_impl->mMediaEntryURL << LL_ENDL;
        }
        else if(!media_impl->mMediaURL.empty() && (media_impl->mMediaURL != media_impl->mMediaEntryURL))
        {
            // If we already have a non-empty media URL set and we aren't doing a navigate, update the media URL to match the media entry.
            media_impl->mMediaURL = media_impl->mMediaEntryURL;

            // If this causes a navigate at some point (such as after a reload), it should be considered server-driven so it isn't broadcast.
            media_impl->mNavigateServerRequest = true;

            LL_DEBUGS() << "updating URL in the media impl to " << media_impl->mMediaEntryURL << LL_ENDL;
        }
    }

    return media_impl;
}

//////////////////////////////////////////////////////////////////////////////////////////
LLViewerMediaImpl* LLViewerMedia::getMediaImplFromTextureID(const LLUUID& texture_id)
{
    LLViewerMediaImpl* result = NULL;

    // Look up the texture ID in the texture id->impl map.
    impl_id_map::iterator iter = sViewerMediaTextureIDMap.find(texture_id);
    if(iter != sViewerMediaTextureIDMap.end())
    {
        result = iter->second;
    }

    return result;
}

//////////////////////////////////////////////////////////////////////////////////////////
std::string LLViewerMedia::getCurrentUserAgent()
{
    // Don't use user-visible string to avoid
    // punctuation and strange characters.
    std::string skin_name = gSavedSettings.getString("SkinCurrent");

    // Just in case we need to check browser differences in A/B test
    // builds.
    std::string channel = LLVersionInfo::instance().getChannel();

    // append our magic version number string to the browser user agent id
    // See the HTTP 1.0 and 1.1 specifications for allowed formats:
    // http://www.ietf.org/rfc/rfc1945.txt section 10.15
    // http://www.ietf.org/rfc/rfc2068.txt section 3.8
    // This was also helpful:
    // http://www.mozilla.org/build/revised-user-agent-strings.html
    std::ostringstream codec;
    codec << "SecondLife/";
    codec << LLVersionInfo::instance().getVersion();
    codec << " (" << channel << "; " << skin_name << " skin)";
    // Built for every media source and every media HTTP request that sends it.
    LL_DEBUGS("Media") << codec.str() << LL_ENDL;

    return codec.str();
}

//////////////////////////////////////////////////////////////////////////////////////////
void LLViewerMedia::updateBrowserUserAgent()
{
    std::string user_agent = getCurrentUserAgent();

    impl_list::iterator iter = sViewerMediaImplList.begin();
    impl_list::iterator end = sViewerMediaImplList.end();

    for(; iter != end; iter++)
    {
        LLViewerMediaImpl* pimpl = *iter;
        if(pimpl->mMediaSource && pimpl->mMediaSource->pluginSupportsMediaBrowser())
        {
            pimpl->mMediaSource->setBrowserUserAgent(user_agent);
        }
    }

}

//////////////////////////////////////////////////////////////////////////////////////////
bool LLViewerMedia::handleSkinCurrentChanged(const LLSD& /*newvalue*/)
{
    // gSavedSettings is already updated when this function is called.
    updateBrowserUserAgent();
    return true;
}

//////////////////////////////////////////////////////////////////////////////////////////
bool LLViewerMedia::textureHasMedia(const LLUUID& texture_id)
{
    impl_list::iterator iter = sViewerMediaImplList.begin();
    impl_list::iterator end = sViewerMediaImplList.end();

    for(; iter != end; iter++)
    {
        LLViewerMediaImpl* pimpl = *iter;
        if(pimpl->getMediaTextureID() == texture_id)
        {
            return true;
        }
    }
    return false;
}

//////////////////////////////////////////////////////////////////////////////////////////
void LLViewerMedia::setVolume(F32 volume, F32 volume_excluding_master)
{
    if(volume != sGlobalVolume || volume_excluding_master != sGlobalVolumeExcludingMaster || sForceUpdate)
    {
        sGlobalVolume = volume;
        sGlobalVolumeExcludingMaster = volume_excluding_master;
        impl_list::iterator iter = sViewerMediaImplList.begin();
        impl_list::iterator end = sViewerMediaImplList.end();

        for(; iter != end; iter++)
        {
            LLViewerMediaImpl* pimpl = *iter;
            pimpl->updateVolume();
        }

        sForceUpdate = false;
    }
}

//////////////////////////////////////////////////////////////////////////////////////////
F32 LLViewerMedia::getVolume()
{
    return sGlobalVolume;
}

//////////////////////////////////////////////////////////////////////////////////////////
F32 LLViewerMedia::getVolumeExcludingMaster()
{
    return sGlobalVolumeExcludingMaster;
}

//////////////////////////////////////////////////////////////////////////////////////////
void LLViewerMedia::muteListChanged()
{
    // When the mute list changes, we need to check mute status on all impls.
    impl_list::iterator iter = sViewerMediaImplList.begin();
    impl_list::iterator end = sViewerMediaImplList.end();

    for(; iter != end; iter++)
    {
        LLViewerMediaImpl* pimpl = *iter;
        pimpl->mNeedsMuteCheck = true;
    }
}

//////////////////////////////////////////////////////////////////////////////////////////
bool LLViewerMedia::isInterestingEnough(const LLVOVolume *object, const F64 &object_interest)
{
    bool result = false;

    if (NULL == object)
    {
        result = false;
    }
    // Focused?  Then it is interesting!
    else if (LLViewerMediaFocus::getInstance()->getFocusedObjectID() == object->getID())
    {
        result = true;
    }
    // Selected?  Then it is interesting!
    // XXX Sadly, 'contains()' doesn't take a const :(
    else if (LLSelectMgr::getInstance()->getSelection()->contains(const_cast<LLVOVolume*>(object)))
    {
        result = true;
    }
    else
    {
        LL_DEBUGS() << "object interest = " << object_interest << ", lowest loadable = " << sLowestLoadableImplInterest << LL_ENDL;
        if(object_interest >= sLowestLoadableImplInterest)
            result = true;
    }

    return result;
}

LLViewerMedia::impl_list &LLViewerMedia::getPriorityList()
{
    return sViewerMediaImplList;
}

LLSD LLViewerMedia::getEmbeddedBrowserDebugInfo()
{
    LLSD result = LLSD::emptyArray();

    for (LLViewerMediaImpl* impl : sViewerMediaImplList)
    {
        if (!impl || !impl->isUsingEmbeddedBrowser())
        {
            continue;
        }

        LLSD row;

        // Stable identity for consumers (e.g. LLFloaterMediaMonitor) that need to act on
        // a specific selected row -- this LLSD array is rebuilt from scratch on every
        // call, so nothing here persists a row-to-impl mapping on its own.
        row["id"] = impl->getMediaTextureID();

        unsigned int slot_index = 0;
        row["slot"] = impl->getEmbeddedBrowserSlotIndex(slot_index) ? (LLSD::Integer)slot_index : LLSD::Integer(-1);

        row["url"] = impl->getCurrentMediaURL();

        // Display name -- the page <title>, matching LLPanelNearByMedia's own
        // getNameAndUrlHelper(), falling back to the URL itself when there's no title
        // (e.g. nothing has loaded yet). getName() already knows to check the embedded-
        // browser's own cached title rather than always returning empty for it.
        row["name"] = impl->getName();
        if (row["name"].asString().empty())
        {
            row["name"] = row["url"];
        }

        row["backend"] = (impl->getEmbeddedBrowserBackend() == LLEmbeddedBrowserBackend::LibVlc) ? "LibVLC" : "CEF";

        // Who is actually playing this media's audio -- see LLViewerMediaImpl::
        // mEmbeddedBrowserAudio. Stats only exist for the Viewer-side case.
        row["audio"] = impl->isEmbeddedBrowserAudioViaViewer() ? "viewer" : "producer";
        if (const auto& audio = impl->getEmbeddedBrowserAudio())
        {
            const LLStreamedAudioSource::Stats stats = audio->getStats();
            row["audio_buffered_ms"] = (LLSD::Integer)stats.mBufferedMs;
            row["audio_underruns"] = (LLSD::Integer)stats.mUnderruns;
            row["audio_overruns"] = (LLSD::Integer)stats.mOverruns;
            row["audio_skipped_frames"] = (LLSD::Integer)stats.mSkippedFrames;
            row["audio_format_drops"] = (LLSD::Integer)stats.mFormatDrops;
        }

        LLPluginClassMedia::EPriority priority = impl->getPriority();
        row["priority"] = (LLSD::Integer)priority;
        row["priority_label"] = LLPluginClassMedia::priorityToString(priority);

        if (impl->getUsedInUI())
        {
            row["kind"] = "ui";
        }
        else if (impl->isParcelMedia())
        {
            row["kind"] = "parcel";
        }
        else
        {
            row["kind"] = "prim";
        }

        // Only prim media resolves to a single object a location (or distance) can be
        // derived from -- UI and parcel media are deliberately left without an slurl/
        // distance rather than a fabricated/misleading one. getProximityDistance()
        // returns distance *squared* (see its own comment in llviewermedia.h).
        row["slurl"] = "";
        LLVOVolume* object = impl->getSomeObject();
        if (object && object->getRegion())
        {
            LLSLURL slurl(object->getRegion()->getName(), object->getPositionRegion());
            row["slurl"] = slurl.getSLURLString();
            row["distance"] = (LLSD::Real)sqrt(impl->getProximityDistance());
        }

        result.append(row);
    }

    return result;
}

// static
// This is the predicate function used to sort sViewerMediaImplList by priority.
bool LLViewerMedia::priorityComparitor(const LLViewerMediaImpl* i1, const LLViewerMediaImpl* i2)
{
    // isForcedUnloaded can be pricey, avoid a repeat,
    // note that this one is specifically i2, when everything else is i1
    // Consider making isForcedUnloaded cache the value temporarily?
    bool i2_forced_unloaded = i2->isForcedUnloaded();
    if (i1->isForcedUnloaded() != i2_forced_unloaded)
    {
        // Muted or failed items always go to the end of the list, period.
        return i2_forced_unloaded;
    }
    else if(i1->hasFocus() != i2->hasFocus())
    {
        // The item with user focus always comes to the front of the list, period.
        return i1->hasFocus();
    }
    else if(i1->isParcelMedia() != i2->isParcelMedia())
    {
        // The parcel media impl sorts above all other inworld media, unless one has focus.
        return i1->isParcelMedia();
    }
    else if (i1->getUsedInUI() != i2->getUsedInUI())
    {
        // UI elements sort above inworld media.
        return i1->getUsedInUI();
    }
    else if (i1->isPlayable() != i2->isPlayable())
    {
        // Playable items sort above ones that wouldn't play even if they got high enough priority
        return i1->isPlayable();
    }
    else if(i1->getInterest() == i2->getInterest())
    {
        // Generally this will mean both objects have zero interest -- exactly
        // the situation right after a region change, when a whole crowd of
        // stale (not-yet-culled) impls from the old region and freshly-
        // noticed impls from the new one are all tied at zero. Sorting that
        // tie purely on distance treats an embedded-browser tab that's
        // already mid-load as fully interchangeable with one that hasn't
        // started at all -- the "closest N" rotation kept reshuffling which
        // 8ish candidates counted as loadable every time distances shifted
        // slightly, bumping a tab out before its page ever finished
        // rendering even with setPriority()'s own debounce in place (that
        // debounce only delays a *specific* impl's own destruction, it can't
        // stop a *different* impl from winning its slot instead). Prefer
        // whichever side already holds a live embedded-browser resource, so
        // a tab that's already loading keeps its slot instead of losing it
        // to a same-interest rival that hasn't even started -- only fall
        // through to distance when neither (or both) already has one.
        if (i1->isUsingEmbeddedBrowser() != i2->isUsingEmbeddedBrowser())
        {
            return i1->isUsingEmbeddedBrowser();
        }
        return (i1->getProximityDistance() < i2->getProximityDistance());
    }
    else
    {
        // The object with the larger interest value should be earlier in the list, so we reverse the sense of the comparison here.
        return (i1->getInterest() > i2->getInterest());
    }
}

static bool proximity_comparitor(const LLViewerMediaImpl* i1, const LLViewerMediaImpl* i2)
{
    if(i1->getProximityDistance() < i2->getProximityDistance())
    {
        return true;
    }
    else if(i1->getProximityDistance() > i2->getProximityDistance())
    {
        return false;
    }
    else
    {
        // Both objects have the same distance.  This most likely means they're two faces of the same object.
        // They may also be faces on different objects with exactly the same distance (like HUD objects).
        // We don't actually care what the sort order is for this case, as long as it's stable and doesn't change when you enable/disable media.
        // Comparing the impl pointers gives a completely arbitrary ordering, but it will be stable.
        return (i1 < i2);
    }
}

// Whether an embedded-browser impl at this priority is one that
// LLViewerMediaImpl::setPriority() will actually tear the media source down
// for outright (see that function's own comment for why: unlike the legacy
// plugin backend, embedded browser has no cheap "throttled but still
// resident" state). Shared with LLViewerMedia::updateMedia()'s own instance-
// cap accounting below -- a deliberately-unloaded impl must stop counting
// against MediaMaxInstances, or the cap stays permanently exhausted by
// media that no longer holds any real resource at all.
static bool wouldUnloadEmbeddedBrowserMedia(LLPluginClassMedia::EPriority priority)
{
    return (priority == LLPluginClassMedia::PRIORITY_SLIDESHOW) ||
           (priority == LLPluginClassMedia::PRIORITY_HIDDEN && gViewerWindow && gViewerWindow->getActive());
}

// How long an embedded-browser impl must continuously stay unload-worthy
// (see wouldUnloadEmbeddedBrowserMedia()) before setPriority() actually
// destroys its CEF tab -- see mEmbeddedBrowserUnloadPending's own comment
// for why this needs to be debounced rather than instant.
static const F32 EMBEDDED_BROWSER_UNLOAD_GRACE_PERIOD = 3.0f;

// Producer-side render throttle for non-UI, non-parcel embedded-browser media
// (see setPriority()'s own is_debounced_embedded_browser split) -- maps the
// same priority tier the legacy plugin used to throttle its own render rate/
// resolution to a target begin-frame rate the producer actually paints at,
// instead of every tab painting at full rate regardless of distance/interest
// the way embedded-browser media did before this. 0 means unthrottled/full
// rate. Deliberately NOT applied to UI or parcel media at all (see
// setPriority()): the legacy CEF plugin was widely felt to be slow/janky,
// and mis-assigned priority was suspected as a possible cause -- UI's render
// rate must stay structurally independent of this shared priority signal,
// not just happen to come out right.
// PRIORITY_NORMAL and PRIORITY_LOW come from the EmbeddedBrowserInWorldFrameRate
// and EmbeddedBrowserLowPriorityFrameRate settings (30 and 10 by default), and
// media the user has focused (PRIORITY_HIGH) is unthrottled. PRIORITY_LOW is
// reachable just by losing focus, not just by real distance --
// LLViewerMediaFocus's own auto-zoom moves the camera in on focus and back out
// on defocus, so clicking off a media face genuinely shrinks its on-screen
// footprint (see the media_is_small heuristic above) even standing in the same
// spot still watching it; the demotion grace period below keeps that from
// dropping the rate the moment the camera moves out. Out of view
// (PRIORITY_HIDDEN) the tab is also hidden, so the producer stops painting it.
static const unsigned int EMBEDDED_BROWSER_FPS_SLIDESHOW = 2;  // PRIORITY_SLIDESHOW
static const unsigned int EMBEDDED_BROWSER_FPS_HIDDEN    = 1;  // PRIORITY_HIDDEN

// Grace period before a render-rate DEMOTION (to a worse/lower tier) is
// actually applied -- promotions (back to a better tier) always apply
// instantly, only demotions wait. Exists for the same reason as
// EMBEDDED_BROWSER_UNLOAD_GRACE_PERIOD above: clicking off a media face's
// focus (see LLViewerMediaFocus's auto-zoom) demotes it from PRIORITY_HIGH
// straight to PRIORITY_LOW for a purely camera-position reason, not because
// the resident actually moved away or stopped watching -- debouncing that
// specific, extremely common transition avoids a visible, jarring frame-rate
// drop for someone who is still standing right there.
static const F32 EMBEDDED_BROWSER_RENDER_RATE_DEMOTION_GRACE_PERIOD = 2.0f;

// Minimum change in computed volume that's worth sending as a kSetVolume opcode (see
// updateVolume()). updateVolume() runs every frame and mProximityCamera changes
// continuously as the camera moves, so without a deadband this would send one opcode
// per LibVLC-backed media per frame. 1% of full scale is well below audible for a
// single gain step, and doubles as the "close enough to silent" threshold in
// updateVolume() -- without that snap, a level drifting to e.g. 0.004f would stop
// sending (below the deadband) and leave a permanent faint trickle of audio.
static const F32 EMBEDDED_BROWSER_VOLUME_EPSILON = 0.01f;

// How long after the user clicks or types into an embedded-browser media, or navigates it
// from the Viewer's controls, a URL change still counts as one the user made -- see
// LLViewerMediaImpl::isUserInitiatedNavigation(). Long enough for a slow page load
// after a click.
static const F64 EMBEDDED_BROWSER_USER_NAVIGATION_TIME = 10.0;

// URLs of the browser's own pages (error pages, blank pages, page-made data:/blob: URLs)
// mean nothing to other residents' Viewers and are never reported to the simulator as a
// face's current URL.
static bool isBrowserInternalURL(const std::string& url)
{
    static const char* const internal_schemes[] = { "about:", "data:", "blob:", "javascript:", "chrome:",
                                                    "chrome-error:", "chrome-extension:", "devtools:",
                                                    "view-source:", "file:" };
    std::string prefix = url.substr(0, 24);
    LLStringUtil::trimHead(prefix);
    LLStringUtil::toLower(prefix);
    for (const char* scheme : internal_schemes)
    {
        if (prefix.rfind(scheme, 0) == 0)
        {
            return true;
        }
    }
    return false;
}

// Hands a tab's captured audio (see LLEmbeddedBrowserAudioSink) straight to its Viewer-side
// stream -- called on the tab's own update thread, which LLStreamedAudioSource::pushPCM()
// is built to accept.
class LLEmbeddedBrowserAudioToStream : public LLEmbeddedBrowserAudioSink
{
public:
    LLEmbeddedBrowserAudioToStream(std::shared_ptr<LLStreamedAudioSource> stream,
                                   std::atomic<bool>& captured)
        : mStream(std::move(stream)), mCaptured(captured)
    {
    }

    void onAudioPacket(const float* interleaved, unsigned int frames, unsigned int sampleRate,
                       unsigned int channels) override
    {
        mStream->pushPCM(interleaved, frames, sampleRate, channels);
        mCaptured.store(true);
    }

    void onAudioStreamStopped() override
    {
        mStream->streamStopped();
    }

private:
    std::shared_ptr<LLStreamedAudioSource> mStream;
    std::atomic<bool>& mCaptured;
};

// How often LLViewerMedia::updateMedia() recalculates interest and priorities when
// nothing it tracks has changed -- see the signature there.
static const F32 MEDIA_PRIORITY_PASS_INTERVAL = 0.25f;

static LLTrace::BlockTimerStatHandle FTM_MEDIA_UPDATE("Update Media");
static LLTrace::BlockTimerStatHandle FTM_MEDIA_SPARE_IDLE("Spare Idle");
static LLTrace::BlockTimerStatHandle FTM_MEDIA_UPDATE_INTEREST("Update/Interest");
static LLTrace::BlockTimerStatHandle FTM_MEDIA_UPDATE_VOLUME("Update/Volume");
static LLTrace::BlockTimerStatHandle FTM_MEDIA_SORT("Media Sort");
static LLTrace::BlockTimerStatHandle FTM_MEDIA_SORT2("Media Sort 2");
static LLTrace::BlockTimerStatHandle FTM_MEDIA_MISC("Misc");


//////////////////////////////////////////////////////////////////////////////////////////
void LLViewerMedia::onIdle(void *dummy_arg)
{
    LLViewerMedia::getInstance()->updateMedia(dummy_arg);
}

//////////////////////////////////////////////////////////////////////////////////////////
void LLViewerMedia::updateMedia(void *dummy_arg)
{
    LL_PROFILE_ZONE_SCOPED_CATEGORY_MEDIA; //LL_RECORD_BLOCK_TIME(FTM_MEDIA_UPDATE);

    llassert(!gCubeSnapshot);
    static LLCachedControl<bool> use_read_thread(gSavedSettings, "PluginUseReadThread", true);

    // Enable/disable the plugin read thread
    LLPluginProcessParent::setUseReadThread(use_read_thread());

    // SL-16418 We can't call LLViewerMediaImpl->update() if we are in the state of shutting down.
    if(LLApp::isExiting())
    {
        setAllMediaEnabled(false);
        return;
    }

    // HACK: we always try to keep a spare running webkit plugin around to improve launch times.
    // 2017-04-19 Removed CP - this doesn't appear to buy us much and consumes a lot of resources so
    // removing it for now.
    //createSpareBrowserMediaSource();

    impl_list::iterator iter = sViewerMediaImplList.begin();
    impl_list::iterator end = sViewerMediaImplList.end();

    static LLCachedControl<bool> inworld_media_enabled(gSavedSettings, "AudioStreamingMedia", true);
    static LLCachedControl<bool> inworld_audio_enabled(gSavedSettings, "AudioStreamingMusic", true);

    // Interest, the priority sort and the priority pass below rarely change from one
    // frame to the next, so they run every MEDIA_PRIORITY_PASS_INTERVAL seconds -- or at
    // once when the impl set, any impl's visibility, focus, load or play state, or the
    // window and media settings change. The signature is an order-independent sum, so
    // the sort itself never triggers a pass. update() still runs every frame.
    U64 signature = 0;

    {
        LL_PROFILE_ZONE_NAMED_CATEGORY_MEDIA("media update"); //LL_RECORD_BLOCK_TIME(FTM_MEDIA_UPDATE_INTEREST);
        for(; iter != end;)
        {
            LLViewerMediaImpl* pimpl = *iter++;
            pimpl->update();

            U64 flags = (pimpl->getVisible() ? 1 : 0)
                | (pimpl->hasFocus() ? 2 : 0)
                | (pimpl->getUsedInUI() ? 4 : 0)
                | (pimpl->hasMedia() ? 8 : 0)
                | (pimpl->isUsingEmbeddedBrowser() ? 16 : 0)
                | (pimpl->isMediaPlaying() ? 32 : 0)
                | (pimpl->mNeedsMuteCheck ? 64 : 0)
                | (pimpl->isForcedUnloaded() ? 128 : 0);
            U64 h = ((U64)(uintptr_t)pimpl ^ flags) * 0x9E3779B97F4A7C15ULL;
            signature += h ^ (h >> 29);
        }
    }

    signature += (U64)sViewerMediaImplList.size() * 0xC2B2AE3D27D4EB4FULL;
    signature ^= (gViewerWindow->getActive() ? 1ULL : 0)
        | (gFocusMgr.getAppHasFocus() ? 2ULL : 0)
        | (inworld_media_enabled() ? 4ULL : 0)
        | (inworld_audio_enabled() ? 8ULL : 0);

    const bool priority_pass = (signature != mPriorityPassSignature) || mPriorityPassTimer.hasExpired();
    if (priority_pass)
    {
        LL_PROFILE_ZONE_NAMED_CATEGORY_MEDIA("media update interest");
        mPriorityPassSignature = signature;
        mPriorityPassTimer.resetWithExpiry(MEDIA_PRIORITY_PASS_INTERVAL);
        for (LLViewerMediaImpl* pimpl : sViewerMediaImplList)
        {
            pimpl->calculateInterest();
        }
    }

    // Let the spare media source actually launch
    if(mSpareBrowserMediaSource)
    {
        LL_PROFILE_ZONE_NAMED_CATEGORY_MEDIA("media spare idle"); //LL_RECORD_BLOCK_TIME(FTM_MEDIA_SPARE_IDLE);
        mSpareBrowserMediaSource->idle();
    }

    if (!priority_pass)
    {
        // Priorities, proximity order and the showing/playing flags keep their values
        // from the last pass.
        return;
    }

    mAnyMediaShowing = false;
    mAnyMediaPlaying = false;

    {
        LL_PROFILE_ZONE_NAMED_CATEGORY_MEDIA("media sort"); //LL_RECORD_BLOCK_TIME(FTM_MEDIA_SORT);
        // Sort the static instance list using our interest criteria
        sViewerMediaImplList.sort(priorityComparitor);
    }

    // Go through the list again and adjust according to priority.
    iter = sViewerMediaImplList.begin();
    end = sViewerMediaImplList.end();

    F64 total_cpu = 0.0f;
    int impl_count_total = 0;
    int impl_count_interest_low = 0;
    int impl_count_interest_normal = 0;

    std::vector<LLViewerMediaImpl*> proximity_order;

    static LLCachedControl<U32> max_normal(gSavedSettings, "PluginInstancesNormal", 2);
    static LLCachedControl<U32> max_low(gSavedSettings, "PluginInstancesLow", 8);
    static LLCachedControl<F32> max_cpu(gSavedSettings, "PluginInstancesCPULimit", 0.9);
    // Setting max_cpu to 0.0 disables CPU usage checking.
    bool check_cpu_usage = (max_cpu != 0.0f);
    // getInterest() (on-screen virtual size) hits zero both when media is
    // truly out of range and when it's merely outside the current view
    // frustum/occluded (e.g. camera turned away) while still well within
    // range -- the renderer only tracks what it actually draws, not real
    // distance. Used below to tell those two cases apart so only the first
    // forces media all the way down to PRIORITY_HIDDEN.
    static LLCachedControl<F32> render_far_clip(gSavedSettings, "RenderFarClip", 256.f);
    F32 max_media_range_squared = (F32)render_far_clip * (F32)render_far_clip;

    LLViewerMediaImpl* lowest_interest_loadable = NULL;

    // Notes on tweakable params:
    // max_instances must be set high enough to allow the various instances used in the UI (for the help browser, search, etc.) to be loaded.
    // If max_normal + max_low is less than max_instances, things will tend to get unloaded instead of being set to slideshow.

    {
        LL_PROFILE_ZONE_NAMED_CATEGORY_MEDIA("media misc"); //LL_RECORD_BLOCK_TIME(FTM_MEDIA_MISC);
        for(; iter != end; iter++)
        {
            LLViewerMediaImpl* pimpl = *iter;

            LLPluginClassMedia::EPriority new_priority = LLPluginClassMedia::PRIORITY_NORMAL;

            if(pimpl->isForcedUnloaded() || (impl_count_total >= mMaxInstances))
            {
                // Never load muted or failed impls.
                // Hard limit on the number of instances that will be loaded at one time
                new_priority = LLPluginClassMedia::PRIORITY_UNLOADED;
            }
            else if(!pimpl->getVisible())
            {
                new_priority = LLPluginClassMedia::PRIORITY_HIDDEN;
            }
            else if(pimpl->hasFocus())
            {
                new_priority = LLPluginClassMedia::PRIORITY_HIGH;
                impl_count_interest_normal++;   // count this against the count of "normal" instances for priority purposes
            }
            else if(pimpl->getUsedInUI())
            {
                new_priority = LLPluginClassMedia::PRIORITY_NORMAL;
                impl_count_interest_normal++;
            }
            else if(pimpl->isParcelMedia())
            {
                new_priority = LLPluginClassMedia::PRIORITY_NORMAL;
                impl_count_interest_normal++;
            }
            else
            {
                // Look at interest and CPU usage for instances that aren't in any of the above states.

                // Heuristic -- if the media texture's approximate screen area is less than 1/4 of the native area of the texture,
                // turn it down to low instead of normal.  This may downsample for plugins that support it.
                bool media_is_small = false;
                F64 approximate_interest = pimpl->getApproximateTextureInterest();
                if(approximate_interest == 0.0f)
                {
                    // this media has no current size, which probably means it's not loaded.
                    media_is_small = true;
                }
                else if(pimpl->getInterest() < (approximate_interest / 4))
                {
                    media_is_small = true;
                }

                if(pimpl->getInterest() == 0.0f && pimpl->getProximityDistance() > max_media_range_squared)
                {
                    // Completely invisible AND genuinely out of range -- hide
                    // it outright. If it's only out of the view frustum (or
                    // occluded) while still within range, fall through to the
                    // normal/low/slideshow competition below instead: that
                    // logic already falls back to proximityDistance-based
                    // sorting for zero-interest ties (see priorityComparitor()),
                    // so the closest still-in-range media wins a reduced tier
                    // rather than being torn down -- keeping media (e.g. a
                    // playing video) alive and resuming instantly when the
                    // camera looks back, instead of reloading from scratch
                    // every time it leaves frame.
                    new_priority = LLPluginClassMedia::PRIORITY_HIDDEN;
                }
                else if(check_cpu_usage && (total_cpu > max_cpu))
                {
                    // Higher priority plugins have already used up the CPU budget.  Set remaining ones to slideshow priority.
                    new_priority = LLPluginClassMedia::PRIORITY_SLIDESHOW;
                }
                else if((impl_count_interest_normal < (int)max_normal) && !media_is_small)
                {
                    // Up to max_normal inworld get normal priority
                    new_priority = LLPluginClassMedia::PRIORITY_NORMAL;
                    impl_count_interest_normal++;
                }
                else if (impl_count_interest_low + impl_count_interest_normal < (int)max_low + (int)max_normal)
                {
                    // The next max_low inworld get turned down
                    new_priority = LLPluginClassMedia::PRIORITY_LOW;
                    impl_count_interest_low++;

                    // Set the low priority size for downsampling to approximately the size the texture is displayed at.
                    {
                        F32 approximate_interest_dimension = (F32) sqrt(pimpl->getInterest());

                        pimpl->setLowPrioritySizeLimit(ll_round(approximate_interest_dimension));
                    }
                }
                else
                {
                    // Any additional impls (up to max_instances) get very infrequent time
                    new_priority = LLPluginClassMedia::PRIORITY_SLIDESHOW;
                }
            }

            // An embedded-browser impl this pass is about to unload outright
            // (see wouldUnloadEmbeddedBrowserMedia()'s own comment) holds no
            // real resource by the time this frame's setPriority() call
            // below returns -- despite new_priority itself still reading
            // SLIDESHOW/HIDDEN rather than UNLOADED, it must not keep
            // occupying a counted slot, or the cap can never actually free
            // up once every slot has ever been touched by "closest N" churn.
            bool counts_toward_instance_cap = (new_priority != LLPluginClassMedia::PRIORITY_UNLOADED);
            if (counts_toward_instance_cap && pimpl->isUsingEmbeddedBrowser() && !pimpl->getUsedInUI()
                && !pimpl->isParcelMedia() && wouldUnloadEmbeddedBrowserMedia(new_priority))
            {
                counts_toward_instance_cap = false;
            }

            if(!pimpl->getUsedInUI() && counts_toward_instance_cap)
            {
                // This is a loadable inworld impl -- the last one in the list in this class defines the lowest loadable interest.
                lowest_interest_loadable = pimpl;

                impl_count_total++;
            }

            // Overrides if the window is minimized or we lost focus (taking care
            // not to accidentally "raise" the priority either)
            if (!gViewerWindow->getActive() /* viewer window minimized? */
                && new_priority > LLPluginClassMedia::PRIORITY_HIDDEN)
            {
                new_priority = LLPluginClassMedia::PRIORITY_HIDDEN;
            }
            else if (!gFocusMgr.getAppHasFocus() /* viewer window lost focus? */
                     && new_priority > LLPluginClassMedia::PRIORITY_LOW)
            {
                new_priority = LLPluginClassMedia::PRIORITY_LOW;
            }

            if(!inworld_media_enabled)
            {
                // If inworld media is locked out, force all inworld media to stay unloaded.
                if(!pimpl->getUsedInUI())
                {
                    new_priority = LLPluginClassMedia::PRIORITY_UNLOADED;
                }
            }
            // update the audio stream here as well
            static bool restore_parcel_audio = false;
            if( !inworld_audio_enabled)
            {
                if(LLViewerMedia::isParcelAudioPlaying() && gAudiop && LLViewerMedia::hasParcelAudio())
                {
                    LLViewerAudio::getInstance()->stopInternetStreamWithAutoFade();
                    restore_parcel_audio = true;
                }
            }
            else
            {
                static LLCachedControl<bool> auto_play(gSavedSettings, "MediaTentativeAutoPlay", true);
                if(gAudiop && LLViewerMedia::hasParcelAudio() && restore_parcel_audio && auto_play())
                {
                    LLViewerAudio::getInstance()->startInternetStreamWithAutoFade(LLViewerMedia::getParcelAudioURL());
                    restore_parcel_audio = false;
                }
            }

            pimpl->setPriority(new_priority);

            if(pimpl->getUsedInUI())
            {
                // Any impls used in the UI should not be in the proximity list.
                pimpl->mProximity = -1;
            }
            else
            {
                proximity_order.push_back(pimpl);
            }

            total_cpu += pimpl->getCPUUsage();

            // hasMedia() alone is false for embedded-browser media (only reflects the
            // legacy mMediaSource pointer) -- same workaround already used at other
            // call sites in this file. Without it, the status bar's play/pause icon
            // never saw embedded-browser-backed prim media as "showing" or "playing"
            // at all, so it stayed stuck on "not playing".
            const bool pimpl_has_media = pimpl->hasMedia() || pimpl->isUsingEmbeddedBrowser();
            if (!pimpl->getUsedInUI() && pimpl_has_media)
            {
                mAnyMediaShowing = true;
            }

            if (!pimpl->getUsedInUI() && pimpl_has_media && (pimpl->isMediaPlaying() || !pimpl->isMediaTimeBased()))
            {
                // consider visible non-timebased media as playing
                mAnyMediaPlaying = true;
            }

        }
    }

    // Re-calculate this every time.
    sLowestLoadableImplInterest = 0.0f;

    // Only do this calculation if we've hit the impl count limit -- up until that point we always need to load media data.
    if(lowest_interest_loadable && (impl_count_total >= mMaxInstances))
    {
        // Get the interest value of this impl's object for use by isInterestingEnough
        LLVOVolume *object = lowest_interest_loadable->getSomeObject();
        if(object)
        {
            // NOTE: Don't use getMediaInterest() here.  We want the pixel area, not the total media interest,
            //      so that we match up with the calculation done in LLMediaDataClient.
            sLowestLoadableImplInterest = object->getPixelArea();
        }
    }

    static LLCachedControl<bool> perf_debug(gSavedSettings, "MediaPerformanceManagerDebug", false);
    if(perf_debug())
    {
        // Give impls the same ordering as the priority list
        // they're already in the right order for this.
    }
    else
    {
        LL_PROFILE_ZONE_NAMED_CATEGORY_MEDIA("media sort2"); // LL_RECORD_BLOCK_TIME(FTM_MEDIA_SORT2);
        // Use a distance-based sort for proximity values.
        std::stable_sort(proximity_order.begin(), proximity_order.end(), proximity_comparitor);
    }

    // Transfer the proximity order to the proximity fields in the objects.
    for(int i = 0; i < (int)proximity_order.size(); i++)
    {
        proximity_order[i]->mProximity = i;
    }

    LL_DEBUGS("PluginPriority") << "Total reported CPU usage is " << total_cpu << LL_ENDL;

}

//////////////////////////////////////////////////////////////////////////////////////////
bool LLViewerMedia::isAnyMediaShowing()
{
    return mAnyMediaShowing;
}

//////////////////////////////////////////////////////////////////////////////////////////
bool LLViewerMedia::isAnyMediaPlaying()
{
    return mAnyMediaPlaying;
}

//////////////////////////////////////////////////////////////////////////////////////////
void LLViewerMedia::setAllMediaEnabled(bool val)
{
    // Set "tentative" autoplay first.  We need to do this here or else
    // re-enabling won't start up the media below.
    gSavedSettings.setBOOL("MediaTentativeAutoPlay", val);

    // Then
    impl_list::iterator iter = sViewerMediaImplList.begin();
    impl_list::iterator end = sViewerMediaImplList.end();

    for(; iter != end; iter++)
    {
        LLViewerMediaImpl* pimpl = *iter;
        if (!pimpl->getUsedInUI())
        {
            pimpl->setDisabled(!val);
        }
    }

    // Also do Parcel Media and Parcel Audio
    if (val)
    {
        if (!LLViewerMedia::isParcelMediaPlaying() && LLViewerMedia::hasParcelMedia())
        {
            LLViewerParcelMedia::getInstance()->play(LLViewerParcelMgr::getInstance()->getAgentParcel());
        }

        static LLCachedControl<bool> audio_streaming_music(gSavedSettings, "AudioStreamingMusic", true);
        if (audio_streaming_music &&
            !LLViewerMedia::isParcelAudioPlaying() &&
            gAudiop &&
            LLViewerMedia::hasParcelAudio())
        {
            if (LLAudioEngine::AUDIO_PAUSED == gAudiop->isInternetStreamPlaying())
            {
                // 'false' means unpause
                gAudiop->pauseInternetStream(false);
            }
            else
            {
                LLViewerAudio::getInstance()->startInternetStreamWithAutoFade(LLViewerMedia::getParcelAudioURL());
            }
        }
    }
    else {
        // This actually unloads the impl, as opposed to "stop"ping the media
        LLViewerParcelMedia::getInstance()->stop();
        if (gAudiop)
        {
            LLViewerAudio::getInstance()->stopInternetStreamWithAutoFade();
        }
    }
}

//////////////////////////////////////////////////////////////////////////////////////////
void LLViewerMedia::setAllMediaPaused(bool val)
{
    // Set "tentative" autoplay first.  We need to do this here or else
    // re-enabling won't start up the media below.
    gSavedSettings.setBOOL("MediaTentativeAutoPlay", !val);

    // Then
    impl_list::iterator iter = sViewerMediaImplList.begin();
    impl_list::iterator end = sViewerMediaImplList.end();

    for (; iter != end; iter++)
    {
        LLViewerMediaImpl* pimpl = *iter;
        if (!pimpl->getUsedInUI())
        {
            // upause/pause time based media, enable/disable any other
            if (!val)
            {
                pimpl->setDisabled(val);
                if (pimpl->isMediaTimeBased() && pimpl->isMediaPaused())
                {
                    pimpl->play();
                }
            }
            else if (pimpl->isMediaTimeBased() && pimpl->mMediaSource && (pimpl->isMediaPlaying() || pimpl->isMediaPaused()))
            {
                pimpl->pause();
            }
            else
            {
                pimpl->setDisabled(val);
            }
        }
    }

    LLParcel *agent_parcel = LLViewerParcelMgr::getInstance()->getAgentParcel();

    // Also do Parcel Media and Parcel Audio
    if (!val)
    {
        if (!LLViewerMedia::isParcelMediaPlaying() && LLViewerMedia::hasParcelMedia())
        {
            LLViewerParcelMedia::getInstance()->play(agent_parcel);
        }

        static LLCachedControl<bool> audio_streaming_music(gSavedSettings, "AudioStreamingMusic", true);
        if (audio_streaming_music &&
            !LLViewerMedia::isParcelAudioPlaying() &&
            gAudiop &&
            LLViewerMedia::hasParcelAudio())
        {
            if (LLAudioEngine::AUDIO_PAUSED == gAudiop->isInternetStreamPlaying())
            {
                // 'false' means unpause
                gAudiop->pauseInternetStream(false);
            }
            else
            {
                LLViewerAudio::getInstance()->startInternetStreamWithAutoFade(LLViewerMedia::getParcelAudioURL());
            }
        }
    }
    else {
        // This actually unloads the impl, as opposed to "stop"ping the media
        LLViewerParcelMedia::getInstance()->stop();
        if (gAudiop)
        {
            LLViewerAudio::getInstance()->stopInternetStreamWithAutoFade();
        }
    }

    // remove play choice for current parcel
    if (agent_parcel && gAgent.getRegion())
    {
        LLViewerParcelAskPlay::getInstance()->resetSetting(gAgent.getRegion()->getRegionID(), agent_parcel->getLocalID());
    }
}

//////////////////////////////////////////////////////////////////////////////////////////
bool LLViewerMedia::isParcelMediaPlaying()
{
    viewer_media_t media = LLViewerParcelMedia::getInstance()->getParcelMedia();
    // hasMedia() alone is false for embedded-browser media (it only reflects the
    // legacy mMediaSource pointer) -- same already-established workaround used at
    // many other call sites in this file/llmediactrl.cpp/llpanelnearbymedia.cpp.
    // Without this, the status bar's play/pause icon never reflected embedded-
    // browser-backed parcel media actually playing, so it stayed stuck showing
    // "not playing" and the toggle button never did anything but repeatedly stop.
    return (LLViewerMedia::hasParcelMedia() && media && (media->hasMedia() || media->isUsingEmbeddedBrowser()));
}

/////////////////////////////////////////////////////////////////////////////////////////
bool LLViewerMedia::isParcelAudioPlaying()
{
    return (LLViewerMedia::hasParcelAudio() && gAudiop && LLAudioEngine::AUDIO_PLAYING == gAudiop->isInternetStreamPlaying());
}

/////////////////////////////////////////////////////////////////////////////////////////
// static
void LLViewerMedia::authSubmitCallback(const LLSD& notification, const LLSD& response)
{
    LLViewerMedia::getInstance()->onAuthSubmit(notification, response);
}

void LLViewerMedia::onAuthSubmit(const LLSD& notification, const LLSD& response)
{
    LLViewerMediaImpl *impl = LLViewerMedia::getMediaImplFromTextureID(notification["payload"]["media_id"]);
    if(impl)
    {
        if (impl->mUseEmbeddedBrowser)
        {
            LLEmbeddedBrowser::getInstance()->respondToAuthRequest(impl->mEmbeddedBrowserId, impl->mEmbeddedAuthRequestId,
                                                                    response["ok"], response["username"], response["password"]);
            // Resolved -- see focus()'s own comment on why a stale id here
            // would be a problem for a later look-away on this same impl.
            impl->mEmbeddedAuthRequestId = 0;
            impl->mEmbeddedAuthNotificationId.setNull();
            return;
        }

        LLPluginClassMedia* media = impl->getMediaPlugin();
        if(media)
        {
            if (response["ok"])
            {
                media->sendAuthResponse(true, response["username"], response["password"]);
            }
            else
            {
                media->sendAuthResponse(false, "", "");
            }
        }
    }
}

/////////////////////////////////////////////////////////////////////////////////////////
void LLViewerMedia::clearAllCookies()
{
    // Clear all cookies for all plugins
    impl_list::iterator iter = sViewerMediaImplList.begin();
    impl_list::iterator end = sViewerMediaImplList.end();
    for (; iter != end; iter++)
    {
        LLViewerMediaImpl* pimpl = *iter;
        if(pimpl->mMediaSource)
        {
            pimpl->mMediaSource->clear_cookies();
        }
    }

    // The loop above only ever reaches the legacy plugin path (mMediaSource) --
    // meaningless once embedded-browser handles everything, since cookies live
    // in SLCefProducer's own cookie store, not in any per-impl object here.
    // One broadcast covers every tab (cookies are a single shared store, not
    // per-tab -- see LLEmbeddedBrowser::clearBrowsingData()'s own comment).
    if (gSavedSettings.getBOOL("UseEmbeddedBrowser"))
    {
        LLEmbeddedBrowser::getInstance()->clearBrowsingData();
    }
}

/////////////////////////////////////////////////////////////////////////////////////////
void LLViewerMedia::clearAllCaches()
{
    // Clear all plugins' caches
    impl_list::iterator iter = sViewerMediaImplList.begin();
    impl_list::iterator end = sViewerMediaImplList.end();
    for (; iter != end; iter++)
    {
        LLViewerMediaImpl* pimpl = *iter;
        pimpl->clearCache();
    }
}

/////////////////////////////////////////////////////////////////////////////////////////
void LLViewerMedia::setCookiesEnabled(bool enabled)
{
    // Set the "cookies enabled" flag for all loaded plugins
    impl_list::iterator iter = sViewerMediaImplList.begin();
    impl_list::iterator end = sViewerMediaImplList.end();
    for (; iter != end; iter++)
    {
        LLViewerMediaImpl* pimpl = *iter;
        if(pimpl->mMediaSource)
        {
            pimpl->mMediaSource->cookies_enabled(enabled);
        }
    }
}

/////////////////////////////////////////////////////////////////////////////////////////
void LLViewerMedia::setProxyConfig(bool enable, const std::string &host, int port)
{
    // Set the proxy config for all loaded plugins
    impl_list::iterator iter = sViewerMediaImplList.begin();
    impl_list::iterator end = sViewerMediaImplList.end();
    for (; iter != end; iter++)
    {
        LLViewerMediaImpl* pimpl = *iter;
        if(pimpl->mMediaSource)
        {
            pimpl->mMediaSource->proxy_setup(enable, host, port);
        }
    }
}

/////////////////////////////////////////////////////////////////////////////////////////
LLSD LLViewerMedia::getHeaders()
{
    LLSD headers = LLSD::emptyMap();
    headers[HTTP_OUT_HEADER_ACCEPT] = "*/*";
    // *TODO: Should this be 'application/llsd+xml' ?
    // *TODO: Should this even be set at all?   This header is only not overridden in 'GET' methods.
    headers[HTTP_OUT_HEADER_CONTENT_TYPE] = HTTP_CONTENT_XML;
    headers[HTTP_OUT_HEADER_COOKIE] = mOpenIDCookie;
    headers[HTTP_OUT_HEADER_USER_AGENT] = getCurrentUserAgent();

    return headers;
}

 /////////////////////////////////////////////////////////////////////////////////////////
bool LLViewerMedia::parseRawCookie(const std::string raw_cookie, std::string& name, std::string& value, std::string& path, bool& httponly, bool& secure)
{
    std::size_t name_pos = raw_cookie.find_first_of("=");
    if (name_pos != std::string::npos)
    {
        name = raw_cookie.substr(0, name_pos);
        std::size_t value_pos = raw_cookie.find_first_of(";", name_pos);
        if (value_pos != std::string::npos)
        {
            value = raw_cookie.substr(name_pos + 1, value_pos - name_pos - 1);
            path = "/"; // assume root path for now

            httponly = true;    // hard coded for now
            secure = true;

            return true;
        }
    }

    return false;
}

/////////////////////////////////////////////////////////////////////////////////////////
LLCore::HttpHeaders::ptr_t LLViewerMedia::getHttpHeaders()
{
    LLCore::HttpHeaders::ptr_t headers = std::make_shared<LLCore::HttpHeaders>();

    headers->append(HTTP_OUT_HEADER_ACCEPT, "*/*");
    headers->append(HTTP_OUT_HEADER_CONTENT_TYPE, HTTP_CONTENT_XML);
    headers->append(HTTP_OUT_HEADER_COOKIE, mOpenIDCookie);
    headers->append(HTTP_OUT_HEADER_USER_AGENT, getCurrentUserAgent());

    return headers;
}

bool LLViewerMedia::getOpenIDCookie(LLMediaCtrl* media_instance) const
{
    if (mOpenIDCookie.empty())
    {
        return false;
    }

    std::string authority = mOpenIDURL.mAuthority;
    std::string::size_type hostStart = authority.find('@');
    if (hostStart == std::string::npos)
    {
        // no username/password
        hostStart = 0;
    }
    else
    {
        // Hostname starts after the @.
        // (If the hostname part is empty, this may put host_start at the end of the string.  In that case, it will end up passing through an empty hostname, which is correct.)
        ++hostStart;
    }
    std::string::size_type hostEnd = authority.rfind(':');
    if ((hostEnd == std::string::npos) || (hostEnd < hostStart))
    {
        // no port
        hostEnd = authority.size();
    }

    std::string cookie_host = authority.substr(hostStart, hostEnd - hostStart);
    std::string cookie_name = "";
    std::string cookie_value = "";
    std::string cookie_path = "";
    bool httponly = true;
    bool secure = true;
    if (!parseRawCookie(mOpenIDCookie, cookie_name, cookie_value, cookie_path, httponly, secure))
    {
        return false;
    }
    std::string cefUrl(std::string(mOpenIDURL.mURI) + "://" + std::string(mOpenIDURL.mAuthority));
    if (media_instance && media_instance->getMediaPlugin())
    {
        media_instance->getMediaPlugin()->setCookie(cefUrl, cookie_name, cookie_value, cookie_host,
            cookie_path, httponly, secure);

        media_instance->getMediaPlugin()->storeOpenIDCookie(cefUrl, cookie_name, cookie_value,
            cookie_host, cookie_path, httponly, secure);
    }
    return true;
}

/////////////////////////////////////////////////////////////////////////////////////////
void LLViewerMedia::setOpenIDCookie(const std::string& url)
{
    if(!gNonInteractive && !mOpenIDCookie.empty())
    {
        std::string profileUrl = getProfileURL("");

        LLCoros::instance().launch("LLViewerMedia::getOpenIDCookieCoro",
            boost::bind(&LLViewerMedia::getOpenIDCookieCoro, profileUrl));
    }
}

//static
void LLViewerMedia::getOpenIDCookieCoro(std::string url)
{
    LLCore::HttpRequest::policy_t httpPolicy(LLCore::HttpRequest::DEFAULT_POLICY_ID);
    LLCoreHttpUtil::HttpCoroutineAdapter::ptr_t
        httpAdapter = std::make_shared<LLCoreHttpUtil::HttpCoroutineAdapter>("getOpenIDCookieCoro", httpPolicy);
    LLCore::HttpRequest::ptr_t httpRequest = std::make_shared<LLCore::HttpRequest>();
    LLCore::HttpOptions::ptr_t httpOpts = std::make_shared<LLCore::HttpOptions>();
    LLCore::HttpHeaders::ptr_t httpHeaders = std::make_shared<LLCore::HttpHeaders>();

    httpOpts->setFollowRedirects(true);
    httpOpts->setWantHeaders(true);
    httpOpts->setSSLVerifyPeer(false); // viewer's cert bundle doesn't appear to agree with web certs from "https://my.secondlife.com/"

    LLURL hostUrl(url.c_str());
    std::string hostAuth = hostUrl.getAuthority();

    // *TODO: Expand LLURL to split and extract this information better.
    // The structure of a URL is well defined and needing to retrieve parts of it are common.
    // original comment:
    // The LLURL can give me the 'authority', which is of the form: [username[:password]@]hostname[:port]
    // We want just the hostname for the cookie code, but LLURL doesn't seem to have a way to extract that.
    // We therefore do it here.
    std::string authority = getInstance()->mOpenIDURL.mAuthority;
    std::string::size_type hostStart = authority.find('@');
    if (hostStart == std::string::npos)
    {   // no username/password
        hostStart = 0;
    }
    else
    {   // Hostname starts after the @.
            // Hostname starts after the @.
        // (If the hostname part is empty, this may put host_start at the end of the string.  In that case, it will end up passing through an empty hostname, which is correct.)
        ++hostStart;
    }
    std::string::size_type hostEnd = authority.rfind(':');
    if ((hostEnd == std::string::npos) || (hostEnd < hostStart))
    {   // no port
        hostEnd = authority.size();
    }

    if (url.length())
    {
        LLAppViewer::instance()->postToMainCoro([=]()
            {
                std::string cookie_host = authority.substr(hostStart, hostEnd - hostStart);
                std::string cookie_name = "";
                std::string cookie_value = "";
                std::string cookie_path = "";
                bool httponly = true;
                bool secure = true;

                LLViewerMedia* inst = getInstance();
                if (parseRawCookie(inst->mOpenIDCookie, cookie_name, cookie_value, cookie_path, httponly, secure))
                {
                    // MAINT-5711 - inexplicably, the CEF setCookie function will no longer set the cookie if the
                    // url and domain are not the same. This used to be my.sl.com and id.sl.com respectively and worked.
                    // For now, we use the URL for the OpenID POST request since it will have the same authority
                    // as the domain field.
                    // (Feels like there must be a less dirty way to construct a URL from component LLURL parts)
                    // MAINT-6392 - Rider: Do not change, however, the original URI requested, since it is used further
                    // down.
                    std::string cefUrl(std::string(inst->mOpenIDURL.mURI) + "://" + std::string(inst->mOpenIDURL.mAuthority));

                    // list of floater names and webbrowser therein to set the cookie that arrived via login into
                    struct MediaCookieInstance {
                        std::string floater_name;
                        std::string browser_name;
                    };
                    struct MediaCookieInstance media_cookie_instances[] = {
                        {"search", "webbrowser" },
                        {"marketplace", "webbrowser" },
                        {"destinations", "destination_guide_contents" },
                    };
                    for (MediaCookieInstance mci : media_cookie_instances)
                    {
                        LLFloater *floaterp = LLFloaterReg::findInstance(mci.floater_name);
                        if (floaterp)
                        {
                            LLMediaCtrl* media_instance = floaterp->getChild<LLMediaCtrl>(mci.browser_name);
                            if (media_instance && media_instance->getMediaPlugin())
                            {
                                media_instance->getMediaPlugin()->setCookie(cefUrl, cookie_name, cookie_value, cookie_host,
                                    cookie_path, httponly, secure);

                                media_instance->getMediaPlugin()->storeOpenIDCookie(cefUrl, cookie_name, cookie_value,
                                    cookie_host, cookie_path, httponly, secure);
                            }
                        }
                    }

                    // Embedded-browser equivalent of the legacy per-instance
                    // injectOpenIDCookie() mechanism above: unlike the legacy plugin's one-
                    // isolated-cache-per-process model, every embedded-browser tab within a
                    // context already shares one cookie store (see llCefBrowserManagerImpl's
                    // UI/prim CefRequestContext split), so setting it once here covers every
                    // current and future tab in that context -- no per-instance loop needed.
                    //
                    // ==========================================================================
                    // POLICY SWITCH: whether prim/in-world media also gets the OpenID login
                    // cookie. Isolating it to 2D floater/UI media only (kShareOpenIDCookieWithPrimMedia
                    // = false) is the more secure default -- prim content may be controlled by an
                    // untrusted third party -- but some users/creators rely on the legacy
                    // Viewer's behavior (which shares it with everything) for content that
                    // expects the logged-in user's identity. Flip this one line to change policy
                    // viewer-wide; no other code needs to change.
                    static const bool kShareOpenIDCookieWithPrimMedia = true;
                    // ==========================================================================

                    LLEmbeddedBrowser::getInstance()->setOpenIDCookie(cefUrl, cookie_name, cookie_value,
                        cookie_host, cookie_path, httponly, secure, kShareOpenIDCookieWithPrimMedia);

                    // Force a real reload of these same identity-bearing floaters (search/
                    // marketplace/destinations), now that the fresh OpenID cookie above has
                    // actually been set -- must come strictly after that call, not before:
                    // an earlier version of this reload ran before setOpenIDCookie() and
                    // intermittently reloaded against the *old* cookie state, producing an
                    // "Invalid authorization" page that a further manual reload didn't fix
                    // either (the floater had already settled on that error page; nothing
                    // after this point asks it to try again). They're eagerly preloaded at
                    // Viewer startup, before login (let alone this cookie-set sequence) ever
                    // runs -- confirmed live via SLCefProducer's own log, which shows all
                    // three navigating within the first second of the producer starting,
                    // tens of seconds before this point -- so without a forced reload here,
                    // each one just keeps showing whatever it rendered back then (a previous
                    // account's identity on a persistent profile, or nothing authenticated at
                    // all on a brand new one) forever; e.g. LLFloaterMarketplace::
                    // openMarketplace() only calls its own navigateTo() when the URL string
                    // changed, which it hasn't.
                    for (MediaCookieInstance mci : media_cookie_instances)
                    {
                        LLFloater *floaterp = LLFloaterReg::findInstance(mci.floater_name);
                        if (!floaterp)
                        {
                            continue;
                        }
                        LLMediaCtrl* media_instance = floaterp->getChild<LLMediaCtrl>(mci.browser_name);
                        if (!media_instance)
                        {
                            continue;
                        }
                        std::string current_url = media_instance->getCurrentNavUrl();
                        if (current_url.empty())
                        {
                            continue;
                        }
                        // unloadMediaSource() first, not just navigateTo(): this floater's
                        // existing media source was created against the producer that was
                        // running before login (and, since restartCefProducerForAccount(),
                        // has since been killed and replaced) -- its tab may still be
                        // mid-reconnect to the new producer when this runs, racing a plain
                        // navigateTo() on it. Dropping the media source outright and letting
                        // navigateTo()'s own ensureMediaSourceExists() build a brand new one
                        // guarantees a fresh connection to whichever producer is live right
                        // now, with no dependency on that reconnect's own timing.
                        media_instance->unloadMediaSource();
                        media_instance->navigateTo(current_url);
                    }
                }
            });
    }

    LLViewerMedia* inst = getInstance();

    // Note: Rider: MAINT-6392 - Some viewer code requires access to the my.sl.com openid cookie for such
    // actions as posting snapshots to the feed.  This is handled through HTTPCore rather than CEF and so
    // we must learn to SHARE the cookies.

    // Do a web profile get so we can store the cookie
    httpHeaders->append(HTTP_OUT_HEADER_ACCEPT, "*/*");
    httpHeaders->append(HTTP_OUT_HEADER_COOKIE, inst->mOpenIDCookie);
    httpHeaders->append(HTTP_OUT_HEADER_USER_AGENT, inst->getCurrentUserAgent());

    LL_DEBUGS("MediaAuth") << "Requesting " << url << LL_ENDL;
    LL_DEBUGS("MediaAuth") << "sOpenIDCookie = [" << inst->mOpenIDCookie << "]" << LL_ENDL;

    LLSD result = httpAdapter->getRawAndSuspend(httpRequest, url, httpOpts, httpHeaders);

    LLSD httpResults = result[LLCoreHttpUtil::HttpCoroutineAdapter::HTTP_RESULTS];
    LLCore::HttpStatus status = LLCoreHttpUtil::HttpCoroutineAdapter::getStatusFromLLSD(httpResults);

    if (!status)
    {
        LL_WARNS("MediaAuth") << "Error getting web profile." << LL_ENDL;
        return;
    }

    LLSD resultHeaders = httpResults[LLCoreHttpUtil::HttpCoroutineAdapter::HTTP_RESULTS_HEADERS];
    if (!resultHeaders.has(HTTP_IN_HEADER_SET_COOKIE))
    {
        LL_WARNS("MediaAuth") << "No cookie in response." << LL_ENDL;
        return;
    }

    const std::string& cookie = resultHeaders[HTTP_IN_HEADER_SET_COOKIE].asStringRef();
    LL_DEBUGS("MediaAuth") << "cookie = " << cookie << LL_ENDL;

    // Set cookie for snapshot publishing.
    std::string authCookie = cookie.substr(0, cookie.find(";")); // strip path
    LLWebProfile::setAuthCookie(authCookie);
}

/////////////////////////////////////////////////////////////////////////////////////////
void LLViewerMedia::openIDSetup(const std::string &openidUrl, const std::string &openidToken)
{
    LL_DEBUGS("MediaAuth") << "url = \"" << openidUrl << "\", token = \"" << openidToken << "\"" << LL_ENDL;

    LLCoros::instance().launch("LLViewerMedia::openIDSetupCoro",
        boost::bind(&LLViewerMedia::openIDSetupCoro, openidUrl, openidToken));
}

void LLViewerMedia::openIDSetupCoro(std::string openidUrl, std::string openidToken)
{
    LLCore::HttpRequest::policy_t httpPolicy(LLCore::HttpRequest::DEFAULT_POLICY_ID);
    LLCoreHttpUtil::HttpCoroutineAdapter::ptr_t
        httpAdapter = std::make_shared<LLCoreHttpUtil::HttpCoroutineAdapter>("openIDSetupCoro", httpPolicy);
    LLCore::HttpRequest::ptr_t httpRequest = std::make_shared<LLCore::HttpRequest>();
    LLCore::HttpOptions::ptr_t httpOpts = std::make_shared<LLCore::HttpOptions>();
    LLCore::HttpHeaders::ptr_t httpHeaders = std::make_shared<LLCore::HttpHeaders>();

    httpOpts->setWantHeaders(true);

    // post the token to the url
    // the responder will need to extract the cookie(s).
    // Save the OpenID URL for later -- we may need the host when adding the cookie.
    getInstance()->mOpenIDURL.init(openidUrl.c_str());

    // We shouldn't ever do this twice, but just in case this code gets repurposed later, clear existing cookies.
    getInstance()->mOpenIDCookie.clear();

    httpHeaders->append(HTTP_OUT_HEADER_ACCEPT, "*/*");
    httpHeaders->append(HTTP_OUT_HEADER_CONTENT_TYPE, "application/x-www-form-urlencoded");

    LLCore::BufferArray::ptr_t rawbody(new LLCore::BufferArray);
    LLCore::BufferArrayStream bas(rawbody.get());

    bas << std::noskipws << openidToken;

    LLSD result = httpAdapter->postRawAndSuspend(httpRequest, openidUrl, rawbody, httpOpts, httpHeaders);

    LLSD httpResults = result[LLCoreHttpUtil::HttpCoroutineAdapter::HTTP_RESULTS];
    LLCore::HttpStatus status = LLCoreHttpUtil::HttpCoroutineAdapter::getStatusFromLLSD(httpResults);

    if (!status)
    {
        LL_WARNS("MediaAuth") << "Error getting Open ID cookie" << LL_ENDL;
        return;
    }

    LLSD resultHeaders = httpResults[LLCoreHttpUtil::HttpCoroutineAdapter::HTTP_RESULTS_HEADERS];
    if (!resultHeaders.has(HTTP_IN_HEADER_SET_COOKIE))
    {
        LL_WARNS("MediaAuth") << "No cookie in response." << LL_ENDL;
        return;
    }

    // We don't care about the content of the response, only the Set-Cookie header.
    const std::string& cookie = resultHeaders[HTTP_IN_HEADER_SET_COOKIE].asString();

    // *TODO: What about bad status codes?  Does this destroy previous cookies?
    LLViewerMedia::getInstance()->openIDCookieResponse(openidUrl, cookie);
    LL_DEBUGS("MediaAuth") << "OpenID cookie set." << LL_ENDL;

}

/////////////////////////////////////////////////////////////////////////////////////////
void LLViewerMedia::openIDCookieResponse(const std::string& url, const std::string &cookie)
{
    LL_DEBUGS("MediaAuth") << "Cookie received: \"" << cookie << "\"" << LL_ENDL;

    mOpenIDCookie += cookie;

    setOpenIDCookie(url);
}

/////////////////////////////////////////////////////////////////////////////////////////
void LLViewerMedia::proxyWindowOpened(const std::string &target, const std::string &uuid)
{
    if(uuid.empty())
        return;

    for (impl_list::iterator iter = sViewerMediaImplList.begin(); iter != sViewerMediaImplList.end(); iter++)
    {
        if((*iter)->mMediaSource && (*iter)->mMediaSource->pluginSupportsMediaBrowser())
        {
            (*iter)->mMediaSource->proxyWindowOpened(target, uuid);
        }
    }
}

/////////////////////////////////////////////////////////////////////////////////////////
void LLViewerMedia::proxyWindowClosed(const std::string &uuid)
{
    if(uuid.empty())
        return;

    for (impl_list::iterator iter = sViewerMediaImplList.begin(); iter != sViewerMediaImplList.end(); iter++)
    {
        if((*iter)->mMediaSource && (*iter)->mMediaSource->pluginSupportsMediaBrowser())
        {
            (*iter)->mMediaSource->proxyWindowClosed(uuid);
        }
    }
}

/////////////////////////////////////////////////////////////////////////////////////////
void LLViewerMedia::createSpareBrowserMediaSource()
{
    // If we don't have a spare browser media source, create one.
    // However, if PluginAttachDebuggerToPlugins is set then don't spawn a spare
    // SLPlugin process in order to not be confused by an unrelated gdb terminal
    // popping up at the moment we start a media plugin.
    if (!mSpareBrowserMediaSource && !gSavedSettings.getBOOL("PluginAttachDebuggerToPlugins"))
    {
        // The null owner will keep the browser plugin from fully initializing
        // (specifically, it keeps LLPluginClassMedia from negotiating a size change,
        // which keeps MediaPluginWebkit::initBrowserWindow from doing anything until we have some necessary data, like the background color)
        mSpareBrowserMediaSource = LLViewerMediaImpl::newSourceFromMediaType(HTTP_CONTENT_TEXT_HTML, NULL, 0, 0, 1.0);
    }
}

/////////////////////////////////////////////////////////////////////////////////////////
LLPluginClassMedia* LLViewerMedia::getSpareBrowserMediaSource()
{
    LLPluginClassMedia* result = mSpareBrowserMediaSource;
    mSpareBrowserMediaSource = NULL;
    return result;
};

bool LLViewerMedia::hasInWorldMedia()
{
    impl_list::iterator iter = sViewerMediaImplList.begin();
    impl_list::iterator end = sViewerMediaImplList.end();
    // This should be quick, because there should be very few non-in-world-media impls
    for (; iter != end; iter++)
    {
        LLViewerMediaImpl* pimpl = *iter;
        if (!pimpl->getUsedInUI() && !pimpl->isParcelMedia())
        {
            // Found an in-world media impl
            return true;
        }
    }
    return false;
}

//////////////////////////////////////////////////////////////////////////////////////////
bool LLViewerMedia::hasParcelMedia()
{
    return !LLViewerParcelMedia::getInstance()->getURL().empty();
}

//////////////////////////////////////////////////////////////////////////////////////////
bool LLViewerMedia::hasParcelAudio()
{
    return !LLViewerMedia::getParcelAudioURL().empty();
}

//////////////////////////////////////////////////////////////////////////////////////////
std::string LLViewerMedia::getParcelAudioURL()
{
    return LLViewerParcelMgr::getInstance()->getAgentParcel()->getMusicURL();
}

//////////////////////////////////////////////////////////////////////////////////////////
void LLViewerMedia::onTeleportFinished()
{
    // On teleport, clear this setting (i.e. set it to true)
    gSavedSettings.setBOOL("MediaTentativeAutoPlay", true);

    LLViewerMediaImpl::sMimeTypesFailed.clear();
}

//////////////////////////////////////////////////////////////////////////////////////////
void LLViewerMedia::setOnlyAudibleMediaTextureID(const LLUUID& texture_id)
{
    sOnlyAudibleTextureID = texture_id;
    sForceUpdate = true;
}

std::vector<std::string> LLViewerMediaImpl::sMimeTypesFailed;
//////////////////////////////////////////////////////////////////////////////////////////
// LLViewerMediaImpl
//////////////////////////////////////////////////////////////////////////////////////////
LLViewerMediaImpl::LLViewerMediaImpl(     const LLUUID& texture_id,
                                          S32 media_width,
                                          S32 media_height,
                                          U8 media_auto_scale,
                                          U8 media_loop)
:
    mMediaSource( NULL ),
    mMovieImageHasMips(false),
    mMediaWidth(media_width),
    mMediaHeight(media_height),
    mMediaAutoScale(media_auto_scale),
    mMediaLoop(media_loop),
    mNeedsNewTexture(true),
    mTextureUsedWidth(0),
    mTextureUsedHeight(0),
    mSuspendUpdates(false),
    mVisible(true),
    mLastSetCursor( UI_CURSOR_ARROW ),
    mMediaNavState( MEDIANAVSTATE_NONE ),
    mInterest(0.0f),
    mUsedInUI(false),
    mHasFocus(false),
    mPriority(LLPluginClassMedia::PRIORITY_UNLOADED),
    mNavigateRediscoverType(false),
    mNavigateServerRequest(false),
    mMediaSourceFailed(false),
    mRequestedVolume(1.0f),
    mPreviousVolume(1.0f),
    mIsMuted(false),
    mNeedsMuteCheck(false),
    mPreviousMediaState(MEDIA_NONE),
    mPreviousMediaTime(0.0f),
    mIsDisabled(false),
    mIsParcelMedia(false),
    mProximity(-1),
    mProximityDistance(0.0f),
    mMediaAutoPlay(false),
    mInNearbyMediaList(false),
    mClearCache(false),
    mBackgroundColor(LLColor4::white),
    mNavigateSuspended(false),
    mNavigateSuspendedDeferred(false),
    mIsUpdated(false),
    mTrustedBrowser(false),
    mZoomFactor(1.0),
    mCleanBrowser(false),
    mMimeProbe(),
    mCanceling(false)
{

    // Set up the mute list observer if it hasn't been set up already.
    if(!sViewerMediaMuteListObserverInitialized)
    {
        LLMuteList::getInstance()->addObserver(&sViewerMediaMuteListObserver);
        sViewerMediaMuteListObserverInitialized = true;
    }

    add_media_impl(this);

    setTextureID(texture_id);

    // connect this media_impl to the media texture, creating it if it doesn't exist.0
    // This is necessary because we need to be able to use getMaxVirtualSize() even if the media plugin is not loaded.
    // *TODO: Consider enabling mipmaps (they have been disabled for a long time). Likely has a significant performance impact for tiled/high texture repeat media. Mip generation in a shader may also be an option if necessary.
    LLViewerMediaTexture* media_tex = LLViewerTextureManager::getMediaTexture(mTextureId, USE_MIPMAPS);
    if(media_tex)
    {
        media_tex->setMediaImpl();
    }

    mMainQueue = LL::WorkQueue::getInstance("mainloop");
    mTexUpdateQueue = LL::WorkQueue::getInstance("LLImageGL"); // Share work queue with tex loader.
}

//////////////////////////////////////////////////////////////////////////////////////////
LLViewerMediaImpl::~LLViewerMediaImpl()
{
    destroyMediaSource();

    LLViewerMediaTexture::removeMediaImplFromTexture(mTextureId) ;

    setTextureID();
    remove_media_impl(this);
}

//////////////////////////////////////////////////////////////////////////////////////////
void LLViewerMediaImpl::emitEvent(LLPluginClassMedia* plugin, LLViewerMediaObserver::EMediaEvent event)
{
    // Broadcast to observers using the superclass version
    LLViewerMediaEventEmitter::emitEvent(plugin, event);

    // If this media is on one or more LLVOVolume objects, tell them about the event as well.
    std::list< LLVOVolume* >::iterator iter = mObjectList.begin() ;
    while(iter != mObjectList.end())
    {
        LLVOVolume *self = *iter;
        ++iter;
        self->mediaEvent(this, plugin, event);
    }
}

//////////////////////////////////////////////////////////////////////////////////////////
bool LLViewerMediaImpl::initializeMedia(const std::string& mime_type)
{
    bool mimeTypeChanged = (mMimeType != mime_type);
    bool pluginChanged = (LLMIMETypes::implType(mCurrentMimeType) != LLMIMETypes::implType(mime_type));

    if(!mMediaSource || pluginChanged)
    {
        // We don't have a plugin at all, or the new mime type is handled by a different plugin than the old mime type.
        (void)initializePlugin(mime_type);
    }
    else if(mimeTypeChanged)
    {
        // The same plugin should be able to handle the new media -- just update the stored mime type.
        mMimeType = mime_type;
    }

    return (mMediaSource != NULL);
}

//////////////////////////////////////////////////////////////////////////////////////////
static const S32 DEFAULT_EMBEDDED_BROWSER_WIDTH = 1024;
static const S32 DEFAULT_EMBEDDED_BROWSER_HEIGHT = 1024;

// In-world embedded-browser media that has been at low or slideshow priority for this
// long in a row is rendered at half size -- see updateEmbeddedBrowserHalfSize(). Pages
// smaller than EMBEDDED_BROWSER_HALF_SIZE_MIN in either dimension are left alone.
static const F64 EMBEDDED_BROWSER_HALF_SIZE_DELAY = 10.0;
static const S32 EMBEDDED_BROWSER_HALF_SIZE_MIN = 256;

// How close ("standing directly in front of it") and how centered in the camera's forward
// direction ("looking directly at it") in-world media must be to unconditionally exempt it
// from half size below, the same as focus/hover -- see isLookedAtDirectly(). This is
// independent of the mouse-driven hover-pick (LLViewerMediaFocus's hover target): that
// tracks the OS cursor's last screen position, which can easily not be over the media at all
// while simply walking toward it and facing it with the keyboard (cursor parked wherever it
// last was), and isn't maintained at all in mouselook -- see
// LLToolPie::teleportToClickedLocation()'s own comment on that. A real per-object raycast
// would be more precise (e.g. would also account for occlusion) but means a full scene
// intersection test every frame for every in-world media impl; this cheap angle+distance
// check is a deliberate approximation, good enough for "close and squarely facing it," the
// actual reported symptom.
static const F32 EMBEDDED_BROWSER_LOOKED_AT_MAX_DISTANCE = 10.0f;
static const F32 EMBEDDED_BROWSER_LOOKED_AT_MIN_COS = 0.906308f; // cos(25 degrees)

// Recovering from half size back to full size via priority alone (no focus/hover -- see
// updateEmbeddedBrowserHalfSize()) requires normal-or-above priority to hold for this long
// first. Added as hysteresis: in a scene with several media sources competing for the
// PluginInstancesNormal budget, small camera movements can tip the "closest N" ranking back
// and forth every recompute pass, and an instant, undebounced recovery turned each of those
// tips into a brief, isolated flash of full resolution rather than smoothing anything.
// Deliberately much shorter than EMBEDDED_BROWSER_HALF_SIZE_DELAY -- genuinely regaining and
// holding a normal-priority slot should still feel responsive, just not flicker on a single
// transient tip.
static const F64 EMBEDDED_BROWSER_HALF_SIZE_RECOVER_DELAY = 2.0;

// Mirrors MIN_UI_SCALE/MAX_UI_SCALE in llviewerwindow.cpp: the page zoom applied to
// embedded-browser content ultimately comes from UIScaleFactor (via
// LLMediaCtrl::ensureMediaSourceExists()'s setPageZoomFactor() call), which isn't
// guaranteed clamped at every point it can be set from (e.g. the Debug Settings
// floater) the way the UI scale slider itself is. Clamp here too so a stray extreme
// UIScaleFactor can't blow up embedded web content unbounded.
static const F64 EMBEDDED_BROWSER_MIN_ZOOM = 0.75;
static const F64 EMBEDDED_BROWSER_MAX_ZOOM = 7.0;

// LLImageGL::setSize() requires power-of-two dimensions; the embedded browser's pixel
// buffer is sized to the media's actual (non-power-of-two) dimensions, so the GL texture
// backing it must be padded up to the next power of two, the same way the CEF plugin's
// getTextureWidth()/getTextureHeight() differ from its getWidth()/getHeight().
static S32 nextPowerOfTwoEmbeddedBrowser(S32 dim)
{
    S32 result = 1;
    while (result < dim)
    {
        result <<= 1;
    }
    return result;
}

// Decides which producer-side backend a new embedded-browser slot should be created
// with. Ordered deliberately:
//   1. The EmbeddedBrowserUseLibVLC kill switch -- off means always CEF, exactly
//      today's behavior for every URL, a safe and well-understood off-state.
//   2. A stream scheme CEF genuinely cannot play routes to LibVLC -- even in a UI
//      context (e.g. the Media Browser floater). These schemes never had DOM/JS/input
//      handling to begin with (they're pure AV streams, not web pages), so LibVLC's
//      total lack of that isn't an actual loss here, and it's the only way such a URL
//      ever renders anything at all instead of a guaranteed CEF error page -- this is
//      what makes it possible to open a stream in a 2D floater at all, e.g. to test
//      resize behavior without needing an in-world prim.
//   3. used_in_ui, for everything else: LibVLC has no DOM, no JS, no scripting and no
//      input handling at all -- it can only ever paint decoded video frames -- so it
//      could never render a real interactive (non-stream) floater.
//   4. Everything else stays on CEF, exactly as before this existed.
static LLEmbeddedBrowserBackend chooseEmbeddedBrowserBackend(const std::string& url, bool used_in_ui)
{
    if (!gSavedSettings.getBOOL("EmbeddedBrowserUseLibVLC"))
    {
        return LLEmbeddedBrowserBackend::Cef;
    }

    // LLURI::scheme() is the raw, case-preserving text before the first ':' -- lowercase
    // before comparing, since "RTSP://..." is a perfectly legal spelling and a scheme
    // comparison is case-insensitive per RFC 3986.
    std::string scheme = LLURI(url).scheme();
    LLStringUtil::toLower(scheme);

    if (scheme == "rtsp"  || scheme == "rtsps" ||
        scheme == "rtmp"  || scheme == "rtmps" ||
        scheme == "mms"   || scheme == "mmsh")
    {
        return LLEmbeddedBrowserBackend::LibVlc;
    }

    // used_in_ui is otherwise moot: a non-stream URL already stays on CEF regardless
    // (used_in_ui or not), and a stream URL already returned LibVlc above regardless
    // of used_in_ui too. Kept as a parameter -- every call site already has it handy,
    // and it documents why point 2 above needed calling out explicitly.
    return LLEmbeddedBrowserBackend::Cef;
}

// CEF has no native continuous per-browser volume (see kSetMuted's own comment in
// cefshm_protocol.h), so distance-rolloff volume for CEF-backed media is approximated
// by setting .volume directly on the page's own <video>/<audio> elements via
// executeJavaScript() -- a best-effort workaround, not a clean solution (ruled out
// first: an OS-level per-process audio trick, like the legacy plugin's own
// VolumeCatcher, can't work here at all, since every CEF tab's audio funnels through
// SLCefProducer.exe's one shared audio-service process -- confirmed via Windows'
// own Volume Mixer showing a single SLCefProducer session across simultaneously
// playing tabs). Known gaps, accepted going in: a page's actual player living inside
// a cross-origin <iframe> (e.g. a YouTube-style embed) is not reached at all --
// ExecuteJavaScript() only targets the main frame, and cross-origin same-origin-policy
// would block it even if it didn't; neither is Web Audio API/WASM-based audio, which
// has no <video>/<audio> element for this to find; and a page's own JS resetting
// .volume/.muted after ours runs can simply win, since this only reacts to DOM
// mutations, not every possible script-driven property write.
//
// Only ever touches .volume, deliberately never .muted: setting .volume=0 already
// silences a native <video>/<audio> element on its own (zero gain), so there is no
// need to also force el.muted=true for our own silencing to work. An earlier version
// of this did force el.muted=true below the epsilon -- and never cleared it again on
// the way back up (matching the intent of leaving a page's own autoplay-compliance
// muting alone otherwise), which left media permanently silent after the first mute:
// once WE set muted=true, WE were the only thing that could ever clear it again, and
// nothing here did. Not touching .muted at all avoids that bug at the root, and still
// doesn't fight a page's own autoplay-mute in either direction.
static std::string buildEmbeddedBrowserVolumeApplyFn()
{
    return "function(v){document.querySelectorAll('video,audio').forEach("
           "function(el){el.volume=v;});}";
}

// Injected once per navigation (see kEventLoadEnd handling in
// updateEmbeddedBrowserEvents()) -- registers a MutationObserver so a <video>/<audio>
// element added to the page after this runs (a common pattern for players that build
// their own markup via JS) still picks up the current volume, not just elements
// present at the moment of injection. The initial volume is baked directly into the
// script's own source rather than left to a stale global, so there's no gap between
// injection and the first real level.
static std::string buildEmbeddedBrowserVolumeSetupScript(F32 volume)
{
    return "(function(){var apply=" + buildEmbeddedBrowserVolumeApplyFn() +
           ";window.__slVolume=" + std::to_string(volume) + ";apply(window.__slVolume);"
           "if(!window.__slVolumeObserver){"
           "window.__slVolumeObserver=new MutationObserver(function(){apply(window.__slVolume);});"
           "window.__slVolumeObserver.observe(document.documentElement,"
           "{childList:true,subtree:true,attributes:true,attributeFilter:['src']});"
           "}})();";
}

// Sent on every dedup-gated volume change (see updateVolume()) -- much smaller than
// the setup script above since the MutationObserver it registered is still alive for
// the lifetime of the current page; this just updates the remembered level and
// re-applies it to whatever elements exist right now.
static std::string buildEmbeddedBrowserVolumeUpdateScript(F32 volume)
{
    return "window.__slVolume=" + std::to_string(volume) + ";(" +
           buildEmbeddedBrowserVolumeApplyFn() + ")(window.__slVolume);";
}

void LLViewerMediaImpl::createMediaSource()
{
    if (mMediaSource || mUseEmbeddedBrowser)
    {
        // A media source already exists (either backend) -- some call sites (e.g.
        // setVisible()) only guard this call with `if(!mMediaSource)`, which is always
        // true on the embedded-browser backend since mMediaSource is never assigned
        // there, so this function must be idempotent itself to avoid leaking a tab.
        return;
    }

    if(mPriority == LLPluginClassMedia::PRIORITY_UNLOADED)
    {
        // This media shouldn't be created yet.
        return;
    }

    if (mMediaURL.empty() && mMimeType.empty())
    {
        // Nothing to load yet -- the legacy-plugin branch below effectively already
        // guards against this (if(!mMediaURL.empty())/else if(!mMimeType.empty()),
        // both empty means it does nothing), but the embedded-browser branch has no
        // such check and would otherwise unconditionally create a real CEF tab from
        // whatever mMediaURL currently holds. Confirmed via a real race: setDisabled(
        // true)'s unload() clears mMediaURL, but mPriority isn't synchronously
        // recomputed to PRIORITY_UNLOADED at the same instant -- so update()'s own
        // deferred-load timer can still slip through the check just above and call
        // this function again with a stale (not-yet-UNLOADED) priority, moments after
        // the URL was wiped. Without this guard that created a real, permanently
        // blank ("about:blank") CEF tab that never gets a real navigate, since
        // nothing here ever retries loading it. See LLPanelNearByMedia's Stop/Play
        // controls, where this was found.
        return;
    }

    if (gSavedSettings.getBOOL("UseEmbeddedBrowser"))
    {
        S32 width = 0;
        S32 height = 0;
        F64 zoom = 1.0;
        getEmbeddedBrowserSize(width, height, zoom);

        LLEmbeddedBrowser::getInstance()->setMaxDimensions(
            gSavedSettings.getU32("EmbeddedBrowserMaxWidth"),
            gSavedSettings.getU32("EmbeddedBrowserMaxHeight"));

        mUseEmbeddedBrowser = true;

        // Decided once, here, and remembered for this slot's whole lifetime -- the
        // producer fixes the backend when it allocates the slot in response to
        // kRequestSlot, before any URL has been sent, so this can't be deferred or
        // recomputed later. See mEmbeddedBrowserBackend.
        mEmbeddedBrowserBackend = chooseEmbeddedBrowserBackend(mMediaURL, mUsedInUI);

        // Do not log the query parts
        LLURI backend_log_uri(mMediaURL);
        std::string backend_log_url = (backend_log_uri.query().empty() ? mMediaURL :
            backend_log_uri.scheme() + "://" + backend_log_uri.authority() + backend_log_uri.path());
        LL_INFOS("Media") << "Creating embedded-browser media source, backend="
            << (mEmbeddedBrowserBackend == LLEmbeddedBrowserBackend::LibVlc ? "LibVLC" : "CEF")
            << ", usedInUI=" << mUsedInUI
            << ", id=" << mTextureId
            << ", url=" << backend_log_url
            << LL_ENDL;

        // Ask the producer to hand this tab's audio to us (see mEmbeddedBrowserAudio) only
        // if there's actually somewhere to play it -- no audio engine, or one that can't do
        // caller-fed streams, leaves the producer playing it itself exactly as before.
        // Both backends: SLCefProducer captures via CEF's CefAudioHandler, SLVlcProducer
        // via libvlc's audio callbacks. Prim media is positioned in the world (see
        // mEmbeddedBrowserAudioPositionGlobal); UI and parcel media have no position and
        // stay stereo. Create the stream and attach its sink before starting the browser
        // update thread, so audio can't be claimed before there's somewhere to send it.
        static LLCachedControl<bool> audio_via_viewer(gSavedSettings, "EmbeddedBrowserAudioViaViewer");
        mEmbeddedBrowserAudioRequested = audio_via_viewer() && gAudiop && gAudiop->supportsStreamedSources();
        // HUD media has no world position to pan from (see calculateInterest()), so it
        // keeps its stereo too rather than being mixed down only to play from the listener.
        mEmbeddedBrowserAudioSpatial = !mUsedInUI && !isParcelMedia() && !isAttachedToHUD();
        std::shared_ptr<LLEmbeddedBrowserAudioSink> audio_sink;
        if (mEmbeddedBrowserAudioRequested)
        {
            static LLCachedControl<U32> audio_prebuffer_ms(gSavedSettings, "EmbeddedBrowserAudioPrebufferMs");
            mEmbeddedBrowserAudioCaptured.store(false);
            mEmbeddedBrowserAudio = gAudiop->createStreamedSource(audio_prebuffer_ms(), mEmbeddedBrowserAudioSpatial);
            if (mEmbeddedBrowserAudio)
            {
                audio_sink = std::make_shared<LLEmbeddedBrowserAudioToStream>(
                    mEmbeddedBrowserAudio, mEmbeddedBrowserAudioCaptured);
            }
            else
            {
                mEmbeddedBrowserAudioRequested = false;
                LL_WARNS("MediaAudio") << "Couldn't create an audio stream for embedded-browser media (id="
                    << mTextureId << ") -- leaving its audio to the producer" << LL_ENDL;
            }
        }

        // Matches loadURI()'s legacy-plugin behavior: data: URIs need their payload
        // re-escaped (see LLURI::escapePathAndData()'s dedicated data: handling) to parse
        // correctly -- plain http(s) URLs pass through this unchanged either way.
        mEmbeddedBrowserId = LLEmbeddedBrowser::getInstance()->create(LLURI::escapePathAndData(mMediaURL), width, height, mUsedInUI,
                                                                       mEmbeddedBrowserBackend, mEmbeddedBrowserAudioRequested,
                                                                       std::move(audio_sink));
        // setPageZoomFactor() may have already updated mZoomFactor before this tab
        // existed (e.g. ensureMediaSourceExists()'s own call, which runs right before
        // this) -- apply whatever it currently is now that there's a real tab to send
        // it to, rather than relying on that earlier call having reached anything.
        if (zoom != 1.0)
        {
            // Temporary diagnostic, see setPageZoomFactor()'s matching log call.
            LL_INFOS("EmbeddedZoom") << "impl=" << this << " post-create apply zoom=" << zoom << LL_ENDL;
            LLEmbeddedBrowser::getInstance()->setPageZoom(mEmbeddedBrowserId, (float)zoom);
        }
        return;
    }

    if(! mMediaURL.empty())
    {
        navigateInternal();
    }
    else if(! mMimeType.empty())
    {
        if (!initializeMedia(mMimeType))
        {
            LL_WARNS("Media") << "Failed to initialize media for mime type " << mMimeType << LL_ENDL;
        }
    }

}

//////////////////////////////////////////////////////////////////////////////////////////
void LLViewerMediaImpl::destroyMediaSource()
{
    LL_PROFILE_ZONE_SCOPED_CATEGORY_MEDIA;
    mNeedsNewTexture = true;
    mLastMediaTexName = 0; // the next source starts with a whole texture update

    // Tell the viewer media texture it's no longer active
    LLViewerMediaTexture* oldImage = LLViewerTextureManager::findMediaTexture( mTextureId );
    if (oldImage)
    {
        oldImage->setPlaying(false) ;
    }

    cancelMimeTypeProbe();

    if (mUseEmbeddedBrowser)
    {
        // Mute first, before asking for the real teardown: destroy() below
        // tears down the CEF tab and releases its producer slot, but that's
        // not instant (closing the browser, then the producer's own idle/
        // close handling) -- audio kept audibly playing for a few seconds
        // after e.g. closing the media debug floater even though the tab was
        // already on its way out. Muting is a single cheap opcode that takes
        // effect immediately, so silence it right away regardless of how
        // long the actual teardown takes.
        if (mEmbeddedBrowserBackend == LLEmbeddedBrowserBackend::LibVlc)
        {
            // Belt and braces alongside the setMuted() below: silencing on teardown
            // must not depend on which of the two opcodes the producer's LibVLC path
            // happens to implement. Both are single cheap fire-and-forget sends.
            LLEmbeddedBrowser::getInstance()->setVolume(mEmbeddedBrowserId, 0.0f);
        }
        LLEmbeddedBrowser::getInstance()->setMuted(mEmbeddedBrowserId, true);
        releaseEmbeddedBrowserAudio();
        mEmbeddedBrowserAudioRequested = false;
        mEmbeddedBrowserAudioClaimed = false;
        LLEmbeddedBrowser::getInstance()->destroy(mEmbeddedBrowserId);
        mUseEmbeddedBrowser = false;
        // A freshly created tab always starts unmuted -- reset this so a stale
        // "already muted" record doesn't suppress the first setMuted() call a
        // future createMediaSource() actually needs (see updateVolume()).
        mEmbeddedBrowserMuted = false;
        // Likewise a freshly created tab's backend/volume state must not carry over --
        // see mEmbeddedBrowserBackend's/mEmbeddedBrowserVolume's own comments.
        mEmbeddedBrowserBackend = LLEmbeddedBrowserBackend::Cef;
        mEmbeddedBrowserVolume = -1.f;
        mEmbeddedBrowserCefVolume = -1.f;
        // Likewise for the render-rate hint -- a freshly created tab always
        // starts unthrottled on the producer side, so this must not skip the
        // first real setRenderRate() call a future createMediaSource() needs.
        mEmbeddedBrowserTargetFps = 0;
        mEmbeddedBrowserAppliedTier = 0;
        mEmbeddedBrowserAppliedRank = 0;
        mEmbeddedBrowserHidden = false;
        mEmbeddedNavigationGestureKnown = false;
        mEmbeddedNavigationUserGesture = false;
        mEmbeddedBrowserRenderRateDemotionPending = false;
        // A freshly created tab has no pending-unload grace period running
        // yet either -- clear this so a stale timer from a previous life
        // doesn't cause an immediate destroy the moment this new tab's own
        // priority first dips, before it ever gets its own fair grace period.
        mEmbeddedBrowserUnloadPending = false;
        return;
    }

    {
        LLCoros::LockType lock(mLock); // Delay tear-down while bg thread is updating
        if(mMediaSource)
        {
            mMediaSource->setDeleteOK(true) ;
            mMediaSource = NULL; // shared pointer
        }
    }
}

//////////////////////////////////////////////////////////////////////////////////////////
void LLViewerMediaImpl::setMediaType(const std::string& media_type)
{
    mMimeType = media_type;
}

//////////////////////////////////////////////////////////////////////////////////////////
/*static*/
LLPluginClassMedia* LLViewerMediaImpl::newSourceFromMediaType(std::string media_type, LLPluginClassMediaOwner *owner /* may be NULL */, S32 default_width, S32 default_height, F64 zoom_factor, const std::string target, bool clean_browser)
{
    if (gNonInteractive)
    {
        return NULL;
    }

    std::string plugin_basename = LLMIMETypes::implType(media_type);
    LLPluginClassMedia* media_source = NULL;

    // HACK: we always try to keep a spare running webkit plugin around to improve launch times.
    // If a spare was already created before PluginAttachDebuggerToPlugins was set, don't use it.
    // Do not use a spare if launching with full viewer control (e.g. Twitter and few others)
    if ((plugin_basename == "media_plugin_cef") &&
        !gSavedSettings.getBOOL("PluginAttachDebuggerToPlugins") && !clean_browser)
    {
        media_source = LLViewerMedia::getInstance()->getSpareBrowserMediaSource();
        if(media_source)
        {
            media_source->setOwner(owner);
            media_source->setTarget(target);
            media_source->setSize(default_width, default_height);
            media_source->setZoomFactor(zoom_factor);

            return media_source;
        }
    }
    if(plugin_basename.empty())
    {
        LL_WARNS_ONCE("Media") << "Couldn't find plugin for media type " << media_type << LL_ENDL;
    }
    else
    {
#if LL_LINUX
        if(plugin_basename == "media_plugin_gstreamer10" && gSavedSettings.getBOOL("MediaPluginForceVLC"))
        {
            plugin_basename = "media_plugin_libvlc";
        }
#endif

        std::string launcher_name = gDirUtilp->getLLPluginLauncher();
        std::string plugin_name = gDirUtilp->getLLPluginFilename(plugin_basename);

        std::string user_data_path_cache = gDirUtilp->getCacheDir(false);
        user_data_path_cache += gDirUtilp->getDirDelimiter();

        // See if the plugin executable exists
        if (!LLFile::isfile(launcher_name))
        {
            LL_WARNS_ONCE("Media") << "Couldn't find launcher at " << launcher_name << LL_ENDL;
        }
        else if (!LLFile::isfile(plugin_name))
        {
            LL_WARNS_ONCE("Media") << "Couldn't find plugin at " << plugin_name << LL_ENDL;
        }
        else
        {
            media_source = new LLPluginClassMedia(owner);
            media_source->setSize(default_width, default_height);
            std::string user_data_path_cef_log = gDirUtilp->getExpandedFilename(LL_PATH_LOGS, "cef.log");
            media_source->setUserDataPath(user_data_path_cache, gDirUtilp->getUserName(), user_data_path_cef_log);
            media_source->setLanguageCode(LLUI::getLanguage());
            media_source->setZoomFactor(zoom_factor);

            // collect 'cookies enabled' setting from prefs and send to embedded browser
            bool cookies_enabled = gSavedSettings.getBOOL( "CookiesEnabled" );
            media_source->cookies_enabled( cookies_enabled || clean_browser);

            // collect 'javascript enabled' setting from prefs and send to embedded browser
            bool javascript_enabled = gSavedSettings.getBOOL("BrowserJavascriptEnabled");
            media_source->setJavascriptEnabled(javascript_enabled || clean_browser);

            media_source->setWebSecurityDisabled(clean_browser);

            // collect setting indicates if local file access from file URLs is allowed from prefs and send to embedded browser
            bool file_access_from_file_urls = gSavedSettings.getBOOL("BrowserFileAccessFromFileUrls");
            media_source->setFileAccessFromFileUrlsEnabled(file_access_from_file_urls || clean_browser);

            // As of SL-15559 PDF files do not load in CEF v91 we enable plugins
            // but explicitly disable Flash (PDF support in CEF is now treated as a plugin)
            media_source->setPluginsEnabled(true);

            bool media_plugin_debugging_enabled = gSavedSettings.getBOOL("MediaPluginDebugging");
            media_source->enableMediaPluginDebugging( media_plugin_debugging_enabled  || clean_browser);

#if LL_LINUX
            bool media_plugin_pipewire_volume_catcher = gSavedSettings.getBOOL("MediaPluginPipeWireVolumeCatcher");
            media_source->enablePipeWireVolumeCatcher( media_plugin_pipewire_volume_catcher );
#endif

            // need to set agent string here before instance created
            media_source->setBrowserUserAgent(LLViewerMedia::getInstance()->getCurrentUserAgent());

            // configure and pass proxy setup based on debug settings that are
            // configured by UI in prefs -> setup
            media_source->proxy_setup(gSavedSettings.getBOOL("BrowserProxyEnabled"), gSavedSettings.getString("BrowserProxyAddress"), gSavedSettings.getS32("BrowserProxyPort"));

            media_source->setTarget(target);

            const std::string plugin_dir = gDirUtilp->getLLPluginDir();
            if (media_source->init(launcher_name, plugin_dir, plugin_name, gSavedSettings.getBOOL("PluginAttachDebuggerToPlugins")))
            {
                return media_source;
            }
            else
            {
                LL_WARNS("Media") << "Failed to init plugin.  Destroying." << LL_ENDL;
                delete media_source;
            }
        }
    }
    LL_WARNS_ONCE("Plugin") << "plugin initialization failed for mime type: " << media_type << LL_ENDL;

    if(gAgent.isInitialized())
    {
        if (std::find(sMimeTypesFailed.begin(), sMimeTypesFailed.end(), media_type) == sMimeTypesFailed.end())
        {
            LLSD args;
            args["MIME_TYPE"] = media_type;
            LLNotificationsUtil::add("NoPlugin", args);
            sMimeTypesFailed.push_back(media_type);
        }
    }
    return NULL;
}

//////////////////////////////////////////////////////////////////////////////////////////
bool LLViewerMediaImpl::initializePlugin(const std::string& media_type)
{
    // Allows a suspended initialization to detect whether a newer one has superseded it.
    const U32 init_generation = ++mPluginInitGeneration;

    if(mMediaSource)
    {
        // Save the previous media source's last set size before destroying it.
        mMediaWidth = mMediaSource->getSetWidth();
        mMediaHeight = mMediaSource->getSetHeight();
        mZoomFactor = mMediaSource->getZoomFactor();
    }

    // Always delete the old media impl first.
    destroyMediaSource();

    // and unconditionally set the mime type
    mMimeType = media_type;

    if(mPriority == LLPluginClassMedia::PRIORITY_UNLOADED)
    {
        // This impl should not be loaded at this time.
        LL_DEBUGS("PluginPriority") << this << "Not loading (PRIORITY_UNLOADED)" << LL_ENDL;

        return false;
    }

    // If we got here, we want to ignore previous init failures.
    mMediaSourceFailed = false;

    // Save the MIME type that really caused the plugin to load
    mCurrentMimeType = mMimeType;

    LLPluginClassMedia* media_source = newSourceFromMediaType(mMimeType, this, mMediaWidth, mMediaHeight, mZoomFactor, mTarget, mCleanBrowser);

    // Plugin creation can yield while acquiring the plugin-process mutex. Another
    // initializePlugin() call may then install a newer source; discard this stale
    // source rather than replacing and deleting the newer one.
    if (init_generation != mPluginInitGeneration)
    {
        LL_WARNS("Media") << "Plugin initialization superseded by a newer one, discarding plugin for mime type " << media_type << LL_ENDL;
        delete media_source;
        return (mMediaSource != nullptr);
    }

    if (media_source)
    {
        media_source->injectOpenIDCookie();
        media_source->setDisableTimeout(gSavedSettings.getBOOL("DebugPluginDisableTimeout"));
        media_source->setLoop(mMediaLoop);
        media_source->setAutoScale(mMediaAutoScale);
        media_source->setBrowserUserAgent(LLViewerMedia::getInstance()->getCurrentUserAgent());
        media_source->focus(mHasFocus);
        media_source->setBackgroundColor(mBackgroundColor);

        if(gSavedSettings.getBOOL("BrowserIgnoreSSLCertErrors"))
        {
            media_source->ignore_ssl_cert_errors(true);
        }

        // the correct way to deal with certs it to load ours from ca-bundle.crt and append them to the ones
        // Qt/WebKit loads from your system location.
        std::string ca_path = gDirUtilp->getCAFile();
        media_source->addCertificateFilePath( ca_path );

        if(mClearCache)
        {
            mClearCache = false;
            media_source->clear_cache();
        }

        mMediaSource.reset(media_source);
        mMediaSource->setDeleteOK(false) ;
        updateVolume();

        return true;
    }

    // Make sure the timer doesn't try re-initing this plugin repeatedly until something else changes.
    mMediaSourceFailed = true;

    return false;
}

//////////////////////////////////////////////////////////////////////////////////////////
void LLViewerMediaImpl::loadURI()
{
    if(mMediaSource)
    {
        // trim whitespace from front and back of URL - fixes EXT-5363
        LLStringUtil::trim( mMediaURL );

        // URI often comes unescaped
        std::string uri = LLURI::escapePathAndData(mMediaURL);
        {
            // Do not log the query parts
            LLURI u(uri);
            std::string sanitized_uri = (u.query().empty() ? uri : u.scheme() + "://" + u.authority() + u.path());
            LL_INFOS() << "Asking media source to load URI: " << sanitized_uri << LL_ENDL;
        }

        mMediaSource->loadURI( uri );

        // A non-zero mPreviousMediaTime means that either this media was previously unloaded by the priority code while playing/paused,
        // or a seek happened before the media loaded.  In either case, seek to the saved time.
        if(mPreviousMediaTime != 0.0f)
        {
            seek((F32)mPreviousMediaTime);
        }

        if(mPreviousMediaState == MEDIA_PLAYING)
        {
            // This media was playing before this instance was unloaded.
            start();
        }
        else if(mPreviousMediaState == MEDIA_PAUSED)
        {
            // This media was paused before this instance was unloaded.
            pause();
        }
        else
        {
            // No relevant previous media play state -- if we're loading the URL, we want to start playing.
            start();
        }
    }
}

//////////////////////////////////////////////////////////////////////////////////////////
void LLViewerMediaImpl::executeJavaScript(const std::string& code)
{
    if (mUseEmbeddedBrowser)
    {
        LLEmbeddedBrowser::getInstance()->executeJavaScript(mEmbeddedBrowserId, code);
    }
    else if (mMediaSource)
    {
        mMediaSource->executeJavaScript(code);
    }
}

//////////////////////////////////////////////////////////////////////////////////////////
void LLViewerMediaImpl::setSize(int width, int height)
{
    mMediaWidth = width;
    mMediaHeight = height;
    if (mUseEmbeddedBrowser)
    {
        if (width > 0 && height > 0)
        {
            // The zoom too: it goes with the size when the size is fitted to the
            // buffer limit or halved -- see getEmbeddedBrowserSize().
            applyEmbeddedBrowserSize();
        }
    }
    else if(mMediaSource)
    {
        mMediaSource->setSize(width, height);
    }
}

//////////////////////////////////////////////////////////////////////////////////////////
void LLViewerMediaImpl::getEmbeddedBrowserSize(S32& width, S32& height, F64& zoom) const
{
    width = (mMediaWidth > 0) ? mMediaWidth : DEFAULT_EMBEDDED_BROWSER_WIDTH;
    height = (mMediaHeight > 0) ? mMediaHeight : DEFAULT_EMBEDDED_BROWSER_HEIGHT;
    zoom = llclamp(mZoomFactor, EMBEDDED_BROWSER_MIN_ZOOM, EMBEDDED_BROWSER_MAX_ZOOM);

    // Too big for the buffer limit (e.g. a large web floater or the login page on a
    // HiDPI display, whose size includes the UI scale): scale the size and the page
    // zoom down together, so the page keeps the same CSS viewport and layout and the
    // whole page stays visible, at a lower resolution. Clamping the size alone (as
    // LLEmbeddedBrowser::resize() does with the same limit) would cut the page off.
    static LLCachedControl<U32> max_width(gSavedSettings, "EmbeddedBrowserMaxWidth", 4096);
    static LLCachedControl<U32> max_height(gSavedSettings, "EmbeddedBrowserMaxHeight", 4096);
    const S32 limit_width = llmax((S32)max_width(), 1);
    const S32 limit_height = llmax((S32)max_height(), 1);
    if (width > limit_width || height > limit_height)
    {
        const F64 fit = llmin((F64)limit_width / width, (F64)limit_height / height);
        width = llclamp((S32)(width * fit), 1, limit_width);
        height = llclamp((S32)(height * fit), 1, limit_height);
        zoom *= fit;
    }

    if (mEmbeddedBrowserHalfSize && width >= EMBEDDED_BROWSER_HALF_SIZE_MIN && height >= EMBEDDED_BROWSER_HALF_SIZE_MIN)
    {
        // Half the pixels each way at half the page zoom: the page keeps the same CSS
        // viewport, so the same layout, with a quarter of the pixels to paint, copy and
        // upload. Mouse input already maps to the tab's real size (scaleTextureCoords()),
        // and interest and priority keep using mMediaWidth/mMediaHeight.
        width /= 2;
        height /= 2;
        zoom *= 0.5;
    }
}

//////////////////////////////////////////////////////////////////////////////////////////
bool LLViewerMediaImpl::isLookedAtDirectly() const
{
    if (mObjectList.empty())
    {
        return false;
    }

    // Same object calculateInterest()/updateEarDistance() measure from.
    LLVOVolume* objp = mObjectList.front();
    if (!objp || objp->isHUDAttachment())
    {
        return false;
    }

    LLVector3 to_obj = objp->getPositionAgent() - LLViewerCamera::getInstance()->getOrigin();
    const F32 dist = to_obj.length();
    if (dist < 0.01f || dist > EMBEDDED_BROWSER_LOOKED_AT_MAX_DISTANCE)
    {
        return false;
    }

    to_obj *= 1.f / dist; // already have the length -- cheaper than a second sqrt via normalize()
    return (to_obj * LLViewerCamera::getInstance()->getAtAxis()) >= EMBEDDED_BROWSER_LOOKED_AT_MIN_COS;
}

//////////////////////////////////////////////////////////////////////////////////////////
void LLViewerMediaImpl::applyEmbeddedBrowserSize()
{
    S32 width = 0;
    S32 height = 0;
    F64 zoom = 1.0;
    getEmbeddedBrowserSize(width, height, zoom);
    LLEmbeddedBrowser::getInstance()->resize(mEmbeddedBrowserId, width, height);
    LLEmbeddedBrowser::getInstance()->setPageZoom(mEmbeddedBrowserId, (float)zoom);
}

//////////////////////////////////////////////////////////////////////////////////////////
void LLViewerMediaImpl::updateEmbeddedBrowserHalfSize(bool in_world)
{
    // In-world media at low or slideshow priority (small, far, or beyond the
    // PluginInstancesNormal budget) for EMBEDDED_BROWSER_HALF_SIZE_DELAY seconds in a row is
    // rendered at half size and half the page zoom -- see getEmbeddedBrowserSize(). Focus,
    // or simply being the hover-pick target (the same signal LLToolPie uses for the media
    // cursor -- i.e. what the user is actually looking at/pointing at right now), clears
    // half size instantly and unconditionally: whatever the user is directly looking at
    // must never be degraded, no matter how many other media sources are competing for the
    // PluginInstancesNormal budget around it. Recovering to full size any other way
    // (priority alone climbing back to normal, with no focus/hover) requires
    // EMBEDDED_BROWSER_HALF_SIZE_RECOVER_DELAY seconds of sustained normal-or-above priority
    // first -- hysteresis added after a dense scene of competing media sources was observed
    // flapping in and out of half size as the "closest N" ranking shifted with small camera
    // movements, each shift looking like a sudden, isolated resolution change. Out of view,
    // or while the viewer doesn't have focus (when updateMedia() caps every media at low
    // priority), it keeps its size, so switching windows doesn't resize anything. UI and
    // parcel media are never halved.
    static LLCachedControl<bool> half_size_enabled(gSavedSettings, "EmbeddedBrowserHalfSizeLowPriority", true);
    bool half_size = mEmbeddedBrowserHalfSize;

    const bool looked_at = mHasFocus
        || (LLViewerMediaFocus::getInstance()->getHoverMediaImpl() == this)
        || isLookedAtDirectly();

    if (!half_size_enabled() || !in_world || looked_at)
    {
        mEmbeddedBrowserLowPrioritySince = -1.0;
        mEmbeddedBrowserNormalPrioritySince = -1.0;
        half_size = false;
    }
    else if ((mPriority == LLPluginClassMedia::PRIORITY_LOW || mPriority == LLPluginClassMedia::PRIORITY_SLIDESHOW)
             && gFocusMgr.getAppHasFocus())
    {
        mEmbeddedBrowserNormalPrioritySince = -1.0;

        const F64 now = LLFrameTimer::getElapsedSeconds();
        if (mEmbeddedBrowserLowPrioritySince < 0.0)
        {
            mEmbeddedBrowserLowPrioritySince = now;
        }
        if (now - mEmbeddedBrowserLowPrioritySince >= EMBEDDED_BROWSER_HALF_SIZE_DELAY)
        {
            half_size = true;
        }
    }
    else if (mPriority >= LLPluginClassMedia::PRIORITY_NORMAL)
    {
        mEmbeddedBrowserLowPrioritySince = -1.0;

        if (!half_size)
        {
            mEmbeddedBrowserNormalPrioritySince = -1.0;
        }
        else
        {
            const F64 now = LLFrameTimer::getElapsedSeconds();
            if (mEmbeddedBrowserNormalPrioritySince < 0.0)
            {
                mEmbeddedBrowserNormalPrioritySince = now;
            }
            if (now - mEmbeddedBrowserNormalPrioritySince >= EMBEDDED_BROWSER_HALF_SIZE_RECOVER_DELAY)
            {
                half_size = false;
                mEmbeddedBrowserNormalPrioritySince = -1.0;
            }
        }
    }
    else
    {
        // PRIORITY_HIDDEN/STOPPED/UNLOADED, or LOW/SLIDESHOW while the viewer itself lacks
        // app focus (updateMedia() caps everything at low priority then) -- matches the
        // original behavior: don't change size either way, just reset both dwell timers so
        // a later real transition starts counting fresh rather than picking up stale
        // progress from before this state.
        mEmbeddedBrowserLowPrioritySince = -1.0;
        mEmbeddedBrowserNormalPrioritySince = -1.0;
    }

    if (half_size != mEmbeddedBrowserHalfSize)
    {
        mEmbeddedBrowserHalfSize = half_size;
        LL_DEBUGS("PluginPriority") << "embedded-browser media " << mTextureId
            << (half_size ? " rendered at half size" : " back to full size") << LL_ENDL;
        applyEmbeddedBrowserSize();
    }
}

//////////////////////////////////////////////////////////////////////////////////////////
void LLViewerMediaImpl::showNotification(LLNotificationPtr notify)
{
    mNotification = notify;
}

//////////////////////////////////////////////////////////////////////////////////////////
void LLViewerMediaImpl::hideNotification()
{
    mNotification.reset();
}

//////////////////////////////////////////////////////////////////////////////////////////
void LLViewerMediaImpl::play()
{
    // LLPanelPrimMediaControls never shows a Play button for CEF media in the first
    // place (kSetUrl already autoplays there, so there's no "start" gesture for that
    // control to make) -- but the global status-bar play/stop-all toggle applies to
    // both backends, so both need to actually reach the producer here. See
    // kSetPlaybackAction's producer-side handling (llcefproducer.cpp/llvlcproducer.cpp)
    // for what each backend actually does with it.
    if (mUseEmbeddedBrowser)
    {
        LLEmbeddedBrowser::getInstance()->play(mEmbeddedBrowserId);
        return;
    }

    // If the media source isn't there, try to initialize it and load an URL.
    if(mMediaSource == NULL)
    {
        if(!initializeMedia(mMimeType))
        {
            // This may be the case where the plugin's priority is PRIORITY_UNLOADED
            return;
        }

        // Only do this if the media source was just loaded.
        loadURI();
    }

    // always start the media
    start();
}

//////////////////////////////////////////////////////////////////////////////////////////
void LLViewerMediaImpl::stop()
{
    if (mUseEmbeddedBrowser)
    {
        LLEmbeddedBrowser::getInstance()->stop(mEmbeddedBrowserId);
        return;
    }

    if(mMediaSource)
    {
        mMediaSource->stop();
        // destroyMediaSource();
    }
}

//////////////////////////////////////////////////////////////////////////////////////////
void LLViewerMediaImpl::pause()
{
    if (mUseEmbeddedBrowser)
    {
        LLEmbeddedBrowser::getInstance()->pause(mEmbeddedBrowserId);
        return;
    }

    if(mMediaSource)
    {
        mMediaSource->pause();
    }
    else
    {
        mPreviousMediaState = MEDIA_PAUSED;
    }
}

//////////////////////////////////////////////////////////////////////////////////////////
void LLViewerMediaImpl::start()
{
    if(mMediaSource)
    {
        mMediaSource->start();
    }
    else
    {
        mPreviousMediaState = MEDIA_PLAYING;
    }
}

//////////////////////////////////////////////////////////////////////////////////////////
void LLViewerMediaImpl::seek(F32 time)
{
    if(mMediaSource)
    {
        mMediaSource->seek(time);
    }
    else
    {
        // Save the seek time to be set when the media is loaded.
        mPreviousMediaTime = time;
    }
}

//////////////////////////////////////////////////////////////////////////////////////////
void LLViewerMediaImpl::skipBack(F32 step_scale)
{
    if(mMediaSource)
    {
        if(mMediaSource->pluginSupportsMediaTime())
        {
            F64 back_step = mMediaSource->getCurrentTime() - (mMediaSource->getDuration()*step_scale);
            if(back_step < 0.0)
            {
                back_step = 0.0;
            }
            mMediaSource->seek((F32)back_step);
        }
    }
}

//////////////////////////////////////////////////////////////////////////////////////////
void LLViewerMediaImpl::skipForward(F32 step_scale)
{
    if(mMediaSource)
    {
        if(mMediaSource->pluginSupportsMediaTime())
        {
            F64 forward_step = mMediaSource->getCurrentTime() + (mMediaSource->getDuration()*step_scale);
            if(forward_step > mMediaSource->getDuration())
            {
                forward_step = mMediaSource->getDuration();
            }
            mMediaSource->seek((F32)forward_step);
        }
    }
}

//////////////////////////////////////////////////////////////////////////////////////////
void LLViewerMediaImpl::setVolume(F32 volume)
{
    mRequestedVolume = volume;
    updateVolume();
}

//////////////////////////////////////////////////////////////////////////////////////////
void LLViewerMediaImpl::setMute(bool mute)
{
    if (mute)
    {
        mPreviousVolume = mRequestedVolume;
        setVolume(0.0);
    }
    else
    {
        setVolume(mPreviousVolume);
    }
}

//////////////////////////////////////////////////////////////////////////////////////////
void LLViewerMediaImpl::updateVolume()
{
    LL_RECORD_BLOCK_TIME(FTM_MEDIA_UPDATE_VOLUME);
    if(mMediaSource || mUseEmbeddedBrowser)
    {
        // This media's own level -- its requested volume, distance rolloff and the
        // only-audible-texture override -- before any global media volume is applied.
        F32 local_volume = mRequestedVolume;

        // Measured now rather than taken from the last priority pass, which runs at
        // about 4 Hz -- the rolloff (and the audio position) would otherwise step while
        // the camera moves.
        updateEarDistance();

        if (mProximityCamera > 0)
        {
            static LLCachedControl<F32> media_rolloff_min(gSavedSettings, "MediaRollOffMin");
            static LLCachedControl<F32> media_rolloff_max(gSavedSettings, "MediaRollOffMax");
            static LLCachedControl<F32> media_rolloff_rate(gSavedSettings, "MediaRollOffRate");
            if (mProximityCamera > media_rolloff_max())
            {
                local_volume = 0;
            }
            else if (mProximityCamera > media_rolloff_min())
            {
                // attenuated_volume = 1 / (roll_off_rate * (d - min))^2
                // the +1 is there so that for distance 0 the volume stays the same
                F64 adjusted_distance = mProximityCamera - media_rolloff_min();
                F64 attenuation = 1.0 + (media_rolloff_rate() * adjusted_distance);
                attenuation = 1.0 / (attenuation * attenuation);
                // the attenuation multiplier should never be more than one since that would increase volume
                local_volume = local_volume * (F32)llmin(1.0, attenuation);
            }
        }

        bool audible = (sOnlyAudibleTextureID == LLUUID::null || sOnlyAudibleTextureID == mTextureId);
        if (!audible)
        {
            local_volume = 0.0f;
        }

        // always scale the volume by the global media volume
        F32 volume = local_volume * LLViewerMedia::getInstance()->getVolume();

        if (mMediaSource)
        {
            mMediaSource->setVolume(volume);
        }
        else if (mUseEmbeddedBrowser)
        {
            // Always kept current, captured or not: it's what the producer plays at whenever
            // it plays this tab's audio itself -- before this tab's claim on the audio
            // channel lands (or if it never does -- see kSlotFlagAudioCapture), for a CEF
            // stream that was already playing when the claim landed, and after a reconnect
            // to a producer that declines capture.
            sendEmbeddedBrowserProducerVolume(volume);

            const bool audio_captured = isEmbeddedBrowserAudioClaimed() &&
                (mEmbeddedBrowserBackend != LLEmbeddedBrowserBackend::Cef ||
                 mEmbeddedBrowserAudioCaptured.load());
            if (audio_captured)
            {
                // The producer is handing this tab's audio to us rather than playing it
                // (see mEmbeddedBrowserAudio), so the full, continuous rolloff curve goes
                // straight onto the stream. A claim alone isn't enough: an already-playing
                // CEF stream remains on native output until it ends, so keep its effective DOM
                // volume until captured PCM reaches the Viewer. Excluding master: OpenAL
                // already applies that as its listener gain. Set every frame rather than
                // deduped -- it's a local engine call, not an IPC opcode.
                const F32 gain = local_volume * LLViewerMedia::getInstance()->getVolumeExcludingMaster();
                if (mEmbeddedBrowserAudio)
                {
                    mEmbeddedBrowserAudio->setGain(gain);
                }

                // The page's own <video>/<audio> elements must stay at full volume: the
                // stream's gain is the volume control now. Anything less isn't just quieter
                // -- Chromium stops an element's audio stream entirely at volume 0, leaving
                // nothing to capture. That's exactly what happened when a level injected by
                // the branch below, before the claim landed, stayed in effect afterwards:
                // often 0, since a tab created during the login/teleport progress screen
                // (sOnlyAudibleTextureID) or out of range starts out silent. Setting
                // mEmbeddedBrowserCefVolume also makes LoadEnd's per-navigation re-injection
                // (see updateEmbeddedBrowserEvents()) use 1.0 from here on. Requires both
                // the claim and a captured packet: a claim alone doesn't reroute a CEF
                // stream that was already playing, so it must keep the real level until it
                // ends. CEF only -- a LibVLC slot has no page/DOM to script.
                if (mEmbeddedBrowserBackend == LLEmbeddedBrowserBackend::Cef && mEmbeddedBrowserCefVolume != 1.f)
                {
                    mEmbeddedBrowserCefVolume = 1.f;
                    executeJavaScript(buildEmbeddedBrowserVolumeUpdateScript(1.f));
                }

                // A no-op for a non-spatial (UI/parcel) stream.
                if (mEmbeddedBrowserAudio && mEmbeddedBrowserAudioHasPosition)
                {
                    mEmbeddedBrowserAudio->setPositionGlobal(mEmbeddedBrowserAudioPositionGlobal);
                }
                else if (mEmbeddedBrowserAudio)
                {
                    mEmbeddedBrowserAudio->clearPosition();
                }

                // What was asked for versus what OpenAL reports is actually in effect --
                // enable debug logging for the MediaAudio tag to see it.
                if (mEmbeddedBrowserAudio && mEmbeddedBrowserAudioLogTimer.hasExpired())
                {
                    mEmbeddedBrowserAudioLogTimer.resetWithExpiry(5.f);
                    const LLStreamedAudioSource::Stats stats = mEmbeddedBrowserAudio->getStats();
                    LL_DEBUGS("MediaAudio") << "id=" << mTextureId
                        << " local_volume=" << local_volume
                        << " volume_excl_master=" << LLViewerMedia::getInstance()->getVolumeExcludingMaster()
                        << " gain=" << gain
                        << " position=" << (mEmbeddedBrowserAudioHasPosition ? mEmbeddedBrowserAudioPositionGlobal : LLVector3d::zero)
                        << (mEmbeddedBrowserAudioHasPosition ? "" : " (listener)")
                        << " al_gain=" << stats.mEngineGain
                        << " al_listener_gain=" << stats.mListenerGain
                        << " al_playing=" << (stats.mEnginePlaying ? "yes" : "no")
                        << " engine_muted=" << ((gAudiop && gAudiop->getMuted()) ? "yes" : "no")
                        << " frames_played=" << stats.mFramesPlayed
                        << " buffered_ms=" << stats.mBufferedMs
                        << " underruns=" << stats.mUnderruns << LL_ENDL;
                }
            }
            else if (mEmbeddedBrowserBackend == LLEmbeddedBrowserBackend::Cef)
            {
                // On top of sendEmbeddedBrowserProducerVolume()'s hard mute, a JS-injected
                // best-effort approximation of the real computed volume (see
                // buildEmbeddedBrowserVolumeUpdateScript()'s own comment for what this can't
                // reach) gives a smooth fade for pages it does work on, rather than a flat
                // mute/unmute jump.
                //
                // Not while this tab's audio capture is still undecided (requested, but not
                // yet connected to learn whether the producer granted it): a 0 injected now
                // could silence a stream before its routing is known. The hard mute still
                // covers the gap; a declined tab picks up its real level here once connected.
                unsigned int slot_index = 0;
                const bool capture_undecided = mEmbeddedBrowserAudioRequested && !getEmbeddedBrowserSlotIndex(slot_index);

                F32 send_volume = (volume < EMBEDDED_BROWSER_VOLUME_EPSILON) ? 0.0f : volume;
                if (!capture_undecided && fabsf(send_volume - mEmbeddedBrowserCefVolume) >= EMBEDDED_BROWSER_VOLUME_EPSILON)
                {
                    mEmbeddedBrowserCefVolume = send_volume;
                    // Routine, not exceptional -- this fires on every meaningful rolloff
                    // step while walking near uncaptured CEF audio (EMBEDDED_BROWSER_VOLUME_
                    // EPSILON is small enough that distance alone crosses it often), so it
                    // doesn't belong at LL_INFOS's always-on noise level like the setMuted()
                    // state-change log below.
                    LL_DEBUGS("MediaVolume") << "CEF media (id=" << mTextureId
                        << ") JS-injected volume=" << send_volume << LL_ENDL;
                    executeJavaScript(buildEmbeddedBrowserVolumeUpdateScript(send_volume));
                }
            }
        }
    }
}

void LLViewerMediaImpl::sendEmbeddedBrowserProducerVolume(F32 volume)
{
    if (mEmbeddedBrowserBackend == LLEmbeddedBrowserBackend::LibVlc)
    {
        // Unlike CEF, libvlc exposes a real per-player output gain, so a LibVLC-backed slot
        // gets the same smooth distance-rolloff curve the legacy plugin had -- the volume
        // goes through as-is rather than collapsing to the mute decision below.
        //
        // Snapped to exact silence below the epsilon so "out of range" is genuinely silent
        // rather than merely very quiet, and so the dedupe below can never leave a residual
        // trickle of audio.
        F32 send_volume = (volume < EMBEDDED_BROWSER_VOLUME_EPSILON) ? 0.0f : volume;

        // Recomputed every frame, and mProximityCamera jitters continuously as the camera
        // moves -- only send when the level actually changes by an audible amount, the same
        // way mEmbeddedBrowserMuted gates the CEF path below. mEmbeddedBrowserVolume starts
        // at -1.f, which no clamped level can equal, so the first call after tab creation
        // always sends.
        if (fabsf(send_volume - mEmbeddedBrowserVolume) >= EMBEDDED_BROWSER_VOLUME_EPSILON)
        {
            mEmbeddedBrowserVolume = send_volume;
            LLEmbeddedBrowser::getInstance()->setVolume(mEmbeddedBrowserId, send_volume);
        }
        return;
    }

    // CEF's public API has no continuous per-browser volume level (audio mixing happens
    // inside Chromium's own audio service, not exposed to the embedder as a gain multiplier
    // -- see kSetMuted's own comment in cefshm_protocol.h). kSetMuted/setMuted() stays as the
    // immediate, guaranteed-to-work hard cutoff -- this is what actually silences
    // embedded-browser media once it's out of rolloff range (e.g. after a teleport, where
    // mProximityCamera becomes enormous), independent of whether updateVolume()'s JS
    // injection has taken effect on this particular page.
    bool should_mute = (volume <= 0.0f);
    if (should_mute != mEmbeddedBrowserMuted)
    {
        mEmbeddedBrowserMuted = should_mute;
        LLEmbeddedBrowser::getInstance()->setMuted(mEmbeddedBrowserId, should_mute);
        LL_INFOS("MediaVolume") << "CEF media (id=" << mTextureId << ") setMuted("
            << (should_mute ? "true" : "false") << ")" << LL_ENDL;
    }
}

//////////////////////////////////////////////////////////////////////////////////////////
F32 LLViewerMediaImpl::getVolume()
{
    return mRequestedVolume;
}

//////////////////////////////////////////////////////////////////////////////////////////
void LLViewerMediaImpl::focus(bool focus)
{
    mHasFocus = focus;

    if (mUseEmbeddedBrowser)
    {
        LLEmbeddedBrowser::getInstance()->setFocus(mEmbeddedBrowserId, focus);

        // Looking away from a prim with an outstanding HTTP auth prompt left
        // that prompt (an ordinary LLNotification, not tied to focus at all)
        // showing indefinitely regardless of what's actually focused -- QA
        // repro: look at an auth-requiring prim (prompt appears, correct),
        // look at a different, unrelated prim instead (prompt stays up,
        // wrong). Cancel it here and tell CEF's still-pending callback not to
        // proceed, same as the user clicking the dialog's own Cancel button,
        // rather than leaving both the UI and the producer-side callback
        // dangling until the user happens to come back and answer it.
        if (!focus && mEmbeddedAuthRequestId != 0)
        {
            LLNotificationPtr auth_notification = LLNotifications::instance().find(mEmbeddedAuthNotificationId);
            if (auth_notification)
            {
                LLNotifications::instance().cancel(auth_notification);
            }
            LLEmbeddedBrowser::getInstance()->respondToAuthRequest(mEmbeddedBrowserId, mEmbeddedAuthRequestId, false, "", "");
            mEmbeddedAuthRequestId = 0;
            mEmbeddedAuthNotificationId.setNull();
        }
    }
    else if (mMediaSource)
    {
        // call focus just for the hell of it, even though this apopears to be a nop
        mMediaSource->focus(focus);
        if (focus)
        {
            // spoof a mouse click to *actually* pass focus
            // Don't do this anymore -- it actually clicks through now.
//          mMediaSource->mouseEvent(LLPluginClassMedia::MOUSE_EVENT_DOWN, 1, 1, 0);
//          mMediaSource->mouseEvent(LLPluginClassMedia::MOUSE_EVENT_UP, 1, 1, 0);
        }
    }
}

//////////////////////////////////////////////////////////////////////////////////////////
bool LLViewerMediaImpl::hasFocus() const
{
    // FIXME: This might be able to be a bit smarter by hooking into LLViewerMediaFocus, etc.
    return mHasFocus;
}

std::string LLViewerMediaImpl::getCurrentMediaURL()
{
    if(!mCurrentMediaURL.empty())
    {
        return mCurrentMediaURL;
    }

    return mMediaURL;
}

//////////////////////////////////////////////////////////////////////////////////////////
void LLViewerMediaImpl::clearCache()
{
    if(mMediaSource)
    {
        mMediaSource->clear_cache();
    }
    else
    {
        mClearCache = true;
    }
}


//////////////////////////////////////////////////////////////////////////////////////////
void LLViewerMediaImpl::setPageZoomFactor( double factor )
{
    if (factor == mZoomFactor)
    {
        return;
    }
    mZoomFactor = factor;

    if (mUseEmbeddedBrowser)
    {
        // Applied live if the tab already exists; otherwise a no-op here, picked up
        // by the current mZoomFactor applied right after tab creation in
        // createMediaSource() below. Halved along with the tab's size, if it is.
        S32 width = 0;
        S32 height = 0;
        F64 zoom = 1.0;
        getEmbeddedBrowserSize(width, height, zoom);
        // Temporary diagnostic for the QA-reported login-page giant-zoom bug, see the
        // matching log calls in llmediactrl.cpp/llembeddedbrowser.cpp -- tagged
        // "EmbeddedZoom" so it's easy to grep out of secondlife.log.
        LL_INFOS("EmbeddedZoom") << "impl=" << this << " setPageZoomFactor factor=" << factor
            << " clamped=" << zoom << LL_ENDL;
        LLEmbeddedBrowser::getInstance()->setPageZoom(mEmbeddedBrowserId, (float)zoom);
    }
    else if (mMediaSource)
    {
        mMediaSource->set_page_zoom_factor( factor );
    }
}

//////////////////////////////////////////////////////////////////////////////////////////
void LLViewerMediaImpl::mouseDown(S32 x, S32 y, MASK mask, S32 button)
{
    mLastUserInputTime = LLFrameTimer::getElapsedSeconds(); // see isUserInitiatedNavigation()
    scaleMouse(&x, &y);
    mLastMouseX = x;
    mLastMouseY = y;
//  LL_INFOS() << "mouse down (" << x << ", " << y << ")" << LL_ENDL;
    if (mUseEmbeddedBrowser)
    {
        // A fresh down means any earlier double-click's up-half was already handled (or the
        // sequence was interrupted some other way) -- either way, stale pending state here
        // would wrongly tag some future, unrelated up as click_count=2.
        mPendingDoubleClickUp = false;
        LLEmbeddedBrowser::getInstance()->mouseButton(mEmbeddedBrowserId, x, y, (unsigned char)button, true, 1);

        // Windowless/OSR CEF has no real OS window to tell it "you're the
        // active one" -- unlike the legacy plugin backend, which calls CEF's
        // own setFocus() unconditionally on every single left mouse-down
        // (media_plugin_cef.cpp's "mouse_event" handler -- see also the
        // removed "spoof a mouse click to *actually* pass focus" workaround
        // in this file's own focus(), a sign this exact class of bug was
        // already fought once before), this backend only reasserts CEF-level
        // focus on a Viewer-UI focus *state change*
        // (LLMediaCtrl::onFocusReceived(), fires at most once per click
        // sequence), not on every subsequent click. Content whose own
        // interaction/hit-testing logic depends on the renderer genuinely
        // believing it has focus (confirmed: Google Maps' POI click/hover
        // stopped working after the first click, despite correct mouse event
        // delivery) can silently stop responding once that state goes stale.
        // Reassert unconditionally on every down, matching legacy exactly.
        LLEmbeddedBrowser::getInstance()->setFocus(mEmbeddedBrowserId, true);
    }
    else if (mMediaSource)
    {
        mMediaSource->mouseEvent(LLPluginClassMedia::MOUSE_EVENT_DOWN, button, x, y, mask);
    }
}

//////////////////////////////////////////////////////////////////////////////////////////
void LLViewerMediaImpl::mouseUp(S32 x, S32 y, MASK mask, S32 button)
{
    mLastUserInputTime = LLFrameTimer::getElapsedSeconds(); // see isUserInitiatedNavigation()
    scaleMouse(&x, &y);
    mLastMouseX = x;
    mLastMouseY = y;
//  LL_INFOS() << "mouse up (" << x << ", " << y << ")" << LL_ENDL;
    if (mUseEmbeddedBrowser)
    {
        const unsigned char click_count = mPendingDoubleClickUp ? 2 : 1;
        mPendingDoubleClickUp = false;
        LLEmbeddedBrowser::getInstance()->mouseButton(mEmbeddedBrowserId, x, y, (unsigned char)button, false, click_count);
    }
    else if (mMediaSource)
    {
        mMediaSource->mouseEvent(LLPluginClassMedia::MOUSE_EVENT_UP, button, x, y, mask);
    }
}

//////////////////////////////////////////////////////////////////////////////////////////
void LLViewerMediaImpl::mouseMove(S32 x, S32 y, MASK mask)
{
    scaleMouse(&x, &y);

    // LLViewerWindow::updateUI() re-dispatches hover to whatever's under the
    // cursor every single frame, using the last-known mouse position,
    // regardless of whether the mouse actually moved since the previous
    // frame -- harmless for most UI, but this forwards every one of those as
    // a real mousemove to the embedded browser's page. Content that
    // distinguishes a stationary click from a drag by watching for any
    // mousemove between mousedown and mouseup (e.g. Google Maps' own pan-vs-
    // tap gesture handling) sees this constant stream and treats every click
    // as the start of a drag, so a plain click on map content never
    // registers even though panning (which already expects a move stream)
    // works fine. A real OS only ever generates a mousemove on genuine
    // movement, so matching that here is also just correct, not a workaround.
    if (mUseEmbeddedBrowser && x == mLastMouseX && y == mLastMouseY)
    {
        return;
    }

    mLastMouseX = x;
    mLastMouseY = y;
//  LL_INFOS() << "mouse move (" << x << ", " << y << ")" << LL_ENDL;
    if (mUseEmbeddedBrowser)
    {
        LLEmbeddedBrowser::getInstance()->mouseMove(mEmbeddedBrowserId, x, y);
    }
    else if (mMediaSource)
    {
        mMediaSource->mouseEvent(LLPluginClassMedia::MOUSE_EVENT_MOVE, 0, x, y, mask);
    }
}

//////////////////////////////////////////////////////////////////////////////////////////
//static
void LLViewerMediaImpl::scaleTextureCoords(const LLVector2& texture_coords, S32 *x, S32 *y)
{
    F32 texture_x = texture_coords.mV[VX];
    F32 texture_y = texture_coords.mV[VY];

    // Deal with repeating textures by wrapping the coordinates into the range [0, 1.0)
    texture_x = fmodf(texture_x, 1.0f);
    if(texture_x < 0.0f)
        texture_x = 1.0f + texture_x;

    texture_y = fmodf(texture_y, 1.0f);
    if(texture_y < 0.0f)
        texture_y = 1.0f + texture_y;

    if (mUseEmbeddedBrowser)
    {
        // No texture-vs-media-size distinction here (unlike the plugin's power-of-two
        // getTextureWidth()/Height()) -- LLEmbeddedBrowser::getWidth()/getHeight() already
        // are the real media dimensions, so no y-delta adjustment is needed either.
        LLEmbeddedBrowser* browser = LLEmbeddedBrowser::getInstance();
        *x = ll_round(texture_x * browser->getWidth(mEmbeddedBrowserId));
        *y = ll_round((1.0f - texture_y) * browser->getHeight(mEmbeddedBrowserId));
        return;
    }

    // scale x and y to texel units.
    *x = ll_round(texture_x * mMediaSource->getTextureWidth());
    *y = ll_round((1.0f - texture_y) * mMediaSource->getTextureHeight());

    // Adjust for the difference between the actual texture height and the amount of the texture in use.
    *y -= (mMediaSource->getTextureHeight() - mMediaSource->getHeight());
}

//////////////////////////////////////////////////////////////////////////////////////////
void LLViewerMediaImpl::mouseDown(const LLVector2& texture_coords, MASK mask, S32 button)
{
    if(mMediaSource || mUseEmbeddedBrowser)
    {
        S32 x, y;
        scaleTextureCoords(texture_coords, &x, &y);

        mouseDown(x, y, mask, button);
    }
}

void LLViewerMediaImpl::mouseUp(const LLVector2& texture_coords, MASK mask, S32 button)
{
    if(mMediaSource || mUseEmbeddedBrowser)
    {
        S32 x, y;
        scaleTextureCoords(texture_coords, &x, &y);

        mouseUp(x, y, mask, button);
    }
}

void LLViewerMediaImpl::mouseMove(const LLVector2& texture_coords, MASK mask)
{
    if(mMediaSource || mUseEmbeddedBrowser)
    {
        S32 x, y;
        scaleTextureCoords(texture_coords, &x, &y);

        mouseMove(x, y, mask);
    }
}

void LLViewerMediaImpl::mouseDoubleClick(const LLVector2& texture_coords, MASK mask)
{
    if (mMediaSource || mUseEmbeddedBrowser)
    {
        S32 x, y;
        scaleTextureCoords(texture_coords, &x, &y);

        mouseDoubleClick(x, y, mask);
    }
}

//////////////////////////////////////////////////////////////////////////////////////////
void LLViewerMediaImpl::mouseDoubleClick(S32 x, S32 y, MASK mask, S32 button)
{
    mLastUserInputTime = LLFrameTimer::getElapsedSeconds(); // see isUserInitiatedNavigation()
    scaleMouse(&x, &y);
    mLastMouseX = x;
    mLastMouseY = y;
    if (mUseEmbeddedBrowser)
    {
        // Sent as a real click_count=2 down, matching CEF's SendMouseClickEvent() semantics --
        // CEF is windowless here, so unlike a real browser window it has no OS-level double-click
        // timing to infer this from on its own; the embedder (us) must say so explicitly. The
        // matching up (fired separately, via mouseUp()/onMouseCaptureLost() when this object
        // loses mouse capture) also needs click_count=2 to close the sequence out correctly,
        // hence mPendingDoubleClickUp.
        mPendingDoubleClickUp = true;
        LLEmbeddedBrowser::getInstance()->mouseButton(mEmbeddedBrowserId, x, y, (unsigned char)button, true, 2);
    }
    else if (mMediaSource)
    {
        mMediaSource->mouseEvent(LLPluginClassMedia::MOUSE_EVENT_DOUBLE_CLICK, button, x, y, mask);
    }
}

//////////////////////////////////////////////////////////////////////////////////////////
void LLViewerMediaImpl::scrollWheel(const LLVector2& texture_coords, S32 scroll_x, S32 scroll_y, MASK mask)
{
    if (mMediaSource || mUseEmbeddedBrowser)
    {
        S32 x, y;
        scaleTextureCoords(texture_coords, &x, &y);

        scrollWheel(x, y, scroll_x, scroll_y, mask);
    }
}

//////////////////////////////////////////////////////////////////////////////////////////
void LLViewerMediaImpl::scrollWheel(S32 x, S32 y, S32 scroll_x, S32 scroll_y, MASK mask)
{
    scaleMouse(&x, &y);
    mLastMouseX = x;
    mLastMouseY = y;
    if (mUseEmbeddedBrowser)
    {
        // scroll_y here is SL's own small per-notch "clicks" value (+-1, +-2... straight
        // from the OS callback, see LLViewerWindow::handleScrollWheel) -- SendMouseWheelEvent
        // expects CEF's own wheel-delta units (~WHEEL_DELTA, 120 per notch on Windows), so
        // this needs scaling up or a real scroll registers as imperceptible to the page.
        // Negated: Dullahan's own scrollEvent() (the legacy path just below) and
        // llCefBrowserManager's SendMouseWheelEvent disagree on which sign of this same
        // scroll_y means "scroll down" -- flipped here so embedded-browser scrolling
        // matches the legacy plugin's established direction rather than CEF's raw default.
        // scroll_x has no equivalent in SendMouseWheelEvent (vertical deltaY only) -- horizontal
        // scroll is dropped rather than approximated.
        static const S32 kCefWheelDeltaPerNotch = 120; // named to avoid colliding with WinUser.h's own WHEEL_DELTA macro
        LLEmbeddedBrowser::getInstance()->scrollWheel(mEmbeddedBrowserId, x, y, -scroll_y * kCefWheelDeltaPerNotch);
    }
    else if (mMediaSource)
    {
        mMediaSource->scrollEvent(x, y, scroll_x, scroll_y, mask);
    }
}

//////////////////////////////////////////////////////////////////////////////////////////
void LLViewerMediaImpl::onMouseCaptureLost()
{
    if (mUseEmbeddedBrowser)
    {
        // See mPendingDoubleClickUp's own comment -- this is the other place a double-click's
        // matching up can arrive from, depending on the caller (prim media via LLToolPie relies
        // on this path alone; LLMediaCtrl fires mouseUp() first, so by the time this runs the
        // flag's already been consumed there and this correctly falls back to click_count=1).
        const unsigned char click_count = mPendingDoubleClickUp ? 2 : 1;
        mPendingDoubleClickUp = false;
        LLEmbeddedBrowser::getInstance()->mouseButton(mEmbeddedBrowserId, mLastMouseX, mLastMouseY, 0, false, click_count);
    }
    else if (mMediaSource)
    {
        mMediaSource->mouseEvent(LLPluginClassMedia::MOUSE_EVENT_UP, 0, mLastMouseX, mLastMouseY, 0);
    }
}

//////////////////////////////////////////////////////////////////////////////////////////
bool LLViewerMediaImpl::handleMouseUp(S32 x, S32 y, MASK mask)
{
    // NOTE: this is called when the mouse is released when we have capture.
    // Due to the way mouse coordinates are mapped to the object, we can't use the x and y coordinates that come in with the event.

    if(hasMouseCapture())
    {
        // Release the mouse -- this will also send a mouseup to the media
        gFocusMgr.setMouseCapture( nullptr );
    }

    return true;
}

//////////////////////////////////////////////////////////////////////////////////////////
void LLViewerMediaImpl::updateJavascriptObject()
{
    static LLFrameTimer timer ;

    if ( mMediaSource )
    {
        // flag to expose this information to internal browser or not.
        bool enable = gSavedSettings.getBOOL("BrowserEnableJSObject");

        if(!enable)
        {
            return ; //no need to go further.
        }

        if(timer.getElapsedTimeF32() < 1.0f)
        {
            return ; //do not update more than once per second.
        }
        timer.reset() ;

        mMediaSource->jsEnableObject( enable );

        // these values are only menaingful after login so don't set them before
        bool logged_in = LLLoginInstance::getInstance()->authSuccess();
        if ( logged_in )
        {
            // current location within a region
            LLVector3 agent_pos = gAgent.getPositionAgent();
            double x = agent_pos.mV[ VX ];
            double y = agent_pos.mV[ VY ];
            double z = agent_pos.mV[ VZ ];
            mMediaSource->jsAgentLocationEvent( x, y, z );

            // current location within the grid
            LLVector3d agent_pos_global = gAgent.getLastPositionGlobal();
            double global_x = agent_pos_global.mdV[ VX ];
            double global_y = agent_pos_global.mdV[ VY ];
            double global_z = agent_pos_global.mdV[ VZ ];
            mMediaSource->jsAgentGlobalLocationEvent( global_x, global_y, global_z );

            // current agent orientation
            double rotation = atan2( gAgent.getAtAxis().mV[VX], gAgent.getAtAxis().mV[VY] );
            double angle = rotation * RAD_TO_DEG;
            if ( angle < 0.0f ) angle = 360.0f + angle; // TODO: has to be a better way to get orientation!
            mMediaSource->jsAgentOrientationEvent( angle );

            // current region agent is in
            std::string region_name("");
            LLViewerRegion* region = gAgent.getRegion();
            if ( region )
            {
                region_name = region->getName();
            };
            mMediaSource->jsAgentRegionEvent( region_name );
        }

        // language code the viewer is set to
        mMediaSource->jsAgentLanguageEvent( LLUI::getLanguage() );

        // maturity setting the agent has selected
        if ( gAgent.prefersAdult() )
            mMediaSource->jsAgentMaturityEvent( "GMA" );    // Adult means see adult, mature and general content
        else
        if ( gAgent.prefersMature() )
            mMediaSource->jsAgentMaturityEvent( "GM" ); // Mature means see mature and general content
        else
        if ( gAgent.prefersPG() )
            mMediaSource->jsAgentMaturityEvent( "G" );  // PG means only see General content
    }
}

//////////////////////////////////////////////////////////////////////////////////////////
const std::string& LLViewerMediaImpl::getName() const
{
    // Mirrors getMediaName()'s own embedded-browser handling -- this is a separate,
    // older accessor that predates the embedded-browser backend and was never updated
    // to check it, so callers using this one (e.g. LLPanelNearByMedia) always saw an
    // empty title for embedded-browser media and fell back to displaying the URL
    // instead, even while playing normally.
    if (mUseEmbeddedBrowser)
    {
        return mEmbeddedBrowserTitle;
    }

    if (mMediaSource)
    {
        return mMediaSource->getMediaName();
    }

    return LLStringUtil::null;
};

//////////////////////////////////////////////////////////////////////////////////////////
void LLViewerMediaImpl::navigateBack()
{
    mLastUserNavigateTime = LLFrameTimer::getElapsedSeconds(); // see isUserInitiatedNavigation()
    if (mMediaSource)
    {
        mMediaSource->browse_back();
    }
    else if (mUseEmbeddedBrowser)
    {
        LLEmbeddedBrowser::getInstance()->goBack(mEmbeddedBrowserId);
    }
}

//////////////////////////////////////////////////////////////////////////////////////////
void LLViewerMediaImpl::navigateForward()
{
    mLastUserNavigateTime = LLFrameTimer::getElapsedSeconds(); // see isUserInitiatedNavigation()
    if (mMediaSource)
    {
        mMediaSource->browse_forward();
    }
    else if (mUseEmbeddedBrowser)
    {
        LLEmbeddedBrowser::getInstance()->goForward(mEmbeddedBrowserId);
    }
}

//////////////////////////////////////////////////////////////////////////////////////////
void LLViewerMediaImpl::navigateReload()
{
    mLastUserNavigateTime = LLFrameTimer::getElapsedSeconds(); // see isUserInitiatedNavigation()
    if (mMediaSource)
    {
        // ignore_cache = true: a hard refresh, matching what every reload call site in the
        // Viewer actually wants (the "Reload" button, not a plain re-navigate).
        mMediaSource->browse_reload(true);
    }
    else if (mUseEmbeddedBrowser)
    {
        LLEmbeddedBrowser::getInstance()->reload(mEmbeddedBrowserId, true);
    }
    else
    {
        navigateTo(getCurrentMediaURL(), "", true, false);
    }
}

//////////////////////////////////////////////////////////////////////////////////////////
bool LLViewerMediaImpl::isUserInitiatedNavigation() const
{
    const F64 now = LLFrameTimer::getElapsedSeconds();
    if (now - mLastUserNavigateTime < EMBEDDED_BROWSER_USER_NAVIGATION_TIME)
    {
        // The Viewer's own controls -- no page gesture needed.
        return true;
    }
    if (now - mLastUserInputTime < EMBEDDED_BROWSER_USER_NAVIGATION_TIME)
    {
        // After a click or key press the navigation must also come from a user gesture in
        // the page, so that e.g. an ad board rotating on its timer just after someone
        // clicked it isn't reported. A producer that doesn't report gestures (no
        // BeforeBrowse event yet) leaves the time window alone to decide.
        return !mEmbeddedNavigationGestureKnown || mEmbeddedNavigationUserGesture;
    }
    return false;
}

//////////////////////////////////////////////////////////////////////////////////////////
void LLViewerMediaImpl::navigateHome()
{
    bool rediscover_mimetype = mHomeMimeType.empty();
    navigateTo(mHomeURL, mHomeMimeType, rediscover_mimetype, false);
}

//////////////////////////////////////////////////////////////////////////////////////////
void LLViewerMediaImpl::unload()
{
    // Unload the media impl and clear its state.
    destroyMediaSource();
    resetPreviousMediaState();
    mMediaURL.clear();
    mMimeType.clear();
    mCurrentMediaURL.clear();
    mCurrentMimeType.clear();
}

//////////////////////////////////////////////////////////////////////////////////////////
void LLViewerMediaImpl::navigateTo(const std::string& url, const std::string& mime_type,  bool rediscover_type, bool server_request, bool clean_browser)
{
    cancelMimeTypeProbe();

    // trim whitespace from front and back of URL -- fixes EXT-5363; loadURI() already does
    // this for the legacy plugin path, but the embedded-browser path (createMediaSource()/
    // chooseEmbeddedBrowserBackend(), below) reads mMediaURL directly and never goes through
    // loadURI(), so a pasted leading/trailing space survived untouched -- silently breaking
    // LLURI's scheme detection (a leading space means "rtmp://..." no longer starts with
    // "rtmp"), falling back to CEF, which then fails to navigate at all.
    std::string trimmed_url = url;
    LLStringUtil::trim(trimmed_url);

    if(mMediaURL != trimmed_url)
    {
        // Don't carry media play state across distinct URLs.
        resetPreviousMediaState();
    }

    // Always set the current URL and MIME type.
    mMediaURL = trimmed_url;
    mMimeType = mime_type;
    mCleanBrowser = clean_browser;

    // Clear the current media URL, since it will no longer be correct.
    mCurrentMediaURL.clear();

    // if mime type discovery was requested, we'll need to do it when the media loads
    mNavigateRediscoverType = rediscover_type;

    // and if this was a server request, the navigate on load will also need to be one.
    mNavigateServerRequest = server_request;

    // See isUserInitiatedNavigation(): a navigate the simulator asked for (someone else
    // changed this face's URL, or the media is being loaded from its media data) is not
    // the user's, whatever they clicked just before; anything else came from the Viewer's
    // own controls (address bar, home, focusing media that has no page yet).
    if (server_request)
    {
        mLastUserInputTime = -1000.0;
        mLastUserNavigateTime = -1000.0;
    }
    else
    {
        mLastUserNavigateTime = LLFrameTimer::getElapsedSeconds();
    }

    // An explicit navigate resets the "failed" flag.
    mMediaSourceFailed = false;

    if(mPriority == LLPluginClassMedia::PRIORITY_UNLOADED)
    {
        // Helpful to have media urls in log file. Shouldn't be spammy.
        {
            // Do not log the query parts
            LLURI u(mMediaURL);
            std::string sanitized_url = (u.query().empty() ? mMediaURL : u.scheme() + "://" + u.authority() + u.path());
            LL_INFOS() << "NOT LOADING media id= " << mTextureId << " url=" << sanitized_url << ", mime_type=" << mime_type << LL_ENDL;
        }

        // This impl should not be loaded at this time.
        LL_DEBUGS("PluginPriority") << this << "Not loading (PRIORITY_UNLOADED)" << LL_ENDL;

        return;
    }

    if (!mMediaSource && !mUseEmbeddedBrowser)
    {
        // First load trigger for this impl (e.g. a UI-driven LLMediaCtrl calling
        // navigateTo() directly, ahead of the priority-driven idle pass that normally
        // calls createMediaSource() first for in-world media) -- resolve embedded-browser-
        // vs-plugin now, so the legacy plugin path below can't win this race and
        // permanently lock this impl out of the embedded browser via createMediaSource()'s
        // own idempotency guard. createMediaSource() already handles the actual
        // navigate/load for either backend using the mMediaURL just set above, so return
        // either way instead of falling through and repeating it.
        createMediaSource();
        return;
    }

    if (mUseEmbeddedBrowser)
    {
        // A slot's backend is fixed when the producer allocates it (see kRequestSlot),
        // so a URL change that crosses the CEF/LibVLC boundary -- e.g. a script
        // swapping a web page for an rtsp:// stream via llSetPrimMediaParams, or vice
        // versa -- can't be served by navigating the existing tab in place. Tear it
        // down and let createMediaSource() request a correctly-backed one; mMediaURL
        // was already updated above, so it will pick up the new URL and issue the
        // initial navigate/play itself, exactly as on a first load.
        if (chooseEmbeddedBrowserBackend(mMediaURL, mUsedInUI) != mEmbeddedBrowserBackend)
        {
            LL_INFOS("Media") << "Embedded-browser backend change on navigate (id=" << mTextureId
                << ") -- recreating media source." << LL_ENDL;
            destroyMediaSource();
            createMediaSource();
            return;
        }

        LLEmbeddedBrowser::getInstance()->navigate(mEmbeddedBrowserId, LLURI::escapePathAndData(mMediaURL));
        return;
    }

    navigateInternal();
}

//////////////////////////////////////////////////////////////////////////////////////////
void LLViewerMediaImpl::navigateInternal(bool should_log)
{
    LL_PROFILE_ZONE_SCOPED_CATEGORY_MEDIA;
    // Helpful to have media urls in log file. Shouldn't be spammy.
    {
        // Do not log the query parts
        LLURI u(mMediaURL);
        std::string sanitized_url = (u.query().empty() ? mMediaURL : u.scheme() + "://" + u.authority() + u.path());
        if (should_log)
        {
            LL_INFOS("Media") << "media id= " << mTextureId << " url=" << sanitized_url << ", mime_type=" << mMimeType << LL_ENDL;
        }
        else
        {
            LL_DEBUGS("Media") << "media id= " << mTextureId << " url=" << sanitized_url << ", mime_type=" << mMimeType << LL_ENDL;
        }
    }

    if(mNavigateSuspended)
    {
        if (should_log || !mNavigateSuspendedDeferred)
        {
            LL_WARNS() << "Deferring navigate." << LL_ENDL;
        }
        mNavigateSuspendedDeferred = true;
        return;
    }


    if (!mMimeProbe.expired())
    {
        if (should_log)
        {
            // media periodically suspends and unsuspends (should_log == false),
            // unsuspend calls this function, it's epxected that sometimes
            // unsuspend will be attempted while a probe is in flight.
            LL_WARNS() << "MIME type probe already in progress -- bailing out." << LL_ENDL;
        }
        return;
    }

    if(mNavigateServerRequest)
    {
        setNavState(MEDIANAVSTATE_SERVER_SENT);
    }
    else
    {
        setNavState(MEDIANAVSTATE_NONE);
    }

    // If the caller has specified a non-empty MIME type, look that up in our MIME types list.
    // If we have a plugin for that MIME type, use that instead of attempting auto-discovery.
    // This helps in supporting legacy media content where the server the media resides on returns a bogus MIME type
    // but the parcel owner has correctly set the MIME type in the parcel media settings.

    if(!mMimeType.empty() && (mMimeType != LLMIMETypes::getDefaultMimeType()))
    {
        std::string plugin_basename = LLMIMETypes::implType(mMimeType);
        if(!plugin_basename.empty())
        {
            // We have a plugin for this mime type
            mNavigateRediscoverType = false;
        }
    }

    if(mNavigateRediscoverType)
    {

        LLURI uri(mMediaURL);
        std::string scheme = uri.scheme();

        if(scheme.empty() || "http" == scheme || "https" == scheme)
        {
            LLCoros::instance().launch("LLViewerMediaImpl::mimeDiscoveryCoro",
                boost::bind(&LLViewerMediaImpl::mimeDiscoveryCoro, this, mMediaURL));
        }
        else if("data" == scheme || "file" == scheme || "about" == scheme)
        {
            // FIXME: figure out how to really discover the type for these schemes
            // We use "data" internally for a text/html url for loading the login screen
            if(initializeMedia(HTTP_CONTENT_TEXT_HTML))
            {
                loadURI();
            }
        }
        else
        {
            // This catches 'rtsp://' urls
            if(initializeMedia(scheme))
            {
                loadURI();
            }
        }
    }
    else if(initializeMedia(mMimeType))
    {
        loadURI();
    }
    else if (should_log)
    {
        LL_WARNS("Media") << "Couldn't navigate to: " << mMediaURL << " as there is no media type for: " << mMimeType << LL_ENDL;
    }
    else
    {
        LL_DEBUGS("Media") << "Couldn't navigate to: " << mMediaURL << " as there is no media type for: " << mMimeType << LL_ENDL;
    }
}

void LLViewerMediaImpl::mimeDiscoveryCoro(std::string url)
{
    LLCore::HttpRequest::policy_t httpPolicy(LLCore::HttpRequest::DEFAULT_POLICY_ID);
    LLCoreHttpUtil::HttpCoroutineAdapter::ptr_t
        httpAdapter = std::make_shared<LLCoreHttpUtil::HttpCoroutineAdapter>("mimeDiscoveryCoro", httpPolicy);
    LLCore::HttpRequest::ptr_t httpRequest = std::make_shared<LLCore::HttpRequest>();
    LLCore::HttpOptions::ptr_t httpOpts = std::make_shared<LLCore::HttpOptions>();
    LLCore::HttpHeaders::ptr_t httpHeaders = std::make_shared<LLCore::HttpHeaders>();

    // Increment our refcount so that we do not go away while the coroutine is active.
    this->ref();

    mMimeProbe = httpAdapter;

    httpOpts->setFollowRedirects(true);
    httpOpts->setHeadersOnly(true);

    httpHeaders->append(HTTP_OUT_HEADER_ACCEPT, "*/*");
    httpHeaders->append(HTTP_OUT_HEADER_COOKIE, "");

    LLSD result = httpAdapter->getRawAndSuspend(httpRequest, url, httpOpts, httpHeaders);

    mMimeProbe.reset();

    LLSD httpResults = result[LLCoreHttpUtil::HttpCoroutineAdapter::HTTP_RESULTS];
    LLCore::HttpStatus status = LLCoreHttpUtil::HttpCoroutineAdapter::getStatusFromLLSD(httpResults);

    if (!status)
    {
        LL_WARNS() << "Error retrieving media headers." << LL_ENDL;
    }

    if (this->getNumRefs() > 1)
    {   // if there is only a single ref count outstanding it will be the one we took out above...
        // we can skip the rest of this routine

        LLSD resultHeaders = httpResults[LLCoreHttpUtil::HttpCoroutineAdapter::HTTP_RESULTS_HEADERS];

        const std::string& mediaType = resultHeaders[HTTP_IN_HEADER_CONTENT_TYPE].asStringRef();

        std::string::size_type idx1 = mediaType.find_first_of(";");
        std::string mimeType = mediaType.substr(0, idx1);

        // We now no longer need to check the error code returned from the probe.
        // If we have a mime type, use it.  If not, default to the web plugin and let it handle error reporting.
        // The probe was successful.
        if (mimeType.empty())
        {
            // Some sites don't return any content-type header at all.
            // Treat an empty mime type as text/html.
            mimeType = HTTP_CONTENT_TEXT_HTML;
        }

        LL_DEBUGS() << "Media type \"" << mediaType << "\", mime type is \"" << mimeType << "\"" << LL_ENDL;

        // the call to initializeMedia may disconnect the responder, which will clear mMediaImpl.
        // Make a local copy so we can call loadURI() afterwards.

        if (!mimeType.empty())
        {
            if (initializeMedia(mimeType))
            {
                ref();
                LLAppViewer::instance()->postToMainCoro([this]()
                    {
                        loadURI();
                        unref();
                    });

            }
        }

    }
    else
    {
        LL_WARNS() << "LLViewerMediaImpl to be released." << LL_ENDL;
    }

    this->unref();
}

//////////////////////////////////////////////////////////////////////////////////////////
void LLViewerMediaImpl::navigateStop()
{
    if(mMediaSource)
    {
        mMediaSource->browse_stop();
    }
    else if (mUseEmbeddedBrowser)
    {
        LLEmbeddedBrowser::getInstance()->stopLoad(mEmbeddedBrowserId);
    }
}

//////////////////////////////////////////////////////////////////////////////////////////
bool LLViewerMediaImpl::handleKeyHere(KEY key, MASK mask)
{
    bool result = false;
    mLastUserInputTime = LLFrameTimer::getElapsedSeconds(); // see isUserInitiatedNavigation()

    if (mMediaSource || mUseEmbeddedBrowser)
    {
        // Previously swallowed every Ctrl+key combo here (other than
        // Left/Right/Home/End) without forwarding it, on the theory that
        // "menu keys should be handled by the menu system, not passed to UI
        // elements." That's already true by construction well before this
        // function is ever reached: LLViewerWindow::handleKey() checks
        // gMenuBarView/gLoginMenuBarView/gEditMenu's own handleAcceleratorKey()
        // for every Ctrl/Alt combo *before* dispatching to the focused
        // widget's handleKey() (which is what eventually calls this). If a
        // combo were actually bound to a real, enabled menu accelerator
        // (e.g. Ctrl+A -> Edit > Select All), it would already have been
        // consumed there and this function would never run at all -- so
        // reaching this point already proves no menu accelerator claimed
        // it. The blanket swallow was needlessly blocking every OTHER
        // Ctrl+key combo (a page's own Ctrl+K/Ctrl+B/Ctrl+A-select-all-in-
        // a-field, etc.) from ever reaching the browser, for embedded-
        // browser media and the legacy plugin alike.
        LLSD native_key_data = gViewerWindow->getWindow()->getNativeKeyData();
        if (mUseEmbeddedBrowser)
        {
            // Absent on a platform with no embedded-browser keyboard translator
            // yet (Windows, macOS, and Linux/SDL all have one now) -- see
            // LLWindow::getNativeKeyData()'s own comment. Skip rather than send
            // zeroed/garbage data.
            if (native_key_data.has("cef_windows_key_code"))
            {
                LLEmbeddedBrowser::getInstance()->keyEvent(mEmbeddedBrowserId,
                    LLEmbeddedBrowserKeyEventType::RawKeyDown,
                    ll_U32_from_sd(native_key_data["cef_modifiers"]),
                    (int)ll_U32_from_sd(native_key_data["cef_windows_key_code"]),
                    (int)ll_U32_from_sd(native_key_data["cef_native_key_code"]),
                    ll_U32_from_sd(native_key_data["cef_character"]),
                    ll_U32_from_sd(native_key_data["cef_unmodified_character"]),
                    native_key_data["cef_is_system_key"].asBoolean());
                result = true;
            }

            // Select All needs its own explicit call (see selectAll() and
            // kSelectAll's own comment in cefshm_protocol.h) -- confirmed via
            // live testing that the RawKeyDown forward just above, while it
            // does reach CEF correctly, does not by itself trigger Blink's
            // internal select-all in this windowless/OSR embedding (unlike a
            // normal windowed Chrome browser). The legacy CEF plugin handled
            // this the same way: its own key handler called Dullahan's
            // editSelectAll() explicitly rather than relying on the raw key
            // event alone. Ctrl (mapped from Cmd on Mac) with no other
            // modifier, matching the "A" accelerator's own binding in
            // menu_edit.xml/SecondLife.xib.
            if (key == 'A' && mask == MASK_CONTROL)
            {
                selectAll();
            }
        }
        else
        {
            result = mMediaSource->keyEvent(LLPluginClassMedia::KEY_EVENT_DOWN, key, mask, native_key_data);
        }
    }

    return result;
}

//////////////////////////////////////////////////////////////////////////////////////////
bool LLViewerMediaImpl::handleKeyUpHere(KEY key, MASK mask)
{
    bool result = false;

    if (mMediaSource || mUseEmbeddedBrowser)
    {
        // See handleKeyHere()'s own comment -- the menu-accelerator system
        // already had first crack at any Ctrl/Alt combo, upstream in
        // LLViewerWindow::handleKey(), before this function is ever called.
        LLSD native_key_data = gViewerWindow->getWindow()->getNativeKeyData();
        if (mUseEmbeddedBrowser)
        {
            // See handleKeyHere()'s own comment on why this key is checked first.
            if (native_key_data.has("cef_windows_key_code"))
            {
                LLEmbeddedBrowser::getInstance()->keyEvent(mEmbeddedBrowserId,
                    LLEmbeddedBrowserKeyEventType::KeyUp,
                    ll_U32_from_sd(native_key_data["cef_modifiers"]),
                    (int)ll_U32_from_sd(native_key_data["cef_windows_key_code"]),
                    (int)ll_U32_from_sd(native_key_data["cef_native_key_code"]),
                    ll_U32_from_sd(native_key_data["cef_character"]),
                    ll_U32_from_sd(native_key_data["cef_unmodified_character"]),
                    native_key_data["cef_is_system_key"].asBoolean());
                result = true;
            }
        }
        else
        {
            result = mMediaSource->keyEvent(LLPluginClassMedia::KEY_EVENT_UP, key, mask, native_key_data);
        }
    }

    return result;
}

//////////////////////////////////////////////////////////////////////////////////////////
bool LLViewerMediaImpl::handleUnicodeCharHere(llwchar uni_char)
{
    bool result = false;
    mLastUserInputTime = LLFrameTimer::getElapsedSeconds(); // see isUserInitiatedNavigation()

    if (mMediaSource || mUseEmbeddedBrowser)
    {
        // only accept 'printable' characters, plus Enter/Tab -- without these,
        // the browser gets a keydown but no character event, so a page's own
        // submit-on-Enter / focus-on-Tab handling never fires -- sigh...
        if ((uni_char >= 32 // discard 'control' characters
            || uni_char == '\r' || uni_char == '\n' || uni_char == '\t')
            && uni_char != 127) // SDL thinks this is 'delete' - yuck.
        {
            LLSD native_key_data = gViewerWindow->getWindow()->getNativeKeyData();

            if (mUseEmbeddedBrowser)
            {
                // See handleKeyHere()'s own comment on why this key is checked first.
                // character/unmodified_character come straight from uni_char, already
                // the resolved Unicode character at this layer (identical on every
                // platform), rather than re-deriving it from native_key_data.
                if (native_key_data.has("cef_windows_key_code"))
                {
                    LLEmbeddedBrowser::getInstance()->keyEvent(mEmbeddedBrowserId,
                        LLEmbeddedBrowserKeyEventType::Char,
                        ll_U32_from_sd(native_key_data["cef_modifiers"]),
                        (int)uni_char,
                        (int)ll_U32_from_sd(native_key_data["cef_native_key_code"]),
                        (unsigned int)uni_char,
                        (unsigned int)uni_char,
                        native_key_data["cef_is_system_key"].asBoolean());
                }
            }
            else
            {
                mMediaSource->textInput(wstring_to_utf8str(LLWString(1, uni_char)), gKeyboard->currentMask(false), native_key_data);
            }
        }
    }

    return result;
}

//////////////////////////////////////////////////////////////////////////////////////////
bool LLViewerMediaImpl::canNavigateForward()
{
    bool result = false;
    if (mMediaSource)
    {
        result = mMediaSource->getHistoryForwardAvailable();
    }
    else if (mUseEmbeddedBrowser)
    {
        result = LLEmbeddedBrowser::getInstance()->canGoForward(mEmbeddedBrowserId);
    }
    return result;
}

//////////////////////////////////////////////////////////////////////////////////////////
bool LLViewerMediaImpl::canNavigateBack()
{
    bool result = false;
    if (mMediaSource)
    {
        result = mMediaSource->getHistoryBackAvailable();
    }
    else if (mUseEmbeddedBrowser)
    {
        result = LLEmbeddedBrowser::getInstance()->canGoBack(mEmbeddedBrowserId);
    }
    return result;
}

//////////////////////////////////////////////////////////////////////////////////////////
static LLTrace::BlockTimerStatHandle FTM_MEDIA_DO_UPDATE("Do Update");
static LLTrace::BlockTimerStatHandle FTM_MEDIA_GET_DATA("Get Data");
static LLTrace::BlockTimerStatHandle FTM_MEDIA_SET_SUBIMAGE("Set Subimage");


void LLViewerMediaImpl::update()
{
    LL_PROFILE_ZONE_SCOPED_CATEGORY_MEDIA; //LL_RECORD_BLOCK_TIME(FTM_MEDIA_DO_UPDATE);
    if(mMediaSource == NULL && !mUseEmbeddedBrowser)
    {
        if(mPriority == LLPluginClassMedia::PRIORITY_UNLOADED)
        {
            // This media source should not be loaded.
        }
        else if(mPriority <= LLPluginClassMedia::PRIORITY_SLIDESHOW)
        {
            // Don't load new instances that are at PRIORITY_SLIDESHOW or below.  They're just kept around to preserve state.
        }
        else if (!mMimeProbe.expired())
        {
            // this media source is doing a MIME type probe -- don't try loading it again.
        }
        else
        {
            // This media may need to be loaded.
            if(sMediaCreateTimer.hasExpired())
            {
                LL_DEBUGS("PluginPriority") << this << ": creating media based on timer expiration" << LL_ENDL;
                createMediaSource();
                sMediaCreateTimer.setTimerExpirySec(LLVIEWERMEDIA_CREATE_DELAY);
            }
            else
            {
                LL_DEBUGS("PluginPriority") << this << ": NOT creating media (waiting on timer)" << LL_ENDL;
            }
        }
    }
    else if (mMediaSource)
    {
        updateVolume();

        // TODO: this is updated every frame - is this bad?
        // Removing this as part of the post viewer64 media update
        // Removed as not implemented in CEF embedded browser
        // See MAINT-8194 for a more fuller description
        // updateJavascriptObject();
    }


    if(mMediaSource == NULL && !mUseEmbeddedBrowser)
    {
        return;
    }

    if (mUseEmbeddedBrowser)
    {
        // Drain regardless of suspend/visible: matches the plugin path, where an async
        // IPC event from the plugin process is never gated on the viewer's own idle-time
        // suspend flags either -- those only guard the texture-copy step below.
        updateEmbeddedBrowserEvents();

        // Before updateVolume(), so a stream created this frame gets its gain and position
        // straight away.
        updateEmbeddedBrowserAudioSource();

        // Also unconditional, matching the legacy branch's own updateVolume() call
        // above (before its suspend/visible checks) -- audio should mute/unmute
        // based on distance and priority regardless of whether the texture itself
        // is currently being copied.
        updateVolume();

        if (mSuspendUpdates || !mVisible)
        {
            return;
        }
    }
    else
    {
        // A pending texture update on the worker thread reads from the plugin's shared memory.
        // Don't process plugin messages until it's done, they can resize or unmap that memory.
        if (mTextureUpdatePending)
        {
            return;
        }

        // Make sure a navigate doesn't happen during the idle -- it can cause mMediaSource to get destroyed, which can cause a crash.
        setNavigateSuspended(true);

        mMediaSource->idle();

        setNavigateSuspended(false);

        if(mMediaSource == NULL)
        {
            return;
        }

        if(mMediaSource->isPluginExited())
        {
            resetPreviousMediaState();
            destroyMediaSource();
            return;
        }

        if(!mMediaSource->textureValid())
        {
            return;
        }

        if(mSuspendUpdates || !mVisible)
        {
            return;
        }
    }


    LLViewerMediaTexture* media_tex;
    U8* data;
    S32 data_width;
    S32 data_height;
    S32 x_pos;
    S32 y_pos;
    S32 width;
    S32 height;

    if (preMediaTexUpdate(media_tex, data, data_width, data_height, x_pos, y_pos, width, height))
    {
        // TEMPORARY DIAGNOSTIC (see its fields' own comment in llviewermedia.h) -- this
        // tab's own call-to-call interval between successful texture updates, the
        // Viewer-side half of the QA frame-rate-consistency investigation.
        {
            const F64 diag_now = LLFrameTimer::getElapsedSeconds();
            if (mTexUpdateDiagLastTime >= 0.0)
            {
                const F64 interval_ms = (diag_now - mTexUpdateDiagLastTime) * 1000.0;
                ++mTexUpdateDiagCount;
                mTexUpdateDiagIntervalSum   += interval_ms;
                mTexUpdateDiagIntervalSumSq += interval_ms * interval_ms;
                mTexUpdateDiagIntervalMax    = llmax(mTexUpdateDiagIntervalMax, interval_ms);
            }
            mTexUpdateDiagLastTime = diag_now;

            if (mTexUpdateDiagWindowStart < 0.0) mTexUpdateDiagWindowStart = diag_now;
            if (mUseEmbeddedBrowser && mTexUpdateDiagCount > 0 && diag_now - mTexUpdateDiagWindowStart >= 1.0)
            {
                const F64 interval_mean = mTexUpdateDiagIntervalSum / F64(mTexUpdateDiagCount);
                const F64 interval_var  = mTexUpdateDiagIntervalSumSq / F64(mTexUpdateDiagCount) - interval_mean * interval_mean;
                const F64 duration_mean = mTexUpdateDiagCount > 0 ? mTexUpdateDiagDurationSum / F64(mTexUpdateDiagCount) : 0.0;
                const F64 duration_var  = mTexUpdateDiagDurationSumSq / F64(mTexUpdateDiagCount) - duration_mean * duration_mean;
                LL_INFOS("Media") << "[texupdate-stats] url=" << mCurrentMediaURL
                    << " n=" << mTexUpdateDiagCount
                    << " interval_mean=" << interval_mean << "ms interval_stddev=" << sqrt(llmax(interval_var, 0.0))
                    << "ms interval_max=" << mTexUpdateDiagIntervalMax << "ms"
                    << " duration_mean=" << duration_mean << "ms duration_stddev=" << sqrt(llmax(duration_var, 0.0))
                    << "ms duration_max=" << mTexUpdateDiagDurationMax << "ms" << LL_ENDL;

                mTexUpdateDiagCount         = 0;
                mTexUpdateDiagIntervalSum   = 0.0;
                mTexUpdateDiagIntervalSumSq = 0.0;
                mTexUpdateDiagIntervalMax   = 0.0;
                mTexUpdateDiagDurationSum   = 0.0;
                mTexUpdateDiagDurationSumSq = 0.0;
                mTexUpdateDiagDurationMax   = 0.0;
                mTexUpdateDiagWindowStart   = diag_now;
            }
        }

        // Push update to worker thread
        auto main_queue = LLImageGLThread::sEnabledMedia ? mMainQueue.lock() : nullptr;
        // Keep this frame's embedded-browser pixel snapshot (if any) alive for as long as
        // the lambdas below might reference `data`, regardless of what
        // mEmbeddedBrowserFrameSnapshot gets reassigned to by a later frame -- see its
        // declaration in llviewermedia.h. [=, this] below captures this local by value.
        auto embedded_frame_snapshot = mEmbeddedBrowserFrameSnapshot;
        // When only part of the page changed and the GL texture is still the one the
        // previous update made, on the same thread (so that upload is ordered before this
        // one), doMediaTexUpdate() copies the rest of the page from it on the GPU and
        // uploads only the changed part. Anything else -- a new or resized texture, or one
        // replaced by someone else -- gets a whole upload.
        LLImageGL* gl_tex = media_tex->getGLTexture();
        const U32 copy_from = (mLastMediaTexName != 0 && gl_tex && gl_tex->getTexName() == mLastMediaTexName
                               && mLastMediaTexOnWorker == (main_queue != nullptr)) ? mLastMediaTexName : 0;
        mLastMediaTexName = 0;
        if (main_queue)
        {
            mTextureUpdatePending = true;
            ref();  // protect texture from deletion while active on bg queue
            media_tex->ref();
            // data points into the plugin's shared memory, keep the plugin alive until the update is done
            std::shared_ptr<LLPluginClassMedia> media_source = mMediaSource;
            main_queue->postTo(
                mTexUpdateQueue, // Worker thread queue
                [=, this]() // work done on update worker thread
                {
#if LL_IMAGEGL_THREAD_CHECK
                    media_tex->getGLTexture()->mActiveThread = LLThread::currentID();
#endif
                    // TEMPORARY DIAGNOSTIC (see llviewermedia.h) -- runs on the GL worker
                    // thread; written with no lock, see that comment. LLTimer, not
                    // LLFrameTimer: the latter's getElapsedSeconds() only updates once
                    // per Viewer frame, so a start/end pair taken within the same frame
                    // (as this one-call duration always is) would read back identical,
                    // always exactly 0ms regardless of real elapsed time.
                    LLTimer diag_timer;
                    doMediaTexUpdate(media_tex, data, data_width, data_height, x_pos, y_pos, width, height, true, copy_from);
                    const F64 diag_ms = diag_timer.getElapsedTimeF64() * 1000.0;
                    mTexUpdateDiagDurationSum   += diag_ms;
                    mTexUpdateDiagDurationSumSq += diag_ms * diag_ms;
                    mTexUpdateDiagDurationMax    = llmax(mTexUpdateDiagDurationMax, diag_ms);
                },
                [=, this, media_source = std::move(media_source)]() // callback to main thread
                {
#if LL_IMAGEGL_THREAD_CHECK
                    media_tex->getGLTexture()->mActiveThread = LLThread::currentID();
#endif
                    mTextureUpdatePending = false;
                    // The texture name swap was queued before this callback, so the
                    // texture has the new name by now.
                    mLastMediaTexName = mPendingMediaTexName;
                    mLastMediaTexOnWorker = true;
                    media_tex->unref();
                    unref();
                });
        }
        else
        {
            // TEMPORARY DIAGNOSTIC (see llviewermedia.h) -- main thread here. LLTimer, not
            // LLFrameTimer -- see the worker-thread call site's own comment above.
            LLTimer diag_timer;
            doMediaTexUpdate(media_tex, data, data_width, data_height, x_pos, y_pos, width, height, false, copy_from); // otherwise, update on main thread
            const F64 diag_ms = diag_timer.getElapsedTimeF64() * 1000.0;
            mTexUpdateDiagDurationSum   += diag_ms;
            mTexUpdateDiagDurationSumSq += diag_ms * diag_ms;
            mTexUpdateDiagDurationMax    = llmax(mTexUpdateDiagDurationMax, diag_ms);
            mLastMediaTexName = mPendingMediaTexName;
            mLastMediaTexOnWorker = false;
        }
    }
}

bool LLViewerMediaImpl::preMediaTexUpdate(LLViewerMediaTexture*& media_tex, U8*& data, S32& data_width, S32& data_height, S32& x_pos, S32& y_pos, S32& width, S32& height)
{
    LL_PROFILE_ZONE_SCOPED_CATEGORY_MEDIA;

    bool retval = false;

    if (!mTextureUpdatePending)
    {
        if (mUseEmbeddedBrowser)
        {
            // Snapshot the tab's pixel buffer AND the width/height it was produced at
            // in one single locked call, BEFORE deciding the GL texture's size below --
            // rather than a live pointer into LLEmbeddedBrowser's internal storage,
            // since the caller in update() may hand `data` off to an async GL-upload
            // task on another thread, and the source tab can be resized (reallocating
            // its buffer) or destroyed in the meantime. This snapshot is kept alive via
            // mEmbeddedBrowserFrameSnapshot -- see update().
            //
            // Deliberately fed into updateMediaImage() below as its own explicit size,
            // rather than letting it independently re-query getMediaWidth()/
            // getMediaHeight() (which separately re-locks the tab): a resize landing on
            // the embedded-browser update thread between two such independent reads
            // used to size the GL texture for a different resolution than the pixel
            // data actually snapshotted moments later -- a real race, confirmed by
            // testing, that only ever showed up while continuously dragging a floater's
            // resize handle and produced severe, non-recovering pixel corruption.
            //
            // Only when the tab got a new frame since the last update, and then only the
            // part of the page that changed is uploaded (see doMediaTexUpdate()) -- a page
            // that isn't repainting costs no copy and no upload at all. The whole current
            // page is taken anyway when the GL texture doesn't hold the last upload (new,
            // recreated or replaced texture, nothing uploaded yet).
            //
            // The snapshot buffer is kept and reused from one update to the next: a fresh
            // page-sized vector per new frame meant allocating, page-faulting in and freeing
            // megabytes on the main thread every time media painted (every other frame for
            // 30 fps media), which showed as regular frame time spikes. No upload can still
            // be reading it here (see mTextureUpdatePending above); a new one is made only if
            // something else still holds it. While it still holds this tab's last copy, only
            // the part of the page that changed is copied into it.
            if (!mEmbeddedBrowserFrameSnapshot || mEmbeddedBrowserFrameSnapshot.use_count() > 1)
            {
                mEmbeddedBrowserFrameSnapshot = std::make_shared<std::vector<U8>>();
                mEmbeddedBrowserFrameSnapshotTab = -1;
            }
            std::vector<U8>& snapshot = *mEmbeddedBrowserFrameSnapshot;
            const bool snapshot_current = (mEmbeddedBrowserFrameSnapshotTab == (S64)mEmbeddedBrowserId);
            unsigned int media_width = 0;
            unsigned int media_height = 0;
            unsigned int dirty_x = 0;
            unsigned int dirty_y = 0;
            unsigned int dirty_width = 0;
            unsigned int dirty_height = 0;
            bool copied = LLEmbeddedBrowser::getInstance()->copyNewPixels(mEmbeddedBrowserId, snapshot, media_width, media_height,
                                                                         dirty_x, dirty_y, dirty_width, dirty_height, false,
                                                                         snapshot_current);
            if (!copied)
            {
                LLViewerMediaTexture* current_tex = LLViewerTextureManager::findMediaTexture(mTextureId);
                LLImageGL* current_gl_tex = current_tex ? current_tex->getGLTexture() : nullptr;
                if (!mNeedsNewTexture && current_gl_tex && mLastMediaTexName != 0
                    && current_gl_tex->getTexName() == mLastMediaTexName)
                {
                    // Nothing new to upload, but faces added since still need switching
                    // to the media texture (see LLViewerMediaTexture::setPlaying()).
                    current_tex->setPlaying(true);
                    return false;
                }
                copied = LLEmbeddedBrowser::getInstance()->copyNewPixels(mEmbeddedBrowserId, snapshot, media_width, media_height,
                                                                        dirty_x, dirty_y, dirty_width, dirty_height, true);
            }
            if (copied)
            {
                // Whether or not it is uploaded below, the buffer now matches the tab.
                mEmbeddedBrowserFrameSnapshotTab = (S64)mEmbeddedBrowserId;
            }

            media_tex = updateMediaImage((S32)media_width, (S32)media_height);

            if (media_tex)
            {
                // Since we're updating this texture, we know it's playing.  Tell the texture to do its replacement magic so it gets rendered.
                media_tex->setPlaying(true);

                x_pos = (S32)dirty_x;
                y_pos = (S32)dirty_y;
                width = (S32)dirty_width;
                height = (S32)dirty_height;
                data_width = (S32)media_width;
                data_height = (S32)media_height;

                if (copied && width > 0 && height > 0)
                {
                    data = mEmbeddedBrowserFrameSnapshot->data();
                    retval = true;
                }
            }
        }
        else
        {
            media_tex = updateMediaImage();

            if (media_tex && mMediaSource)
            {
                LLRect dirty_rect;
                S32 media_width = mMediaSource->getTextureWidth();
                S32 media_height = mMediaSource->getTextureHeight();
                //S32 media_depth = mMediaSource->getTextureDepth();

                // Since we're updating this texture, we know it's playing.  Tell the texture to do its replacement magic so it gets rendered.
                media_tex->setPlaying(true);

                if (mMediaSource->getDirty(&dirty_rect))
                {
                    // Constrain the dirty rect to be inside the texture
                    x_pos = llmax(dirty_rect.mLeft, 0);
                    y_pos = llmax(dirty_rect.mBottom, 0);
                    width = llmin(dirty_rect.mRight, media_width) - x_pos;
                    height = llmin(dirty_rect.mTop, media_height) - y_pos;

                    if (width > 0 && height > 0)
                    {
                        data = mMediaSource->getBitsData();
                        data_width = mMediaSource->getWidth();
                        data_height = mMediaSource->getHeight();

                        if (data != NULL)
                        {
                            // data is ready to be copied to GL
                            retval = true;
                        }
                    }

                    mMediaSource->resetDirty();
                }
            }
        }
    }

    return retval;
}

//////////////////////////////////////////////////////////////////////////////////////////
void LLViewerMediaImpl::doMediaTexUpdate(LLViewerMediaTexture* media_tex, U8* data, S32 data_width, S32 data_height, S32 x_pos, S32 y_pos, S32 width, S32 height, bool sync, U32 copy_from)
{
    LL_PROFILE_ZONE_SCOPED_CATEGORY_MEDIA;
    LLCoros::LockType lock(mLock); // don't allow media source tear-down during update

    // wrap "data" in an LLImageRaw but do NOT make a copy
    LLPointer<LLImageRaw> raw = new LLImageRaw(data, media_tex->getWidth(), media_tex->getHeight(), media_tex->getComponents(), true);

    // *NOTE: Recreating the GL texture each media update may seem wasteful
    // (note the texture creation in preMediaTexUpdate), however, it apparently
    // prevents GL calls from blocking, due to poor bookkeeping of state of
    // updated textures by the OpenGL implementation. (Windows 10/Nvidia)
    // -Cosmic,2023-04-04
    // Allocate GL texture based on LLImageRaw but do NOT copy to GL
    LLGLuint tex_name = 0;
    if (!media_tex->createGLTexture(0, raw, 0, true, LLGLTexture::OTHER, true, &tex_name))
    {
        LL_WARNS("Media") << "Failed to create media texture" << LL_ENDL;
    }

    // The new texture starts out undefined. When only part of the page changed, the
    // previous texture (copy_from, see update()) is copied into it on the GPU, which costs
    // no CPU time and no bus transfer, and only the changed part is uploaded; otherwise
    // the whole page is. The dirty rect is in the same (bottom-up) rows as the data and
    // the texture.
    {
        const S32 tex_width = media_tex->getWidth();
        const S32 tex_height = media_tex->getHeight();
        const S32 full_width = llmin(data_width, tex_width);
        const S32 full_height = llmin(data_height, tex_height);
        if (x_pos > 0 || y_pos > 0 || width < full_width || height < full_height)
        {
            bool copied = false;
#if !LL_DARWIN // glCopyImageSubData needs OpenGL 4.3
            if (copy_from != 0 && tex_name != 0 && copy_from != tex_name && glCopyImageSubData)
            {
                glCopyImageSubData(copy_from, GL_TEXTURE_2D, 0, 0, 0, 0, tex_name, GL_TEXTURE_2D, 0, 0, 0, 0, tex_width, tex_height, 1);
                copied = true;
                // On the main thread setSubImage() may upload a partial width line by
                // line (see should_stagger_image_set()): a tall change goes as whole rows
                // in batches of 32 lines instead.
                if (!sync && height > 64)
                {
                    x_pos = 0;
                    width = full_width;
                    const S32 height32 = (height + 31) & ~31;
                    if (height32 <= full_height)
                    {
                        y_pos = llmin(y_pos, full_height - height32);
                        height = height32;
                    }
                }
            }
#endif
            if (!copied)
            {
                x_pos = 0;
                y_pos = 0;
                width = full_width;
                height = full_height;
            }
        }
        mPendingMediaTexName = tex_name;
    }

    // copy just the subimage covered by the image raw to GL
    media_tex->setSubImage(data, data_width, data_height, x_pos, y_pos, width, height, tex_name);

    if (sync)
    {
        media_tex->getGLTexture()->syncToMainThread(tex_name);
    }
    else
    {
        media_tex->getGLTexture()->syncTexName(tex_name);
    }

    // release the data pointer before freeing raw so LLImageRaw destructor doesn't
    // free memory at data pointer
    raw->releaseData();
}

//////////////////////////////////////////////////////////////////////////////////////////
void LLViewerMediaImpl::updateImagesMediaStreams()
{
}

//////////////////////////////////////////////////////////////////////////////////////////
LLViewerMediaTexture* LLViewerMediaImpl::updateMediaImage(S32 embedded_browser_width, S32 embedded_browser_height)
{
    LL_PROFILE_ZONE_SCOPED_CATEGORY_MEDIA;
    llassert(!gCubeSnapshot);
    if (!mMediaSource && !mUseEmbeddedBrowser)
    {
        return nullptr; // not ready for updating
    }

    //llassert(!mTextureId.isNull());
    // *TODO: Consider enabling mipmaps (they have been disabled for a long time). Likely has a significant performance impact for tiled/high texture repeat media. Mip generation in a shader may also be an option if necessary.
    LLViewerMediaTexture* media_tex = LLViewerTextureManager::getMediaTexture( mTextureId, USE_MIPMAPS );

    if (mUseEmbeddedBrowser)
    {
        // LLImageGL::setSize() requires power-of-two dimensions, so the GL texture is
        // allocated at the padded size and the actual (non-power-of-two) media content
        // is copied into its top-left corner by doMediaTexUpdate()'s setSubImage() call.
        //
        // media_width/media_height MUST come from the caller's own snapshot
        // (embedded_browser_width/height), not a fresh getMediaWidth()/getMediaHeight()
        // query here -- those separately re-lock the tab and can return a DIFFERENT size
        // than whatever preMediaTexUpdate() is about to hand to copyPixels() moments
        // later, if a resize lands on the embedded-browser update thread in between the
        // two calls. That's a genuine race, confirmed by real testing: it only ever
        // showed up while continuously dragging a floater's resize handle (which fires
        // many resize requests in rapid succession), never for an occasional in-world
        // prim resize, and produced severe, non-recovering pixel corruption -- the GL
        // texture ends up sized for one resolution while the actual pixel data snapshot
        // is for a different one. Falling back to a fresh query here only when the
        // caller has no snapshot yet (embedded_browser_width < 0) keeps this safe to
        // call from anywhere else in the future without a snapshot on hand.
        S32 media_width = (embedded_browser_width >= 0) ? embedded_browser_width : getMediaWidth();
        S32 media_height = (embedded_browser_height >= 0) ? embedded_browser_height : getMediaHeight();
        // Derived from the SAME media_width/media_height above, not via
        // getMediaTextureWidth()/getMediaTextureHeight() -- those compute
        // nextPowerOfTwoEmbeddedBrowser(getMediaWidth()) internally, which is exactly
        // the same kind of independent re-query this fix exists to avoid.
        S32 texture_width = nextPowerOfTwoEmbeddedBrowser(media_width);
        S32 texture_height = nextPowerOfTwoEmbeddedBrowser(media_height);
        const S32 texture_depth = 4;

        if ( mNeedsNewTexture
            || (media_tex->getWidth() != texture_width)
            || (media_tex->getHeight() != texture_height)
            )
        {
            media_tex->destroyGLTexture();

            LLPointer<LLImageRaw> raw = new LLImageRaw(texture_width, texture_height, texture_depth);
            raw->clear(int(mBackgroundColor.mV[VX] * 255.0f), int(mBackgroundColor.mV[VY] * 255.0f), int(mBackgroundColor.mV[VZ] * 255.0f), 0xff);

            // llembeddedbrowser's pixel buffer is CEF's native OnPaint byte order (BGRA),
            // same as llshmframe's own documented convention -- unlike the CEF-plugin path
            // just below, there's no LLPluginClassMedia to ask via getTextureFormatPrimary(),
            // so this has to know that byte order explicitly rather than assuming RGBA.
            media_tex->setExplicitFormat(GL_RGBA, GL_BGRA, GL_UNSIGNED_BYTE, false);

            int discard_level = 0;
            if (!media_tex->createGLTexture(discard_level, raw))
            {
                LL_WARNS("Media") << "Failed to create media texture" << LL_ENDL;
            }

            mNeedsNewTexture = false;
            mLastMediaTexName = 0; // the next update fills the new texture whole
            mTextureUsedWidth = media_width;
            mTextureUsedHeight = media_height;
        }

        return media_tex;
    }

    if ( mNeedsNewTexture
        || (media_tex->getWidth() != mMediaSource->getTextureWidth())
        || (media_tex->getHeight() != mMediaSource->getTextureHeight())
        || (mTextureUsedWidth != mMediaSource->getWidth())
        || (mTextureUsedHeight != mMediaSource->getHeight())
        )
    {
        LL_DEBUGS("Media") << "initializing media placeholder" << LL_ENDL;
        LL_DEBUGS("Media") << "movie image id " << mTextureId << LL_ENDL;

        int texture_width = mMediaSource->getTextureWidth();
        int texture_height = mMediaSource->getTextureHeight();
        int texture_depth = mMediaSource->getTextureDepth();

        // MEDIAOPT: check to see if size actually changed before doing work
        media_tex->destroyGLTexture();

        // MEDIAOPT: seems insane that we actually have to make an imageraw then
        // immediately discard it
        LLPointer<LLImageRaw> raw = new LLImageRaw(texture_width, texture_height, texture_depth);
        // Clear the texture to the background color, ignoring alpha.
        // convert background color channels from [0.0, 1.0] to [0, 255];
        raw->clear(int(mBackgroundColor.mV[VX] * 255.0f), int(mBackgroundColor.mV[VY] * 255.0f), int(mBackgroundColor.mV[VZ] * 255.0f), 0xff);

        // ask media source for correct GL image format constants
        media_tex->setExplicitFormat(mMediaSource->getTextureFormatInternal(),
            mMediaSource->getTextureFormatPrimary(),
            mMediaSource->getTextureFormatType(),
            mMediaSource->getTextureFormatSwapBytes());

        int discard_level = 0;
        if (!media_tex->createGLTexture(discard_level, raw))
        {
            LL_WARNS("Media") << "Failed to create media texture" << LL_ENDL;
        }

        // MEDIAOPT: set this dynamically on play/stop
        // FIXME
//      media_tex->mIsMediaTexture = true;
        mNeedsNewTexture = false;
        mLastMediaTexName = 0; // the next update fills the new texture whole

        // If the amount of the texture being drawn by the media goes down in either width or height,
        // recreate the texture to avoid leaving parts of the old image behind.
        mTextureUsedWidth = mMediaSource->getWidth();
        mTextureUsedHeight = mMediaSource->getHeight();
    }
    return media_tex;
}


//////////////////////////////////////////////////////////////////////////////////////////
LLUUID LLViewerMediaImpl::getMediaTextureID() const
{
    return mTextureId;
}

//////////////////////////////////////////////////////////////////////////////////////////
void LLViewerMediaImpl::setVisible(bool visible)
{
    mVisible = visible;

    if(mVisible)
    {
        if(mMediaSource && mMediaSource->isPluginExited())
        {
            destroyMediaSource();
        }

        if(!mMediaSource)
        {
            createMediaSource();
        }
    }
}

//////////////////////////////////////////////////////////////////////////////////////////
void LLViewerMediaImpl::mouseCapture()
{
    gFocusMgr.setMouseCapture(this);
}

//////////////////////////////////////////////////////////////////////////////////////////
void LLViewerMediaImpl::scaleMouse(S32 *mouse_x, S32 *mouse_y)
{
#if 0
    S32 media_width, media_height;
    S32 texture_width, texture_height;
    getMediaSize( &media_width, &media_height );
    getTextureSize( &texture_width, &texture_height );
    S32 y_delta = texture_height - media_height;

    *mouse_y -= y_delta;
#endif
}



//////////////////////////////////////////////////////////////////////////////////////////
bool LLViewerMediaImpl::isMediaTimeBased()
{
    bool result = false;

    if(mMediaSource)
    {
        result = mMediaSource->pluginSupportsMediaTime();
    }

    return result;
}

//////////////////////////////////////////////////////////////////////////////////////////
bool LLViewerMediaImpl::isMediaPlaying()
{
    bool result = false;

    if(mMediaSource)
    {
        EMediaStatus status = mMediaSource->getStatus();
        if(status == MEDIA_PLAYING || status == MEDIA_LOADING)
            result = true;
    }

    return result;
}
//////////////////////////////////////////////////////////////////////////////////////////
bool LLViewerMediaImpl::isMediaPaused()
{
    bool result = false;

    if(mMediaSource)
    {
        if(mMediaSource->getStatus() == MEDIA_PAUSED)
            result = true;
    }

    return result;
}

//////////////////////////////////////////////////////////////////////////////////////////
//
bool LLViewerMediaImpl::hasMedia() const
{
    return mMediaSource != NULL;
}

//////////////////////////////////////////////////////////////////////////////////////////
bool LLViewerMediaImpl::isTextureReady() const
{
    if (mUseEmbeddedBrowser)
    {
        return LLEmbeddedBrowser::getInstance()->getPixels(mEmbeddedBrowserId) != NULL;
    }
    return mMediaSource && mMediaSource->textureValid();
}

//////////////////////////////////////////////////////////////////////////////////////////
S32 LLViewerMediaImpl::getMediaWidth() const
{
    if (mUseEmbeddedBrowser)
    {
        return (S32)LLEmbeddedBrowser::getInstance()->getWidth(mEmbeddedBrowserId);
    }
    return mMediaSource ? mMediaSource->getWidth() : 0;
}

//////////////////////////////////////////////////////////////////////////////////////////
S32 LLViewerMediaImpl::getMediaHeight() const
{
    if (mUseEmbeddedBrowser)
    {
        return (S32)LLEmbeddedBrowser::getInstance()->getHeight(mEmbeddedBrowserId);
    }
    return mMediaSource ? mMediaSource->getHeight() : 0;
}

//////////////////////////////////////////////////////////////////////////////////////////
S32 LLViewerMediaImpl::getMediaTextureWidth() const
{
    if (mUseEmbeddedBrowser)
    {
        return nextPowerOfTwoEmbeddedBrowser(getMediaWidth());
    }
    return mMediaSource ? mMediaSource->getTextureWidth() : 0;
}

//////////////////////////////////////////////////////////////////////////////////////////
S32 LLViewerMediaImpl::getMediaTextureHeight() const
{
    if (mUseEmbeddedBrowser)
    {
        return nextPowerOfTwoEmbeddedBrowser(getMediaHeight());
    }
    return mMediaSource ? mMediaSource->getTextureHeight() : 0;
}

//////////////////////////////////////////////////////////////////////////////////////////
bool LLViewerMediaImpl::getMediaTextureCoordsOpenGL() const
{
    if (mUseEmbeddedBrowser)
    {
        // LLEmbeddedBrowserTab::update() now flips its buffer to bottom-up rows to match
        // what prim-face rendering has always assumed (see the row-flip there), so this
        // buffer is GL-native, same as the plugin path reporting coords_opengl == true.
        return true;
    }
    return mMediaSource && mMediaSource->getTextureCoordsOpenGL();
}

//////////////////////////////////////////////////////////////////////////////////////////
std::string LLViewerMediaImpl::getMediaName() const
{
    if (mUseEmbeddedBrowser)
    {
        return mEmbeddedBrowserTitle;
    }
    return mMediaSource ? mMediaSource->getMediaName() : LLStringUtil::null;
}

//////////////////////////////////////////////////////////////////////////////////////////
// Maps a subset of llCefCursorType's ordinals (see llCefBrowserHandle.h, not visible from
// here -- this only crosses the wire as an opaque uint32, see cefshm_protocol.h's
// kEventCursorChanged) to the closest ECursorType, matching getCursorFromString()'s string
// table above it in spirit. Deliberately partial: the common pointer/text/link/wait/resize
// cursors a web page actually uses, not an exhaustive 1:1 of every llCefCursorType value --
// anything else (single-direction resize, panning, column/row resize, custom images, etc.)
// falls back to the plain arrow rather than misrepresenting a cursor SL has no equivalent
// for. Fragile by ordinal position: would silently mismap if llCefCursorType's own ordering
// ever changes, since nothing on this side re-derives it from the enum itself.
static ECursorType cursorTypeFromEmbeddedBrowserCursor(unsigned int cef_cursor_type)
{
    switch (cef_cursor_type)
    {
        case 0: return UI_CURSOR_ARROW;    // Pointer
        case 1: return UI_CURSOR_CROSS;    // Cross
        case 2: return UI_CURSOR_HAND;     // Hand
        case 3: return UI_CURSOR_IBEAM;    // IBeam
        case 4: return UI_CURSOR_WAIT;     // Wait
        case 14: return UI_CURSOR_SIZENS;   // NorthSouthResize
        case 15: return UI_CURSOR_SIZEWE;   // EastWestResize
        case 16: return UI_CURSOR_SIZENESW; // NorthEastSouthWestResize
        case 17: return UI_CURSOR_SIZENWSE; // NorthWestSouthEastResize
        default: return UI_CURSOR_ARROW;
    }
}

void LLViewerMediaImpl::updateEmbeddedBrowserEvents()
{
    LLEmbeddedBrowserEvent event;
    while (LLEmbeddedBrowser::getInstance()->popEvent(mEmbeddedBrowserId, event))
    {
        switch (event.type)
        {
            case LLEmbeddedBrowserEventType::LoadStart:
                emitEvent(nullptr, LLViewerMediaObserver::MEDIA_EVENT_NAVIGATE_BEGIN);
                break;

            case LLEmbeddedBrowserEventType::LoadEnd:
                if (mEmbeddedBrowserBackend == LLEmbeddedBrowserBackend::Cef)
                {
                    // A fresh page has a fresh DOM/JS global scope -- any earlier
                    // MutationObserver this tab registered is gone with it, so the
                    // setup script (see its own comment) needs re-injecting on every
                    // navigation, not just the first. mEmbeddedBrowserCefVolume is the
                    // last real volume updateVolume() computed; -1.f only if this
                    // fires before that has ever run once (unlikely in practice, but
                    // possible), in which case default to full volume rather than 0.
                    F32 current_volume = (mEmbeddedBrowserCefVolume >= 0.0f) ? mEmbeddedBrowserCefVolume : 1.0f;
                    executeJavaScript(buildEmbeddedBrowserVolumeSetupScript(current_volume));
                }
                emitEvent(nullptr, LLViewerMediaObserver::MEDIA_EVENT_NAVIGATE_COMPLETE);
                break;

            case LLEmbeddedBrowserEventType::TitleChanged:
                mEmbeddedBrowserTitle = event.mText;
                emitEvent(nullptr, LLViewerMediaObserver::MEDIA_EVENT_NAME_CHANGED);
                break;

            case LLEmbeddedBrowserEventType::AddressChanged:
            {
                // Cached so observers that need a real URL (rather than the LLPluginClassMedia*
                // they'd normally read one from) have somewhere safe to get it -- see the
                // handleMediaEvent patches in llmediactrl.cpp and elsewhere.
                bool url_changed = (event.mText != mCurrentMediaURL);
                mCurrentMediaURL = event.mText;
                emitEvent(nullptr, LLViewerMediaObserver::MEDIA_EVENT_LOCATION_CHANGED);

                // The legacy plugin path reports a navigated-to URL back to the simulator
                // (so every OTHER resident's own media impl learns a real, playable
                // current_url instead of the permanently empty one home_url-only media
                // starts with) via LLVOVolume::mediaEvent()'s mNavState state machine --
                // but every mNavState transition lives inside handleMediaEvent(), the
                // LLPluginClassMediaOwner callback the embedded-browser path never goes
                // through (see its own "never invoked for embedded browser" comment
                // elsewhere in this file). mNavState therefore never leaves its default
                // for embedded-browser media, so that broadcast silently never fires --
                // confirmed via a real cross-viewer repro where a bystander's legacy
                // Viewer showed the media in Nearby Media but could never play it, since
                // its own current_url from the sim stayed empty forever. Call
                // mediaNavigated() directly instead of trying to route through that
                // plugin-shaped state machine -- its body only ever uses impl/
                // new_location, never the plugin pointer, so nullptr is safe here.
                //
                // Only for a URL change the user made, though: every Viewer that has this
                // media loaded sees the same URL changes, and the legacy path's mNavState
                // only ever reported the first location change of a navigation that wasn't
                // server-directed. Without that, every bystander's Viewer sent the page's
                // own script redirects, ad rotations and error pages to the simulator as
                // the face's URL, echoed back URLs the simulator itself had just sent
                // (navigateTo() clears mCurrentMediaURL, so even the server-directed load
                // counts as a change), and for a bystander without interact permission a
                // home/current URL that redirects bounced back and reloaded in a loop
                // (mediaNavigated() -> mediaNavigateBounceBack() -> navigateTo() ->
                // redirect -> AddressChanged again).
                if (url_changed && isUserInitiatedNavigation() && !isBrowserInternalURL(mCurrentMediaURL))
                {
                    for (LLVOVolume* obj : mObjectList)
                    {
                        obj->mediaNavigated(this, nullptr, mCurrentMediaURL);
                    }
                }
                break;
            }

            case LLEmbeddedBrowserEventType::CursorChanged:
                mLastSetCursor = cursorTypeFromEmbeddedBrowserCursor(event.mValue);
                emitEvent(nullptr, LLViewerMediaObserver::MEDIA_EVENT_CURSOR_CHANGED);
                break;

            case LLEmbeddedBrowserEventType::ClickLinkHref:
                // Mirrors LLPluginClassMedia's own handling of the plugin's "click_href"
                // message (see llpluginclassmedia.cpp) -- the UUID is generated here, at the
                // owner layer, rather than carried over shm, for the same reason: it only
                // needs to identify this click to code further upstream (e.g. a popup
                // notification), not to the producer/CEF side.
                mEmbeddedClickURL    = event.mText;
                mEmbeddedClickTarget = event.mTarget;
                mEmbeddedClickUUID   = LLUUID::generateNewID().asString();
                emitEvent(nullptr, LLViewerMediaObserver::MEDIA_EVENT_CLICK_LINK_HREF);
                break;

            case LLEmbeddedBrowserEventType::ClickLinkNoFollow:
                // Mirrors handleMediaEvent()'s own MEDIA_EVENT_CLICK_LINK_NOFOLLOW case just
                // below -- that one only ever runs for the plugin path (it's this class's own
                // LLPluginClassMediaOwner callback, never invoked for embedded browser), so
                // the actual SLURL dispatch needs doing here too rather than relying on
                // LLMediaCtrl's copy of this case, which is log-only.
                //
                // This event only ever fires for a scheme CEF itself refused to navigate to
                // (see SetOnCustomSchemeURLCallback in llcefproducer.cpp) -- e.g. a clicked
                // rtsp:// link inside an otherwise-CEF page. dispatch() returns false for
                // anything that isn't a secondlife:// SLURL, so fall back to navigateTo() in
                // that case: it re-evaluates chooseEmbeddedBrowserBackend() and will recreate
                // this slot as LibVLC-backed if the scheme demands it, exactly as typing the
                // same URL into an address bar already does.
                mEmbeddedClickURL     = event.mText;
                mEmbeddedClickNavType = event.mUserGesture ? "clicked" : "navigated";
                if (!LLURLDispatcher::dispatch(mEmbeddedClickURL, mEmbeddedClickNavType, NULL, mTrustedBrowser))
                {
                    navigateTo(mEmbeddedClickURL);
                }
                emitEvent(nullptr, LLViewerMediaObserver::MEDIA_EVENT_CLICK_LINK_NOFOLLOW);
                break;

            case LLEmbeddedBrowserEventType::LoadError:
                // CEF failed to navigate here and has already rendered its own built-in
                // error page -- e.g. a clicked-in-page "rtsp://" link, a scheme CEF's own
                // URL parser recognizes but has no protocol handler for. That case isn't
                // caught by ClickLinkNoFollow above (its custom-scheme set is effectively
                // just "secondlife://"), so it lands here instead. Only act when the failed
                // URL is one chooseEmbeddedBrowserBackend() would route to a different
                // backend than this slot's current one -- an ordinary load failure (bad
                // DNS, 404, etc.) keeps the same backend, so this is a no-op for those.
                if (chooseEmbeddedBrowserBackend(event.mText, mUsedInUI) != mEmbeddedBrowserBackend)
                {
                    navigateTo(event.mText);
                }
                break;

            case LLEmbeddedBrowserEventType::FileDialogRequest:
            {
                mEmbeddedFileDialogId = event.mDialogId;

                // Mode is an llCefFileDialogMode ordinal (see cefshm_protocol.h) -- kept as a
                // plain int rather than pulling in llcefbrowser's own enum, same reasoning as
                // kEventCursorChanged's llCefCursorType. Open/OpenMultiple mirrors this class's
                // own MEDIA_EVENT_PICK_FILE_REQUEST handling further below (which only ever runs
                // for the plugin path); Save is left to LLMediaCtrl's existing FILE_DOWNLOAD
                // handling (mAllowFileDownload-gated) via the emitEvent() below, since that gate
                // is owned by the widget, not this class.
                switch (event.mValue)
                {
                    case 0: // Open
                    case 1: // OpenMultiple
                        (new LLEmbeddedMediaFilePicker(this, LLFilePicker::FFLOAD_ALL, event.mValue == 1))->getFile();
                        emitEvent(nullptr, LLViewerMediaObserver::MEDIA_EVENT_PICK_FILE_REQUEST);
                        break;

                    case 3: // Save
                        mEmbeddedFileDownloadFilename = event.mText;
                        emitEvent(nullptr, LLViewerMediaObserver::MEDIA_EVENT_FILE_DOWNLOAD);
                        break;

                    default: // OpenFolder (2), or anything unrecognized -- not supported, matching
                             // the legacy CEF plugin's own onFileDialog(), which silently returns
                             // an empty response for any dialog_type it doesn't explicitly handle.
                        respondToFileDialog(std::vector<std::string>());
                        break;
                }
                break;
            }

            case LLEmbeddedBrowserEventType::AuthRequest:
            {
                // Same notification/substitutions the legacy plugin's own
                // MEDIA_EVENT_AUTH_REQUEST case used (see LLViewerMediaImpl::
                // handleMediaEvent below) -- just sourced from the wire event
                // instead of plugin->getAuthURL()/getAuthRealm(), since there's
                // no LLPluginClassMedia object to ask here.
                mEmbeddedAuthRequestId = event.mDialogId;

                LLNotification::Params auth_request_params;
                auth_request_params.name = "AuthRequest";
                LLSD args;
                args["HOST_NAME"] = event.mText;
                args["REALM"] = event.mTarget;
                auth_request_params.substitutions = args;
                auth_request_params.payload = LLSD().with("media_id", mTextureId);
                auth_request_params.functor.function = boost::bind(&LLViewerMedia::authSubmitCallback, _1, _2);
                LLNotificationPtr auth_notification = LLNotifications::instance().add(auth_request_params);
                // See focus()'s own comment -- lets a later look-away find and
                // cancel this specific notification rather than leaving it to
                // persist regardless of what's focused.
                mEmbeddedAuthNotificationId = auth_notification ? auth_notification->id() : LLUUID::null;
                break;
            }

            case LLEmbeddedBrowserEventType::RenderProcessTerminated:
            {
                // The producer's browser library reloads the page by itself, waiting longer
                // each time for a page that keeps crashing -- just make it visible in the log.
                LLURI uri(getCurrentMediaURL());
                std::string url = uri.query().empty() ? getCurrentMediaURL() :
                    uri.scheme() + "://" + uri.authority() + uri.path(); // without the query
                LL_WARNS("Media") << "Embedded-browser renderer process terminated (status " << event.mValue
                    << ", error " << event.mErrorCode << "), id=" << mTextureId << ", url=" << url
                    << " -- the page reloads by itself" << LL_ENDL;
                break;
            }

            case LLEmbeddedBrowserEventType::BeforeBrowse:
                // See isUserInitiatedNavigation(). A server redirect keeps the gesture of the
                // navigation it redirects.
                if (!event.mIsRedirect)
                {
                    mEmbeddedNavigationGestureKnown = true;
                    mEmbeddedNavigationUserGesture = event.mUserGesture;
                }
                break;

            case LLEmbeddedBrowserEventType::StatusTextChanged:
                mEmbeddedStatusText = event.mText;
                emitEvent(nullptr, LLViewerMediaObserver::MEDIA_EVENT_STATUS_TEXT_CHANGED);
                break;

            case LLEmbeddedBrowserEventType::ConsoleMessage:
                // Matches MediaPluginCEF::onConsoleMessageCallback()'s own format exactly (see
                // media_plugin_cef.cpp) -- LLMediaCtrlListener::getMediaText() searches this text
                // for its PAGE_TEXT_EXTRACT_MARKER, so the console.log() argument (event.mText)
                // needs to survive intact somewhere in here, which it does regardless of the
                // surrounding wording.
                mEmbeddedDebugMessageText = "Console message: " + event.mText + " in file(" +
                                             event.mTarget + ") at line " + std::to_string(event.mValue);
                emitEvent(nullptr, LLViewerMediaObserver::MEDIA_EVENT_DEBUG_MESSAGE);
                break;

            case LLEmbeddedBrowserEventType::JSQuery:
            {
                // See LLJSBridge's own comment -- this class has no opinion about what
                // any particular "cmd" means, it just parses/dispatches/serializes.
                LLJSBridge::Result result = LLJSBridge::getInstance()->dispatch(event.mText);
                LLEmbeddedBrowser::getInstance()->respondToQuery(mEmbeddedBrowserId, event.mDialogId,
                                                                  result.success, result.body);
                break;
            }

            case LLEmbeddedBrowserEventType::ProducerDisconnected:
                // Don't act (or alert) immediately -- see
                // EMBEDDED_BROWSER_DISCONNECT_GRACE_PERIOD's own comment. Only becomes a
                // real MEDIA_EVENT_PLUGIN_FAILED/alert if the grace-period check below
                // still finds us disconnected once it expires.
                mEmbeddedDisconnectPending = true;
                mEmbeddedDisconnectTimer.setTimerExpirySec(EMBEDDED_BROWSER_DISCONNECT_GRACE_PERIOD);
                break;

            case LLEmbeddedBrowserEventType::ProducerReconnected:
                // connectToProducer() already re-sent the last URL, so a fresh LoadStart/
                // LoadEnd pair (and the usual NAVIGATE_BEGIN/COMPLETE they drive) is on its way
                // through the normal event path once the page reloads -- nothing else to redo
                // here beyond letting this media be considered live again. Also cancels any
                // still-pending disconnect from the grace-period check below, so a disconnect
                // that reconnected within the window never turns into an alert at all.
                mEmbeddedDisconnectPending = false;
                mMediaSourceFailed = false;
                break;
        }
    }

    if (mEmbeddedDisconnectPending && mEmbeddedDisconnectTimer.hasExpired())
    {
        // Mirrors this class's own MEDIA_EVENT_PLUGIN_FAILED handling further below
        // (mMediaSourceFailed/resetPreviousMediaState), except that one's own
        // notification is deliberately left disabled (see the "getting called every
        // frame" comment there) because that path can re-fire every frame while the
        // plugin is stuck failing to load. This one is safe to actually show: it only
        // fires once per outage, right here, when the grace period elapses without a
        // ProducerReconnected having cancelled it above.
        mEmbeddedDisconnectPending = false;
        mMediaSourceFailed = true;
        resetPreviousMediaState();
        {
            // Not LLMIMETypes::implType(mCurrentMimeType) here -- that maps to
            // "media_plugin_cef", which names the legacy plugin backend's DLL and
            // is actively wrong for this backend: there's no such plugin process
            // behind an embedded-browser failure, just a dead cefshm_producer.
            LLSD args;
            args["REASON"] = "Media Provider failed";
            LLNotificationsUtil::add("EmbeddedBrowserFailed", args);
        }
        emitEvent(nullptr, LLViewerMediaObserver::MEDIA_EVENT_PLUGIN_FAILED);
    }
}

void LLViewerMediaImpl::respondToFileDialog(const std::vector<std::string>& filePaths)
{
    LLEmbeddedBrowser::getInstance()->respondToFileDialog(mEmbeddedBrowserId, mEmbeddedFileDialogId, filePaths);
}

//////////////////////////////////////////////////////////////////////////////////////////
//
void LLViewerMediaImpl::resetPreviousMediaState()
{
    mPreviousMediaState = MEDIA_NONE;
    mPreviousMediaTime = 0.0f;
}


//////////////////////////////////////////////////////////////////////////////////////////
//
void LLViewerMediaImpl::setDisabled(bool disabled, bool forcePlayOnEnable)
{
    if(mIsDisabled != disabled)
    {
        // Only do this on actual state transitions.
        mIsDisabled = disabled;

        if(mIsDisabled)
        {
            // We just disabled this media.  Clear all state.
            unload();
        }
        else
        {
            // We just (re)enabled this media.  Do a navigate if auto-play is in order.
            if(isAutoPlayable() || forcePlayOnEnable)
            {
                navigateTo(mMediaEntryURL, "", true, true);
            }
        }

    }
};

//////////////////////////////////////////////////////////////////////////////////////////
//
bool LLViewerMediaImpl::isForcedUnloaded() const
{
    if(mIsMuted || mMediaSourceFailed || mIsDisabled)
    {
        return true;
    }

    // If this media's class is not supposed to be shown, unload
    if (!shouldShowBasedOnClass() || isObscured())
    {
        return true;
    }

    return false;
}

//////////////////////////////////////////////////////////////////////////////////////////
//
bool LLViewerMediaImpl::isPlayable() const
{
    if(isForcedUnloaded())
    {
        // All of the forced-unloaded criteria also imply not playable.
        return false;
    }

    if(hasMedia())
    {
        // Anything that's already playing is, by definition, playable.
        return true;
    }

    if(!mMediaURL.empty())
    {
        // If something has navigated the instance, it's ready to be played.
        return true;
    }

    return false;
}

//////////////////////////////////////////////////////////////////////////////////////////
void LLViewerMediaImpl::handleMediaEvent(LLPluginClassMedia* plugin, LLPluginClassMediaOwner::EMediaEvent event)
{
    bool pass_through = true;
    switch(event)
    {
        case MEDIA_EVENT_CLICK_LINK_NOFOLLOW:
        {
            LL_DEBUGS("Media") << "MEDIA_EVENT_CLICK_LINK_NOFOLLOW, uri is: " << plugin->getClickURL() << LL_ENDL;
            std::string url = plugin->getClickURL();
            std::string nav_type = plugin->getClickNavType();
            LLURLDispatcher::dispatch(url, nav_type, NULL, mTrustedBrowser);
        }
        break;
        case MEDIA_EVENT_CLICK_LINK_HREF:
        {
            LL_DEBUGS("Media") <<  "Media event:  MEDIA_EVENT_CLICK_LINK_HREF, target is \"" << plugin->getClickTarget() << "\", uri is " << plugin->getClickURL() << LL_ENDL;
        };
        break;
        case MEDIA_EVENT_PLUGIN_FAILED_LAUNCH:
        {
            // The plugin failed to load properly.  Make sure the timer doesn't retry.
            // TODO: maybe mark this plugin as not loadable somehow?
            mMediaSourceFailed = true;

            // Reset the last known state of the media to defaults.
            resetPreviousMediaState();

            // TODO: may want a different message for this case?
            LLSD args;
            args["PLUGIN"] = LLMIMETypes::implType(mCurrentMimeType);
            LLNotificationsUtil::add("MediaPluginFailed", args);
        }
        break;

        case MEDIA_EVENT_PLUGIN_FAILED:
        {
            // The plugin crashed.
            mMediaSourceFailed = true;

            // Reset the last known state of the media to defaults.
            resetPreviousMediaState();

            LLSD args;
            args["PLUGIN"] = LLMIMETypes::implType(mCurrentMimeType);
            // SJB: This is getting called every frame if the plugin fails to load, continuously respawining the alert!
            //LLNotificationsUtil::add("MediaPluginFailed", args);
        }
        break;

        case MEDIA_EVENT_CURSOR_CHANGED:
        {
            LL_DEBUGS("Media") <<  "Media event:  MEDIA_EVENT_CURSOR_CHANGED, new cursor is " << plugin->getCursorName() << LL_ENDL;

            std::string cursor = plugin->getCursorName();
            mLastSetCursor = getCursorFromString(cursor);
        }
        break;

        case LLViewerMediaObserver::MEDIA_EVENT_FILE_DOWNLOAD:
        {
            LL_DEBUGS("Media") << "Media event - file download requested - filename is " << plugin->getFileDownloadFilename() << LL_ENDL;
        }
        break;

        case MEDIA_EVENT_FILE_DOWNLOAD_PROGRESS:
        {
        }
        break;

        case LLViewerMediaObserver::MEDIA_EVENT_NAVIGATE_BEGIN:
        {
            LL_DEBUGS("Media") << "MEDIA_EVENT_NAVIGATE_BEGIN, uri is: " << plugin->getNavigateURI() << LL_ENDL;
            hideNotification();

            if(getNavState() == MEDIANAVSTATE_SERVER_SENT)
            {
                setNavState(MEDIANAVSTATE_SERVER_BEGUN);
            }
            else
            {
                setNavState(MEDIANAVSTATE_BEGUN);
            }
        }
        break;

        case LLViewerMediaObserver::MEDIA_EVENT_NAVIGATE_COMPLETE:
        {
            LL_DEBUGS("Media") << "MEDIA_EVENT_NAVIGATE_COMPLETE, uri is: " << plugin->getNavigateURI() << LL_ENDL;

            std::string url = plugin->getNavigateURI();
            if(getNavState() == MEDIANAVSTATE_BEGUN)
            {
                if(mCurrentMediaURL == url)
                {
                    // This is a navigate that takes us to the same url as the previous navigate.
                    setNavState(MEDIANAVSTATE_COMPLETE_BEFORE_LOCATION_CHANGED_SPURIOUS);
                }
                else
                {
                    mCurrentMediaURL = url;
                    setNavState(MEDIANAVSTATE_COMPLETE_BEFORE_LOCATION_CHANGED);
                }
            }
            else if(getNavState() == MEDIANAVSTATE_SERVER_BEGUN)
            {
                mCurrentMediaURL = url;
                setNavState(MEDIANAVSTATE_SERVER_COMPLETE_BEFORE_LOCATION_CHANGED);
            }
            else
            {
                // all other cases need to leave the state alone.
            }
        }
        break;

        case LLViewerMediaObserver::MEDIA_EVENT_LOCATION_CHANGED:
        {
            LL_DEBUGS("Media") << "MEDIA_EVENT_LOCATION_CHANGED, uri is: " << plugin->getLocation() << LL_ENDL;

            std::string url = plugin->getLocation();

            if(getNavState() == MEDIANAVSTATE_BEGUN)
            {
                if(mCurrentMediaURL == url)
                {
                    // This is a navigate that takes us to the same url as the previous navigate.
                    setNavState(MEDIANAVSTATE_FIRST_LOCATION_CHANGED_SPURIOUS);
                }
                else
                {
                    mCurrentMediaURL = url;
                    setNavState(MEDIANAVSTATE_FIRST_LOCATION_CHANGED);
                }
            }
            else if(getNavState() == MEDIANAVSTATE_SERVER_BEGUN)
            {
                mCurrentMediaURL = url;
                setNavState(MEDIANAVSTATE_SERVER_FIRST_LOCATION_CHANGED);
            }
            else
            {
                bool internal_nav = false;
                if (url != mCurrentMediaURL)
                {
                    // Check if it is internal navigation
                    // Note: Not sure if we should detect internal navigations as 'address change',
                    // but they are not redirects and do not cause NAVIGATE_BEGIN (also see SL-1005)
                    size_t pos = url.find("#");
                    if (pos != std::string::npos)
                    {
                        // assume that new link always have '#', so this is either
                        // transfer from 'link#1' to 'link#2' or from link to 'link#2'
                        // filter out cases like 'redirect?link'
                        std::string base_url = url.substr(0, pos);
                        pos = mCurrentMediaURL.find(base_url);
                        if (pos == 0)
                        {
                            // base link hasn't changed
                            internal_nav = true;
                        }
                    }
                }

                if (internal_nav)
                {
                    // Internal navigation by '#'
                    mCurrentMediaURL = url;
                    setNavState(MEDIANAVSTATE_FIRST_LOCATION_CHANGED);
                }
                else
                {
                    // Don't track redirects.
                    setNavState(MEDIANAVSTATE_NONE);
                }
            }
        }
        break;

        case LLViewerMediaObserver::MEDIA_EVENT_PICK_FILE_REQUEST:
        {
            LL_DEBUGS("Media") << "Media event - file pick requested." <<  LL_ENDL;

            init_threaded_picker_load_dialog(plugin, LLFilePicker::FFLOAD_ALL, plugin->getIsMultipleFilePick());
        }
        break;

        case LLViewerMediaObserver::MEDIA_EVENT_AUTH_REQUEST:
        {
            LLNotification::Params auth_request_params;
            auth_request_params.name = "AuthRequest";

            // pass in host name and realm for site (may be zero length but will always exist)
            LLSD args;
            LLURL raw_url( plugin->getAuthURL().c_str() );
            args["HOST_NAME"] = raw_url.getAuthority();
            args["REALM"] = plugin->getAuthRealm();
            auth_request_params.substitutions = args;

            auth_request_params.payload = LLSD().with("media_id", mTextureId);
            auth_request_params.functor.function = boost::bind(&LLViewerMedia::authSubmitCallback, _1, _2);
            LLNotifications::instance().add(auth_request_params);
        };
        break;

        case LLViewerMediaObserver::MEDIA_EVENT_CLOSE_REQUEST:
        {
            std::string uuid = plugin->getClickUUID();

            LL_INFOS() << "MEDIA_EVENT_CLOSE_REQUEST for uuid " << uuid << LL_ENDL;

            if(uuid.empty())
            {
                // This close request is directed at this instance, let it fall through.
            }
            else
            {
                // This close request is directed at another instance
                pass_through = false;
                LLFloaterWebContent::closeRequest(uuid);
            }
        }
        break;

        case LLViewerMediaObserver::MEDIA_EVENT_GEOMETRY_CHANGE:
        {
            std::string uuid = plugin->getClickUUID();

            LL_INFOS() << "MEDIA_EVENT_GEOMETRY_CHANGE for uuid " << uuid << LL_ENDL;

            if(uuid.empty())
            {
                // This geometry change request is directed at this instance, let it fall through.
            }
            else
            {
                // This request is directed at another instance
                pass_through = false;
                LLFloaterWebContent::geometryChanged(uuid, plugin->getGeometryX(), plugin->getGeometryY(), plugin->getGeometryWidth(), plugin->getGeometryHeight());
            }
        }
        break;

        default:
        break;
    }

    if(pass_through)
    {
        // Just chain the event to observers.
        emitEvent(plugin, event);
    }
}

////////////////////////////////////////////////////////////////////////////////
// virtual
void
LLViewerMediaImpl::undo()
{
    if (mMediaSource)
        mMediaSource->undo();
}

////////////////////////////////////////////////////////////////////////////////
// virtual
bool
LLViewerMediaImpl::canUndo() const
{
    if (mMediaSource)
        return mMediaSource->canUndo();
    else
        return false;
}

////////////////////////////////////////////////////////////////////////////////
// virtual
void
LLViewerMediaImpl::redo()
{
    if (mMediaSource)
        mMediaSource->redo();
}

////////////////////////////////////////////////////////////////////////////////
// virtual
bool
LLViewerMediaImpl::canRedo() const
{
    if (mMediaSource)
        return mMediaSource->canRedo();
    else
        return false;
}

////////////////////////////////////////////////////////////////////////////////
// virtual
void
LLViewerMediaImpl::cut()
{
    if (mUseEmbeddedBrowser)
        LLEmbeddedBrowser::getInstance()->cut(mEmbeddedBrowserId);
    else if (mMediaSource)
        mMediaSource->cut();
}

////////////////////////////////////////////////////////////////////////////////
// virtual
bool
LLViewerMediaImpl::canCut() const
{
    // CEF exposes no real edit-capability query (see llCefBrowserManager::CanCut(),
    // always true, matching the legacy plugin's own editCanCut() -- see dullahan_impl.cpp)
    // -- unconditionally enabled, same as the legacy-plugin path below.
    if (mUseEmbeddedBrowser)
        return true;
    else if (mMediaSource)
        return mMediaSource->canCut();
    else
        return false;
}

////////////////////////////////////////////////////////////////////////////////
// virtual
void
LLViewerMediaImpl::copy()
{
    if (mUseEmbeddedBrowser)
        LLEmbeddedBrowser::getInstance()->copy(mEmbeddedBrowserId);
    else if (mMediaSource)
        mMediaSource->copy();
}

////////////////////////////////////////////////////////////////////////////////
// virtual
bool
LLViewerMediaImpl::canCopy() const
{
    if (mUseEmbeddedBrowser)
        return true;
    else if (mMediaSource)
        return mMediaSource->canCopy();
    else
        return false;
}

////////////////////////////////////////////////////////////////////////////////
// virtual
void
LLViewerMediaImpl::paste()
{
    if (mUseEmbeddedBrowser)
        LLEmbeddedBrowser::getInstance()->paste(mEmbeddedBrowserId);
    else if (mMediaSource)
        mMediaSource->paste();
}

////////////////////////////////////////////////////////////////////////////////
// virtual
bool
LLViewerMediaImpl::canPaste() const
{
    if (mUseEmbeddedBrowser)
        return true;
    else if (mMediaSource)
        return mMediaSource->canPaste();
    else
        return false;
}

////////////////////////////////////////////////////////////////////////////////
// virtual
void
LLViewerMediaImpl::doDelete()
{
    if (mMediaSource)
        mMediaSource->doDelete();
}

////////////////////////////////////////////////////////////////////////////////
// virtual
bool
LLViewerMediaImpl::canDoDelete() const
{
    if (mMediaSource)
        return mMediaSource->canDoDelete();
    else
        return false;
}

////////////////////////////////////////////////////////////////////////////////
// virtual
void
LLViewerMediaImpl::selectAll()
{
    // Unlike cut()/copy()/paste() just above, this one was never updated for
    // embedded-browser media at all -- confirmed via live testing that this
    // was the actual cause of Ctrl/Cmd+A doing nothing on a CEF-focused page.
    if (mUseEmbeddedBrowser)
        LLEmbeddedBrowser::getInstance()->selectAll(mEmbeddedBrowserId);
    else if (mMediaSource)
        mMediaSource->selectAll();
}

////////////////////////////////////////////////////////////////////////////////
// virtual
bool
LLViewerMediaImpl::canSelectAll() const
{
    // See selectAll()'s own comment. CEF exposes no real edit-capability query,
    // same reasoning as canCut()/canCopy()/canPaste() above -- unconditionally
    // enabled.
    if (mUseEmbeddedBrowser)
        return true;
    else if (mMediaSource)
        return mMediaSource->canSelectAll();
    else
        return false;
}

void LLViewerMediaImpl::setUpdated(bool updated)
{
    mIsUpdated = updated ;
}

bool LLViewerMediaImpl::isUpdated()
{
    return mIsUpdated ;
}

static LLTrace::BlockTimerStatHandle FTM_MEDIA_CALCULATE_INTEREST("Calculate Interest");

void LLViewerMediaImpl::calculateInterest()
{
    LL_PROFILE_ZONE_SCOPED_CATEGORY_MEDIA; //LL_RECORD_BLOCK_TIME(FTM_MEDIA_CALCULATE_INTEREST);
    LLViewerMediaTexture* texture = LLViewerTextureManager::findMediaTexture( mTextureId );

    llassert(!gCubeSnapshot);

    if(texture != NULL)
    {
        mInterest = texture->getMaxVirtualSize();
    }
    else
    {
        // This will be a relatively common case now, since it will always be true for unloaded media.
        mInterest = 0.0f;
    }

    // Calculate distance from the avatar, for use in the proximity calculation.
    mProximityDistance = 0.0f;
    if(!mObjectList.empty())
    {
        // Just use the first object in the list.  We could go through the list and find the closest object, but this should work well enough.
        std::list< LLVOVolume* >::iterator iter = mObjectList.begin() ;
        LLVOVolume* objp = *iter ;
        llassert_always(objp != NULL) ;

        // The distance calculation is invalid for HUD attachments -- leave mProximityDistance at 0 for them.
        if(!objp->isHUDAttachment())
        {
            LLVector3d obj_global = objp->getPositionGlobal() ;
            LLVector3d agent_global = gAgent.getPositionGlobal() ;
            LLVector3d global_delta = agent_global - obj_global ;
            mProximityDistance = global_delta.magVecSquared();  // use distance-squared because it's cheaper and sorts the same.
        }
    }

    updateEarDistance();

    if(mNeedsMuteCheck)
    {
        // Check all objects this instance is associated with, and those objects' owners, against the mute list
        mIsMuted = false;

        std::list< LLVOVolume* >::iterator iter = mObjectList.begin() ;
        for(; iter != mObjectList.end() ; ++iter)
        {
            LLVOVolume *obj = *iter;
            llassert(obj);
            if (!obj) continue;
            if(LLMuteList::getInstance() &&
               LLMuteList::getInstance()->isMuted(obj->getID()))
            {
                mIsMuted = true;
            }
            else
            {
                // We won't have full permissions data for all objects.  Attempt to mute objects when we can tell their owners are muted.
                if (LLSelectMgr::getInstance())
                {
                    LLPermissions* obj_perm = LLSelectMgr::getInstance()->findObjectPermissions(obj);
                    if(obj_perm)
                    {
                        if(LLMuteList::getInstance() &&
                           LLMuteList::getInstance()->isMuted(obj_perm->getOwner()))
                            mIsMuted = true;
                    }
                }
            }
        }

        mNeedsMuteCheck = false;
    }
}

void LLViewerMediaImpl::updateEarDistance()
{
    mProximityCamera = 0.0f;
    mEmbeddedBrowserAudioHasPosition = false;
    if (mObjectList.empty())
    {
        return;
    }

    // The same object calculateInterest() measures from.
    LLVOVolume* objp = mObjectList.front();

    // The distance calculation is invalid for HUD attachments -- leave mProximityCamera at 0 for them.
    if (!objp || objp->isHUDAttachment())
    {
        return;
    }

    LLVector3d obj_global = objp->getPositionGlobal();

    static LLUICachedControl<S32> ear_location("MediaSoundsEarLocation", 0);
    LLVector3d ear_position;
    switch (ear_location)
    {
    case 0:
    default:
        ear_position = gAgentCamera.getCameraPositionGlobal();
        break;

    case 1:
        ear_position = gAgent.getPositionGlobal();
        break;
    }
    LLVector3d camera_delta = ear_position - obj_global;
    mProximityCamera = camera_delta.magVec();

    mEmbeddedBrowserAudioPositionGlobal = obj_global;
    mEmbeddedBrowserAudioHasPosition = true;
}

F64 LLViewerMediaImpl::getApproximateTextureInterest()
{
    F64 result = 0.0f;

    if(mMediaSource)
    {
        result = mMediaSource->getFullWidth();
        result *= mMediaSource->getFullHeight();
    }
    else
    {
        // No media source is loaded -- all we have to go on is the texture size that has been set on the impl, if any.
        result = mMediaWidth;
        result *= mMediaHeight;
    }

    return result;
}

void LLViewerMediaImpl::setUsedInUI(bool used_in_ui)
{
    mUsedInUI = used_in_ui;

    // HACK: Force elements used in UI to load right away.
    // This fixes some issues where UI code that uses the browser instance doesn't expect it to be unloaded.
    if(mUsedInUI && (mPriority == LLPluginClassMedia::PRIORITY_UNLOADED))
    {
        if(getVisible())
        {
            setPriority(LLPluginClassMedia::PRIORITY_NORMAL);
        }
        else
        {
            setPriority(LLPluginClassMedia::PRIORITY_HIDDEN);
        }

        createMediaSource();
    }
};

void LLViewerMediaImpl::setBackgroundColor(LLColor4 color)
{
    mBackgroundColor = color;

    if(mMediaSource)
    {
        mMediaSource->setBackgroundColor(mBackgroundColor);
    }
};

F64 LLViewerMediaImpl::getCPUUsage() const
{
    F64 result = 0.0f;

    if(mMediaSource)
    {
        result = mMediaSource->getCPUUsage();
    }

    return result;
}

void LLViewerMediaImpl::setPriority(LLPluginClassMedia::EPriority priority)
{
    if(mPriority != priority)
    {
        LL_DEBUGS("PluginPriority")
            << "changing priority of media id " << mTextureId
            << " from " << LLPluginClassMedia::priorityToString(mPriority)
            << " to " << LLPluginClassMedia::priorityToString(priority)
            << LL_ENDL;
    }

    mPriority = priority;

    // Non-UI, non-parcel embedded-browser media is where the "closest N"
    // churn actually happens (a region's ordinary prim media), so it's the
    // only case that needs debouncing below -- see mEmbeddedBrowserUnloadPending's
    // own comment. UI and parcel media keep the plain, immediate handling
    // further down (they aren't part of that churn).
    const bool is_debounced_embedded_browser = mUseEmbeddedBrowser && !mUsedInUI && !mIsParcelMedia;

    // A debounced embedded-browser impl must react the same way to EITHER
    // route that says "don't keep this loaded": literal PRIORITY_UNLOADED
    // (the hard MediaMaxInstances cap below, or muted/failed) or
    // PRIORITY_SLIDESHOW/HIDDEN (lost the "closest N" cut -- see
    // wouldUnloadEmbeddedBrowserMedia()'s own comment). These used to be two
    // separate branches, and only the second was debounced -- but
    // LLViewerMedia::updateMedia()'s cap-accounting fix excludes an already-
    // SLIDESHOW impl from impl_count_total, which lets other candidates fill
    // the cap and can then push that same impl into literal UNLOADED on a
    // later frame, silently bypassing the debounce meant to protect it.
    // Unifying both routes into one check closes that hole.
    if (is_debounced_embedded_browser &&
        ((priority == LLPluginClassMedia::PRIORITY_UNLOADED) || wouldUnloadEmbeddedBrowserMedia(priority)))
    {
        // Debounced, not instant: right after a region change, many impls'
        // interest values are still settling, and a freshly-created tab can
        // flicker across the loadable/not-loadable boundary for a frame or
        // two purely from sort-order noise among many competing candidates.
        // Reacting to a single frame's demotion tore the tab down before its
        // page ever finished rendering -- restarting it from scratch on
        // every flicker, which is what actually made a region transition
        // look like it took forever to load anything. Require the demotion
        // to hold for a short, continuous grace period before actually
        // destroying it; recovering back to a loadable priority before then
        // cancels the pending unload with no destroy at all.
        if (!mEmbeddedBrowserUnloadPending)
        {
            mEmbeddedBrowserUnloadPending = true;
            mEmbeddedBrowserUnloadTimer.reset();
        }
        else if (mEmbeddedBrowserUnloadTimer.getElapsedTimeF32() >= EMBEDDED_BROWSER_UNLOAD_GRACE_PERIOD)
        {
            destroyMediaSource();
        }
    }
    else
    {
        if (is_debounced_embedded_browser)
        {
            mEmbeddedBrowserUnloadPending = false;
        }

        if(priority == LLPluginClassMedia::PRIORITY_UNLOADED)
        {
            if(mMediaSource)
            {
                // Need to unload the media source

                // First, save off previous media state
                mPreviousMediaState = mMediaSource->getStatus();
                mPreviousMediaTime = mMediaSource->getCurrentTime();

                destroyMediaSource();
            }
            else if (mUseEmbeddedBrowser)
            {
                // Only UI/parcel embedded-browser media reaches here (the debounced
                // case above handles everything else) -- unconditional, matching
                // the legacy branch just above: neither is part of the "closest N"
                // churn this file is otherwise debouncing against.
                destroyMediaSource();
            }
        }
    }

    if(mMediaSource)
    {
        mMediaSource->setPriority(mPriority);
    }
    else if (mUseEmbeddedBrowser)
    {
        // target_fps stays 0 (unthrottled) for UI and parcel media unconditionally --
        // only the debounced, non-UI/non-parcel population's render rate is ever
        // reduced. See EMBEDDED_BROWSER_FPS_* and this function's own comment above.
        // In-world media follows how it is being looked at: unthrottled while the user
        // has it focused, EmbeddedBrowserInWorldFrameRate at normal priority,
        // EmbeddedBrowserLowPriorityFrameRate when small or far, and out of view it is
        // hidden -- the producer stops painting it while its audio keeps playing.
        // priority_tier is the tier as a small, wire-friendly number (0=Normal/High,
        // 1=Low, 2=Slideshow, 3=Hidden) for the producer's log -- see kSetRenderRate's
        // own comment. rank orders the states from best (0, unthrottled) to worst.
        unsigned int target_fps = 0;
        unsigned int priority_tier = 0;
        unsigned int rank = 0;
        bool hidden = false;
        if (is_debounced_embedded_browser)
        {
            static LLCachedControl<U32> inworld_fps(gSavedSettings, "EmbeddedBrowserInWorldFrameRate", 30);
            static LLCachedControl<U32> low_priority_fps(gSavedSettings, "EmbeddedBrowserLowPriorityFrameRate", 10);
            const unsigned int max_fps = 60;
            switch (mPriority)
            {
                case LLPluginClassMedia::PRIORITY_NORMAL:
                    target_fps = llmin((unsigned int)inworld_fps(), max_fps);
                    rank = 1;
                    break;
                case LLPluginClassMedia::PRIORITY_LOW:
                    // While the viewer doesn't have focus updateMedia() caps every media at
                    // PRIORITY_LOW, so media being watched on another screen keeps the
                    // normal in-world rate then.
                    target_fps = llmin((unsigned int)(gFocusMgr.getAppHasFocus() ? low_priority_fps() : inworld_fps()), max_fps);
                    priority_tier = 1;
                    rank = 2;
                    break;
                case LLPluginClassMedia::PRIORITY_SLIDESHOW:
                    target_fps = EMBEDDED_BROWSER_FPS_SLIDESHOW;
                    priority_tier = 2;
                    rank = 3;
                    break;
                case LLPluginClassMedia::PRIORITY_HIDDEN:
                    target_fps = EMBEDDED_BROWSER_FPS_HIDDEN;
                    priority_tier = 3;
                    rank = 4;
                    hidden = true;
                    break;
                default:
                    break; // HIGH (the user's focus), and UNLOADED/STOPPED, moot -- about to be torn down
            }
        }
        // A rank higher than what's currently applied is a demotion and gets debounced
        // below; anything else (an improvement, or the same state at a changed rate)
        // applies right away.
        auto apply_render_rate = [this, target_fps, priority_tier, rank, hidden]()
        {
            const std::string url = getCurrentMediaURL();
            if (target_fps != mEmbeddedBrowserTargetFps || priority_tier != mEmbeddedBrowserAppliedTier)
            {
                LLEmbeddedBrowser::getInstance()->setRenderRate(mEmbeddedBrowserId, target_fps, priority_tier, url);
            }
            if (hidden != mEmbeddedBrowserHidden)
            {
                LLEmbeddedBrowser::getInstance()->setHidden(mEmbeddedBrowserId, hidden);
            }
            mEmbeddedBrowserTargetFps = target_fps;
            mEmbeddedBrowserAppliedTier = priority_tier;
            mEmbeddedBrowserAppliedRank = rank;
            mEmbeddedBrowserHidden = hidden;

            unsigned int slot_index = 0;
            const bool has_slot = LLEmbeddedBrowser::getInstance()->getSlotIndex(mEmbeddedBrowserId, slot_index);
            LL_DEBUGS("PluginPriority") << "embedded-browser render rate for slot "
                << (has_slot ? std::to_string(slot_index) : std::string("?"))
                << ": " << LLPluginClassMedia::priorityToString(mPriority)
                << " (" << (target_fps == 0 ? std::string("unthrottled") : (std::to_string(target_fps) + "fps"))
                << (hidden ? ", hidden" : "")
                << ") - " << url << LL_ENDL;
        };

        updateEmbeddedBrowserHalfSize(is_debounced_embedded_browser);

        if (rank > mEmbeddedBrowserAppliedRank)
        {
            // Demotion -- see EMBEDDED_BROWSER_RENDER_RATE_DEMOTION_GRACE_PERIOD's
            // own comment for why this specifically (and only this direction)
            // needs debouncing rather than applying instantly.
            if (!mEmbeddedBrowserRenderRateDemotionPending)
            {
                mEmbeddedBrowserRenderRateDemotionPending = true;
                mEmbeddedBrowserRenderRateDemotionTimer.reset();
            }
            else if (mEmbeddedBrowserRenderRateDemotionTimer.getElapsedTimeF32() >=
                     EMBEDDED_BROWSER_RENDER_RATE_DEMOTION_GRACE_PERIOD)
            {
                mEmbeddedBrowserRenderRateDemotionPending = false;
                apply_render_rate();
            }
        }
        else
        {
            // An improvement (or no change) always applies immediately, and
            // cancels any demotion that was still waiting out its grace period.
            mEmbeddedBrowserRenderRateDemotionPending = false;
            if (rank != mEmbeddedBrowserAppliedRank || target_fps != mEmbeddedBrowserTargetFps)
            {
                apply_render_rate();
            }
        }
    }

    // NOTE: loading (or reloading) media sources whose priority has risen above PRIORITY_UNLOADED is done in update().
}

void LLViewerMediaImpl::setLowPrioritySizeLimit(int size)
{
    if(mMediaSource)
    {
        mMediaSource->setLowPrioritySizeLimit(size);
    }
}

void LLViewerMediaImpl::setNavState(EMediaNavState state)
{
    mMediaNavState = state;

    switch (state)
    {
        case MEDIANAVSTATE_NONE: LL_DEBUGS("Media") << "Setting nav state to MEDIANAVSTATE_NONE" << LL_ENDL; break;
        case MEDIANAVSTATE_BEGUN: LL_DEBUGS("Media") << "Setting nav state to MEDIANAVSTATE_BEGUN" << LL_ENDL; break;
        case MEDIANAVSTATE_FIRST_LOCATION_CHANGED: LL_DEBUGS("Media") << "Setting nav state to MEDIANAVSTATE_FIRST_LOCATION_CHANGED" << LL_ENDL; break;
        case MEDIANAVSTATE_FIRST_LOCATION_CHANGED_SPURIOUS: LL_DEBUGS("Media") << "Setting nav state to MEDIANAVSTATE_FIRST_LOCATION_CHANGED_SPURIOUS" << LL_ENDL; break;
        case MEDIANAVSTATE_COMPLETE_BEFORE_LOCATION_CHANGED: LL_DEBUGS("Media") << "Setting nav state to MEDIANAVSTATE_COMPLETE_BEFORE_LOCATION_CHANGED" << LL_ENDL; break;
        case MEDIANAVSTATE_COMPLETE_BEFORE_LOCATION_CHANGED_SPURIOUS: LL_DEBUGS("Media") << "Setting nav state to MEDIANAVSTATE_COMPLETE_BEFORE_LOCATION_CHANGED_SPURIOUS" << LL_ENDL; break;
        case MEDIANAVSTATE_SERVER_SENT: LL_DEBUGS("Media") << "Setting nav state to MEDIANAVSTATE_SERVER_SENT" << LL_ENDL; break;
        case MEDIANAVSTATE_SERVER_BEGUN: LL_DEBUGS("Media") << "Setting nav state to MEDIANAVSTATE_SERVER_BEGUN" << LL_ENDL; break;
        case MEDIANAVSTATE_SERVER_FIRST_LOCATION_CHANGED: LL_DEBUGS("Media") << "Setting nav state to MEDIANAVSTATE_SERVER_FIRST_LOCATION_CHANGED" << LL_ENDL; break;
        case MEDIANAVSTATE_SERVER_COMPLETE_BEFORE_LOCATION_CHANGED: LL_DEBUGS("Media") << "Setting nav state to MEDIANAVSTATE_SERVER_COMPLETE_BEFORE_LOCATION_CHANGED" << LL_ENDL; break;
    }
}

void LLViewerMediaImpl::setNavigateSuspended(bool suspend)
{
    if(mNavigateSuspended != suspend)
    {
        mNavigateSuspended = suspend;
        if(!suspend)
        {
            // We're coming out of suspend.  If someone tried to do a navigate while suspended, do one now instead.
            if(mNavigateSuspendedDeferred)
            {
                mNavigateSuspendedDeferred = false;
                navigateInternal(false /*suspend happens periodically, don't log*/);
            }
        }
    }
}

void LLViewerMediaImpl::cancelMimeTypeProbe()
{
    LLCoreHttpUtil::HttpCoroutineAdapter::ptr_t probeAdapter = mMimeProbe.lock();

    if (probeAdapter)
        probeAdapter->cancelSuspendedOperation();

}

void LLViewerMediaImpl::addObject(LLVOVolume* obj)
{
    std::list< LLVOVolume* >::iterator iter = mObjectList.begin() ;
    for(; iter != mObjectList.end() ; ++iter)
    {
        if(*iter == obj)
        {
            return ; //already in the list.
        }
    }

    mObjectList.push_back(obj) ;
    mNeedsMuteCheck = true;
}

void LLViewerMediaImpl::removeObject(LLVOVolume* obj)
{
    mObjectList.remove(obj) ;
    mNeedsMuteCheck = true;

    // For embedded-browser prim media, don't wait for the generic priority
    // system to notice this impl is no longer wanted -- LLViewerMediaImpl::
    // calculateInterest()'s mInterest comes from LLViewerTexture::
    // getMaxVirtualSize(), a "how big did this texture render recently" stat
    // that decays gradually over many seconds rather than dropping to zero
    // the instant the last owning object is gone (it was never designed for
    // an instant region change, just normal same-region visibility changes).
    // That gradual decay is cheap to just ride out for the legacy plugin
    // backend, but for embedded browser it means a torn-down region's tabs
    // keep contesting the fixed MediaMaxInstances cap against the new
    // region's own media for a long tail after a teleport (observed: tens of
    // seconds). mObjectList going empty is a precise, immediate signal that
    // this impl's last reason to exist just disappeared -- act on it directly.
    if (mObjectList.empty() && mUseEmbeddedBrowser && !mUsedInUI && !mIsParcelMedia)
    {
        destroyMediaSource();
    }
}

const std::list< LLVOVolume* >* LLViewerMediaImpl::getObjectList() const
{
    return &mObjectList ;
}

LLVOVolume *LLViewerMediaImpl::getSomeObject()
{
    LLVOVolume *result = NULL;

    std::list< LLVOVolume* >::iterator iter = mObjectList.begin() ;
    if(iter != mObjectList.end())
    {
        result = *iter;
    }

    return result;
}

bool LLViewerMediaImpl::getEmbeddedBrowserSlotIndex(unsigned int& out_index) const
{
    if (!mUseEmbeddedBrowser)
    {
        return false;
    }

    return LLEmbeddedBrowser::getInstance()->getSlotIndex(mEmbeddedBrowserId, out_index);
}

bool LLViewerMediaImpl::isEmbeddedBrowserAudioViaViewer()
{
    return mUseEmbeddedBrowser && mEmbeddedBrowserAudio;
}

bool LLViewerMediaImpl::isEmbeddedBrowserAudioClaimed()
{
    return mUseEmbeddedBrowser && mEmbeddedBrowserAudioClaimed;
}

void LLViewerMediaImpl::updateEmbeddedBrowserAudioSource()
{
    // The stream and sink are created before the browser update thread can claim this tab's
    // audio channel (see createMediaSource()). Keep them attached while capture is requested,
    // including while the producer is still retrying its claim.
    mEmbeddedBrowserAudioClaimed = mEmbeddedBrowserAudioRequested &&
                                   LLEmbeddedBrowser::getInstance()->isAudioClaimed(mEmbeddedBrowserId);
    if (!mEmbeddedBrowserAudioRequested)
    {
        releaseEmbeddedBrowserAudio();
    }
}

void LLViewerMediaImpl::releaseEmbeddedBrowserAudio()
{
    if (!mEmbeddedBrowserAudio)
    {
        mEmbeddedBrowserAudioCaptured.store(false);
        return;
    }

    // Detach first: once setAudioSink() returns, the tab's update thread can no longer be
    // pushing into this stream, so releasing it here (on the main thread, where its OpenAL
    // teardown has to happen) is safe.
    LLEmbeddedBrowser::getInstance()->setAudioSink(mEmbeddedBrowserId, nullptr);
    mEmbeddedBrowserAudioCaptured.store(false);
    const LLStreamedAudioSource::Stats stats = mEmbeddedBrowserAudio->getStats();
    LL_INFOS("MediaAudio") << "Embedded-browser audio stream closed (id=" << mTextureId
        << "): underruns=" << stats.mUnderruns << " overruns=" << stats.mOverruns
        << " skipped_frames=" << stats.mSkippedFrames << " format_drops=" << stats.mFormatDrops
        << " buffered_ms=" << stats.mBufferedMs << LL_ENDL;
    mEmbeddedBrowserAudio.reset();
}

void LLViewerMediaImpl::setTextureID(LLUUID id)
{
    if(id != mTextureId)
    {
        if(mTextureId.notNull())
        {
            // Remove this item's entry from the map
            sViewerMediaTextureIDMap.erase(mTextureId);
        }

        if(id.notNull())
        {
            sViewerMediaTextureIDMap.insert(LLViewerMedia::impl_id_map::value_type(id, this));
        }

        mTextureId = id;
    }
}

//////////////////////////////////////////////////////////////////////////////////////////
//
bool LLViewerMediaImpl::isAutoPlayable() const
{
    return (mMediaAutoPlay &&
            gSavedSettings.getS32("ParcelMediaAutoPlayEnable") != 0 &&
            gSavedSettings.getBOOL("MediaTentativeAutoPlay"));
}

//////////////////////////////////////////////////////////////////////////////////////////
//
bool LLViewerMediaImpl::shouldShowBasedOnClass() const
{
    // If this is parcel media or in the UI, return true always
    if (getUsedInUI() || isParcelMedia()) return true;

    bool attached_to_another_avatar = isAttachedToAnotherAvatar();
    bool inside_parcel = isInAgentParcel();

    //  LL_INFOS() << " hasFocus = " << hasFocus() <<
    //  " others = " << (attached_to_another_avatar && gSavedSettings.getBOOL(LLViewerMedia::SHOW_MEDIA_ON_OTHERS_SETTING)) <<
    //  " within = " << (inside_parcel && gSavedSettings.getBOOL(LLViewerMedia::SHOW_MEDIA_WITHIN_PARCEL_SETTING)) <<
    //  " outside = " << (!inside_parcel && gSavedSettings.getBOOL(LLViewerMedia::SHOW_MEDIA_OUTSIDE_PARCEL_SETTING)) << LL_ENDL;

    // If it has focus, we should show it
    // This is incorrect, and causes EXT-6750 (disabled attachment media still plays)
//  if (hasFocus())
//      return true;

    // If it is attached to an avatar and the pref is off, we shouldn't show it
    if (attached_to_another_avatar)
    {
        static LLCachedControl<bool> show_media_on_others(gSavedSettings, LLViewerMedia::SHOW_MEDIA_ON_OTHERS_SETTING, false);
        return show_media_on_others;
    }
    if (inside_parcel)
    {
        static LLCachedControl<bool> show_media_within_parcel(gSavedSettings, LLViewerMedia::SHOW_MEDIA_WITHIN_PARCEL_SETTING, true);

        return show_media_within_parcel;
    }
    else
    {
        static LLCachedControl<bool> show_media_outside_parcel(gSavedSettings, LLViewerMedia::SHOW_MEDIA_OUTSIDE_PARCEL_SETTING, true);

        return show_media_outside_parcel;
    }
}

//////////////////////////////////////////////////////////////////////////////////////////
//
bool LLViewerMediaImpl::isObscured() const
{
    if (getUsedInUI() || isParcelMedia() || isAttachedToHUD()) return false;

    LLParcel* agent_parcel = LLViewerParcelMgr::getInstance()->getAgentParcel();
    if (!agent_parcel)
    {
        return false;
    }

    if (agent_parcel->getObscureMOAP() && !isInAgentParcel())
    {
        return true;
    }

    return false;
}

bool LLViewerMediaImpl::isAttachedToHUD() const
{
    std::list< LLVOVolume* >::const_iterator iter = mObjectList.begin();
    std::list< LLVOVolume* >::const_iterator end = mObjectList.end();
    for ( ; iter != end; iter++)
    {
        if ((*iter)->isHUDAttachment())
        {
            return true;
        }
    }
    return false;
}

//////////////////////////////////////////////////////////////////////////////////////////
//
bool LLViewerMediaImpl::isAttachedToAnotherAvatar() const
{
    bool result = false;

    std::list< LLVOVolume* >::const_iterator iter = mObjectList.begin();
    std::list< LLVOVolume* >::const_iterator end = mObjectList.end();
    for ( ; iter != end; iter++)
    {
        if (isObjectAttachedToAnotherAvatar(*iter))
        {
            result = true;
            break;
        }
    }
    return result;
}

//////////////////////////////////////////////////////////////////////////////////////////
//
//static
bool LLViewerMediaImpl::isObjectAttachedToAnotherAvatar(LLVOVolume *obj)
{
    bool result = false;
    LLXform *xform = obj;
    // Walk up parent chain
    while (NULL != xform)
    {
        LLViewerObject *object = dynamic_cast<LLViewerObject*> (xform);
        if (NULL != object)
        {
            LLVOAvatar *avatar = object->asAvatar();
            if ((NULL != avatar) && (avatar != gAgentAvatarp))
            {
                result = true;
                break;
            }
        }
        xform = xform->getParent();
    }
    return result;
}

//////////////////////////////////////////////////////////////////////////////////////////
//
bool LLViewerMediaImpl::isInAgentParcel() const
{
    bool result = false;

    std::list< LLVOVolume* >::const_iterator iter = mObjectList.begin();
    std::list< LLVOVolume* >::const_iterator end = mObjectList.end();
    for ( ; iter != end; iter++)
    {
        LLVOVolume *object = *iter;
        if (LLViewerMediaImpl::isObjectInAgentParcel(object))
        {
            result = true;
            break;
        }
    }
    return result;
}

LLNotificationPtr LLViewerMediaImpl::getCurrentNotification() const
{
    return mNotification;
}

//////////////////////////////////////////////////////////////////////////////////////////
//
// static
bool LLViewerMediaImpl::isObjectInAgentParcel(LLVOVolume *obj)
{
    return (LLViewerParcelMgr::getInstance()->inAgentParcel(obj->getPositionGlobal()));
}
