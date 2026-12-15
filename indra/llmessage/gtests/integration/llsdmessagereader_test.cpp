/**
 * @file llsdmessagereader_test.cpp
 * @date   February 2006
 * @brief LLSDMessageReader unit tests
 *
 * $LicenseInfo:firstyear=2006&license=viewerlgpl$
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

#include "support/llcommontest.h"

#include "v3dmath.h"
#include "v3math.h"
#include "v4math.h"
#include "llquaternion.h"

#include "message.h"
#include "llsdmessagereader.h"
#include "llsdutil.h"
#include "llsdutil_math.h"

class LLSDMessageReaderTest : public ::testing::Test
{
protected:
    static void ensureMessageName(const std::string& msg_name,
                                const LLSD& msg_data,
                                const std::string& expected_name)
    {
        LLSDMessageReader msg;
        msg.setMessage(LLMessageStringTable::getInstance()->getString(msg_name.c_str()), msg_data);
        EXPECT_EQ(std::string(msg.getMessageName()), expected_name) << "Ensure name";
    }

    static void ensureNumberOfBlocks(const LLSD& msg_data,
                                const std::string& block,
                                S32 expected_number)
    {
        LLSDMessageReader msg;
        msg.setMessage("fakename", msg_data);
        EXPECT_EQ(msg.getNumberOfBlocks(block.c_str()), expected_number) << "Ensure number of blocks";
    }

    static void ensureMessageSize(const LLSD& msg_data,
                                S32 expected_size)
    {
        LLSDMessageReader msg;
        msg.setMessage("fakename", msg_data);
        EXPECT_EQ(msg.getMessageSize(), expected_size) << "Ensure size";
    }

    static void ensureBool(const LLSD& msg_data,
                            const std::string& block,
                            const std::string& var,
                            S32 blocknum,
                            bool expected)
    {
        LLSDMessageReader msg;
        msg.setMessage("fakename", msg_data);
        bool test_data;
        msg.getBOOL(block.c_str(), var.c_str(), test_data, blocknum);
        EXPECT_EQ(test_data, expected) << "Ensure bool field";
    }
};

TEST_F(LLSDMessageReaderTest, EmptyMessage)
    // construction and test of empty LLSD
{
    LLSD message = LLSD::emptyMap();

    ensureMessageName("", message, "");
    ensureNumberOfBlocks(message, "Fakeblock", 0);
    ensureMessageSize(message, 0);
}

TEST_F(LLSDMessageReaderTest, SingleBlock)
    // construction and test of simple message with one block
{
    LLSD message = LLSD::emptyMap();
    message["block1"] = LLSD::emptyArray();
    message["block1"][0] = LLSD::emptyMap();
    message["block1"][0]["Field1"] = 0;

    ensureMessageName("name2", message, "name2");
    ensureNumberOfBlocks(message, "block1", 1);
    ensureMessageSize(message, 0);
}

TEST_F(LLSDMessageReaderTest, MultipleBlocks)
    // multiple blocks
{
    LLSD message = LLSD::emptyMap();
    message["block1"] = LLSD::emptyArray();
    bool bool_true = true;
    bool bool_false = false;
    message["block1"][0] = LLSD::emptyMap();
    message["block1"][0]["BoolField1"] = bool_true;
    message["block1"][1] = LLSD::emptyMap();
    message["block1"][1]["BoolField1"] = bool_false;
    message["block1"][1]["BoolField2"] = bool_true;

    ensureMessageName("name3", message, "name3");
    ensureBool(message, "block1", "BoolField1", 0, true);
    ensureBool(message, "block1", "BoolField1", 1, false);
    ensureBool(message, "block1", "BoolField2", 1, true);
    ensureNumberOfBlocks(message, "block1", 2);
    ensureMessageSize(message, 0);
}

namespace
{
template<typename T>
LLSDMessageReader testType(const T& value)
{
    LLSD message = LLSD::emptyMap();
    message["block"][0]["var"] = value;
    LLSDMessageReader msg;
    msg.setMessage("fakename", message);
    return msg;
}
} // namespace

TEST_F(LLSDMessageReaderTest, S8)
    // S8
{
    S8 outValue, inValue = -3;
    LLSDMessageReader msg = testType(inValue);
    msg.getS8("block", "var", outValue);
    EXPECT_EQ(outValue, inValue) << "Ensure S8";
}

TEST_F(LLSDMessageReaderTest, U8)
    // U8
{
    U8 outValue, inValue = 2;
    LLSDMessageReader msg = testType(inValue);
    msg.getU8("block", "var", outValue);
    EXPECT_EQ(outValue, inValue) << "Ensure U8";
}

TEST_F(LLSDMessageReaderTest, S16)
    // S16
{
    S16 outValue, inValue = 90;
    LLSDMessageReader msg = testType(inValue);
    msg.getS16("block", "var", outValue);
    EXPECT_EQ(outValue, inValue) << "Ensure S16";
}

TEST_F(LLSDMessageReaderTest, U16)
    // U16
{
    U16 outValue, inValue = 3;
    LLSDMessageReader msg = testType(inValue);
    msg.getU16("block", "var", outValue);
    EXPECT_EQ(outValue, inValue) << "Ensure S16";
}

TEST_F(LLSDMessageReaderTest, S32)
    // S32
{
    S32 outValue, inValue = 44;
    LLSDMessageReader msg = testType(inValue);
    msg.getS32("block", "var", outValue);
    EXPECT_EQ(outValue, inValue) << "Ensure S32";
}

TEST_F(LLSDMessageReaderTest, F32)
    // F32
{
    F32 outValue, inValue = 121.44f;
    LLSDMessageReader msg = testType(inValue);
    msg.getF32("block", "var", outValue);
    EXPECT_EQ(outValue, inValue) << "Ensure F32";
}

TEST_F(LLSDMessageReaderTest, U32)
    // U32
{
    U32 outValue, inValue = 88;
    LLSD sdValue = ll_sd_from_U32(inValue);
    LLSDMessageReader msg = testType(sdValue);
    msg.getU32("block", "var", outValue);
    EXPECT_EQ(outValue, inValue) << "Ensure U32";
}

TEST_F(LLSDMessageReaderTest, U64)
    // U64
{
    U64 outValue, inValue = 121;
    LLSD sdValue = ll_sd_from_U64(inValue);
    LLSDMessageReader msg = testType(sdValue);
    msg.getU64("block", "var", outValue);
    EXPECT_EQ(outValue, inValue) << "Ensure U64";
}

TEST_F(LLSDMessageReaderTest, F64)
    // F64
{
    F64 outValue, inValue = 3232143.33;
    LLSDMessageReader msg = testType(inValue);
    msg.getF64("block", "var", outValue);
    EXPECT_EQ(outValue, inValue) << "Ensure F64";
}

TEST_F(LLSDMessageReaderTest, String)
    // String
{
    std::string outValue, inValue = "testing";
    LLSDMessageReader msg = testType<std::string>(inValue.c_str());

    char buffer[MAX_STRING];
    msg.getString("block", "var", MAX_STRING, buffer);
    outValue = buffer;
    EXPECT_EQ(outValue, inValue) << "Ensure String";
}

TEST_F(LLSDMessageReaderTest, Vector3)
    // Vector3
{
    LLVector3 outValue, inValue = LLVector3(1,2,3);
    LLSD sdValue = ll_sd_from_vector3(inValue);
    LLSDMessageReader msg = testType(sdValue);
    msg.getVector3("block", "var", outValue);
    EXPECT_EQ(outValue, inValue) << "Ensure Vector3";
}

TEST_F(LLSDMessageReaderTest, Vector4)
    // Vector4
{
    LLVector4 outValue, inValue = LLVector4(1,2,3,4);
    LLSD sdValue = ll_sd_from_vector4(inValue);
    LLSDMessageReader msg = testType(sdValue);
    msg.getVector4("block", "var", outValue);
    EXPECT_EQ(outValue, inValue) << "Ensure Vector4";
}

TEST_F(LLSDMessageReaderTest, Vector3d)
    // Vector3d
{
    LLVector3d outValue, inValue = LLVector3d(1,2,3);
    LLSD sdValue = ll_sd_from_vector3d(inValue);
    LLSDMessageReader msg = testType(sdValue);
    msg.getVector3d("block", "var", outValue);
    EXPECT_EQ(outValue, inValue) << "Ensure Vector3d";
}

TEST_F(LLSDMessageReaderTest, Quaternion)
    // Quaternion
{
    LLQuaternion outValue, inValue = LLQuaternion(1,LLVector3(2,3,4));
    LLSD sdValue = ll_sd_from_quaternion(inValue);
    LLSDMessageReader msg = testType(sdValue);
    msg.getQuat("block", "var", outValue);
    EXPECT_EQ(outValue, inValue) << "Ensure Quaternion";
}

TEST_F(LLSDMessageReaderTest, UUID)
    // UUID
{
    LLUUID outValue, inValue;
    inValue.generate();
    LLSDMessageReader msg = testType(inValue);
    msg.getUUID("block", "var", outValue);
    EXPECT_EQ(outValue, inValue) << "Ensure UUID";
}

TEST_F(LLSDMessageReaderTest, IPAddr)
    // IPAddr
{
    U32 outValue, inValue = 12344556;
    LLSD sdValue = ll_sd_from_ipaddr(inValue);
    LLSDMessageReader msg = testType(sdValue);
    msg.getIPAddr("block", "var", outValue);
    EXPECT_EQ(outValue, inValue) << "Ensure IPAddr";
}

TEST_F(LLSDMessageReaderTest, IPPort)
    // IPPort
{
    U16 outValue, inValue = 80;
    LLSDMessageReader msg = testType(inValue);
    msg.getIPPort("block", "var", outValue);
    EXPECT_EQ(outValue, inValue) << "Ensure IPPort";
}

TEST_F(LLSDMessageReaderTest, Binary)
    // Binary
{
    std::vector<U8> outValue(2), inValue(2);
    inValue[0] = 0;
    inValue[1] = 1;

    LLSDMessageReader msg = testType(inValue);
    msg.getBinaryData("block", "var", &(outValue[0]), static_cast<S32>(inValue.size()));
    EXPECT_EQ(outValue, inValue) << "Ensure Binary";
}
