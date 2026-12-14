/**
 * @file llstatslistener.cpp
 * @brief EventAPI interface for querying performance statistics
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

#include "llstatslistener.h"

#include "llinventorymodel.h"
#include "llinventorymodelbackgroundfetch.h"
#include "llimagegl.h"
#include "llviewerstats.h"
#include "llappviewer.h"
#include "llmeshrepository.h"
#include "lltexturefetch.h"
#include "llviewerobjectlist.h"
#include "llviewertexturelist.h"

namespace
{
template <typename STAT, typename EXTRACTOR>
LLSD collectPeriodArray(LLTrace::PeriodicRecording& recording,
                        size_t num_periods,
                        const STAT& stat,
                        EXTRACTOR extractor)
{
    LLSD values = LLSD::emptyArray();
    for (size_t i = 1; i <= num_periods; ++i)
    {
        LLTrace::Recording& period = recording.getPrevRecording(i);
        if (period.hasValue(stat))
        {
            values.append((F64)extractor(period, stat));
        }
    }
    return values;
}

template <typename STAT, typename EXTRACTOR>
void setPeriodArray(LLSD& out,
                    const char* key,
                    LLTrace::Recording& last,
                    LLTrace::PeriodicRecording& recording,
                    size_t num_periods,
                    const STAT& stat,
                    EXTRACTOR extractor)
{
    if (last.hasValue(stat))
    {
        out[key] = collectPeriodArray(recording, num_periods, stat, extractor);
    }
}
}

LLStatsListener::LLStatsListener()
    : LLEventAPI("LLStats", "Query performance statistics")
{
    add("getPerfData",
        "Get performance data from the frame recording buffer, plus texture memory\n"
        "and inventory loading timing information.\n"
        "Reply contains [\"stats\"] with nested group maps.",
        &LLStatsListener::getPerfData,
        llsd::map("reply", LLSD()));
    add("getLoadingCounts",
        "Get the number of things that the viewer is still loading:\n"
        "[\"textures_loading\"]: the textures that it downloads, reads from the cache or decodes.\n"
        "[\"textures_pending\"]: the textures that have a lower resolution than they need, or no\n"
        "data yet. This includes the textures that the viewer hasn't started to load yet.\n"
        "[\"meshes\"]: the meshes that objects wait for. Each level of detail counts separately.\n"
        "[\"skins\"]: the rigged meshes that wait for their skin info.\n"
        "[\"objects\"]: the number of objects that the viewer has. This number keeps rising for a\n"
        "while as the region sends more objects.\n"
        "[\"frame\"]: the current frame's number.\n"
        "To know when the scene has loaded, for example before a snapshot, wait until\n"
        "textures_pending, meshes and skins are zero, and objects stops growing. Wait for all\n"
        "of these to be true for a few seconds. This delay is needed because the viewer can\n"
        "reach 0 for a moment before it discovers new things it needs to load, at which point\n"
        "the count rises again.",
        &LLStatsListener::getLoadingCounts,
        llsd::map("reply", LLSD()));
}

void LLStatsListener::getLoadingCounts(LLSD const & evt)
{
    LLEventAPI::Response response(LLSD(), evt);

    // An object waits for a mesh's LOD until the mesh repository says that the LOD has loaded, or
    // that it's unavailable. So these counts include every step: the header, the download, and
    // the decoding.
    S32 meshes = 0;
    S32 skins = 0;
    {
        LLMutexLock lock(gMeshRepo.mMeshMutex);
        for (const auto& lod : gMeshRepo.mLoadingMeshes)
        {
            meshes += (S32)lod.size();
        }
        skins = (S32)gMeshRepo.mLoadingSkins.size();
    }

    // A texture that needs a higher resolution might not have a request yet, because the viewer
    // updates its textures in turns, a few in each frame. So count these textures too.
    S32 textures_pending = 0;
    for (const LLPointer<LLViewerFetchedTexture>& image_ptr : gTextureList)
    {
        // Skip the textures that the viewer gave up on, and the ones that nothing in the scene
        // uses, such as the UI's images. Also skip the map's tiles: the viewer keeps asking for
        // the tile of a region without a map image for about 20 seconds.
        LLViewerFetchedTexture* image = image_ptr.get();
        if (image->isMissingAsset() || image->getMaxVirtualSize() <= 0.f ||
            image->getFTType() == FTT_MAP_TILE)
        {
            continue;
        }
        // A texture without any data has discard level -1
        S32 desired = image->getDesiredDiscardLevel();
        S32 current = image->getDiscardLevel();
        if (desired <= MAX_DISCARD_LEVEL && (current < 0 || current > desired))
        {
            textures_pending++;
        }
    }

    response["textures_loading"] = LLAppViewer::getTextureFetch()->getNumRequests();
    response["textures_pending"] = textures_pending;
    response["meshes"] = meshes;
    response["skins"] = skins;
    response["objects"] = gObjectList.getNumObjects();
    response["frame"] = (LLSD::Integer)gFrameCount;
}

void LLStatsListener::getPerfData(LLSD const & evt)
{
    LLEventAPI::Response response(LLSD(), evt);

    // get_frame_recording() is a PeriodicRecording with 200 periods
    LLTrace::PeriodicRecording& recording = LLTrace::get_frame_recording();
    LLTrace::Recording& last = recording.getLastRecording();

    size_t num_periods = recording.getNumRecordedPeriods();
    F64 total_duration = recording.getDuration().value();

    LLSD stats;
    stats["total_periods_duration"] = total_duration;
    stats["num_periods"] = (LLSD::Integer)num_periods;

    LLSD frametime;

    setPeriodArray(frametime, "fps", last, recording, num_periods, LLStatViewer::FPS,
        [](LLTrace::Recording& period, const auto& stat) { return period.getPerSec(stat); });

    setPeriodArray(frametime, "frame_time_ms", last, recording, num_periods, LLStatViewer::FRAMETIME,
        [](LLTrace::Recording& period, const auto& stat) { return period.getMean(stat); });

    setPeriodArray(frametime, "do_frame_time_us", last, recording, num_periods, LLStatViewer::DOFRAME_TIME_US,
        [](LLTrace::Recording& period, const auto& stat) { return period.getMean(stat); });

    setPeriodArray(frametime, "frame_time_jitter_ms", last, recording, num_periods, LLStatViewer::FRAMETIME_JITTER,
        [](LLTrace::Recording& period, const auto& stat) { return period.getMean(stat); });

    // Normalized jitter - scalar samples updated per frame
    // report the current (last) value since they are session/period rolling stats
    if (last.hasValue(LLStatViewer::NOTRMALIZED_FRAMETIME_JITTER_SESSION))
    {
        frametime["normalized_jitter_session"] = last.getLastValue(LLStatViewer::NOTRMALIZED_FRAMETIME_JITTER_SESSION);
    }
    if (last.hasValue(LLStatViewer::NORMALIZED_FRAMTIME_JITTER_PERIOD))
    {
        frametime["normalized_jitter_period"] = last.getLastValue(LLStatViewer::NORMALIZED_FRAMTIME_JITTER_PERIOD);
    }
    if (last.hasValue(LLStatViewer::NFTV))
    {
        frametime["normalized_frametime_variation"] = last.getLastValue(LLStatViewer::NFTV);
    }

    // Jitter event minute counters: running avg per minute and count in last completed minute
    // These are already minute-window aggregates, so sending single value, not arrays
    if (last.hasValue(LLStatViewer::FRAMETIME_JITTER_EVENTS_PER_MINUTE))
    {
        frametime["frame_time_jitter_events_per_minute"] = (F64)last.getLastValue(LLStatViewer::FRAMETIME_JITTER_EVENTS_PER_MINUTE);
    }
    if (last.hasValue(LLStatViewer::FRAMETIME_JITTER_EVENTS_LAST_MINUTE))
    {
        frametime["frame_time_jitter_events_last_minute"] = (F64)last.getLastValue(LLStatViewer::FRAMETIME_JITTER_EVENTS_LAST_MINUTE);
    }

    // Jitter percentiles / cumulative
    setPeriodArray(frametime, "jitter_cumulative_ms", last, recording, num_periods, LLStatViewer::FRAMETIME_JITTER_CUMULATIVE,
        [](LLTrace::Recording& period, const auto& stat) { return period.getMean(stat); });
    setPeriodArray(frametime, "jitter_99th_ms", last, recording, num_periods, LLStatViewer::FRAMETIME_JITTER_99TH,
        [](LLTrace::Recording& period, const auto& stat) { return period.getMean(stat); });
    setPeriodArray(frametime, "jitter_95th_ms", last, recording, num_periods, LLStatViewer::FRAMETIME_JITTER_95TH,
        [](LLTrace::Recording& period, const auto& stat) { return period.getMean(stat); });
    setPeriodArray(frametime, "jitter_stddev_ms", last, recording, num_periods, LLStatViewer::FRAMETIME_JITTER_STDDEV,
        [](LLTrace::Recording& period, const auto& stat) { return period.getMean(stat); });

    // Frame time percentiles
    setPeriodArray(frametime, "frametime_99th_ms", last, recording, num_periods, LLStatViewer::FRAMETIME_99TH,
        [](LLTrace::Recording& period, const auto& stat) { return period.getMean(stat); });
    setPeriodArray(frametime, "frametime_95th_ms", last, recording, num_periods, LLStatViewer::FRAMETIME_95TH,
        [](LLTrace::Recording& period, const auto& stat) { return period.getMean(stat); });
    setPeriodArray(frametime, "frametime_stddev_ms", last, recording, num_periods, LLStatViewer::FRAMETIME_STDDEV,
        [](LLTrace::Recording& period, const auto& stat) { return period.getMean(stat); });

    // Frametime jitter event count
    setPeriodArray(frametime, "frametime_jitter_events", last, recording, num_periods, LLStatViewer::FRAMETIME_JITTER_EVENTS,
        [](LLTrace::Recording& period, const auto& stat) { return period.getMean(stat); });

    stats["frametime"] = frametime;

    LLSD other;

    // Packet loss
    setPeriodArray(other, "packet_loss_percent", last, recording, num_periods, LLStatViewer::PACKETS_LOST_PERCENT,
        [](LLTrace::Recording& period, const auto& stat) { return period.getMean(stat); });

    // Sim ping
    setPeriodArray(other, "sim_ping_ms", last, recording, num_periods, LLStatViewer::SIM_PING,
        [](LLTrace::Recording& period, const auto& stat) { return period.getMean(stat); });

    // Triangle rendering
    setPeriodArray(other, "ktris_per_frame", last, recording, num_periods, LLStatViewer::TRIANGLES_DRAWN,
        [](LLTrace::Recording& period, const auto& stat) { return period.getSum(stat); });
    setPeriodArray(other, "ktris_per_sec", last, recording, num_periods, LLStatViewer::TRIANGLES_DRAWN,
        [](LLTrace::Recording& period, const auto& stat) { return period.getPerSec(stat); });

    // Object counts
    setPeriodArray(other, "num_objects", last, recording, num_periods, LLStatViewer::NUM_OBJECTS,
        [](LLTrace::Recording& period, const auto& stat) { return period.getMean(stat); });
    setPeriodArray(other, "num_active_objects", last, recording, num_periods, LLStatViewer::NUM_ACTIVE_OBJECTS,
        [](LLTrace::Recording& period, const auto& stat) { return period.getMean(stat); });

    stats["other"] = other;

    // texture memory usage
    LLSD memory;
    memory["texture_bytes_alloc_mb"] = (F64)LLImageGL::getTextureBytesAllocated() / 1024.0 / 512.0;
    stats["memory"] = memory;

    LLSD inventory;
    // library skeleton cache merge duration (main thread only, excludes async wait)
    inventory["skeleton_load_time_library_seconds"] = gInventory.getLibrarySkeletonLoadTime();
    // agent skeleton cache merge duration (main thread only, excludes async wait)
    inventory["skeleton_load_time_agent_seconds"] = gInventory.getAgentSkeletonLoadTime();
    // library skeleton wait duration (from first STATE_INVENTORY_SKEL entry to loadSkeleton())
    inventory["skeleton_wait_time_library_seconds"] = gInventory.getLibrarySkeletonWaitTime();
    // agent skeleton wait duration (from first STATE_INVENTORY_SKEL entry to loadSkeleton())
    inventory["skeleton_wait_time_agent_seconds"] = gInventory.getAgentSkeletonWaitTime();
    // initial recursive inventory/library background fetch duration
    inventory["initial_fetch_time_seconds"] = LLInventoryModelBackgroundFetch::instance().getInitialFetchDuration();
    inventory["fetch_completed"] = LLInventoryModelBackgroundFetch::instance().isEverythingFetched();
    stats["inventory"] = inventory;

    response["stats"] = stats;
}
