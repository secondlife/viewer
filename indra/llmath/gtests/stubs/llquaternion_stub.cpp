/**
 * @file llquaternion_stub.cpp
 * @brief Failing stubs for llquaternion.cpp, for llmath unit tests.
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

#include "llquaternion.h"
#include "v3dmath.h"
#include "v3math.h"
#include "v4math.h"
#include "m3math.h"

#include <ostream>

LLQuaternion::LLQuaternion(const LLMatrix3&)
{
    LL_UNIT_STUB("llquaternion", "LLQuaternion(const LLMatrix3&)");
    loadIdentity();
}

LLQuaternion::LLQuaternion(F32, const LLVector4&)
{
    LL_UNIT_STUB("llquaternion", "LLQuaternion(F32, const LLVector4&)");
    loadIdentity();
}

LLQuaternion::LLQuaternion(F32, const LLVector3&)
{
    LL_UNIT_STUB("llquaternion", "LLQuaternion(F32, const LLVector3&)");
    loadIdentity();
}

LLMatrix3 LLQuaternion::getMatrix3() const
{
    LL_UNIT_STUB("llquaternion", "LLQuaternion::getMatrix3()");
    return LLMatrix3();
}

const LLQuaternion& LLQuaternion::setQuat(F32, F32, F32)
{
    LL_UNIT_STUB("llquaternion", "LLQuaternion::setQuat(F32, F32, F32)");
    return *this;
}

std::ostream& operator<<(std::ostream& s, const LLQuaternion& a)
{
    // Only reached to print a failed EXPECT_EQ; not worth failing over.
    return s << "{ " << a.mQ[VX] << ", " << a.mQ[VY] << ", " << a.mQ[VZ] << ", " << a.mQ[VW] << " }";
}

LLQuaternion operator*(const LLQuaternion&, const LLQuaternion&)
{
    LL_UNIT_STUB("llquaternion", "operator*(LLQuaternion, LLQuaternion)");
    return LLQuaternion();
}

LLVector4 operator*(const LLVector4& a, const LLQuaternion&)
{
    LL_UNIT_STUB("llquaternion", "operator*(LLVector4, LLQuaternion)");
    return a;
}

LLVector3 operator*(const LLVector3& a, const LLQuaternion&)
{
    LL_UNIT_STUB("llquaternion", "operator*(LLVector3, LLQuaternion)");
    return a;
}

LLVector3d operator*(const LLVector3d& a, const LLQuaternion&)
{
    LL_UNIT_STUB("llquaternion", "operator*(LLVector3d, LLQuaternion)");
    return a;
}
