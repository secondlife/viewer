/**
 * @file llnamevalue_test.cpp
 * @brief Unit tests of LLNameValue (llnamevalue.cpp).
 *
 * $LicenseInfo:firstyear=2007&license=viewerlgpl$
 * Second Life Viewer Source Code
 * Copyright (C) 2010-2026, Linden Research, Inc.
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

#include "llnamevalue.h"

#include <sstream>
#include <string>

namespace
{

void expectEnums(const LLNameValue& nv, ENameValueType type, ENameValueClass nvclass, ENameValueSendto sendto)
{
    EXPECT_EQ(nv.getTypeEnum(), type);
    EXPECT_EQ(nv.getClassEnum(), nvclass);
    EXPECT_EQ(nv.getSendtoEnum(), sendto);
}

} // namespace

TEST(LLNameValueTest, DefaultIsNull)
{
    LLNameValue nv;
    EXPECT_EQ(nv.mName, nullptr);
    expectEnums(nv, NVT_NULL, NVC_NULL, NVS_NULL);
}

/*--------------------- LLNameValue(const char* data) ----------------------*/

// "name type class sendto value", with leading whitespace skipped.
TEST(LLNameValueTest, ParseAsset)
{
    LLNameValue nv(" SecondLife ASSET RW S 232324343");
    EXPECT_STREQ(nv.mName, "SecondLife");
    expectEnums(nv, NVT_ASSET, NVC_READ_WRITE, NVS_SIM);
    EXPECT_STREQ(nv.getAsset(), "232324343");
    EXPECT_FALSE(nv.sendToData());
    EXPECT_FALSE(nv.sendToViewer());
}

TEST(LLNameValueTest, ParseStringWithLongNames)
{
    LLNameValue nv("\n\r SecondLife_1 STRING READ_WRITE SIM 232324343");
    EXPECT_STREQ(nv.mName, "SecondLife_1");
    expectEnums(nv, NVT_STRING, NVC_READ_WRITE, NVS_SIM);
    EXPECT_STREQ(nv.getString(), "232324343");
    EXPECT_FALSE(nv.sendToData());
    EXPECT_FALSE(nv.sendToViewer());
}

/*----------- LLNameValue(name, data, type, nvclass, nvsendto) -------------*/

TEST(LLNameValueTest, ConstructF32SentToDataAndSim)
{
    LLNameValue nv("SecondLife", "23.5", "F32", "R", "DS");
    expectEnums(nv, NVT_F32, NVC_READ_ONLY, NVS_DATA_SIM);
    EXPECT_EQ(*nv.getF32(), 23.5f);
    EXPECT_TRUE(nv.sendToData());
    EXPECT_FALSE(nv.sendToViewer());
}

// SIM_SPACE is the long form of DS.
TEST(LLNameValueTest, ConstructS32SentToSimSpace)
{
    LLNameValue nv("SecondLife", "-43456787", "S32", "READ_ONLY", "SIM_SPACE");
    expectEnums(nv, NVT_S32, NVC_READ_ONLY, NVS_DATA_SIM);
    EXPECT_EQ(*nv.getS32(), -43456787);
    EXPECT_TRUE(nv.sendToData());
    EXPECT_FALSE(nv.sendToViewer());
}

// A VEC3 can be written with or without angle brackets.
TEST(LLNameValueTest, ConstructVec3SentToSimAndViewer)
{
    LLNameValue nv("SecondLife", "<1.0, 2.0, 3.0>", "VEC3", "RW", "SV");
    expectEnums(nv, NVT_VEC3, NVC_READ_WRITE, NVS_SIM_VIEWER);
    EXPECT_EQ(*nv.getVec3(), LLVector3(1.f, 2.f, 3.f));
    EXPECT_FALSE(nv.sendToData());
    EXPECT_TRUE(nv.sendToViewer());

    LLNameValue nv2("SecondLife", "-1.0, 2.4, 3", "VEC3", "RW", "SIM_VIEWER");
    expectEnums(nv2, NVT_VEC3, NVC_READ_WRITE, NVS_SIM_VIEWER);
    EXPECT_EQ(*nv2.getVec3(), LLVector3(-1.f, 2.4f, 3.f));
}

TEST(LLNameValueTest, ConstructU32SentEverywhere)
{
    LLNameValue nv("SecondLife", "89764323", "U32", "RW", "DSV");
    expectEnums(nv, NVT_U32, NVC_READ_WRITE, NVS_DATA_SIM_VIEWER);
    EXPECT_EQ(*nv.getU32(), 89764323u);
    EXPECT_TRUE(nv.sendToData());
    EXPECT_TRUE(nv.sendToViewer());
}

