/**
 * @file llimage_stub.cpp
 * @brief Unit-test stubs of LLImage, LLImageBase and LLImageRaw (llimage.cpp).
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

#include "llimage_stub.h"

#include "llimage.h"

// LLImageBase's constructor runs for any LLImageRaw, so it leaves the image
// empty as well as failing the test.
LLImageBase::LLImageBase() :
    mData(nullptr),
    mDataSize(0),
    mWidth(0),
    mHeight(0),
    mComponents(0),
    mBadBufferAllocation(false),
    mAllowOverSize(false)
{
    LL_UNIT_STUB("llimage", "LLImageBase()");
}

LLImageBase::~LLImageBase() {}

void LLImageBase::dump() { LL_UNIT_STUB("llimage", "LLImageBase::dump()"); }
void LLImageBase::sanityCheck() { LL_UNIT_STUB("llimage", "LLImageBase::sanityCheck()"); }
void LLImageBase::deleteData() { LL_UNIT_STUB("llimage", "LLImageBase::deleteData()"); }

U8* LLImageBase::allocateData(S32)
{
    LL_UNIT_STUB("llimage", "LLImageBase::allocateData()");
    return nullptr;
}

U8* LLImageBase::reallocateData(S32)
{
    LL_UNIT_STUB("llimage", "LLImageBase::reallocateData()");
    return nullptr;
}

const U8* LLImageBase::getData() const
{
    LL_UNIT_STUB("llimage", "LLImageBase::getData()");
    return nullptr;
}

U8* LLImageBase::getData()
{
    LL_UNIT_STUB("llimage", "LLImageBase::getData()");
    return nullptr;
}

LLImageRaw::LLImageRaw(U16, U16, S8) { LL_UNIT_STUB("llimage", "LLImageRaw(width, height, components)"); }
LLImageRaw::~LLImageRaw() {}
void LLImageRaw::deleteData() { LL_UNIT_STUB("llimage", "LLImageRaw::deleteData()"); }

U8* LLImageRaw::allocateData(S32)
{
    LL_UNIT_STUB("llimage", "LLImageRaw::allocateData()");
    return nullptr;
}

U8* LLImageRaw::reallocateData(S32)
{
    LL_UNIT_STUB("llimage", "LLImageRaw::reallocateData()");
    return nullptr;
}

const std::string& LLImage::getLastThreadError()
{
    LL_UNIT_STUB("llimage", "LLImage::getLastThreadError()");
    static const std::string none;
    return none;
}
