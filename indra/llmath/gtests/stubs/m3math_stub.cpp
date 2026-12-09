/**
 * @file m3math_stub.cpp
 * @brief Failing stubs for m3math.cpp, for llmath unit tests.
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

#include "m3math.h"
#include "llquaternion.h"
#include "v3dmath.h"
#include "v3math.h"
#include "v4math.h"

LLMatrix3::LLMatrix3(const LLQuaternion&)
{
    LL_UNIT_STUB("m3math", "LLMatrix3(const LLQuaternion&)");
    *this = LLMatrix3(); // identity; setIdentity() lives in m3math.cpp
}

LLMatrix3::LLMatrix3(const F32, const LLVector3&)
{
    LL_UNIT_STUB("m3math", "LLMatrix3(F32, const LLVector3&)");
    *this = LLMatrix3(); // identity; setIdentity() lives in m3math.cpp
}

LLMatrix3::LLMatrix3(const F32, const LLVector3d&)
{
    LL_UNIT_STUB("m3math", "LLMatrix3(F32, const LLVector3d&)");
    *this = LLMatrix3(); // identity; setIdentity() lives in m3math.cpp
}

LLMatrix3::LLMatrix3(const F32, const LLVector4&)
{
    LL_UNIT_STUB("m3math", "LLMatrix3(F32, const LLVector4&)");
    *this = LLMatrix3(); // identity; setIdentity() lives in m3math.cpp
}

LLMatrix3::LLMatrix3(const F32, const F32, const F32)
{
    LL_UNIT_STUB("m3math", "LLMatrix3(F32 roll, F32 pitch, F32 yaw)");
    *this = LLMatrix3(); // identity; setIdentity() lives in m3math.cpp
}

const LLMatrix3& LLMatrix3::setRows(const LLVector3&, const LLVector3&, const LLVector3&)
{
    LL_UNIT_STUB("m3math", "LLMatrix3::setRows()");
    return *this;
}

const LLMatrix3& LLMatrix3::orthogonalize()
{
    LL_UNIT_STUB("m3math", "LLMatrix3::orthogonalize()");
    return *this;
}

LLQuaternion LLMatrix3::quaternion() const
{
    LL_UNIT_STUB("m3math", "LLMatrix3::quaternion()");
    return LLQuaternion();
}

LLVector3 operator*(const LLVector3& a, const LLMatrix3&)
{
    LL_UNIT_STUB("m3math", "operator*(LLVector3, LLMatrix3)");
    return a;
}

LLVector3d operator*(const LLVector3d& a, const LLMatrix3&)
{
    LL_UNIT_STUB("m3math", "operator*(LLVector3d, LLMatrix3)");
    return a;
}