// SIM_SPACE_VIEWER is the long form of DSV.
TEST(LLNameValueTest, ConstructU64SentToSimSpaceViewer)
{
    LLNameValue nv("SecondLife", "89764323323232", "U64", "RW", "SIM_SPACE_VIEWER");
    expectEnums(nv, NVT_U64, NVC_READ_WRITE, NVS_DATA_SIM_VIEWER);
    EXPECT_EQ(*nv.getU64(), U64L(89764323323232));
    EXPECT_TRUE(nv.sendToData());
    EXPECT_TRUE(nv.sendToViewer());
}

/*--------- LLNameValue(name, data, type, nvclass): sent to the sim --------*/

TEST(LLNameValueTest, ConstructWithoutSendtoSendsToSim)
{
    LLNameValue asset("SecondLife", "232324343", "ASSET", "READ_WRITE");
    EXPECT_STREQ(asset.mName, "SecondLife");
    expectEnums(asset, NVT_ASSET, NVC_READ_WRITE, NVS_SIM);
    EXPECT_STREQ(asset.getAsset(), "232324343");

    LLNameValue str("SecondLife", "232324343", "STRING", "READ_WRITE");
    expectEnums(str, NVT_STRING, NVC_READ_WRITE, NVS_SIM);
    EXPECT_STREQ(str.getString(), "232324343");

    LLNameValue f32("SecondLife", "23.5", "F32", "R");
    expectEnums(f32, NVT_F32, NVC_READ_ONLY, NVS_SIM);
    EXPECT_EQ(*f32.getF32(), 23.5f);

    LLNameValue s32("SecondLife", "-43456787", "S32", "READ_ONLY");
    expectEnums(s32, NVT_S32, NVC_READ_ONLY, NVS_SIM);
    EXPECT_EQ(*s32.getS32(), -43456787);

    LLNameValue vec("SecondLife", "<1.0, 2.0, 3.0>", "VEC3", "RW");
    expectEnums(vec, NVT_VEC3, NVC_READ_WRITE, NVS_SIM);
    EXPECT_EQ(*vec.getVec3(), LLVector3(1.f, 2.f, 3.f));

    LLNameValue u32("SecondLife", "89764323", "U32", "RW");
    expectEnums(u32, NVT_U32, NVC_READ_WRITE, NVS_SIM);
    EXPECT_EQ(*u32.getU32(), 89764323u);

    LLNameValue u64("SecondLife", "89764323323232", "U64", "RW");
    expectEnums(u64, NVT_U64, NVC_READ_WRITE, NVS_SIM);
    EXPECT_EQ(*u64.getU64(), U64L(89764323323232));
}

/*-------------- LLNameValue(name, type, nvclass): no value ----------------*/

TEST(LLNameValueTest, ConstructWithoutValue)
{
    LLNameValue str("SecondLife", "STRING", "READ_WRITE");
    EXPECT_STREQ(str.mName, "SecondLife");
    expectEnums(str, NVT_STRING, NVC_READ_WRITE, NVS_SIM);

    expectEnums(LLNameValue("SecondLife", "ASSET", "READ_WRITE"), NVT_ASSET, NVC_READ_WRITE, NVS_SIM);
    expectEnums(LLNameValue("SecondLife", "F32", "READ_ONLY"), NVT_F32, NVC_READ_ONLY, NVS_SIM);
    expectEnums(LLNameValue("SecondLife", "S32", "READ_ONLY"), NVT_S32, NVC_READ_ONLY, NVS_SIM);
    expectEnums(LLNameValue("SecondLife", "VEC3", "READ_WRITE"), NVT_VEC3, NVC_READ_WRITE, NVS_SIM);
    expectEnums(LLNameValue("SecondLife", "U32", "READ_WRITE"), NVT_U32, NVC_READ_WRITE, NVS_SIM);
    expectEnums(LLNameValue("SecondLife", "U64", "READ_WRITE"), NVT_U64, NVC_READ_WRITE, NVS_SIM);
}

/*---------------------------- getters/setters -----------------------------*/

TEST(LLNameValueTest, StringWithSpaces)
{
    LLNameValue nv("SecondLife", "This is a test", "STRING", "RW", "SIM");
    EXPECT_STREQ(nv.getString(), "This is a test");
}

TEST(LLNameValueTest, AssetWithSpaces)
{
    LLNameValue nv("SecondLife", "This is a test", "ASSET", "RW", "S");
    EXPECT_STREQ(nv.getAsset(), "This is a test");
}

TEST(LLNameValueTest, F32)
{
    LLNameValue nv("SecondLife", "555555", "F32", "RW", "SIM");
    EXPECT_EQ(*nv.getF32(), 555555.f);
}

