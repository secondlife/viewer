/**
 * @file v4color_test.cpp
 * @author Adroit
 * @date 2007-03
 * @brief Tests for LLColor4.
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
#include "v4color.h"
#include "v4coloru.h"

#include <cmath>
#include <sstream>
#include <string>

TEST(LLColor4, Constructors)
{
    LLColor4 llcolor4;
    EXPECT_TRUE((0 == llcolor4.mV[VRED]) && (0 == llcolor4.mV[VGREEN]) && (0 == llcolor4.mV[VBLUE])&& (1.0f == llcolor4.mV[VALPHA])) << "1:LLColor4:Fail to initialize ";

    F32 r = 0x20, g = 0xFFFF, b = 0xFF, a = 0xAF;
    LLColor4 llcolor4a(r,g,b);
    EXPECT_TRUE((r == llcolor4a.mV[VRED]) && (g == llcolor4a.mV[VGREEN]) && (b == llcolor4a.mV[VBLUE])&& (1.0f == llcolor4a.mV[VALPHA])) << "2:LLColor4:Fail to initialize ";

    LLColor4 llcolor4b(r,g,b,a);
    EXPECT_TRUE((r == llcolor4b.mV[VRED]) && (g == llcolor4b.mV[VGREEN]) && (b == llcolor4b.mV[VBLUE])&& (a == llcolor4b.mV[VALPHA])) << "3:LLColor4:Fail to initialize ";

    const F32 vec[4] = {.112f ,23.2f, -4.2f, -.0001f};
    LLColor4 llcolor4c(vec);
    EXPECT_TRUE((vec[0] == llcolor4c.mV[VRED]) && (vec[1] == llcolor4c.mV[VGREEN]) && (vec[2] == llcolor4c.mV[VBLUE])&& (vec[3] == llcolor4c.mV[VALPHA])) << "4:LLColor4:Fail to initialize ";

    LLColor3 llcolor3(-2.23f,1.01f,42.3f);
    F32 val = -.1f;
    LLColor4 llcolor4d(llcolor3,val);
    EXPECT_TRUE((llcolor3.mV[VRED] == llcolor4d.mV[VRED]) && (llcolor3.mV[VGREEN] == llcolor4d.mV[VGREEN]) && (llcolor3.mV[VBLUE] == llcolor4d.mV[VBLUE])&& (val == llcolor4d.mV[VALPHA])) << "5:LLColor4:Fail to initialize ";

    LLSD sd = llcolor4d.getValue();
    LLColor4 llcolor4e(sd);
    EXPECT_EQ(llcolor4d, llcolor4e) << "6:LLColor4:(LLSD) failed ";

    U8 r1 = 0xF2, g1 = 0xFA, b1 = 0xBF;
    LLColor4U color4u(r1,g1,b1);
    LLColor4 llcolor4g(color4u);
    const F32 SCALE = 1.f/255.f;
    F32 r2 = r1*SCALE, g2 = g1* SCALE, b2 = b1* SCALE;
    EXPECT_TRUE((r2 == llcolor4g.mV[VRED]) && (g2 == llcolor4g.mV[VGREEN]) && (b2 == llcolor4g.mV[VBLUE])) << "7:LLColor4:Fail to initialize ";
}

TEST(LLColor4, SetValueGetValue)
{
    LLColor4 llcolor(1.0, 2.0, 3.0, 4.0);
    LLSD llsd = llcolor.getValue();
    LLColor4 llcolor4(llsd), llcolor4a;
    llcolor4a.setValue(llsd);
    EXPECT_TRUE(llcolor4 == llcolor4a) << "setValue: failed";
    LLSD sd = llcolor4a.getValue();
    LLColor4 llcolor4b(sd);
    EXPECT_TRUE(llcolor4b == llcolor4a) << "getValue: Failed ";
}

TEST(LLColor4, SetToBlackAndWhite)
{
    F32 r = 0x20, g = 0xFFFF, b = 0xFF,a = 0xAF;
    LLColor4 llcolor4(r,g,b,a);
    llcolor4.setToBlack();
    EXPECT_TRUE((0 == llcolor4.mV[VRED]) && (0 == llcolor4.mV[VGREEN]) && (0 == llcolor4.mV[VBLUE])&& (1.0f == llcolor4.mV[VALPHA])) << "setToBlack:Fail to set the black ";

    llcolor4.setToWhite();
    EXPECT_TRUE((1.f == llcolor4.mV[VRED]) && (1.f == llcolor4.mV[VGREEN]) && (1.f == llcolor4.mV[VBLUE])&& (1.0f == llcolor4.mV[VALPHA])) << "setToWhite:Fail to set the white ";
}

TEST(LLColor4, SetVec)
{
    F32 r = 0x20, g = 0xFFFF, b = 0xFF, a = 0xAF;
    LLColor4 llcolor4;
    llcolor4.setVec(r,g,b);
    EXPECT_TRUE((r == llcolor4.mV[VRED]) && (g == llcolor4.mV[VGREEN]) && (b == llcolor4.mV[VBLUE])&& (1.f == llcolor4.mV[VALPHA])) << "1:setVec:Fail to set the values ";

    llcolor4.setVec(r,g,b,a);
    EXPECT_TRUE((r == llcolor4.mV[VRED]) && (g == llcolor4.mV[VGREEN]) && (b == llcolor4.mV[VBLUE])&& (a == llcolor4.mV[VALPHA])) << "2:setVec:Fail to set the values ";

    LLColor4 llcolor4a;
    llcolor4a.setVec(llcolor4);
    EXPECT_EQ(llcolor4a, llcolor4) << "3:setVec:Fail to set the values ";

    LLColor3 llcolor3(-2.23f,1.01f,42.3f);
    llcolor4a.setVec(llcolor3);
    EXPECT_TRUE((llcolor3.mV[VRED] == llcolor4a.mV[VRED]) && (llcolor3.mV[VGREEN] == llcolor4a.mV[VGREEN]) && (llcolor3.mV[VBLUE] == llcolor4a.mV[VBLUE])) << "4:setVec:Fail to set the values ";

    F32 val = -.33f;
    llcolor4a.setVec(llcolor3,val);
    EXPECT_TRUE((llcolor3.mV[VRED] == llcolor4a.mV[VRED]) && (llcolor3.mV[VGREEN] == llcolor4a.mV[VGREEN]) && (llcolor3.mV[VBLUE] == llcolor4a.mV[VBLUE]) && (val == llcolor4a.mV[VALPHA])) << "4:setVec:Fail to set the values ";

    const F32 vec[4] = {.112f ,23.2f, -4.2f, -.0001f};
    LLColor4 llcolor4c;
    llcolor4c.setVec(vec);
    EXPECT_TRUE((vec[0] == llcolor4c.mV[VRED]) && (vec[1] == llcolor4c.mV[VGREEN]) && (vec[2] == llcolor4c.mV[VBLUE])&& (vec[3] == llcolor4c.mV[VALPHA])) << "5:setVec:Fail to initialize ";

    U8 r1 = 0xF2, g1 = 0xFA, b1= 0xBF;
    LLColor4U color4u(r1,g1,b1);
    llcolor4.setVec(color4u);
    const F32 SCALE = 1.f/255.f;
    F32 r2 = r1*SCALE, g2 = g1* SCALE, b2 = b1* SCALE;
    EXPECT_TRUE((r2 == llcolor4.mV[VRED]) && (g2 == llcolor4.mV[VGREEN]) && (b2 == llcolor4.mV[VBLUE])) << "6:setVec:Fail to initialize ";
}

TEST(LLColor4, SetAlpha)
{
    F32 alpha = 0xAF;
    LLColor4 llcolor4;
    llcolor4.setAlpha(alpha);
    EXPECT_TRUE(alpha == llcolor4.mV[VALPHA]) << "setAlpha:Fail to initialize ";
}

TEST(LLColor4, MagVec)
{
    F32 r = 0x20, g = 0xFFFF, b = 0xFF;
    LLColor4 llcolor4(r,g,b);
    EXPECT_TRUE(is_approx_equal(llcolor4.magVecSquared(), (r*r + g*g + b*b))) << "magVecSquared:Fail ";
    EXPECT_TRUE(is_approx_equal(llcolor4.magVec(), (F32) sqrt(r*r + g*g + b*b))) << "magVec:Fail ";
}

TEST(LLColor4, NormVec)
{
    F32 r = 0x20, g = 0xFFFF, b = 0xFF;
    LLColor4 llcolor4(r,g,b);
    F32 vecMag = llcolor4.normVec();
    F32 mag = (F32) sqrt(r*r + g*g + b*b);
    F32 oomag = 1.f / mag;
    F32 val1 = r * oomag, val2 = g * oomag, val3 = b * oomag;
    EXPECT_TRUE(is_approx_equal(val1, llcolor4.mV[0]) && is_approx_equal(val2, llcolor4.mV[1]) && is_approx_equal(val3, llcolor4.mV[2]) && is_approx_equal(vecMag, mag)) << "1:normVec failed ";
}

TEST(LLColor4, IsOpaque)
{
    LLColor4 llcolor4;
    EXPECT_TRUE(1 == llcolor4.isOpaque()) << "1:isOpaque failed ";
    F32 r = 0x20, g = 0xFFFF, b = 0xFF,a = 1.f;
    llcolor4.setVec(r,g,b,a);
    EXPECT_TRUE(1 == llcolor4.isOpaque()) << "2:isOpaque failed ";
    a = 2.f;
    llcolor4.setVec(r,g,b,a);
    EXPECT_TRUE(0 == llcolor4.isOpaque()) << "3:isOpaque failed ";
}

TEST(LLColor4, IndexOperator)
{
    F32 r = 0x20, g = 0xFFFF, b = 0xFF;
    LLColor4 llcolor4(r,g,b);
    EXPECT_TRUE(r ==  llcolor4[0]) << "1:operator [] failed";
    EXPECT_TRUE(g ==  llcolor4[1]) << "2:operator [] failed";
    EXPECT_TRUE(b ==  llcolor4[2]) << "3:operator [] failed";

    r = 0xA20, g = 0xFBFF, b = 0xFFF;
    llcolor4.setVec(r,g,b);
    F32 &ref1 = llcolor4[0];
    EXPECT_TRUE(ref1 ==  llcolor4[0]) << "4:operator [] failed";
    F32 &ref2 = llcolor4[1];
    EXPECT_TRUE(ref2 ==  llcolor4[1]) << "5:operator [] failed";
    F32 &ref3 = llcolor4[2];
    EXPECT_TRUE(ref3 ==  llcolor4[2]) << "6:operator [] failed";
}

TEST(LLColor4, AssignFromLLColor3AndLLSD)
{
    F32 r = 0x20, g = 0xFFFF, b = 0xFF;
    LLColor3 llcolor3(r,g,b);
    LLColor4 llcolor4a,llcolor4b;
    llcolor4a = llcolor3;
    EXPECT_TRUE((llcolor3.mV[0] == llcolor4a.mV[VRED]) && (llcolor3.mV[1] == llcolor4a.mV[VGREEN]) && (llcolor3.mV[2] == llcolor4a.mV[VBLUE])) << "Operator=:Fail to initialize ";
    LLSD sd = llcolor4a.getValue();
    llcolor4b = LLColor4(sd);
    EXPECT_EQ(llcolor4a, llcolor4b) << "Operator= LLSD:Fail ";
}

TEST(LLColor4, StreamOutput)
{
    F32 r = 0x20, g = 0xFFFF, b = 0xFF;
    std::ostringstream stream1, stream2;
    LLColor4 llcolor4a(r,g,b),llcolor4b;
    stream1 << llcolor4a;
    llcolor4b.setVec(r,g,b);
    stream2 << llcolor4b;
    EXPECT_TRUE(stream1.str() == stream2.str()) << "operator << failed ";
}

TEST(LLColor4, AdditionAndAddAssign)
{
    F32 r1 = 0x20, g1 = 0xFFFF, b1 = 0xFF;
    F32 r2 = 0xABF, g2 = 0xFB, b2 = 0xFFF;
    LLColor4 llcolor4a(r1,g1,b1),llcolor4b(r2,g2,b2),llcolor4c;
    llcolor4c = llcolor4b + llcolor4a;
    EXPECT_TRUE(is_approx_equal(r1+r2,llcolor4c.mV[VRED]) && is_approx_equal(g1+g2,llcolor4c.mV[VGREEN]) && is_approx_equal(b1+b2,llcolor4c.mV[VBLUE])) << "operator+:Fail to Add the values ";

    llcolor4b += llcolor4a;
    EXPECT_TRUE(is_approx_equal(r1+r2,llcolor4b.mV[VRED]) && is_approx_equal(g1+g2,llcolor4b.mV[VGREEN]) && is_approx_equal(b1+b2,llcolor4b.mV[VBLUE])) << "operator+=:Fail to Add the values ";
}

TEST(LLColor4, SubtractionAndSubtractAssign)
{
    F32 r1 = 0x20, g1 = 0xFFFF, b1 = 0xFF;
    F32 r2 = 0xABF, g2 = 0xFB, b2 = 0xFFF;
    LLColor4 llcolor4a(r1,g1,b1),llcolor4b(r2,g2,b2),llcolor4c;
    llcolor4c = llcolor4a - llcolor4b;
    EXPECT_TRUE(is_approx_equal(r1-r2,llcolor4c.mV[VRED]) && is_approx_equal(g1-g2,llcolor4c.mV[VGREEN]) && is_approx_equal(b1-b2,llcolor4c.mV[VBLUE])) << "operator-:Fail to subtract the values ";

    llcolor4a -= llcolor4b;
    EXPECT_TRUE(is_approx_equal(r1-r2,llcolor4a.mV[VRED]) && is_approx_equal(g1-g2,llcolor4a.mV[VGREEN]) && is_approx_equal(b1-b2,llcolor4a.mV[VBLUE])) << "operator-=:Fail to subtract the values ";
}

TEST(LLColor4, MultiplicationAndMultiplyAssign)
{
    F32 r1 = 0x20, g1 = 0xFFFF, b1 = 0xFF;
    F32 r2 = 0xABF, g2 = 0xFB, b2 = 0xFFF;
    LLColor4 llcolor4a(r1,g1,b1),llcolor4b(r2,g2,b2),llcolor4c;
    llcolor4c = llcolor4a * llcolor4b;
    EXPECT_TRUE(is_approx_equal(r1*r2,llcolor4c.mV[VRED]) && is_approx_equal(g1*g2,llcolor4c.mV[VGREEN]) && is_approx_equal(b1*b2,llcolor4c.mV[VBLUE])) << "1:operator*:Fail to multiply the values";

    F32 mulVal = 3.33f;
    llcolor4c = llcolor4a * mulVal;
    EXPECT_TRUE(is_approx_equal(r1*mulVal,llcolor4c.mV[VRED]) && is_approx_equal(g1*mulVal,llcolor4c.mV[VGREEN]) && is_approx_equal(b1*mulVal,llcolor4c.mV[VBLUE])) << "2:operator*:Fail ";
    llcolor4c = mulVal * llcolor4a;
    EXPECT_TRUE(is_approx_equal(r1*mulVal,llcolor4c.mV[VRED]) && is_approx_equal(g1*mulVal,llcolor4c.mV[VGREEN]) && is_approx_equal(b1*mulVal,llcolor4c.mV[VBLUE])) << "3:operator*:Fail to multiply the values";

    llcolor4a *= mulVal;
    EXPECT_TRUE(is_approx_equal(r1*mulVal,llcolor4a.mV[VRED]) && is_approx_equal(g1*mulVal,llcolor4a.mV[VGREEN]) && is_approx_equal(b1*mulVal,llcolor4a.mV[VBLUE])) << "4:operator*=:Fail to multiply the values ";

    LLColor4 llcolor4d(r1,g1,b1),llcolor4e(r2,g2,b2);
    llcolor4e *= llcolor4d;
    EXPECT_TRUE(is_approx_equal(r1*r2,llcolor4e.mV[VRED]) && is_approx_equal(g1*g2,llcolor4e.mV[VGREEN]) && is_approx_equal(b1*b2,llcolor4e.mV[VBLUE])) << "5:operator*=:Fail to multiply the values ";
}

TEST(LLColor4, AlphaMultiplyOperator)
{
    F32 r = 0x20, g = 0xFFFF, b = 0xFF,a = 0x30;
    F32 div = 12.345f;
    LLColor4 llcolor4a(r,g,b,a),llcolor4b;
    llcolor4b = llcolor4a % div; // change only alpha value, not r,g,b
    EXPECT_TRUE(is_approx_equal(r,llcolor4b.mV[VRED]) && is_approx_equal(g,llcolor4b.mV[VGREEN]) && is_approx_equal(b,llcolor4b.mV[VBLUE])&& is_approx_equal(div*a,llcolor4b.mV[VALPHA])) << "1operator%:Fail ";

    llcolor4b = div % llcolor4a;
    EXPECT_TRUE(is_approx_equal(r,llcolor4b.mV[VRED]) && is_approx_equal(g,llcolor4b.mV[VGREEN]) && is_approx_equal(b,llcolor4b.mV[VBLUE])&& is_approx_equal(div*a,llcolor4b.mV[VALPHA])) << "2operator%:Fail ";

    llcolor4a %= div;
    EXPECT_TRUE(is_approx_equal(a*div,llcolor4a.mV[VALPHA])) << "operator%=:Fail ";
}

TEST(LLColor4, EqualityAndInequality)
{
    F32 r = 0x20, g = 0xFFFF, b = 0xFF,a = 0x30;
    LLColor4 llcolor4a(r,g,b,a),llcolor4b;
    llcolor4b = llcolor4a;
    EXPECT_TRUE(llcolor4b == llcolor4a) << "1:operator== failed to ensure the equality ";
    F32 r1 = 0x2, g1 = 0xFF, b1 = 0xFA;
    LLColor3 llcolor3(r1,g1,b1);
    llcolor4b = llcolor3;
    EXPECT_TRUE(llcolor4b == llcolor3) << "2:operator== failed to ensure the equality ";
    EXPECT_TRUE(llcolor4a != llcolor3) << "2:operator!= failed to ensure the equality ";
}

TEST(LLColor4, Vec4To3AndVec3To4)
{
    F32 r = 0x20, g = 0xFFFF, b = 0xFF;
    LLColor4 llcolor4a(r,g,b),llcolor4b;
    LLColor3 llcolor3 = vec4to3(llcolor4a);
    EXPECT_TRUE(is_approx_equal(llcolor3.mV[VRED],llcolor4a.mV[VRED]) && is_approx_equal(llcolor3.mV[VGREEN],llcolor4a.mV[VGREEN]) && is_approx_equal(llcolor3.mV[VBLUE],llcolor4a.mV[VBLUE])) << "vec4to3:Fail to convert vec4 to vec3 ";
    llcolor4b = vec3to4(llcolor3);
    EXPECT_EQ(llcolor4b, llcolor4a) << "vec3to4:Fail to convert vec3 to vec4 ";
}

TEST(LLColor4, Lerp)
{
    F32 r1 = 0x20, g1 = 0xFFFF, b1 = 0xFF, val = 0x20;
    F32 r2 = 0xABF, g2 = 0xFB, b2 = 0xFFF;
    LLColor4 llcolor4a(r1,g1,b1),llcolor4b(r2,g2,b2),llcolor4c;
    llcolor4c = lerp(llcolor4a,llcolor4b,val);
    EXPECT_TRUE(is_approx_equal(r1 + (r2 - r1)* val,llcolor4c.mV[VRED]) && is_approx_equal(g1 + (g2 - g1)* val,llcolor4c.mV[VGREEN]) && is_approx_equal(b1 + (b2 - b1)* val,llcolor4c.mV[VBLUE])) << "lerp:Fail ";
}

TEST(LLColor4, ParseColor)
{
    F32 r = 12.0f, g = -2.3f, b = 1.32f, a = 5.0f;
    LLColor4 llcolor4a(r,g,b,a),llcolor4b;
    std::string color("red");
    LLColor4::parseColor(color, &llcolor4b);
    EXPECT_EQ(llcolor4b, LLColor4::red) << "1:parseColor() failed to parse the color value ";

    color = "12.0, -2.3, 1.32, 5.0";
    LLColor4::parseColor(color, &llcolor4b);
    llcolor4a = llcolor4a * (1.f / 255.f);
    EXPECT_EQ(llcolor4a, llcolor4b) << "2:parseColor() failed to parse the color value ";

    color = "yellow5";
    llcolor4a.setVec(r,g,b);
    LLColor4::parseColor(color, &llcolor4a);
    EXPECT_EQ(llcolor4a, LLColor4::yellow5) << "3:parseColor() failed to parse the color value ";
}

TEST(LLColor4, ParseColor4)
{
    F32 r = 12.0f, g = -2.3f, b = 1.32f, a = 5.0f;
    LLColor4 llcolor4a(r,g,b,a),llcolor4b;
    std::string color("12.0, -2.3, 1.32, 5.0");
    LLColor4::parseColor4(color, &llcolor4b);
    EXPECT_EQ(llcolor4a, llcolor4b) << "parseColor4() failed to parse the color value ";
}
