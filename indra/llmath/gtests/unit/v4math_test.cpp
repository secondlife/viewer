/**
 * @file v4math_test.cpp
 * @author Adroit
 * @date 2007-03
 * @brief Unit tests for LLVector4 (v4math.cpp).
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

TEST(LLVector4, Constructors)
{
    LLVector4 vec4;
    EXPECT_TRUE((0 == vec4.mV[VX]) && (0 == vec4.mV[VY]) && (0 == vec4.mV[VZ]) && (1.0f == vec4.mV[VW])) << "1:LLVector4:Fail to initialize ";
    F32 x = 10.f, y = -2.3f, z = -.023f, w = -2.0f;
    LLVector4 vec4a(x, y, z);
    EXPECT_TRUE((x == vec4a.mV[VX]) && (y == vec4a.mV[VY]) && (z == vec4a.mV[VZ]) && (1.0f == vec4a.mV[VW])) << "2:LLVector4:Fail to initialize ";
    LLVector4 vec4b(x, y, z, w);
    EXPECT_TRUE((x == vec4b.mV[VX]) && (y == vec4b.mV[VY]) && (z == vec4b.mV[VZ]) && (w == vec4b.mV[VW])) << "3:LLVector4:Fail to initialize ";
    const F32 vec[4] = {.112f, 23.2f, -4.2f, -.0001f};
    LLVector4 vec4c(vec);
    EXPECT_TRUE((vec[0] == vec4c.mV[VX]) && (vec[1] == vec4c.mV[VY]) && (vec[2] == vec4c.mV[VZ]) && (vec[3] == vec4c.mV[VW])) << "4:LLVector4:Fail to initialize ";
    LLVector3 vec3(-2.23f, 1.01f, 42.3f);
    LLVector4 vec4d(vec3);
    EXPECT_TRUE((vec3.mV[VX] == vec4d.mV[VX]) && (vec3.mV[VY] == vec4d.mV[VY]) && (vec3.mV[VZ] == vec4d.mV[VZ]) && (1.f == vec4d.mV[VW])) << "5:LLVector4:Fail to initialize ";
    F32 w1 = -.234f;
    LLVector4 vec4e(vec3, w1);
    EXPECT_TRUE((vec3.mV[VX] == vec4e.mV[VX]) && (vec3.mV[VY] == vec4e.mV[VY]) && (vec3.mV[VZ] == vec4e.mV[VZ]) && (w1 == vec4e.mV[VW])) << "6:LLVector4:Fail to initialize ";
}

TEST(LLVector4, SetClearAndZeroVec)
{
    F32 x = 10.f, y = -2.3f, z = -.023f, w = -2.0f;
    LLVector4 vec4;
    vec4.setVec(x, y, z);
    EXPECT_TRUE((x == vec4.mV[VX]) && (y == vec4.mV[VY]) && (z == vec4.mV[VZ]) && (1.0f == vec4.mV[VW])) << "1:setVec:Fail to initialize ";
    vec4.clearVec();
    EXPECT_TRUE((0 == vec4.mV[VX]) && (0 == vec4.mV[VY]) && (0 == vec4.mV[VZ]) && (1.0f == vec4.mV[VW])) << "2:clearVec:Fail ";
    vec4.setVec(x, y, z, w);
    EXPECT_TRUE((x == vec4.mV[VX]) && (y == vec4.mV[VY]) && (z == vec4.mV[VZ]) && (w == vec4.mV[VW])) << "3:setVec:Fail to initialize ";
    vec4.zeroVec();
    EXPECT_TRUE((0 == vec4.mV[VX]) && (0 == vec4.mV[VY]) && (0 == vec4.mV[VZ]) && (0 == vec4.mV[VW])) << "4:zeroVec:Fail ";
    LLVector3 vec3(-2.23f, 1.01f, 42.3f);
    vec4.clearVec();
    vec4.setVec(vec3);
    EXPECT_TRUE((vec3.mV[VX] == vec4.mV[VX]) && (vec3.mV[VY] == vec4.mV[VY]) && (vec3.mV[VZ] == vec4.mV[VZ]) && (1.f == vec4.mV[VW])) << "5:setVec:Fail to initialize ";
    F32 w1 = -.234f;
    vec4.zeroVec();
    vec4.setVec(vec3, w1);
    EXPECT_TRUE((vec3.mV[VX] == vec4.mV[VX]) && (vec3.mV[VY] == vec4.mV[VY]) && (vec3.mV[VZ] == vec4.mV[VZ]) && (w1 == vec4.mV[VW])) << "6:setVec:Fail to initialize ";
    const F32 vec[4] = {.112f, 23.2f, -4.2f, -.0001f};
    LLVector4 vec4a;
    vec4a.setVec(vec);
    EXPECT_TRUE((vec[0] == vec4a.mV[VX]) && (vec[1] == vec4a.mV[VY]) && (vec[2] == vec4a.mV[VZ]) && (vec[3] == vec4a.mV[VW])) << "7:setVec:Fail to initialize ";
}

TEST(LLVector4, MagVecAndMagVecSquared)
{
    F32 x = 10.f, y = -2.3f, z = -.023f;
    LLVector4 vec4(x, y, z);
    EXPECT_TRUE(is_approx_equal(vec4.magVec(), (F32) sqrt(x*x + y*y + z*z))) << "magVec:Fail ";
    EXPECT_TRUE(is_approx_equal(vec4.magVecSquared(), (x*x + y*y + z*z))) << "magVecSquared:Fail ";
}

TEST(LLVector4, NormVec)
{
    F32 x = 10.f, y = -2.3f, z = -.023f;
    LLVector4 vec4(x, y, z);
    F32 mag = vec4.normVec();
    mag = 1.f / mag;
    EXPECT_TRUE(is_approx_equal(mag*x, vec4.mV[VX]) && is_approx_equal(mag*y, vec4.mV[VY]) && is_approx_equal(mag*z, vec4.mV[VZ])) << "1:normVec: Fail ";
    x = 0.000000001f, y = 0.000000001f, z = 0.000000001f;
    vec4.clearVec();
    vec4.setVec(x, y, z);
    mag = vec4.normVec();
    EXPECT_TRUE(is_approx_equal(mag*x, vec4.mV[VX]) && is_approx_equal(mag*y, vec4.mV[VY]) && is_approx_equal(mag*z, vec4.mV[VZ])) << "2:normVec: Fail ";
}

TEST(LLVector4, AbsAndIsExactlyClearOrZero)
{
    F32 x = 10.f, y = -2.3f, z = -.023f, w = -2.0f;
    LLVector4 vec4(x, y, z, w);
    vec4.abs();
    EXPECT_TRUE((x == vec4.mV[VX]) && (-y == vec4.mV[VY]) && (-z == vec4.mV[VZ]) && (-w == vec4.mV[VW])) << "abs:Fail ";
    vec4.clearVec();
    EXPECT_TRUE(true == vec4.isExactlyClear()) << "isExactlyClear:Fail ";
    vec4.zeroVec();
    EXPECT_TRUE(true == vec4.isExactlyZero()) << "isExactlyZero:Fail ";
}

TEST(LLVector4, ScaleVec)
{
    F32 x = 10.f, y = -2.3f, z = -.023f, w = -2.0f;
    LLVector4 vec4(x, y, z, w), vec4a;
    vec4a = vec4.scaleVec(vec4);
    EXPECT_TRUE(is_approx_equal(x*x, vec4a.mV[VX]) && is_approx_equal(y*y, vec4a.mV[VY]) && is_approx_equal(z*z, vec4a.mV[VZ]) && is_approx_equal(w*w, vec4a.mV[VW])) << "scaleVec:Fail ";
}

TEST(LLVector4, SubscriptOperator)
{
    F32 x = 10.f, y = -2.3f, z = -.023f, w = -2.0f;
    LLVector4 vec4(x, y, z, w);
    EXPECT_TRUE(x == vec4[0]) << "1:operator [] failed ";
    EXPECT_TRUE(y == vec4[1]) << "2:operator [] failed ";
    EXPECT_TRUE(z == vec4[2]) << "3:operator [] failed ";
    EXPECT_TRUE(w == vec4[3]) << "4:operator [] failed ";
    x = 23.f, y = -.2361f, z = 3.25;
    vec4.setVec(x, y, z);
    F32 &ref1 = vec4[0];
    EXPECT_TRUE(ref1 == vec4[0]) << "5:operator [] failed ";
    F32 &ref2 = vec4[1];
    EXPECT_TRUE(ref2 == vec4[1]) << "6:operator [] failed ";
    F32 &ref3 = vec4[2];
    EXPECT_TRUE(ref3 == vec4[2]) << "7:operator [] failed ";
    F32 &ref4 = vec4[3];
    EXPECT_TRUE(ref4 == vec4[3]) << "8:operator [] failed ";
}

TEST(LLVector4, StreamOutputOperator)
{
    F32 x = 10.f, y = -2.3f, z = -.023f, w = -2.0f;
    LLVector4 vec4(x, y, z, w), vec4a;
    std::ostringstream stream1, stream2;
    stream1 << vec4;
    vec4a.setVec(x, y, z, w);
    stream2 << vec4a;
    EXPECT_TRUE(stream1.str() == stream2.str()) << "operator << failed";
}

TEST(LLVector4, AdditionOperators)
{
    F32 x1 = 1.f, y1 = 2.f, z1 = -1.1f, w1 = .23f;
    F32 x2 = 1.2f, y2 = 2.5f, z2 = 1.f, w2 = 1.3f;
    LLVector4 vec4(x1, y1, z1, w1), vec4a(x2, y2, z2, w2), vec4b;
    vec4b = vec4a + vec4;
    EXPECT_TRUE(is_approx_equal(x1+x2, vec4b.mV[VX]) && is_approx_equal(y1+y2, vec4b.mV[VY]) && is_approx_equal(z1+z2, vec4b.mV[VZ])) << "1:operator+:Fail to initialize ";
    x1 = -2.45f, y1 = 2.1f, z1 = 3.0f;
    vec4.clearVec();
    vec4a.clearVec();
    vec4.setVec(x1, y1, z1);
    vec4a += vec4;
    EXPECT_EQ(vec4a, vec4) << "2:operator+=: Fail to initialize";
    vec4a += vec4;
    EXPECT_TRUE(is_approx_equal(2*x1, vec4a.mV[VX]) && is_approx_equal(2*y1, vec4a.mV[VY]) && is_approx_equal(2*z1, vec4a.mV[VZ])) << "3:operator+=:Fail to initialize ";
}

TEST(LLVector4, SubtractionOperators)
{
    F32 x1 = 1.f, y1 = 2.f, z1 = -1.1f, w1 = .23f;
    F32 x2 = 1.2f, y2 = 2.5f, z2 = 1.f, w2 = 1.3f;
    LLVector4 vec4(x1, y1, z1, w1), vec4a(x2, y2, z2, w2), vec4b;
    vec4b = vec4a - vec4;
    EXPECT_TRUE(is_approx_equal(x2-x1, vec4b.mV[VX]) && is_approx_equal(y2-y1, vec4b.mV[VY]) && is_approx_equal(z2-z1, vec4b.mV[VZ])) << "1:operator-:Fail to initialize ";
    x1 = -2.45f, y1 = 2.1f, z1 = 3.0f;
    vec4.clearVec();
    vec4a.clearVec();
    vec4.setVec(x1, y1, z1);
    vec4a -= vec4;
    EXPECT_EQ(vec4a, -vec4) << "2:operator-=: Fail to initialize";
    vec4a -= vec4;
    EXPECT_TRUE(is_approx_equal(-2*x1, vec4a.mV[VX]) && is_approx_equal(-2*y1, vec4a.mV[VY]) && is_approx_equal(-2*z1, vec4a.mV[VZ])) << "3:operator-=:Fail to initialize ";
}

TEST(LLVector4, DotProductAndScalarMultiplication)
{
    F32 x1 = 1.f, y1 = 2.f, z1 = -1.1f;
    F32 x2 = 1.2f, y2 = 2.5f, z2 = 1.f;
    LLVector4 vec4(x1, y1, z1), vec4a(x2, y2, z2);
    F32 res = vec4 * vec4a;
    EXPECT_TRUE(is_approx_equal(res, x1*x2 + y1*y2 + z1*z2)) << "1:operator* failed ";
    vec4a.clearVec();
    F32 mulVal = 4.2f;
    vec4a = vec4 * mulVal;
    EXPECT_TRUE(is_approx_equal(x1*mulVal, vec4a.mV[VX]) && is_approx_equal(y1*mulVal, vec4a.mV[VY]) && is_approx_equal(z1*mulVal, vec4a.mV[VZ])) << "2:operator* failed ";
    vec4a.clearVec();
    vec4a = mulVal * vec4;
    EXPECT_TRUE(is_approx_equal(x1*mulVal, vec4a.mV[VX]) && is_approx_equal(y1*mulVal, vec4a.mV[VY]) && is_approx_equal(z1*mulVal, vec4a.mV[VZ])) << "3:operator* failed ";
    vec4 *= mulVal;
    EXPECT_TRUE(is_approx_equal(x1*mulVal, vec4.mV[VX]) && is_approx_equal(y1*mulVal, vec4.mV[VY]) && is_approx_equal(z1*mulVal, vec4.mV[VZ])) << "4:operator*= failed ";
}

TEST(LLVector4, CrossProductOperators)
{
    F32 x1 = 1.f, y1 = 2.f, z1 = -1.1f;
    F32 x2 = 1.2f, y2 = 2.5f, z2 = 1.f;
    LLVector4 vec4(x1, y1, z1), vec4a(x2, y2, z2), vec4b;
    vec4b = vec4 % vec4a;
    EXPECT_TRUE(is_approx_equal(y1*z2 - y2*z1, vec4b.mV[VX]) && is_approx_equal(z1*x2 - z2*x1, vec4b.mV[VY]) && is_approx_equal(x1*y2 - x2*y1, vec4b.mV[VZ])) << "1:operator% failed ";
    vec4 %= vec4a;
    EXPECT_EQ(vec4, vec4b) << "operator%= failed ";
}

TEST(LLVector4, DivisionOperators)
{
    F32 x = 1.f, y = 2.f, z = -1.1f, div = 4.2f;
    F32 t = 1.f / div;
    LLVector4 vec4(x, y, z), vec4a;
    vec4a = vec4 / div;
    EXPECT_TRUE(is_approx_equal(x*t, vec4a.mV[VX]) && is_approx_equal(y*t, vec4a.mV[VY]) && is_approx_equal(z*t, vec4a.mV[VZ])) << "1:operator/ failed ";
    x = 1.23f, y = 4.f, z = -2.32f;
    vec4.clearVec();
    vec4a.clearVec();
    vec4.setVec(x, y, z);
    vec4a = vec4 / div;
    EXPECT_TRUE(is_approx_equal(x*t, vec4a.mV[VX]) && is_approx_equal(y*t, vec4a.mV[VY]) && is_approx_equal(z*t, vec4a.mV[VZ])) << "2:operator/ failed ";
    vec4 /= div;
    EXPECT_TRUE(is_approx_equal(x*t, vec4.mV[VX]) && is_approx_equal(y*t, vec4.mV[VY]) && is_approx_equal(z*t, vec4.mV[VZ])) << "3:operator/ failed ";
}

TEST(LLVector4, EqualityAndInequalityOperators)
{
    F32 x = 1.f, y = 2.f, z = -1.1f;
    LLVector4 vec4(x, y, z), vec4a;
    EXPECT_TRUE(vec4 != vec4a) << "operator!= failed ";
    vec4a = vec4;
    EXPECT_TRUE(vec4 == vec4a) << "operator== failed ";
}

TEST(LLVector4, UnaryNegationOperator)
{
    F32 x = 1.f, y = 2.f, z = -1.1f;
    LLVector4 vec4(x, y, z), vec4a;
    vec4a = - vec4;
    EXPECT_TRUE(vec4 == - vec4a) << "operator- failed ";
}

TEST(LLVector4, AreParallel)
{
    F32 x = 1.f, y = 2.f, z = -1.1f, epsilon = .23425f;
    LLVector4 vec4(x, y, z), vec4a(x, y, z);
    EXPECT_TRUE(true == are_parallel(vec4a, vec4, epsilon)) << "1:are_parallel: Fail ";
    x = 21.f, y = 12.f, z = -123.1f;
    vec4a.clearVec();
    vec4a.setVec(x, y, z);
    EXPECT_TRUE(false == are_parallel(vec4a, vec4, epsilon)) << "2:are_parallel: Fail ";
}

TEST(LLVector4, AngleBetween)
{
    F32 x = 1.f, y = 2.f, z = -1.1f;
    F32 angle1, angle2;
    LLVector4 vec4(x, y, z), vec4a(x, y, z);
    angle1 = angle_between(vec4, vec4a);
    vec4.normVec();
    vec4a.normVec();
    angle2 = acos(vec4 * vec4a);
    EXPECT_TRUE(is_approx_equal_fraction(angle1, angle2, 8)) << "1:angle_between: Fail " << ": actual " << angle1 << " expected " << angle2;
    F32 x1 = 21.f, y1 = 2.23f, z1 = -1.1f;
    LLVector4 vec4b(x, y, z), vec4c(x1, y1, z1);
    angle1 = angle_between(vec4b, vec4c);
    vec4b.normVec();
    vec4c.normVec();
    angle2 = acos(vec4b * vec4c);
    EXPECT_TRUE(is_approx_equal_fraction(angle1, angle2, 8)) << "2:angle_between: Fail " << ": actual " << angle1 << " expected " << angle2;
}

TEST(LLVector4, DistVecAndDistVecSquared)
{
    F32 x1 = -2.3f, y1 = 2.f, z1 = 1.2f, x2 = 1.3f, y2 = 1.f, z2 = 1.f;
    F32 val1, val2;
    LLVector4 vec4(x1, y1, z1), vec4a(x2, y2, z2);
    val1 = dist_vec(vec4, vec4a);
    val2 = (F32) sqrt((x1 - x2)*(x1 - x2) + (y1 - y2)*(y1 - y2) + (z1 - z2)*(z1 - z2));
    EXPECT_EQ(val2, val1) << "dist_vec: Fail ";
    val1 = dist_vec_squared(vec4, vec4a);
    val2 = ((x1 - x2)*(x1 - x2) + (y1 - y2)*(y1 - y2) + (z1 - z2)*(z1 - z2));
    EXPECT_EQ(val2, val1) << "dist_vec_squared: Fail ";
}

TEST(LLVector4, Lerp)
{
    F32 x1 = -2.3f, y1 = 2.f, z1 = 1.2f, w1 = -.23f, x2 = 1.3f, y2 = 1.f, z2 = 1.f, w2 = .12f;
    F32 val = 2.3f, val1, val2, val3, val4;
    LLVector4 vec4(x1, y1, z1, w1), vec4a(x2, y2, z2, w2);
    val1 = x1 + (x2 - x1) * val;
    val2 = y1 + (y2 - y1) * val;
    val3 = z1 + (z2 - z1) * val;
    val4 = w1 + (w2 - w1) * val;
    LLVector4 vec4b = lerp(vec4, vec4a, val);
    LLVector4 check(val1, val2, val3, val4);
    EXPECT_EQ(check, vec4b) << "lerp failed";
}

TEST(LLVector4, Vec4To3AndVec3To4)
{
    F32 x = 1.f, y = 2.f, z = -1.1f;
    LLVector4 vec4(x, y, z);
    LLVector3 vec3 = vec4to3(vec4);
    EXPECT_TRUE((x == vec3.mV[VX]) && (y == vec3.mV[VY]) && (z == vec3.mV[VZ])) << "vec4to3 failed";
    LLVector4 vec4a = vec3to4(vec3);
    EXPECT_EQ(vec4a, vec4) << "vec3to4 failed";
}