TEST(LLNameValueTest, S32Limits)
{
    LLNameValue nv("SecondLife", "-5555", "S32", "RW", "SIM");
    EXPECT_EQ(*nv.getS32(), -5555);

    for (S32 value : { S32(0x7FFFFFFF), S32(-0x7FFFFFFF), S32(0) })
    {
        nv.setS32(value);
        EXPECT_EQ(*nv.getS32(), value);
    }
}

TEST(LLNameValueTest, Vec3IntoVector)
{
    LLNameValue nv("SecondLife", "<-3, 2, 1>", "VEC3", "RW", "SIM");
    LLVector3 vec;
    nv.getVec3(vec);
    EXPECT_EQ(vec, LLVector3(-3.f, 2.f, 1.f));
}

TEST(LLNameValueTest, U32Limits)
{
    LLNameValue nv("SecondLife", "12345678", "U32", "RW", "SIM");
    EXPECT_EQ(*nv.getU32(), 12345678u);

    for (U32 value : { U32(0xFFFFFFFF), U32(0) })
    {
        nv.setU32(value);
        EXPECT_EQ(*nv.getU32(), value);
    }
}

// There's no setU64().
TEST(LLNameValueTest, U64)
{
    LLNameValue nv("SecondLife", "44444444444", "U64", "RW", "SIM");
    EXPECT_EQ(*nv.getU64(), U64L(44444444444));
}

// Read-only values can't be set.
TEST(LLNameValueTest, ReadOnlyValuesDontChange)
{
    LLNameValue asset("SecondLife", "This is a test", "ASSET", "R", "S");
    asset.setAsset("New Value should not be updated");
    EXPECT_STREQ(asset.getAsset(), "This is a test");

    LLNameValue u32("SecondLife", "1234", "U32", "R", "S");
    u32.setU32(4567);
    EXPECT_EQ(*u32.getU32(), 1234u);

    LLNameValue s32("SecondLife", "1234", "S32", "R", "S");
    s32.setS32(4567);
    EXPECT_EQ(*s32.getS32(), 1234);

    LLNameValue f32("SecondLife", "1234", "F32", "R", "S");
    f32.setF32(4567);
    EXPECT_EQ(*f32.getF32(), 1234.f);

    LLNameValue vec("SecondLife", "<1,2,3>", "VEC3", "R", "S");
    vec.setVec3(LLVector3(4.f, 5.f, 6.f));
    EXPECT_EQ(*vec.getVec3(), LLVector3(1.f, 2.f, 3.f));

    // There's no setU64() to try.
}

TEST(LLNameValueTest, WritableValuesChange)
{
    LLNameValue str("SecondLife", "old", "STRING", "RW", "S");
    str.setString("new");
    EXPECT_STREQ(str.getString(), "new");

    LLNameValue asset("SecondLife", "old", "ASSET", "RW", "S");
    asset.setAsset("new");
    EXPECT_STREQ(asset.getAsset(), "new");

    LLNameValue f32("SecondLife", "1234", "F32", "RW", "S");
    f32.setF32(4567.f);
    EXPECT_EQ(*f32.getF32(), 4567.f);

    LLNameValue vec("SecondLife", "<1,2,3>", "VEC3", "RW", "S");
    vec.setVec3(LLVector3(4.f, 5.f, 6.f));
    EXPECT_EQ(*vec.getVec3(), LLVector3(4.f, 5.f, 6.f));
}

/*-------------------------------- printing --------------------------------*/

// printNameValue() writes what the parsing constructor reads.
TEST(LLNameValueTest, PrintNameValueRoundTrips)
{
    LLNameValue nv("SecondLife U64 RW DSV 44444444444");
    std::string printed = nv.printNameValue();
    EXPECT_EQ(printed, "SecondLife U64 RW DSV 44444444444");

    LLNameValue parsed(printed.c_str());
    EXPECT_EQ(*parsed.getU64(), *nv.getU64());
}

TEST(LLNameValueTest, PrintData)
{
    EXPECT_EQ(LLNameValue("SecondLife STRING RW DSV 44444444444").printData(), "44444444444");
    EXPECT_EQ(LLNameValue("SecondLife S32 RW DSV 44444").printData(), "44444");
}

// operator<< writes just the value.  (U64 isn't supported.)
TEST(LLNameValueTest, StreamOutput)
{
    auto streamed = [](const char* data)
    {
        std::ostringstream out;
        out << LLNameValue(data);
        return out.str();
    };
    EXPECT_EQ(streamed("SecondLife STRING RW SIM 22222"), "22222");
    EXPECT_EQ(streamed("SecondLife F32 RW SIM 22222"), "22222");
    EXPECT_EQ(streamed("SecondLife S32 RW SIM 22222"), "22222");
    EXPECT_EQ(streamed("SecondLife U32 RW SIM 122222"), "122222");
}
