/**
 * @file llmediapriority.h
 * @brief Media load/update priority tiers, shared by every media backend.
 *
 * @cond
 * $LicenseInfo:firstyear=2008&license=viewerlgpl$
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
 * @endcond
 */

#ifndef LL_LLMEDIAPRIORITY_H
#define LL_LLMEDIAPRIORITY_H

// Extracted from the legacy LLPluginClassMedia (now removed -- see
// indra/llplugin/llpluginclassmediaowner.h's own comment) when that class's
// actual plugin/IPC engine was deleted as dead code. This enum itself was
// never plugin-specific -- it's a shared "how much attention does this media
// deserve right now" signal that LLViewerMediaImpl::setPriority() computes
// and both backends (previously the legacy CEF/LibVLC plugins, now solely
// the embedded browser) act on, so it survives as a small standalone header
// with no plugin/IPC dependency at all.
class LLMediaPriority
{
public:
    typedef enum
    {
        PRIORITY_UNLOADED,  // media isn't even loaded.
        PRIORITY_STOPPED,   // media is not playing, shouldn't need to update at all.
        PRIORITY_HIDDEN,    // media is not being displayed or is out of view, don't need to do graphic updates, but may still update audio, playhead, etc.
        PRIORITY_SLIDESHOW, // media is in the far distance, updates very infrequently
        PRIORITY_LOW,       // media is in the distance, may be rendered at reduced size
        PRIORITY_NORMAL,    // normal (default) priority
        PRIORITY_HIGH       // media has user focus and/or is taking up most of the screen
    } EPriority;

    static const char* priorityToString(EPriority priority)
    {
        switch (priority)
        {
            case PRIORITY_UNLOADED:    return "unloaded";
            case PRIORITY_STOPPED:     return "stopped";
            case PRIORITY_HIDDEN:      return "hidden";
            case PRIORITY_SLIDESHOW:   return "slideshow";
            case PRIORITY_LOW:         return "low";
            case PRIORITY_NORMAL:      return "normal";
            case PRIORITY_HIGH:        return "high";
        }
        return "UNKNOWN";
    }
};

#endif // LL_LLMEDIAPRIORITY_H
