/**
 * @file v3math_stub.cpp
 * @brief Failing stubs for v3math.cpp, for llmath unit tests.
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

#include "llmath_stub.h"

#include "llmath.h"

#include "v3math.h"
#include "llquaternion.h"
#include "llsd.h"
#include "v3dmath.h"

LLVector3::LLVector3(const LLSD&)
{
    LL_UNIT_STUB("v3math", "LLVector3(const LLSD&)");
    clear();
}

const LLVector3& LLVector3::setVec(const LLVector3d&)
{
    LL_UNIT_STUB("v3math", "LLVector3::setVec(const LLVector3d&)");
    return *this;
}

const LLVector3& LLVector3::rotVec(const LLQuaternion&)
{
    LL_UNIT_STUB("v3math", "LLVector3::rotVec(const LLQuaternion&)");
    return *this;
}

const LLVector3& LLVector3::scaleVec(const LLVector3&)
{
    LL_UNIT_STUB("v3math", "LLVector3::scaleVec(const LLVector3&)");
    return *this;
}

const LLVector3& operator*=(LLVector3& a, const LLQuaternion&)
{
    LL_UNIT_STUB("v3math", "operator*=(LLVector3&, LLQuaternion)");
    return a;
}
