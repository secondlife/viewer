/**
 * @file v3math_test.cpp
 * @author Adroit
 * @date 2007-02
 * @brief Integration tests: v3math together with the rest of llmath.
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
#include "v3dmath.h"
#include "m3math.h"
#include "v4math.h"
#include "v3math.h"
#include "llquaternion.h"
#include "llquantize.h"

#include <sstream>
#include <string>

TEST(LLVector3, RotVecIsDeterministic)
{
    F32 x = 20.0f, y = 30.0f, z = 15.f;
    F32 angle = 100.f;
    LLVector3 vec3(x, y, z), vec3a(1.f, 2.f, 3.f);
    vec3a = vec3a.rotVec(angle, vec3);
    LLVector3 vec3b(1.f, 2.f, 3.f);
    vec3b = vec3b.rotVec(angle, vec3);
    EXPECT_EQ(vec3b, vec3a) << "rotVec():Fail";
}
