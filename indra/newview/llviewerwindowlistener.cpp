/**
 * @file   llviewerwindowlistener.cpp
 * @author Nat Goodspeed
 * @date   2009-06-30
 * @brief  Implementation for llviewerwindowlistener.
 *
 * $LicenseInfo:firstyear=2009&license=viewerlgpl$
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

// Precompiled header
#include "llviewerprecompiledheaders.h"
// associated header
#include "llviewerwindowlistener.h"
// STL headers
#include <map>
// std headers
// external library headers
// other Linden headers
#include "lldir.h"
#include "llviewercamera.h"
#include "llviewerwindow.h"

LLViewerWindowListener::LLViewerWindowListener(LLViewerWindow* llviewerwindow):
    LLEventAPI("LLViewerWindow",
               "LLViewerWindow listener to (e.g.) save a screenshot"),
    mViewerWindow(llviewerwindow)
{
    // add() every method we want to be able to invoke via this event API.
    LLSD saveSnapshotArgs;
    saveSnapshotArgs["filename"] = LLSD::String();
    saveSnapshotArgs["reply"] = LLSD::String();
    // The following are optional, so don't build them into required prototype.
//  saveSnapshotArgs["width"] = LLSD::Integer();
//  saveSnapshotArgs["height"] = LLSD::Integer();
//  saveSnapshotArgs["showui"] = LLSD::Boolean();
//  saveSnapshotArgs["showhud"] = LLSD::Boolean();
//  saveSnapshotArgs["rebuild"] = LLSD::Boolean();
//  saveSnapshotArgs["type"] = LLSD::String();
    add("saveSnapshot",
        "Save screenshot: [\"filename\"], [\"width\"], [\"height\"], [\"showui\"], [\"showhud\"], [\"rebuild\"], [\"type\"]\n"
        "type: \"COLOR\", \"DEPTH\", \"DEPTH24\"\n"
        "In a DEPTH image, a pixel's value is its distance from the camera: 0 is the near plane,\n"
        "and 255 is the draw distance (the setting RenderFarClip).\n"
        "A DEPTH24 image stores a pixel's distance from the camera as a 24-bit number from 0 to\n"
        "16777215: red * 65536 + green * 256 + blue. 0 is the near plane, and 16777215 is 1024 m.\n"
        "The file name's extension sets the format: .png, .jpg or .jpeg. Any other name saves a BMP.\n"
        "Don't save a depth image as a JPEG, because JPEG changes the values.\n"
        "Post on [\"reply\"] an event containing [\"ok\"]. If [\"type\"] isn't recognized,\n"
        "then [\"ok\"] is false, and the event also contains [\"error\"].\n"
        "If [\"showui\"] is false, then the event also contains [\"fov\"]: the image's vertical field\n"
        "of view, in radians",
        &LLViewerWindowListener::saveSnapshot,
        saveSnapshotArgs);
    add("requestReshape",
        "Resize the window: [\"w\"], [\"h\"]",
        &LLViewerWindowListener::requestReshape);
}

void LLViewerWindowListener::saveSnapshot(const LLSD& event) const
{
    typedef std::map<LLSD::String, LLSnapshotModel::ESnapshotLayerType> TypeMap;
    TypeMap types;
#define tp(name) types[#name] = LLSnapshotModel::SNAPSHOT_TYPE_##name
    tp(COLOR);
    tp(DEPTH);
    tp(DEPTH24);
#undef  tp
    // Our add() call should ensure that the incoming LLSD does in fact
    // contain our required arguments. Deal with the optional ones.
    S32 width (mViewerWindow->getWindowWidthRaw());
    S32 height(mViewerWindow->getWindowHeightRaw());
    if (event.has("width"))
        width = event["width"].asInteger();
    if (event.has("height"))
        height = event["height"].asInteger();
    // showui defaults to true, requiring special treatment
    bool showui = true;
    if (event.has("showui"))
        showui = event["showui"].asBoolean();
    bool showhud = true;
    if (event.has("showhud"))
        showhud = event["showhud"].asBoolean();
    bool rebuild(event["rebuild"]); // defaults to false
    LLSnapshotModel::ESnapshotLayerType type(LLSnapshotModel::SNAPSHOT_TYPE_COLOR);
    if (event.has("type"))
    {
        TypeMap::const_iterator found = types.find(event["type"]);
        if (found == types.end())
        {
            // This is the caller's mistake, so report it to the caller. Don't
            // end the viewer because of it.
            LL_WARNS("LLViewerWindowListener") << "LLViewerWindowListener::saveSnapshot(): "
                                               << "unrecognized type " << event["type"] << LL_ENDL;
            sendReply(llsd::map("ok", false, "error", "unrecognized type " + event["type"].asString()), event);
            return;
        }
        type = found->second;
    }
    LLSnapshotModel::ESnapshotFormat format(LLSnapshotModel::SNAPSHOT_FORMAT_BMP);
    std::string extension = gDirUtilp->getExtension(event["filename"]);
    if (extension == "png")
    {
        format = LLSnapshotModel::SNAPSHOT_FORMAT_PNG;
    }
    else if (extension == "jpg" || extension == "jpeg")
    {
        format = LLSnapshotModel::SNAPSHOT_FORMAT_JPEG;
    }
    bool ok = mViewerWindow->saveSnapshot(event["filename"], width, height, showui, showhud, rebuild, true /*L$ Balance*/, type, format);

    // Report the image's vertical field of view. Without the UI, the image shows the middle of
    // the window's view, cropped to the image's aspect ratio. So an image with a wider aspect
    // ratio than the window shows less of the view's height. With the UI, the camera's view
    // covers only the world's part of the window, and not the whole image. So we report the
    // field of view only for an image without the UI.
    LLSD reply = llsd::map("ok", ok);
    if (ok && !showui && width > 0 && height > 0)
    {
        F32 fov = LLViewerCamera::getInstance()->getView();
        F32 window_aspect = (F32)mViewerWindow->getWindowWidthRaw() / (F32)mViewerWindow->getWindowHeightRaw();
        F32 image_aspect = (F32)width / (F32)height;
        if (image_aspect > window_aspect)
        {
            fov = 2.f * atanf(tanf(fov * 0.5f) * window_aspect / image_aspect);
        }
        reply["fov"] = fov;
    }
    sendReply(reply, event);
}

void LLViewerWindowListener::requestReshape(LLSD const & event_data) const
{
    if(event_data.has("w") && event_data.has("h"))
    {
        mViewerWindow->reshape(event_data["w"].asInteger(), event_data["h"].asInteger());
    }
}
