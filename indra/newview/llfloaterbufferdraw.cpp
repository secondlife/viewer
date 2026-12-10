/**
 * @file llfloaterbuffereddraw.cpp
 * @brief Lets an LLFloater reuse a cached render of itself
 *        while backgrounded, redrawing only at a reduced rate.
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

// Floating "windows" within the GL display, like the inventory floater,
// mini-map floater, etc.

#include "llviewerprecompiledheaders.h"

#include "llfloaterbufferdraw.h"

#include "llfloater.h"
#include "llui.h"
#include "llrender.h"
#include "llviewershadermgr.h"
#include "llglheaders.h"
#include "llviewerstats.h"
#include "llviewercontrol.h"

constexpr F32 MIN_FPS_FOR_FRAME_SKIP = 45.f;
constexpr F32 FRAME_SKIP_RECALC_PERIOD = 1.f; // seconds

S32 LLFloaterBufferedDraw::sFramesToSkip = 0;
LLFrameTimer LLFloaterBufferedDraw::sRecalcTimer;
bool LLFloaterBufferedDraw::sRecalcTimerStarted = false;

LLFloaterBufferedDraw::LLFloaterBufferedDraw()
    : mBufferValid(false)
    , mPhaseInitialized(false)
    , mFramePhase(0)
    , mLastScaleX(1.f)
    , mLastScaleY(1.f)
    , mLastResGeneration(0)
{
}

LLFloaterBufferedDraw::~LLFloaterBufferedDraw()
{
    if (mBuffer.isComplete())
    {
        mBuffer.release();
    }
}

void LLFloaterBufferedDraw::recalculateFrameSkip()
{
    static LLCachedControl<S32> background_fps(gSavedSettings, "BackgroundFloaterFPS", 20);

    if (!sRecalcTimerStarted)
    {
        // force recalculation on first call regardless of elapsed time
        sRecalcTimerStarted = true;
    }
    else if (sRecalcTimer.getElapsedTimeF32() < FRAME_SKIP_RECALC_PERIOD)
    {
        return;
    }

    sRecalcTimer.reset();

    F32 avg_fps = (F32)LLViewerStats::instance().getRecording().getPerSec(LLStatViewer::FPS);

    // Clamp the sample to a floor: if the app is already running below
    // MIN_FPS_FOR_FRAME_SKIP, do not let that translate into a *smaller*
    // skip interval (which would mean more frequent background redraws).
    // Using the floor here rather than bailing out entirely still allows
    // the skip interval to widen further if fps is merely low-but-stable,
    // while never letting a real stall shrink it.
    avg_fps = llmax(avg_fps, MIN_FPS_FOR_FRAME_SKIP);

    S32 target_fps = llmax((S32)background_fps(), 1);
    S32 frames_to_skip = (S32)llround(avg_fps / (F32)target_fps) - 1;

    sFramesToSkip = llmax(frames_to_skip, 0);
}

// static
S32 LLFloaterBufferedDraw::getFramesToSkip()
{
    recalculateFrameSkip();
    return sFramesToSkip;
}

bool LLFloaterBufferedDraw::isForeground(LLFloater* self) const
{
    // "Foreground" == frontmost floater or currently holds keyboard focus.
    // Either condition is enough to warrant full frame rate drawing, since
    // the user is actively looking at or interacting with this floater.
    if (self->isFrontmost() || self->hasFocus())
    {
        return true;
    }

    // An active dependent floater might mean that we should stay active.
    // TODO: Finish this. There can be multiple dependies and some don't require
    // parent to stay active.
    // Ex: color picker refreshes a UI element in the parent, emoji picker inserts
    // characters, but an avatar picker causes no refreshes.
    // But instead of tracking dependees, might be better to hook into their callbacks.
    if (LLFloater* dependee = self->getDependee())
    {
        if (dependee == self) // self is the dependee being actively used by a child
        {
            return true;
        }
    }

    return false;
}

void LLFloaterBufferedDraw::drawBuffered(LLFloater* self, const std::function<void()>& draw_content)
{
    const LLRect local_rect = self->getLocalRect();

    if (local_rect.getWidth() <= 0 || local_rect.getHeight() <= 0)
    {
        // Degenerate rect (e.g. mid-minimize/mid-reshape) -- just draw
        // directly rather than trying to allocate a zero-size buffer.
        draw_content();
        return;
    }

    // Todo: hook into same global conditions as LLFontVertexBuffer
    if (isForeground(self))
    {
        // Full fps path: behave exactly as an unbuffered floater would.
        mBufferValid = false;
        draw_content();
        return;
    }

    if (!mPhaseInitialized)
    {
        // Stagger this floater's refresh phase so multiple buffered floaters
        // don't all redraw on the same frame. Derive a stable, cheap
        // pseudo-random offset from this object's address rather than
        // pulling in a RNG dependency -- we only need spread, not
        // unpredictability.
        mFramePhase = (U32)(reinterpret_cast<uintptr_t>(this) >> 4);
        mPhaseInitialized = true;
    }

    S32 frames_to_skip = getFramesToSkip();
    U32 interval = (U32)frames_to_skip + 1;
    U32 frame = LLFrameTimer::getFrameCount();
    bool due = ((frame + mFramePhase) % interval) == 0;

    bool need_redraw = !mBufferValid
        || mBufferedScreenRect != local_rect
        || due
        || mLastScaleX != LLFontGL::sScaleX
        || mLastScaleY != LLFontGL::sScaleY
        || mLastResGeneration != LLFontGL::sResolutionGeneration;

    if (need_redraw)
    {
        renderToBuffer(self, draw_content, local_rect);
        mBufferedScreenRect = local_rect;
        mLastScaleX = LLFontGL::sScaleX;
        mLastScaleY = LLFontGL::sScaleY;
        mLastResGeneration = LLFontGL::sResolutionGeneration;
        mBufferValid = true;
        mBufferTimer.reset();
    }

    blitBuffer(local_rect);
}

void LLFloaterBufferedDraw::renderToBuffer(LLFloater* self, const std::function<void()>& draw_content, const LLRect& local_rect)
{
    S32 width = llmax(local_rect.getWidth(), 1);
    S32 height = llmax(local_rect.getHeight(), 1);

    // Flush any batches/display-list captures still pending from sibling
    // widgets drawn immediately before us -- switching render targets out
    // from under an in-flight gGL.beginList()/vertex batch corrupts shader
    // and vertex buffer bookkeeping.
    gGL.flush();

    if (!mBuffer.isComplete() || (S32)mBuffer.getWidth() != width || (S32)mBuffer.getHeight() != height)
    {
        mBuffer.allocate(width, height, GL_RGBA, false);
    }

    gGL.pushMatrix();
    gGL.loadIdentity();
    gGL.matrixMode(LLRender::MM_PROJECTION);
    gGL.pushMatrix();
    gGL.loadIdentity();
    gGL.ortho(0.f, (F32)width, 0.f, (F32)height, -1.f, 1.f);
    gGL.matrixMode(LLRender::MM_MODELVIEW);

    mBuffer.bindTarget();
    mBuffer.clear();

    draw_content();

    // draw_content() may have left an arbitrary shader bound/unbound deep in
    // a child widget -- flush and explicitly restore gUIProgram before we
    // touch the render target stack again.
    gGL.flush();
    gUIProgram.bind();

    mBuffer.flush();

    gGL.matrixMode(LLRender::MM_PROJECTION);
    gGL.popMatrix();
    gGL.matrixMode(LLRender::MM_MODELVIEW);
    gGL.popMatrix();
}

void LLFloaterBufferedDraw::blitBuffer(const LLRect& local_rect)
{
    S32 width = local_rect.getWidth();
    S32 height = local_rect.getHeight();

    LLGLDisable cull(GL_CULL_FACE);
    LLGLEnable blend(GL_BLEND);
    gGL.getTexUnit(0)->bind(&mBuffer);
    gUIProgram.bind();
    gGL.color4f(1.f, 1.f, 1.f, 1.f);
    gGL.begin(LLRender::TRIANGLE_STRIP);
    gGL.texCoord2f(0.f, 0.f); gGL.vertex2i(0, 0);
    gGL.texCoord2f(1.f, 0.f); gGL.vertex2i(width, 0);
    gGL.texCoord2f(0.f, 1.f); gGL.vertex2i(0, height);
    gGL.texCoord2f(1.f, 1.f); gGL.vertex2i(width, height);
    gGL.end();
    gUIProgram.unbind();
    gGL.getTexUnit(0)->unbind(LLTexUnit::TT_TEXTURE);
}

