/**
 * @file m4math_stub.cpp
 * @brief Failing stubs for m4math.cpp, for llmath unit tests.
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

#include "m4math.h"
#include "llquaternion.h"
#include "v3math.h"
#include "v4math.h"

LLMatrix4::LLMatrix4(const F32*)
{
    LL_UNIT_STUB("m4math", "LLMatrix4(const F32*)");
    setIdentity();
}

LLMatrix4::LLMatrix4(const LLQuaternion&)
{
    LL_UNIT_STUB("m4math", "LLMatrix4(const LLQuaternion&)");
    setIdentity();
}

void LLMatrix4::initRows(const LLVector4&, const LLVector4&, const LLVector4&, const LLVector4&)
{
    LL_UNIT_STUB("m4math", "LLMatrix4::initRows()");
}

const LLMatrix4& LLMatrix4::initAll(const LLVector3&, const LLQuaternion&, const LLVector3&)
{
    LL_UNIT_STUB("m4math", "LLMatrix4::initAll()");
    return *this;
}

const LLMatrix4& LLMatrix4::rotate(const LLQuaternion&)
{
    LL_UNIT_STUB("m4math", "LLMatrix4::rotate(const LLQuaternion&)");
    return *this;
}

const LLMatrix4& LLMatrix4::translate(const LLVector3&)
{
    LL_UNIT_STUB("m4math", "LLMatrix4::translate(const LLVector3&)");
    return *this;
}

LLQuaternion LLMatrix4::quaternion() const
{
    LL_UNIT_STUB("m4math", "LLMatrix4::quaternion()");
    return LLQuaternion();
}

LLVector4 operator*(const LLVector4& a, const LLMatrix4&)
{
    LL_UNIT_STUB("m4math", "operator*(LLVector4, LLMatrix4)");
    return a;
}
