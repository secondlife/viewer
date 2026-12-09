/**
 * @file llquaternion_test.cpp
 * @brief Integration tests: llquaternion together with the rest of llmath.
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

#include "llgtest.h"

#include "llmath.h"
#include "llquaternion.h"
#include "m4math.h"
#include "v3math.h"
#include "v4math.h"

#include <cmath>

namespace
{

constexpr F32 TOLERANCE = 1e-5f;

// q and -q are the same rotation, so compare quaternions by |dot| == 1
// rather than component by component.
::testing::AssertionResult sameRotation(const LLQuaternion& actual, const LLQuaternion& expected)
{
    const F32 d = std::fabs(dot(actual, expected));
    if (std::fabs(d - 1.f) <= TOLERANCE)
    {
        return ::testing::AssertionSuccess();
    }
    return ::testing::AssertionFailure() << "rotations differ: actual " << actual
                                         << ", expected " << expected << ", |dot| " << d;
}

// A few rotations, about the principal axes and an arbitrary one.
const LLQuaternion ROTATIONS[] = {
    LLQuaternion(F_PI_BY_TWO, LLVector3(0.f, 0.f, 1.f)),
    LLQuaternion(F_PI / 6.f, LLVector3(1.f, 0.f, 0.f)),
    LLQuaternion(F_PI, LLVector3(0.f, 1.f, 0.f)),
    LLQuaternion(2.f, LLVector3(1.f, -2.f, 3.f)),
};

} // namespace

// test case for explicit LLQuaternion(const LLMatrix4 &mat) fn.
TEST(LLQuaternion, FromIdentityMatrix4IsIdentity)
{
    LLQuaternion quat{ LLMatrix4() };
    EXPECT_TRUE(quat.isIdentity()) << "LLQuaternion(identity LLMatrix4) gave " << quat;
}

// LLQuaternion(LLMatrix4) recovers the rotation an LLMatrix4 was built from.
TEST(LLQuaternion, FromMatrix4RoundTripsRotation)
{
    for (const LLQuaternion& rotation : ROTATIONS)
    {
        LLQuaternion quat{ LLMatrix4(rotation) };
        EXPECT_TRUE(sameRotation(quat, rotation));

        // And it rotates vectors the same way.
        const LLVector3 v(1.f, 2.f, 3.f);
        EXPECT_LT(dist_vec(v * quat, v * rotation), TOLERANCE) << "rotating by " << rotation;
    }
}

// The matrix's translation does not leak into the rotation.
TEST(LLQuaternion, FromMatrix4IgnoresTranslation)
{
    for (const LLQuaternion& rotation : ROTATIONS)
    {
        LLQuaternion quat{ LLMatrix4(rotation, LLVector4(10.f, -20.f, 30.f, 1.f)) };
        EXPECT_TRUE(sameRotation(quat, rotation));
    }
}

// The result is a unit quaternion.
TEST(LLQuaternion, FromMatrix4IsNormalized)
{
    for (const LLQuaternion& rotation : ROTATIONS)
    {
        LLQuaternion quat{ LLMatrix4(rotation) };
        EXPECT_NEAR(dot(quat, quat), 1.f, TOLERANCE) << "for " << rotation;
    }
}
