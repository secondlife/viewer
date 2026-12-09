/**
 * @file v3color_test.cpp
 * @author Adroit
 * @date 2007-03
 * @brief Tests for LLColor3.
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
#include "v3color.h"

#include <cmath>
#include <sstream>

TEST(LLColor3, Constructors)
{
    LLColor3 llcolor3;
    EXPECT_TRUE((0.0f == llcolor3.mV[0]) && (0.0f == llcolor3.mV[1]) && (0.0f == llcolor3.mV[2])) << "1:LLColor3:Fail to default-initialize ";
    F32 r = 2.0f, g = 3.2f, b = 1.f;
    F32 v1,v2,v3;
    LLColor3 llcolor3a(r,g,b);
    EXPECT_TRUE((2.0f == llcolor3a.mV[0]) && (3.2f == llcolor3a.mV[1]) && (1.f == llcolor3a.mV[2])) << "2:LLColor3:Fail to initialize ";

    const F32 vec[3] = {2.0f, 3.2f,1.f};
    LLColor3 llcolor3b(vec);
    EXPECT_TRUE((2.0f == llcolor3b.mV[0]) && (3.2f == llcolor3b.mV[1]) && (1.f == llcolor3b.mV[2])) << "3:LLColor3:Fail to initialize ";
    const char* str = "561122";
    LLColor3 llcolor3c(str);
    v1 = (F32)86.0f/255.0f; // 0x56 = 86
    v2 = (F32)17.0f/255.0f; // 0x11 = 17
    v3 = (F32)34.0f/255.f;  // 0x22 = 34
    EXPECT_TRUE(is_approx_equal(v1, llcolor3c.mV[0]) && is_approx_equal(v2, llcolor3c.mV[1]) && is_approx_equal(v3, llcolor3c.mV[2])) << "4:LLColor3:Fail to initialize ";
}

TEST(LLColor3, SetToBlackAndWhite)
{
    LLColor3 llcolor3;
    llcolor3.setToBlack();
    EXPECT_TRUE((llcolor3.mV[0] == 0.f) && (llcolor3.mV[1] == 0.f) && (llcolor3.mV[2] == 0.f)) << "setToBlack:Fail to set black ";
    llcolor3.setToWhite();
    EXPECT_TRUE((llcolor3.mV[0] == 1.f) && (llcolor3.mV[1] == 1.f) && (llcolor3.mV[2] == 1.f)) << "setToWhite:Fail to set white  ";
}

TEST(LLColor3, SetVec)
{
    F32 r = 2.3436212f, g = 1231.f, b = 4.7849321232f;
    LLColor3 llcolor3, llcolor3a;
    llcolor3.setVec(r,g,b);
    EXPECT_TRUE((r == llcolor3.mV[0]) && (g == llcolor3.mV[1]) && (b == llcolor3.mV[2])) << "1:setVec(r,g,b) Fail ";
    llcolor3a.setVec(llcolor3);
    EXPECT_EQ(llcolor3, llcolor3a) << "2:setVec(LLColor3) Fail ";
    F32 vec[3] = {1.2324f, 2.45634f, .234563f};
    llcolor3.setToBlack();
    llcolor3.setVec(vec);
    EXPECT_TRUE((vec[0] == llcolor3.mV[0]) && (vec[1] == llcolor3.mV[1]) && (vec[2] == llcolor3.mV[2])) << "3:setVec(F32*) Fail ";
}

TEST(LLColor3, MagVec)
{
    F32 r = 2.3436212f, g = 1231.f, b = 4.7849321232f;
    LLColor3 llcolor3(r,g,b);
    EXPECT_TRUE(is_approx_equal(llcolor3.magVecSquared(), (r*r + g*g + b*b))) << "magVecSquared:Fail ";
    EXPECT_TRUE(is_approx_equal(llcolor3.magVec(), (F32) sqrt(r*r + g*g + b*b))) << "magVec:Fail ";
}

TEST(LLColor3, NormVec)
{
    F32 r = 2.3436212f, g = 1231.f, b = 4.7849321232f;
    F32 val1, val2,val3;
    LLColor3 llcolor3(r,g,b);
    F32 vecMag = llcolor3.normVec();
    F32 mag = (F32) sqrt(r*r + g*g + b*b);
    F32 oomag = 1.f / mag;
    val1 = r * oomag;
    val2 = g * oomag;
    val3 = b * oomag;
    EXPECT_TRUE(is_approx_equal(val1, llcolor3.mV[0]) && is_approx_equal(val2, llcolor3.mV[1]) && is_approx_equal(val3, llcolor3.mV[2]) && is_approx_equal(vecMag, mag)) << "1:normVec failed ";
    r = .000000000f, g = 0.f, b = 0.0f;
    llcolor3.setVec(r,g,b);
    vecMag = llcolor3.normVec();
    EXPECT_TRUE(0. == llcolor3.mV[0] && 0. == llcolor3.mV[1] && 0. == llcolor3.mV[2] && vecMag == 0.) << "2:normVec failed should be 0. ";
}

TEST(LLColor3, StreamOutput)
{
    F32 r = 2.3436212f, g = -1231.f, b = .7849321232f;
    std::ostringstream stream1, stream2;
    LLColor3 llcolor3(r,g,b),llcolor3a;
    stream1 << llcolor3;
    llcolor3a.setVec(r,g,b);
    stream2 << llcolor3a;
    EXPECT_TRUE(stream1.str() == stream2.str()) << "operator << failed ";
}

TEST(LLColor3, Assignment)
{
    F32 r = 2.3436212f, g = -1231.f, b = .7849321232f;
    LLColor3 llcolor3(r,g,b),llcolor3a;
    llcolor3a = llcolor3;
    EXPECT_TRUE(llcolor3a == llcolor3) << "operator == failed ";
}

TEST(LLColor3, Addition)
{
    F32 r1 =1.f, g1 = 2.f,b1 = 1.2f, r2 = -2.3f, g2 = 1.11f, b2 = 1234.234f;
    LLColor3 llcolor3(r1,g1,b1),llcolor3a(r2,g2,b2),llcolor3b;
    llcolor3b = llcolor3 + llcolor3a ;
    EXPECT_TRUE(is_approx_equal(r1+r2 ,llcolor3b.mV[0]) && is_approx_equal(g1+g2,llcolor3b.mV[1])&& is_approx_equal(b1+b2,llcolor3b.mV[2])) << "1:operator+ failed";
    r1 = -.235f, g1 = -24.32f, b1 = 2.13f,  r2 = -2.3f, g2 = 1.f, b2 = 34.21f;
    llcolor3.setVec(r1,g1,b1);
    llcolor3a.setVec(r2,g2,b2);
    llcolor3b = llcolor3 + llcolor3a;
    EXPECT_TRUE(is_approx_equal(r1+r2 ,llcolor3b.mV[0]) && is_approx_equal(g1+g2,llcolor3b.mV[1])&& is_approx_equal(b1+b2,llcolor3b.mV[2])) << "2:operator+ failed";
}

TEST(LLColor3, Subtraction)
{
    F32 r1 =1.f, g1 = 2.f,b1 = 1.2f, r2 = -2.3f, g2 = 1.11f, b2 = 1234.234f;
    LLColor3 llcolor3(r1,g1,b1),llcolor3a(r2,g2,b2),llcolor3b;
    llcolor3b = llcolor3 - llcolor3a ;
    EXPECT_TRUE(is_approx_equal(r1-r2 ,llcolor3b.mV[0]) && is_approx_equal(g1-g2,llcolor3b.mV[1])&& is_approx_equal(b1-b2,llcolor3b.mV[2])) << "1:operator- failed";
    r1 = -.235f, g1 = -24.32f, b1 = 2.13f,  r2 = -2.3f, g2 = 1.f, b2 = 34.21f;
    llcolor3.setVec(r1,g1,b1);
    llcolor3a.setVec(r2,g2,b2);
    llcolor3b = llcolor3 - llcolor3a;
    EXPECT_TRUE(is_approx_equal(r1-r2 ,llcolor3b.mV[0]) && is_approx_equal(g1-g2,llcolor3b.mV[1])&& is_approx_equal(b1-b2,llcolor3b.mV[2])) << "2:operator- failed";
}

TEST(LLColor3, Multiplication)
{
    F32 r1 =1.f, g1 = 2.f,b1 = 1.2f, r2 = -2.3f, g2 = 1.11f, b2 = 1234.234f;
    LLColor3 llcolor3(r1,g1,b1),llcolor3a(r2,g2,b2),llcolor3b;
    llcolor3b = llcolor3 * llcolor3a;
    EXPECT_TRUE(is_approx_equal(r1*r2 ,llcolor3b.mV[0]) && is_approx_equal(g1*g2,llcolor3b.mV[1])&& is_approx_equal(b1*b2,llcolor3b.mV[2])) << "1:operator* failed";
    llcolor3a.setToBlack();
    F32 mulVal = 4.332f;
    llcolor3a = llcolor3 * mulVal;
    EXPECT_TRUE(is_approx_equal(r1*mulVal ,llcolor3a.mV[0]) && is_approx_equal(g1*mulVal,llcolor3a.mV[1])&& is_approx_equal(b1*mulVal,llcolor3a.mV[2])) << "2:operator* failed";
    llcolor3a.setToBlack();
    llcolor3a = mulVal * llcolor3;
    EXPECT_TRUE(is_approx_equal(r1*mulVal ,llcolor3a.mV[0]) && is_approx_equal(g1*mulVal,llcolor3a.mV[1])&& is_approx_equal(b1*mulVal,llcolor3a.mV[2])) << "3:operator* failed";
}

TEST(LLColor3, UnaryNegation)
{
    F32 r = 2.3436212f, g = 1231.f, b = 4.7849321232f;
    LLColor3 llcolor3(r,g,b),llcolor3a;
    llcolor3a = -llcolor3;
    EXPECT_TRUE(-llcolor3a == llcolor3) << "operator- failed ";
}

TEST(LLColor3, Equality)
{
    F32 r = 2.3436212f, g = 1231.f, b = 4.7849321232f;
    LLColor3 llcolor3(r,g,b),llcolor3a(r,g,b);
    EXPECT_EQ(llcolor3a, llcolor3) << "1:operator== failed";
    r = 13.3436212f, g = -11.f, b = .7849321232f;
    llcolor3.setVec(r,g,b);
    llcolor3a.setVec(r,g,b);
    EXPECT_EQ(llcolor3a, llcolor3) << "2:operator== failed";
}

TEST(LLColor3, Inequality)
{
    F32 r1 =1.f, g1 = 2.f,b1 = 1.2f, r2 = -2.3f, g2 = 1.11f, b2 = 1234.234f;
    LLColor3 llcolor3(r1,g1,b1),llcolor3a(r2,g2,b2);
    EXPECT_TRUE(llcolor3 != llcolor3a) << "1:operator!= failed";
    llcolor3.setToBlack();
    llcolor3a.setVec(llcolor3);
    EXPECT_TRUE(false == (llcolor3a != llcolor3)) << "2:operator!= failed";
}

TEST(LLColor3, AddAssign)
{
    F32 r1 =1.f, g1 = 2.f,b1 = 1.2f, r2 = -2.3f, g2 = 1.11f, b2 = 1234.234f;
    LLColor3 llcolor3(r1,g1,b1),llcolor3a(r2,g2,b2);
    llcolor3a += llcolor3;
    EXPECT_TRUE(is_approx_equal(r1+r2 ,llcolor3a.mV[0]) && is_approx_equal(g1+g2,llcolor3a.mV[1])&& is_approx_equal(b1+b2,llcolor3a.mV[2])) << "1:operator+= failed";
    llcolor3.setVec(r1,g1,b1);
    llcolor3a.setVec(r2,g2,b2);
    llcolor3a += llcolor3;
    EXPECT_TRUE(is_approx_equal(r1+r2 ,llcolor3a.mV[0]) && is_approx_equal(g1+g2,llcolor3a.mV[1])&& is_approx_equal(b1+b2,llcolor3a.mV[2])) << "2:operator+= failed";
}

TEST(LLColor3, SubtractAssign)
{
    F32 r1 =1.f, g1 = 2.f,b1 = 1.2f, r2 = -2.3f, g2 = 1.11f, b2 = 1234.234f;
    LLColor3 llcolor3(r1,g1,b1),llcolor3a(r2,g2,b2);
    llcolor3a -= llcolor3;
    EXPECT_TRUE(is_approx_equal(r2-r1, llcolor3a.mV[0])) << "1:operator-= failed";
    EXPECT_TRUE(is_approx_equal(g2-g1, llcolor3a.mV[1])) << "2:operator-= failed";
    EXPECT_TRUE(is_approx_equal(b2-b1, llcolor3a.mV[2])) << "3:operator-= failed";
    llcolor3.setVec(r1,g1,b1);
    llcolor3a.setVec(r2,g2,b2);
    llcolor3a -= llcolor3;
    EXPECT_TRUE(is_approx_equal(r2-r1, llcolor3a.mV[0])) << "4:operator-= failed";
    EXPECT_TRUE(is_approx_equal(g2-g1, llcolor3a.mV[1])) << "5:operator-= failed";
    EXPECT_TRUE(is_approx_equal(b2-b1, llcolor3a.mV[2])) << "6:operator-= failed";
}

TEST(LLColor3, MultiplyAssign)
{
    F32 r1 =1.f, g1 = 2.f,b1 = 1.2f, r2 = -2.3f, g2 = 1.11f, b2 = 1234.234f;
    LLColor3 llcolor3(r1,g1,b1),llcolor3a(r2,g2,b2);
    llcolor3a *= llcolor3;
    EXPECT_TRUE(is_approx_equal(r1*r2 ,llcolor3a.mV[0]) && is_approx_equal(g1*g2,llcolor3a.mV[1])&& is_approx_equal(b1*b2,llcolor3a.mV[2])) << "1:operator*= failed";
    F32 mulVal = 4.332f;
    llcolor3 *=mulVal;
    EXPECT_TRUE(is_approx_equal(r1*mulVal ,llcolor3.mV[0]) && is_approx_equal(g1*mulVal,llcolor3.mV[1])&& is_approx_equal(b1*mulVal,llcolor3.mV[2])) << "2:operator*= failed";
}

TEST(LLColor3, Clamp)
{
    F32 r = 2.3436212f, g = -1231.f, b = .7849321232f;
    LLColor3 llcolor3(r,g,b);
    llcolor3.clamp();
    EXPECT_TRUE((1.0f == llcolor3.mV[0]) && (0.f == llcolor3.mV[1]) && (b == llcolor3.mV[2])) << "1:clamp:Fail to clamp ";
    r = -2.3436212f, g = -1231.f, b = 67.7849321232f;
    llcolor3.setVec(r,g,b);
    llcolor3.clamp();
    EXPECT_TRUE((0.f == llcolor3.mV[0]) && (0.f == llcolor3.mV[1]) && (1.f == llcolor3.mV[2])) << "2:clamp:Fail to clamp ";
}

TEST(LLColor3, Lerp)
{
    F32 r1 =1.f, g1 = 2.f,b1 = 1.2f, r2 = -2.3f, g2 = 1.11f, b2 = 1234.234f;
    F32 val = 2.3f,val1,val2,val3;
    LLColor3 llcolor3(r1,g1,b1),llcolor3a(r2,g2,b2);
    val1 = r1 + (r2 - r1)* val;
    val2 = g1 + (g2 - g1)* val;
    val3 = b1 + (b2 - b1)* val;
    LLColor3 llcolor3b = lerp(llcolor3,llcolor3a,val);
    EXPECT_TRUE((val1 ==llcolor3b.mV[0])&& (val2 ==llcolor3b.mV[1]) && (val3 ==llcolor3b.mV[2])) << "lerp failed ";
}

TEST(LLColor3, DistVec)
{
    F32 r1 =1.f, g1 = 2.f,b1 = 1.2f, r2 = -2.3f, g2 = 1.11f, b2 = 1234.234f;
    LLColor3 llcolor3(r1,g1,b1),llcolor3a(r2,g2,b2);
    F32 val = distVec(llcolor3,llcolor3a);
    EXPECT_TRUE(is_approx_equal((F32) sqrt((r1-r2)*(r1-r2) + (g1-g2)*(g1-g2) + (b1-b2)*(b1-b2)) ,val)) << "distVec failed ";

    F32 val1 = distVec_squared(llcolor3,llcolor3a);
    EXPECT_TRUE(is_approx_equal(((r1-r2)*(r1-r2) + (g1-g2)*(g1-g2) + (b1-b2)*(b1-b2)) ,val1)) << "distVec_squared failed ";
}

TEST(LLColor3, LLSDRoundTrip)
{
    F32 r1 = 1.02223f, g1 = 22222.212f, b1 = 122222.00002f;
    LLColor3 llcolor31(r1,g1,b1);

    LLSD sd = llcolor31.getValue();
    LLColor3 llcolor32;
    llcolor32.setValue(sd);
    EXPECT_EQ(llcolor31, llcolor32) << "LLColor3::setValue/getValue failed";

    LLColor3 llcolor33(sd);
    EXPECT_EQ(llcolor31, llcolor33) << "LLColor3(LLSD) failed";
}
