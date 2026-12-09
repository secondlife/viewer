/**
 * @file v4math_test.cpp
 * @author Adroit
 * @date 2007-03
 * @brief Integration tests: v4math together with the rest of llmath.
 *
 * $LicenseInfo:firstyear=2007&license=viewerlgpl$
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

#include "linden_common.h"

#include "llgtest.h"

#include "llsd.h"
#include "m4math.h"
#include "v4math.h"
#include "llquaternion.h"

#include <sstream>

TEST(LLVector4, RotVecByMatrixAndQuaternion)
{
    F32 x = 10.f, y = -2.3f, z = -.023f, w = -2.0f;
    const F32 val[16] = {
        1.f,  2.f,   3.f,    0.f,
        .34f, .1f,   -.5f,   0.f,
        2.f,  1.23f, 1.234f, 0.f,
        .89f, 0.f,   0.f,    0.f
    };
    LLMatrix4 mat(val);
    LLVector4 vec4(x, y, z, w), vec4a;
    vec4.rotVec(mat);
    vec4a.setVec(x, y, z, w);
    vec4a.rotVec(mat);
    EXPECT_EQ(vec4a, vec4) << "1:rotVec: Fail ";
    F32 a = 2.32f, b = -23.2f, c = -34.1112f, d = 1.010112f;
    LLQuaternion q(a, b, c, d);
    LLVector4 vec4b(a, b, c, d), vec4c;
    vec4b.rotVec(q);
    vec4c.setVec(a, b, c, d);
    vec4c.rotVec(q);
    EXPECT_EQ(vec4b, vec4c) << "2:rotVec: Fail ";
}

TEST(LLVector4, GetValueRoundTripsThroughLLSD)
{
    F32 x = 1.f, y = 2.f, z = -1.1f;
    LLVector4 vec4(x, y, z);
    LLSD llsd = vec4.getValue();
    LLVector3 vec3(llsd);
    LLVector4 vec4a = vec3to4(vec3);
    EXPECT_EQ(vec4a, vec4) << "getValue failed";
}
