/**
 * @file v3dmath_test.cpp
 * @author Adroit
 * @date 2007-03
 * @brief Tests for LLVector3d (v3dmath.h).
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
#include "m3math.h"
#include "v4math.h"
#include "v3dmath.h"
#include "llquaternion.h"
#include "is_approx_equal_fraction.h"

#include <sstream>

namespace
{

// Equivalent of tut's ensure_approximately_equals(): compares with
// is_approx_equal_fraction() and reports both values on failure.
::testing::AssertionResult approxEqualFraction(F64 actual, F64 expected, U32 frac_bits)
{
    if (is_approx_equal_fraction(actual, expected, frac_bits))
    {
        return ::testing::AssertionSuccess();
    }
    return ::testing::AssertionFailure() << "actual " << actual << " expected " << expected;
}

} // namespace

TEST(LLVector3d, Constructors)
{
    LLVector3d vec3D;
    EXPECT_TRUE((0 == vec3D.mdV[VX]) && (0 == vec3D.mdV[VY]) && (0 == vec3D.mdV[VZ])) << "1:LLVector3d:Fail to initialize ";
    F64 x = 2.32f, y = 1.212f, z = -.12f;
    LLVector3d vec3Da(x,y,z);
    EXPECT_TRUE((2.32f == vec3Da.mdV[VX]) && (1.212f == vec3Da.mdV[VY]) && (-.12f == vec3Da.mdV[VZ])) << "2:LLVector3d:Fail to initialize ";
    const F64 vec[3] = {1.2f ,3.2f, -4.2f};
    LLVector3d vec3Db(vec);
    EXPECT_TRUE((1.2f == vec3Db.mdV[VX]) && (3.2f == vec3Db.mdV[VY]) && (-4.2f == vec3Db.mdV[VZ])) << "3:LLVector3d:Fail to initialize ";
    LLVector3 vec3((F32)x,(F32)y,(F32)z);
    LLVector3d vec3Dc(vec3);
    EXPECT_EQ(vec3Da, vec3Dc) << "4:LLVector3d Fail to initialize";
}

TEST(LLVector3d, ConstructFromLLSDRoundTripsGetValue)
{
    S32 a = -235;
    LLSD llsd(a);
    LLVector3d vec3d(llsd);
    LLSD sd = vec3d.getValue();
    LLVector3d vec3da(sd);
    EXPECT_TRUE(vec3d == vec3da) << "1:getValue:Fail ";
}

TEST(LLVector3d, SetValueRoundTripsGetValue)
{
    F64 a = 232345521.411132;
    LLSD llsd(a);
    LLVector3d vec3d;
    vec3d.setValue(llsd);
    LLSD sd = vec3d.getValue();
    LLVector3d vec3da(sd);
    EXPECT_TRUE(vec3d == vec3da) << "1:setValue:Fail to initialize ";
}

TEST(LLVector3d, AssignFromLLSDArray)
{
    F64 a[3] = {222231.43222, 12345.2343, -434343.33222};
    LLSD llsd;
    llsd[0] = a[0];
    llsd[1] = a[1];
    llsd[2] = a[2];
    LLVector3d vec3D;
    vec3D = (LLVector3d)llsd;
    EXPECT_TRUE((llsd[0].asReal()== vec3D.mdV[VX]) && (llsd[1].asReal() == vec3D.mdV[VY]) && (llsd[2].asReal() == vec3D.mdV[VZ])) << "1:operator=:Fail to initialize ";
}

TEST(LLVector3d, ClearSetAndZeroVec)
{
    F64 x = 2.32f, y = 1.212f, z = -.12f;
    LLVector3d vec3D(x,y,z);
    vec3D.clearVec();
    EXPECT_TRUE((0 == vec3D.mdV[VX]) && (0 == vec3D.mdV[VY]) && (0 == vec3D.mdV[VZ])) << "1:clearVec:Fail to initialize ";
    vec3D.setVec(x,y,z);
    EXPECT_TRUE((x == vec3D.mdV[VX]) && (y == vec3D.mdV[VY]) && (z == vec3D.mdV[VZ])) << "2:setVec:Fail to initialize ";
    vec3D.zeroVec();
    EXPECT_TRUE((0 == vec3D.mdV[VX]) && (0 == vec3D.mdV[VY]) && (0 == vec3D.mdV[VZ])) << "3:zeroVec:Fail to initialize ";
    vec3D.clearVec();
    LLVector3 vec3((F32)x,(F32)y,(F32)z);
    vec3D.setVec(vec3);
    EXPECT_TRUE((x == vec3D.mdV[VX]) && (y == vec3D.mdV[VY]) && (z == vec3D.mdV[VZ])) << "4:setVec:Fail to initialize ";
    vec3D.clearVec();
    const F64 vec[3] = {x,y,z};
    vec3D.setVec(vec);
    EXPECT_TRUE((x == vec3D.mdV[VX]) && (y == vec3D.mdV[VY]) && (z == vec3D.mdV[VZ])) << "5:setVec:Fail to initialize ";
    LLVector3d vec3Da;
    vec3Da.setVec(vec3D);
    EXPECT_EQ(vec3D, vec3Da) << "6:setVec: Fail to initialize";
}

TEST(LLVector3d, AbsIsNullAndIsExactlyZero)
{
    F64 x = -2.32, y = 1.212, z = -.12;
    LLVector3d vec3D(x,y,z);
    vec3D.abs();
    EXPECT_TRUE((-x == vec3D.mdV[VX]) && (y == vec3D.mdV[VY]) && (-z == vec3D.mdV[VZ])) << "1:abs:Fail  ";
    EXPECT_TRUE(false == vec3D.isNull()) << "2:isNull():Fail ";
    vec3D.clearVec();
    x =.00000001, y = .000001001, z = .000001001;
    vec3D.setVec(x,y,z);
    EXPECT_TRUE(true == vec3D.isNull()) << "3:isNull():Fail ";
    EXPECT_TRUE(false == vec3D.isExactlyZero()) << "4:isExactlyZero():Fail ";
    x =.0000000, y = .00000000, z = .00000000;
    vec3D.setVec(x,y,z);
    EXPECT_TRUE(true == vec3D.isExactlyZero()) << "5:isExactlyZero():Fail ";
}

TEST(LLVector3d, SubscriptOperator)
{
    F64 x = -2.32, y = 1.212, z = -.12;
    LLVector3d vec3D(x,y,z);

    EXPECT_TRUE(x == vec3D[0]) << "1:operator [] failed";
    EXPECT_TRUE(y == vec3D[1]) << "2:operator [] failed";
    EXPECT_TRUE(z == vec3D[2]) << "3:operator [] failed";
    vec3D.clearVec();
    x = 23.23, y = -.2361, z = 3.25;
    vec3D.setVec(x,y,z);
    F64 &ref1 = vec3D[0];
    EXPECT_TRUE(ref1 == vec3D[0]) << "4:operator [] failed";
    F64 &ref2 = vec3D[1];
    EXPECT_TRUE(ref2 == vec3D[1]) << "5:operator [] failed";
    F64 &ref3 = vec3D[2];
    EXPECT_TRUE(ref3 == vec3D[2]) << "6:operator [] failed";
}

TEST(LLVector3d, AssignFromLLVector4)
{
    F32 x = 1.f, y = 2.f, z = -1.f;
    LLVector4 vec4(x,y,z);
    LLVector3d vec3D;
    vec3D = vec4;
    EXPECT_TRUE((vec4.mV[VX] == vec3D.mdV[VX]) && (vec4.mV[VY] == vec3D.mdV[VY]) && (vec4.mV[VZ] == vec3D.mdV[VZ])) << "1:operator=:Fail to initialize ";
}

TEST(LLVector3d, AdditionOperators)
{
    F64 x1 = 1.78787878, y1 = 232322.2121, z1 = -12121.121212;
    F64 x2 = 1.2, y2 = 2.5, z2 = 1.;
    LLVector3d vec3D(x1,y1,z1),vec3Da(x2,y2,z2),vec3Db;
    vec3Db = vec3Da+ vec3D;
    EXPECT_TRUE((x1+x2 == vec3Db.mdV[VX]) && (y1+y2 == vec3Db.mdV[VY]) && (z1+z2 == vec3Db.mdV[VZ])) << "1:operator+:Fail to initialize ";
    x1 = -2.45, y1 = 2.1, z1 = 3.0;
    vec3D.clearVec();
    vec3Da.clearVec();
    vec3D.setVec(x1,y1,z1);
    vec3Da += vec3D;
    EXPECT_EQ(vec3Da, vec3D) << "2:operator+=: Fail to initialize";
    vec3Da += vec3D;
    EXPECT_TRUE((2*x1 == vec3Da.mdV[VX]) && (2*y1 == vec3Da.mdV[VY]) && (2*z1 == vec3Da.mdV[VZ])) << "3:operator+=:Fail to initialize ";
}

TEST(LLVector3d, SubtractionOperators)
{
    F64 x1 = 1., y1 = 2., z1 = -1.1;
    F64 x2 = 1.2, y2 = 2.5, z2 = 1.;
    LLVector3d vec3D(x1,y1,z1),vec3Da(x2,y2,z2),vec3Db;
    vec3Db = vec3Da - vec3D;
    EXPECT_TRUE((x2-x1 == vec3Db.mdV[VX]) && (y2-y1 == vec3Db.mdV[VY]) && (z2-z1 == vec3Db.mdV[VZ])) << "1:operator-:Fail to initialize ";
    x1 = -2.45, y1 = 2.1, z1 = 3.0;
    vec3D.clearVec();
    vec3Da.clearVec();
    vec3D.setVec(x1,y1,z1);
    vec3Da -=vec3D;
    EXPECT_TRUE((2.45 == vec3Da.mdV[VX]) && (-2.1 == vec3Da.mdV[VY]) && (-3.0 == vec3Da.mdV[VZ])) << "2:operator-=:Fail to initialize ";
    vec3Da -= vec3D;
    EXPECT_TRUE((-2*x1 == vec3Da.mdV[VX]) && (-2*y1 == vec3Da.mdV[VY]) && (-2*z1 == vec3Da.mdV[VZ])) << "3:operator-=:Fail to initialize ";
}

TEST(LLVector3d, DotProductAndScalarMultiplication)
{
    F64 x1 = 1., y1 = 2., z1 = -1.1;
    F64 x2 = 1.2, y2 = 2.5, z2 = 1.;
    LLVector3d vec3D(x1,y1,z1),vec3Da(x2,y2,z2);
    F64 res = vec3D * vec3Da;
    EXPECT_TRUE(approxEqualFraction(res, (x1*x2 + y1*y2 + z1*z2), 8)) << "1:operator* failed";
    vec3Da.clearVec();
    F64 mulVal = 4.2;
    vec3Da = vec3D * mulVal;
    EXPECT_TRUE(approxEqualFraction(vec3Da.mdV[VX], x1*mulVal, 8)) << "2a:operator* failed";
    EXPECT_TRUE(approxEqualFraction(vec3Da.mdV[VY], y1*mulVal, 8)) << "2b:operator* failed";
    EXPECT_TRUE(approxEqualFraction(vec3Da.mdV[VZ], z1*mulVal, 8)) << "2c:operator* failed";
    vec3Da.clearVec();
    vec3Da = mulVal * vec3D;
    EXPECT_TRUE(approxEqualFraction(vec3Da.mdV[VX], x1*mulVal, 8)) << "3a:operator* failed";
    EXPECT_TRUE(approxEqualFraction(vec3Da.mdV[VY], y1*mulVal, 8)) << "3b:operator* failed";
    EXPECT_TRUE(approxEqualFraction(vec3Da.mdV[VZ], z1*mulVal, 8)) << "3c:operator* failed";
    vec3D *= mulVal;
    EXPECT_TRUE(approxEqualFraction(vec3D.mdV[VX], x1*mulVal, 8)) << "4a:operator*= failed";
    EXPECT_TRUE(approxEqualFraction(vec3D.mdV[VY], y1*mulVal, 8)) << "4b:operator*= failed";
    EXPECT_TRUE(approxEqualFraction(vec3D.mdV[VZ], z1*mulVal, 8)) << "4c:operator*= failed";
}

TEST(LLVector3d, CrossProductOperators)
{
    F64 x1 = 1., y1 = 2., z1 = -1.1;
    F64 x2 = 1.2, y2 = 2.5, z2 = 1.;
    F64 val1, val2, val3;
    LLVector3d vec3D(x1,y1,z1),vec3Da(x2,y2,z2), vec3Db;
    vec3Db = vec3D % vec3Da;
    val1 = y1*z2 - y2*z1;
    val2 = z1*x2 -z2*x1;
    val3 = x1*y2-x2*y1;
    EXPECT_TRUE((val1 == vec3Db.mdV[VX]) && (val2 == vec3Db.mdV[VY]) && (val3 == vec3Db.mdV[VZ])) << "1:operator% failed";
    vec3D %= vec3Da;
    EXPECT_TRUE(is_approx_equal(vec3D.mdV[VX],vec3Db.mdV[VX]) &&
                is_approx_equal(vec3D.mdV[VY],vec3Db.mdV[VY]) &&
                is_approx_equal(vec3D.mdV[VZ],vec3Db.mdV[VZ])) << "2:operator%= failed";
}

TEST(LLVector3d, DivisionOperators)
{
    F64 x1 = 1., y1 = 2., z1 = -1.1,div = 4.2;
    F64 t = 1.f / div;
    LLVector3d vec3D(x1,y1,z1), vec3Da;
    vec3Da = vec3D/div;
    EXPECT_TRUE(approxEqualFraction(vec3Da.mdV[VX], x1*t, 8)) << "1a:operator/ failed";
    EXPECT_TRUE(approxEqualFraction(vec3Da.mdV[VY], y1*t, 8)) << "1b:operator/ failed";
    EXPECT_TRUE(approxEqualFraction(vec3Da.mdV[VZ], z1*t, 8)) << "1c:operator/ failed";
    x1 = 1.23, y1 = 4., z1 = -2.32;
    vec3D.clearVec();
    vec3Da.clearVec();
    vec3D.setVec(x1,y1,z1);
    vec3Da = vec3D/div;
    EXPECT_TRUE(approxEqualFraction(vec3Da.mdV[VX], x1*t, 8)) << "2a:operator/ failed";
    EXPECT_TRUE(approxEqualFraction(vec3Da.mdV[VY], y1*t, 8)) << "2b:operator/ failed";
    EXPECT_TRUE(approxEqualFraction(vec3Da.mdV[VZ], z1*t, 8)) << "2c:operator/ failed";
    vec3D /= div;
    EXPECT_TRUE(approxEqualFraction(vec3D.mdV[VX], x1*t, 8)) << "3a:operator/= failed";
    EXPECT_TRUE(approxEqualFraction(vec3D.mdV[VY], y1*t, 8)) << "3b:operator/= failed";
    EXPECT_TRUE(approxEqualFraction(vec3D.mdV[VZ], z1*t, 8)) << "3c:operator/= failed";
}

TEST(LLVector3d, EqualityAndInequalityOperators)
{
    F64 x1 = 1., y1 = 2., z1 = -1.1;
    LLVector3d vec3D(x1,y1,z1), vec3Da;
    EXPECT_TRUE(true == (vec3D !=vec3Da)) << "1:operator!= failed";
    vec3Da = vec3D;
    EXPECT_TRUE(vec3D ==vec3Da) << "2:operator== failed";
    vec3D.clearVec();
    vec3Da.clearVec();
    x1 = .211, y1 = 21.111, z1 = 23.22;
    vec3D.setVec(x1,y1,z1);
    vec3Da.setVec(x1,y1,z1);
    EXPECT_TRUE(vec3D ==vec3Da) << "3:operator== failed";
    EXPECT_TRUE(false == (vec3D !=vec3Da)) << "4:operator!= failed";
}

TEST(LLVector3d, StreamOutputOperator)
{
    F64 x1 = 1., y1 = 2., z1 = -1.1;
    LLVector3d vec3D(x1,y1,z1), vec3Da;
    std::ostringstream stream1, stream2;
    stream1 << vec3D;
    vec3Da.setVec(x1,y1,z1);
    stream2 << vec3Da;
    EXPECT_TRUE(stream1.str() == stream2.str()) << "1:operator << failed";
}

TEST(LLVector3d, ParseVector3dSimpleValues)
{
    F64 x1 = 1.23, y1 = 2.0, z1 = 4.;
    std::string buf("1.23 2. 4");
    LLVector3d vec3D, vec3Da(x1,y1,z1);
    LLVector3d::parseVector3d(buf, &vec3D);
    EXPECT_EQ(vec3D, vec3Da) << "1:parseVector3d: failed ";
}

TEST(LLVector3d, UnaryNegation)
{
    F64 x1 = 1., y1 = 2., z1 = -1.1;
    LLVector3d vec3D(x1,y1,z1), vec3Da;
    vec3Da = -vec3D;
    EXPECT_TRUE(vec3D == - vec3Da) << "1:operator- failed";
}

TEST(LLVector3d, MagVecSquaredAndMagVec)
{
    F64 x = 1., y = 2., z = -1.1;
    LLVector3d vec3D(x,y,z);
    F64 res = (x*x + y*y + z*z) - vec3D.magVecSquared();
    EXPECT_TRUE((-F_APPROXIMATELY_ZERO <= res)&& (res <=F_APPROXIMATELY_ZERO)) << "1:magVecSquared:Fail ";
    res = (F32) sqrt(x*x + y*y + z*z) - vec3D.magVec();
    EXPECT_TRUE((-F_APPROXIMATELY_ZERO <= res)&& (res <=F_APPROXIMATELY_ZERO)) << "2:magVec: Fail ";
}

TEST(LLVector3d, NormVec)
{
    F64 x = 1., y = 2., z = -1.1;
    LLVector3d vec3D(x,y,z);
    F64 mag = vec3D.normVec();
    mag = 1.f/ mag;
    EXPECT_TRUE(approxEqualFraction(vec3D.mdV[VX], x * mag, 8)) << "1a:normVec: Fail ";
    EXPECT_TRUE(approxEqualFraction(vec3D.mdV[VY], y * mag, 8)) << "1b:normVec: Fail ";
    EXPECT_TRUE(approxEqualFraction(vec3D.mdV[VZ], z * mag, 8)) << "1c:normVec: Fail ";
    x = 0.000000001, y = 0.000000001, z = 0.000000001;
    vec3D.clearVec();
    vec3D.setVec(x,y,z);
    mag = vec3D.normVec();
    EXPECT_TRUE(approxEqualFraction(vec3D.mdV[VX], x * mag, 8)) << "2a:normVec: Fail ";
    EXPECT_TRUE(approxEqualFraction(vec3D.mdV[VY], y * mag, 8)) << "2b:normVec: Fail ";
    EXPECT_TRUE(approxEqualFraction(vec3D.mdV[VZ], z * mag, 8)) << "2c:normVec: Fail ";
}

TEST(LLVector3d, ParseVector3dLargeValues)
{
    F64 x1 = 1111.232222;
    F64 y1 = 2222222222.22;
    F64 z1 = 422222222222.0;
    std::string buf("1111.232222 2222222222.22 422222222222");
    LLVector3d vec3Da, vec3Db(x1,y1,z1);
    LLVector3d::parseVector3d(buf, &vec3Da);
    EXPECT_EQ(vec3Da, vec3Db) << "1:parseVector3 failed";
}

TEST(LLVector3d, Lerp)
{
    F64 x1 = 1., y1 = 2., z1 = -1.1;
    F64 x2 = 1.2, y2 = 2.5, z2 = 1.;
    F64 val = 2.3f,val1,val2,val3;
    val1 = x1 + (x2 - x1)* val;
    val2 = y1 + (y2 - y1)* val;
    val3 = z1 + (z2 - z1)* val;
    LLVector3d vec3Da(x1,y1,z1),vec3Db(x2,y2,z2);
    LLVector3d vec3d = lerp(vec3Da,vec3Db,val);
    EXPECT_TRUE((val1 ==vec3d.mdV[VX])&& (val2 ==vec3d.mdV[VY]) && (val3 ==vec3d.mdV[VZ])) << "1:lerp failed";
}

TEST(LLVector3d, Clamp)
{
    F64 x = 2.32, y = 1.212, z = -.12;
    F64 min = 0.0001, max = 3.0;
    LLVector3d vec3d(x,y,z);
    EXPECT_TRUE(true == (vec3d.clamp(min, max))) << "1:clamp:Fail ";
    x = 0.000001f, z = 5.3f;
    vec3d.setVec(x,y,z);
    EXPECT_TRUE(true == (vec3d.clamp(min, max))) << "2:clamp:Fail ";
}

TEST(LLVector3d, AreParallel)
{
    F64 x = 10., y = 20., z = -15.;
    F64 epsilon = .23425;
    LLVector3d vec3Da(x,y,z), vec3Db(x,y,z);
    EXPECT_TRUE(true == are_parallel(vec3Da,vec3Db,epsilon)) << "1:are_parallel: Fail ";
    F64 x1 = -12., y1 = -20., z1 = -100.;
    vec3Db.clearVec();
    vec3Db.setVec(x1,y1,z1);
    EXPECT_TRUE(false == are_parallel(vec3Da,vec3Db,epsilon)) << "2:are_parallel: Fail ";
}

TEST(LLVector3d, AngleBetween)
{
#if LL_WINDOWS && _MSC_VER < 1400
    GTEST_SKIP() << "This fails on VS2003!";
#else
    F64 x = 10., y = 20., z = -15.;
    F64 angle1, angle2;
    LLVector3d vec3Da(x,y,z), vec3Db(x,y,z);
    angle1 = angle_between(vec3Da, vec3Db);
    EXPECT_TRUE(0 == angle1) << "1:angle_between: Fail ";
    F64 x1 = -1., y1 = -20., z1 = -1.;
    vec3Da.clearVec();
    vec3Da.setVec(x1,y1,z1);
    angle2 = angle_between(vec3Da, vec3Db);
    vec3Db.normVec();
    vec3Da.normVec();
    F64 angle = vec3Db*vec3Da;
    angle = acos(angle);
#if LL_WINDOWS && _MSC_VER > 1900
    GTEST_SKIP() << "This fails on VS2017!";
#else
    EXPECT_TRUE(angle == angle2) << "2:angle_between: Fail ";
#endif

#endif
}
