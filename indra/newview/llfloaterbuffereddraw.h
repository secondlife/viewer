/**
 * @file llfloaterbuffereddraw.h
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


#ifndef LL_LLFLOATERBUFFEREDDRAW_H
#define LL_LLFLOATERBUFFEREDDRAW_H

#include "llrendertarget.h"
#include "llframetimer.h"
#include "llrect.h"

#include <functional>

class LLFloater;

// Proof-of-concept mixin: lets a specific LLFloater subclass cache its own
// rendered content in an offscreen buffer and reuse that buffer while the
// floater is backgrounded, instead of fully re-drawing every frame.
//
// Usage:
//   class LLFloaterFoo : public LLFloater, public LLFloaterBufferedDraw
//   {
//       void draw() override
//       {
//           drawBuffered(this, [this]()
//           {
//               // ... existing LLFloaterFoo::draw() content ...
//               LLFloater::draw();
//           });
//       }
//   };
//
// While in foreground (frontmost or focused), draw_content is invoked every
// frame as before -- zero behavior change.
// While backgrounded, draw_content is only invoked at a throttled rate
// (see "BackgroundFloaterFPS" debug setting), and the floater is otherwise
// blitted from its cached buffer.
class LLFloaterBufferedDraw
{
public:
    LLFloaterBufferedDraw();
    virtual ~LLFloaterBufferedDraw();

protected:
    // Call from the derived floater's draw(), wrapping its normal draw logic.
    // self must be the same object as the derived LLFloater (passed explicitly
    // since LLFloaterBufferedDraw does not inherit from LLFloater).
    void drawBuffered(LLFloater* self, const std::function<void()>& draw_content);

    // Invalidate the cached buffer immediately; the next drawBuffered() call
    // (even while backgrounded) will do a full re-render instead of
    // reusing/waiting on the throttle timer.
    void forceNextDraw() { mBufferValid = false; }

private:
    bool isForeground(LLFloater* self) const;
    void renderToBuffer(LLFloater* self, const std::function<void()>& draw_content, const LLRect& screen_rect);
    void blitBuffer(LLFloater* self, const LLRect& screen_rect);

    // Shared frame-skip interval, recomputed at most once per
    // second from measured average viewer fps and the "BackgroundFloaterFPS"
    // debug setting. Shared across all instances so every buffered floater
    // agrees on the same interval.
    static S32 getFramesToSkip();
    static void recalculateFrameSkip();

    static S32         sFramesToSkip;
    static LLFrameTimer sRecalcTimer;
    static bool        sRecalcTimerStarted;

    // Depth of drawBuffered() calls currently in progress, across all
    // instances. Incremented only while actually inside renderToBuffer()'s
    // draw_content() call (i.e. while a buffer capture is in flight), so
    // that any nested LLFloaterBufferedDraw-derived floater drawn as part of
    // that capture can detect it is nested and skip its own buffering logic.
    static S32 sCaptureDepth;

    LLRenderTarget mBuffer;
    LLRect         mBufferedScreenRect;
    bool           mBufferValid = false;
    bool           mPhaseInitialized = false;
    U32            mFramePhase = 0; // per-instance offset within the skip interval
    F32 mLastScaleX = 1.f;
    F32 mLastScaleY = 1.f;
    S32 mLastResGeneration = 0;
    U32 mLastRectDirtyGeneration = 0;
};

#endif // LL_LLFLOATERBUFFEREDDRAW_H
