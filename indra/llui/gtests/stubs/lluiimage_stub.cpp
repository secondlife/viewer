/**
 * @file lluiimage_stub.cpp
 * @brief Unit-test stubs of lluiimage.cpp's (llrender) LLInitParam specializations for images.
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

#include "linden_common.h"

#include "llui_stub.h"

#include "llinitparam.h"
#include "lluiimage.h"

#define LL_UIIMAGE_STUB(function) LL_UNIT_STUB("lluiimage", function)

// LLStyle::Params has an Optional<LLUIImage*>, whose param code uses
// typeid(LLUIImage*), and that needs LLUIImage's typeinfo.  With the Itanium
// C++ ABI (clang, gcc) that's only emitted alongside the vtable, in the file
// defining the first virtual function, ~LLUIImage(); so the virtuals are
// defined here.  No LLUIImage is ever made, so they can't run.
LLUIImage::~LLUIImage() {}
S32 LLUIImage::getWidth() const { LL_UIIMAGE_STUB("LLUIImage::getWidth()"); return 0; }
S32 LLUIImage::getHeight() const { LL_UIIMAGE_STUB("LLUIImage::getHeight()"); return 0; }

namespace LLInitParam
{
    void ParamValue<LLUIImage*>::updateValueFromBlock() { LL_UIIMAGE_STUB("ParamValue<LLUIImage*>::updateValueFromBlock()"); }
    // Runs whenever an LLStyle::Params is made or copied, so it doesn't
    // fail: with no image set, there's nothing for it to do.
    void ParamValue<LLUIImage*>::updateBlockFromValue(bool) {}
    bool ParamCompare<LLUIImage*, false>::equals(LLUIImage* const&, LLUIImage* const&)
    {
        LL_UIIMAGE_STUB("ParamCompare<LLUIImage*>::equals()");
        return false;
    }
}
