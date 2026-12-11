/**
 * @file llsdmessagebuilder_test.cpp
 * @date   February 2006
 * @brief LLSDMessageBuilder unit tests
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

#include "llmessagetemplate.h"
#include "llsdmessagebuilder.h"
#include "llsdmessagereader.h"
#include "llsdtraits.h"
#include "llmath.h"
#include "llquaternion.h"
#include "u64.h"
#include "v3dmath.h"
#include "v3math.h"
#include "v4math.h"
#include "llsdutil.h"
//#include "llsdutil.cpp"
#include "llsdutil_math.cpp"
#include "lltemplatemessagebuilder.h"

namespace
{
    LLTemplateMessageBuilder::message_template_name_map_t templateNameMap;

    LLMsgData* messageData = NULL;
    LLMsgBlkData* messageBlockData = NULL;
} // namespace

class LLSDMessageBuilderTest : public ::testing::Test
{
protected:
    LLSDMessageBuilderTest()
    {
        messageData = new LLMsgData("testMessage");
        messageBlockData = new LLMsgBlkData("testBlock", 0);
    }

    static LLSDMessageBuilder defaultBuilder()
    {
        LLSDMessageBuilder builder;
        builder.newMessage("name");
        builder.nextBlock("block");
        return builder;
    }

    static LLSDMessageReader setReader(const LLSDMessageBuilder& builder)
    {
        LLSDMessageReader reader;
        reader.setMessage("name", builder.getMessage());
        return reader;
    }

    static void addValue(LLMsgBlkData* mbd, char* name, void* v, EMsgVariableType type, int size, int data_size = -1)
    {
        LLMsgVarData tmp(name, type);
        tmp.addData(v, size, type, data_size);
        mbd->mMemberVarData[name] = tmp;
    }


    static LLMessageBlock* defaultTemplateBlock(const EMsgVariableType type = MVT_NULL, const S32 size = 0, EMsgBlockType block = MBT_VARIABLE)
    {
        return createTemplateBlock(_PREHASH_Test0, type, size, block);
    }

    static LLMessageBlock* createTemplateBlock(const char* name, const EMsgVariableType type = MVT_NULL, const S32 size = 0, EMsgBlockType block = MBT_VARIABLE)
    {
        LLMessageBlock* result = new LLMessageBlock(name, block);
        if(type != MVT_NULL)
        {
            result->addVariable(const_cast<char*>(_PREHASH_Test0), type, size);
        }
        return result;
    }

    static LLTemplateMessageBuilder* defaultTemplateBuilder(LLMessageTemplate& messageTemplate, char* name = const_cast<char*>(_PREHASH_Test0))
    {
        templateNameMap[_PREHASH_TestMessage] = &messageTemplate;
        LLTemplateMessageBuilder* builder = new LLTemplateMessageBuilder(templateNameMap);
        builder->newMessage(_PREHASH_TestMessage);
        builder->nextBlock(name);
        return builder;
    }

    static LLMessageTemplate defaultTemplate()
    {
        return LLMessageTemplate(_PREHASH_TestMessage, 1, MFT_HIGH);
    }
};

TEST_F(LLSDMessageBuilderTest, Undefined)
    // construction and test of undefined
{
  LLSDMessageBuilder builder = defaultBuilder();
  LLSDMessageReader reader = setReader(builder);
}

TEST_F(LLSDMessageBuilderTest, Bool)
     // bool
{
  bool outValue, inValue = true;
  LLSDMessageBuilder builder = defaultBuilder();
  builder.addBOOL("var", inValue);
  LLSDMessageReader reader = setReader(builder);
  reader.getBOOL("block", "var", outValue);
  EXPECT_EQ(inValue, outValue) << "Ensure bool";
}

TEST_F(LLSDMessageBuilderTest, U8)
     // U8
{
  U8 outValue, inValue = 2;
  LLSDMessageBuilder builder = defaultBuilder();
  builder.addU8("var", inValue);
  LLSDMessageReader reader = setReader(builder);
  reader.getU8("block", "var", outValue);
  EXPECT_EQ(inValue, outValue) << "Ensure U8";
}

TEST_F(LLSDMessageBuilderTest, S16)
     // S16
{
  S16 outValue, inValue = 90;
  LLSDMessageBuilder builder = defaultBuilder();
  builder.addS16("var", inValue);
  LLSDMessageReader reader = setReader(builder);
  reader.getS16("block", "var", outValue);
  EXPECT_EQ(inValue, outValue) << "Ensure S16";
}

TEST_F(LLSDMessageBuilderTest, U16)
     // U16
{
  U16 outValue, inValue = 3;
  LLSDMessageBuilder builder = defaultBuilder();
  builder.addU16("var", inValue);
  LLSDMessageReader reader = setReader(builder);
  reader.getU16("block", "var", outValue);
  EXPECT_EQ(inValue, outValue) << "Ensure U16";
}

TEST_F(LLSDMessageBuilderTest, S32)
     // S32
{
  S32 outValue, inValue = 44;
  LLSDMessageBuilder builder = defaultBuilder();
  builder.addS32("var", inValue);
  LLSDMessageReader reader = setReader(builder);
  reader.getS32("block", "var", outValue);
  EXPECT_EQ(inValue, outValue) << "Ensure S32";
}

TEST_F(LLSDMessageBuilderTest, F32)
     // F32
{
  F32 outValue, inValue = 121.44f;
  LLSDMessageBuilder builder = defaultBuilder();
  builder.addF32("var", inValue);
  LLSDMessageReader reader = setReader(builder);
  reader.getF32("block", "var", outValue);
  EXPECT_EQ(inValue, outValue) << "Ensure F32";
}

TEST_F(LLSDMessageBuilderTest, U32)
     // U32
{
  U32 outValue, inValue = 88;
  LLSDMessageBuilder builder = defaultBuilder();
  builder.addU32("var", inValue);
  LLSDMessageReader reader = setReader(builder);
  reader.getU32("block", "var", outValue);
  EXPECT_EQ(inValue, outValue) << "Ensure U32";
}

TEST_F(LLSDMessageBuilderTest, U64)
     // U64
{
  U64 outValue, inValue = 121;
  LLSDMessageBuilder builder = defaultBuilder();
  builder.addU64("var", inValue);
  LLSDMessageReader reader = setReader(builder);
  reader.getU64("block", "var", outValue);
  EXPECT_EQ(inValue, outValue) << "Ensure U64";
}

TEST_F(LLSDMessageBuilderTest, F64)
     // F64
{
  F64 outValue, inValue = 3232143.33;
  LLSDMessageBuilder builder = defaultBuilder();
  builder.addF64("var", inValue);
  LLSDMessageReader reader = setReader(builder);
  reader.getF64("block", "var", outValue);
  EXPECT_EQ(inValue, outValue) << "Ensure F64";
}

TEST_F(LLSDMessageBuilderTest, Vector3)
     // Vector3
{
  LLVector3 outValue, inValue = LLVector3(1,2,3);
  LLSDMessageBuilder builder = defaultBuilder();
  builder.addVector3("var", inValue);
  LLSDMessageReader reader = setReader(builder);
  reader.getVector3("block", "var", outValue);
  EXPECT_EQ(inValue, outValue) << "Ensure Vector3";
}

TEST_F(LLSDMessageBuilderTest, Vector4)
     // Vector4
{
  LLVector4 outValue, inValue = LLVector4(1,2,3,4);
  LLSDMessageBuilder builder = defaultBuilder();
  builder.addVector4("var", inValue);
  LLSDMessageReader reader = setReader(builder);
  reader.getVector4("block", "var", outValue);
  EXPECT_EQ(inValue, outValue) << "Ensure Vector4";
}

TEST_F(LLSDMessageBuilderTest, Vector3d)
     // Vector3d
{
  LLVector3d outValue, inValue = LLVector3d(1,2,3);
  LLSDMessageBuilder builder = defaultBuilder();
  builder.addVector3d("var", inValue);
  LLSDMessageReader reader = setReader(builder);
  reader.getVector3d("block", "var", outValue);
  EXPECT_EQ(inValue, outValue) << "Ensure Vector3d";
}

TEST_F(LLSDMessageBuilderTest, Quaternion)
     // Quaternion
{
  LLQuaternion outValue, inValue = LLQuaternion(1,LLVector3(2,3,4));
  LLSDMessageBuilder builder = defaultBuilder();
  builder.addQuat("var", inValue);
  LLSDMessageReader reader = setReader(builder);
  reader.getQuat("block", "var", outValue);
  EXPECT_EQ(inValue, outValue) << "Ensure Quaternion";
}

TEST_F(LLSDMessageBuilderTest, UUID)
     // UUID
{
  LLUUID outValue, inValue;
  inValue.generate();
  LLSDMessageBuilder builder = defaultBuilder();
  builder.addUUID("var", inValue);
  LLSDMessageReader reader = setReader(builder);
  reader.getUUID("block", "var", outValue);
  EXPECT_EQ(inValue, outValue) << "Ensure UUID";
}

TEST_F(LLSDMessageBuilderTest, IPAddr)
     // IPAddr
{
  U32 outValue, inValue = 12344556;
  LLSDMessageBuilder builder = defaultBuilder();
  builder.addIPAddr("var", inValue);
  LLSDMessageReader reader = setReader(builder);
  reader.getIPAddr("block", "var", outValue);
  EXPECT_EQ(inValue, outValue) << "Ensure IPAddr";
}

TEST_F(LLSDMessageBuilderTest, IPPort)
     // IPPort
{
  U16 outValue, inValue = 80;
  LLSDMessageBuilder builder = defaultBuilder();
  builder.addIPPort("var", inValue);
  LLSDMessageReader reader = setReader(builder);
  reader.getIPPort("block", "var", outValue);
  EXPECT_EQ(inValue, outValue) << "Ensure IPPort";
}

TEST_F(LLSDMessageBuilderTest, String)
{
  std::string outValue, inValue = "testing";
  LLSDMessageBuilder builder = defaultBuilder();
  builder.addString("var", inValue.c_str());
  LLSDMessageReader reader = setReader(builder);
  char buffer[MAX_STRING];
  reader.getString("block", "var", MAX_STRING, buffer);
  outValue = buffer;
  EXPECT_EQ(inValue, outValue) << "Ensure String";
}

TEST_F(LLSDMessageBuilderTest, CopyFromMessageDataCreatesBlock)
{
  LLMsgBlkData* mbd = new LLMsgBlkData("testBlock", 0);
  LLMsgData* md = new LLMsgData("testMessage");
  md->addBlock(mbd);
  LLSDMessageBuilder builder = defaultBuilder();

  builder.copyFromMessageData(*md);
  LLSD output = builder.getMessage();

  EXPECT_TRUE(output["testBlock"].isDefined()) << "Ensure message block created when copied from legacy message to llsd";
}

// MVT_FIXED
TEST_F(LLSDMessageBuilderTest, CopyFixed)
{
  char binData[] = "abcdefghijklmnop";

  addValue(messageBlockData, (char *)"testBinData", &binData, MVT_FIXED, sizeof(binData));
  messageData->addBlock(messageBlockData);
  LLSDMessageBuilder builder = defaultBuilder();

  builder.copyFromMessageData(*messageData);
  LLSD output = builder.getMessage();

  std::vector<U8> v = output["testBlock"][0]["testBinData"].asBinary();
  ASSERT_TRUE(v.size() > 0) << "Ensure MVT_S16Array data copied from legacy to llsd give a valid vector";

  EXPECT_TRUE(llgtest::MemoryMatches(&v[0], sizeof(binData), binData, sizeof(binData)))
      << "Ensure fixed binary data works in a message copied from legacy to llsd";
}

// MVT_VARIABLE data_size 1 (U8's)
// (This test was disabled, its body commented out, in the tut version.)
/*
{
  U8 binData[] = "abcdefghijklmnop";

  addValue(messageBlockData, "testBinData", &binData, MVT_VARIABLE, sizeof(binData), 1);
  messageData->addBlock(messageBlockData);
  LLSDMessageBuilder builder = defaultBuilder();

  builder.copyFromMessageData(*messageData);
  LLSD output = builder.getMessage();

  std::vector<U8> v = output["testBlock"][0]["testBinData"].asBinary();
  ensure("Ensure MVT_S16Array data copied from legacy to llsd give a valid vector", v.size() > 0);

  ensure_memory_matches("Ensure MVT_VARIABLE U8 binary data works in a message copied from legacy to llsd",
      &v[0], sizeof(binData), binData, sizeof(binData));
}
*/

// MVT_VARIABLE data_size 2 (U16's)
TEST_F(LLSDMessageBuilderTest, CopyVariableU16)
{
  U16 binData[] = {1,2,3,4,5,6,7,8,9}; //9 shorts

  addValue(messageBlockData, (char *)"testBinData", &binData, MVT_VARIABLE, sizeof(binData) >> 1, 2);
  messageData->addBlock(messageBlockData);
  LLSDMessageBuilder builder = defaultBuilder();

  builder.copyFromMessageData(*messageData);
  LLSD output = builder.getMessage();

  std::vector<U8> v = output["testBlock"][0]["testBinData"].asBinary();
  ASSERT_TRUE(v.size() > 0) << "Ensure MVT_S16Array data copied from legacy to llsd give a valid vector";

  EXPECT_TRUE(llgtest::MemoryMatches(&v[0], sizeof(binData) >> 1, binData, sizeof(binData) >> 1))
      << "Ensure MVT_VARIABLE U16 binary data works in a message copied from legacy to llsd";
}

// MVT_VARIABLE data_size 4 (S32's)
TEST_F(LLSDMessageBuilderTest, CopyVariableS32)
{
  U32 binData[] = {9,8,7,6,5,4,3,2,1};

  addValue(messageBlockData, (char *)"testBinData", &binData, MVT_VARIABLE, sizeof(binData) >> 2, 4);
  messageData->addBlock(messageBlockData);
  LLSDMessageBuilder builder = defaultBuilder();

  builder.copyFromMessageData(*messageData);
  LLSD output = builder.getMessage();

  std::vector<U8> v = output["testBlock"][0]["testBinData"].asBinary();
  ASSERT_TRUE(v.size() > 0) << "Ensure MVT_S16Array data copied from legacy to llsd give a valid vector";

  EXPECT_TRUE(llgtest::MemoryMatches(&v[0], sizeof(binData) >> 2, binData, sizeof(binData) >> 2))
      << "Ensure MVT_VARIABLE S32 binary data works in a message copied from legacy to llsd";
}

// MVT_U8
TEST_F(LLSDMessageBuilderTest, CopyU8)
{
  U8 data = 0xa5;

  addValue(messageBlockData, (char *)"testBinData", &data, MVT_U8, sizeof(data));
  messageData->addBlock(messageBlockData);
  LLSDMessageBuilder builder = defaultBuilder();

  builder.copyFromMessageData(*messageData);
  LLSD output = builder.getMessage();

  EXPECT_EQ(output["testBlock"][0]["testBinData"].asInteger(), data)
      << "Ensure MVT_U8 data works in a message copied from legacy to llsd";
}

// MVT_U16
TEST_F(LLSDMessageBuilderTest, CopyU16)
{
  U16 data = 0xa55a;

  addValue(messageBlockData, (char *)"testBinData", &data, MVT_U16, sizeof(data));
  messageData->addBlock(messageBlockData);
  LLSDMessageBuilder builder = defaultBuilder();

  builder.copyFromMessageData(*messageData);
  LLSD output = builder.getMessage();

  EXPECT_EQ(output["testBlock"][0]["testBinData"].asInteger(), data)
      << "Ensure MVT_U16 data works in a message copied from legacy to llsd";
}

// MVT_U32
TEST_F(LLSDMessageBuilderTest, CopyU32)
{
  U32 data = 0xa55a7117;

  addValue(messageBlockData, (char *)"testBinData", &data, MVT_U32, sizeof(data));
  messageData->addBlock(messageBlockData);
  LLSDMessageBuilder builder = defaultBuilder();

  builder.copyFromMessageData(*messageData);
  LLSD output = builder.getMessage();

  EXPECT_EQ(ll_U32_from_sd(output["testBlock"][0]["testBinData"]), data)
      << "Ensure MVT_U32 data works in a message copied from legacy to llsd";
}

// MVT_U64 - crush into an s32: LLSD does not support 64 bit values
TEST_F(LLSDMessageBuilderTest, CopyU64)
{
  U64 data = U64L(0xa55a711711223344);
  addValue(messageBlockData, (char *)"testBinData", &data, MVT_U64, sizeof(data));
  messageData->addBlock(messageBlockData);
  LLSDMessageBuilder builder = defaultBuilder();

  builder.copyFromMessageData(*messageData);
  LLSD output = builder.getMessage();

  EXPECT_EQ(ll_U64_from_sd(output["testBlock"][0]["testBinData"]), data)
      << "Ensure MVT_U64 data works in a message copied from legacy to llsd";
}

// MVT_S8
TEST_F(LLSDMessageBuilderTest, CopyS8)
{
  S8 data = -31;

  addValue(messageBlockData, (char *)"testBinData", &data, MVT_S8, sizeof(data));
  messageData->addBlock(messageBlockData);
  LLSDMessageBuilder builder = defaultBuilder();

  builder.copyFromMessageData(*messageData);
  LLSD output = builder.getMessage();

  EXPECT_EQ(output["testBlock"][0]["testBinData"].asInteger(), data)
      << "Ensure MVT_S8 data works in a message copied from legacy to llsd";
}

// MVT_S16
TEST_F(LLSDMessageBuilderTest, CopyS16)
{
  S16 data = -31;

  addValue(messageBlockData, (char *)"testBinData", &data, MVT_S16, sizeof(data));
  messageData->addBlock(messageBlockData);
  LLSDMessageBuilder builder = defaultBuilder();

  builder.copyFromMessageData(*messageData);
  LLSD output = builder.getMessage();

  EXPECT_EQ(output["testBlock"][0]["testBinData"].asInteger(), data)
      << "Ensure MVT_S16 data works in a message copied from legacy to llsd";
}

// MVT_S32
TEST_F(LLSDMessageBuilderTest, CopyS32)
{
  S32 data = -3100;

  addValue(messageBlockData, (char *)"testBinData", &data, MVT_S32, sizeof(data));
  messageData->addBlock(messageBlockData);
  LLSDMessageBuilder builder = defaultBuilder();

  builder.copyFromMessageData(*messageData);
  LLSD output = builder.getMessage();

  EXPECT_EQ(output["testBlock"][0]["testBinData"].asInteger(), data)
      << "Ensure MVT_S32 data works in a message copied from legacy to llsd";
}

// MVT_S64 - crush into an s32: LLSD does not support 64 bit values
TEST_F(LLSDMessageBuilderTest, CopyS64)
{
  S64 data = -31003100;

  addValue(messageBlockData, (char *)"testBinData", &data, MVT_S64, sizeof(data));
  messageData->addBlock(messageBlockData);
  LLSDMessageBuilder builder = defaultBuilder();

  builder.copyFromMessageData(*messageData);
  LLSD output = builder.getMessage();

  EXPECT_EQ(output["testBlock"][0]["testBinData"].asInteger(), (S32)data)
      << "Ensure MVT_S64 data works in a message copied from legacy to llsd";
}

// MVT_F32
TEST_F(LLSDMessageBuilderTest, CopyF32)
{
  F32 data = 1234.1234f;

  addValue(messageBlockData, (char *)"testBinData", &data, MVT_F32, sizeof(data));
  messageData->addBlock(messageBlockData);
  LLSDMessageBuilder builder = defaultBuilder();

  builder.copyFromMessageData(*messageData);
  LLSD output = builder.getMessage();

  EXPECT_EQ(output["testBlock"][0]["testBinData"].asReal(), data)
      << "Ensure MVT_F32 data works in a message copied from legacy to llsd";
}

// MVT_F64
TEST_F(LLSDMessageBuilderTest, CopyF64)
{
  F64 data = 1234.1234;

  addValue(messageBlockData, (char *)"testBinData", &data, MVT_F64, sizeof(data));
  messageData->addBlock(messageBlockData);
  LLSDMessageBuilder builder = defaultBuilder();

  builder.copyFromMessageData(*messageData);
  LLSD output = builder.getMessage();

  EXPECT_EQ(output["testBlock"][0]["testBinData"].asReal(), data)
      << "Ensure MVT_F64 data works in a message copied from legacy to llsd";
}

// MVT_LLVector3
TEST_F(LLSDMessageBuilderTest, CopyLLVector3)
{
  LLVector3 data(1,2,3);

  addValue(messageBlockData, (char *)"testBinData", &data, MVT_LLVector3, sizeof(data));
  messageData->addBlock(messageBlockData);
  LLSDMessageBuilder builder = defaultBuilder();

  builder.copyFromMessageData(*messageData);
  LLSD output = builder.getMessage();

  EXPECT_EQ(ll_vector3_from_sd(output["testBlock"][0]["testBinData"]), data)
      << "Ensure MVT_LLVector3 data works in a message copied from legacy to llsd";
}

// MVT_LLVector3d
TEST_F(LLSDMessageBuilderTest, CopyLLVector3d)
{
  LLVector3d data(1,2,3);

  addValue(messageBlockData, (char *)"testBinData", &data, MVT_LLVector3d, sizeof(data));
  messageData->addBlock(messageBlockData);
  LLSDMessageBuilder builder = defaultBuilder();

  builder.copyFromMessageData(*messageData);
  LLSD output = builder.getMessage();

  EXPECT_EQ(ll_vector3d_from_sd(output["testBlock"][0]["testBinData"]), data)
      << "Ensure MVT_LLVector3 data works in a message copied from legacy to llsd";
}

// MVT_LLVector4
TEST_F(LLSDMessageBuilderTest, CopyLLVector4)
{
  LLVector4 data(1,2,3,4);
  LLSD v = ll_sd_from_vector4(data);

  addValue(messageBlockData, (char *)"testBinData", &data, MVT_LLVector4, sizeof(data));
  messageData->addBlock(messageBlockData);
  LLSDMessageBuilder builder = defaultBuilder();

  builder.copyFromMessageData(*messageData);
  LLSD output = builder.getMessage();

  EXPECT_LLSD_EQ(output["testBlock"][0]["testBinData"], v)
      << "Ensure MVT_LLVector4 data works in a message copied from legacy to llsd";
}

// MVT_LLQuaternion
TEST_F(LLSDMessageBuilderTest, CopyLLQuaternion)
{
  LLQuaternion data(0.3713907f, 0.5570861f, 0.7427813f,0.0f);

  //we send a quaternion packed into a vec3 (w is infered) - so sizeof(vec) == 12 bytes not 16.
  LLVector3 vec = data.packToVector3();

  addValue(messageBlockData, (char *)"testBinData", &vec, MVT_LLQuaternion, sizeof(vec));
  messageData->addBlock(messageBlockData);
  LLSDMessageBuilder builder = defaultBuilder();

  builder.copyFromMessageData(*messageData);
  LLSD output = builder.getMessage();

  EXPECT_EQ(ll_quaternion_from_sd(output["testBlock"][0]["testBinData"]), data)
      << "Ensure MVT_LLQuaternion data works in a message copied from legacy to llsd";
}

// MVT_LLUUID
TEST_F(LLSDMessageBuilderTest, CopyLLUUID)
{
  LLUUID data("01234567-0123-0123-0123-234567abcdef");

  addValue(messageBlockData, (char *)"testBinData", &data, MVT_LLUUID, sizeof(data));
  messageData->addBlock(messageBlockData);
  LLSDMessageBuilder builder = defaultBuilder();

  builder.copyFromMessageData(*messageData);
  LLSD output = builder.getMessage();

  std::string v = output["testBlock"][0]["testBinData"].asUUID().asString();

  EXPECT_EQ(output["testBlock"][0]["testBinData"].asUUID(), data)
      << "Ensure MVT_LLUUID data works in a message copied from legacy to llsd";
}

// MVT_BOOL
TEST_F(LLSDMessageBuilderTest, CopyBool)
{
  bool valueTrue = true;
  bool valueFalse = false;

  LLMsgData* md = new LLMsgData("testMessage");
  LLMsgBlkData* mbd = new LLMsgBlkData("testBlock", 0);
  addValue(mbd, (char *)"testBoolFalse", &valueFalse, MVT_BOOL, sizeof(bool));
  addValue(mbd, (char *)"testBoolTrue", &valueTrue, MVT_BOOL, sizeof(bool));
  md->addBlock(mbd);
  LLSDMessageBuilder builder = defaultBuilder();

  builder.copyFromMessageData(*md);
  LLSD output = builder.getMessage();

  EXPECT_TRUE(output["testBlock"][0]["testBoolTrue"].asBoolean() && !output["testBlock"][0]["testBoolFalse"].asBoolean())
      << "Ensure bools work in a message copied from legacy to llsd";
}

// MVT_IP_ADDR
TEST_F(LLSDMessageBuilderTest, CopyIPAddr)
{
  U32 data(0xff887766);
  LLSD v = ll_sd_from_ipaddr(data);

  addValue(messageBlockData, (char *)"testBinData", &data, MVT_IP_ADDR, sizeof(data));
  messageData->addBlock(messageBlockData);
  LLSDMessageBuilder builder = defaultBuilder();

  builder.copyFromMessageData(*messageData);
  LLSD output = builder.getMessage();

  EXPECT_LLSD_EQ(output["testBlock"][0]["testBinData"], v)
      << "Ensure MVT_IP_ADDR data works in a message copied from legacy to llsd";
}

// MVT_IP_PORT
TEST_F(LLSDMessageBuilderTest, CopyIPPort)
{
  U16 data = 0xff88;

  addValue(messageBlockData, (char *)"testBinData", &data, MVT_IP_PORT, sizeof(data));
  messageData->addBlock(messageBlockData);
  LLSDMessageBuilder builder = defaultBuilder();

  builder.copyFromMessageData(*messageData);
  LLSD output = builder.getMessage();

  EXPECT_EQ(output["testBlock"][0]["testBinData"].asInteger(), data)
      << "Ensure MVT_IP_PORT data works in a message copied from legacy to llsd";
}

// MVT_U16Vec3
TEST_F(LLSDMessageBuilderTest, CopyU16Vec3)
{
  U16 data[3] = {0,1,2};

  addValue(messageBlockData, (char *)"testBinData", &data, MVT_U16Vec3, sizeof(data));
  messageData->addBlock(messageBlockData);
  LLSDMessageBuilder builder = defaultBuilder();

  builder.copyFromMessageData(*messageData);
  LLSD output = builder.getMessage();

  std::vector<U8> v = output["testBlock"][0]["testBinData"].asBinary();
  ASSERT_TRUE(v.size() > 0) << "Ensure MVT_U16Vec3 data copied from legacy to llsd give a valid vector";

  EXPECT_TRUE(llgtest::MemoryMatches((U16*)&v[0], 6, data, 6))
      << "Ensure MVT_U16Vec3 data works in a message copied from legacy to llsd";
}

// MVT_U16Quat
TEST_F(LLSDMessageBuilderTest, CopyU16Quat)
{
  U16 data[4] = {0,1,2,4};

  addValue(messageBlockData, (char *)"testBinData", &data, MVT_U16Quat, sizeof(data));
  messageData->addBlock(messageBlockData);
  LLSDMessageBuilder builder = defaultBuilder();

  builder.copyFromMessageData(*messageData);
  LLSD output = builder.getMessage();

  std::vector<U8> v = output["testBlock"][0]["testBinData"].asBinary();
  ASSERT_TRUE(v.size() > 0) << "Ensure MVT_U16Quat data copied from legacy to llsd give a valid vector";

  EXPECT_TRUE(llgtest::MemoryMatches((U16*)&v[0], 8, data, 8))
      << "Ensure MVT_U16Quat data works in a message copied from legacy to llsd";
}

// MVT_S16Array
TEST_F(LLSDMessageBuilderTest, CopyS16Array)
{
  S16 data[19] = {0,-1,2,-4,5,-6,7,-8,9,-10,11,-12,13,-14,15,16,17,18};

  addValue(messageBlockData, (char *)"testBinData", &data, MVT_S16Array, sizeof(data));
  messageData->addBlock(messageBlockData);
  LLSDMessageBuilder builder = defaultBuilder();

  builder.copyFromMessageData(*messageData);
  LLSD output = builder.getMessage();

  std::vector<U8> v = output["testBlock"][0]["testBinData"].asBinary();
  ASSERT_TRUE(v.size() > 0) << "Ensure MVT_S16Array data copied from legacy to llsd give a valid vector";

  EXPECT_TRUE(llgtest::MemoryMatches((U16*)&v[0], 19, data, 19))
      << "Ensure MVT_S16Array data works in a message copied from legacy to llsd";
}

TEST_F(LLSDMessageBuilderTest, CopyFromTemplateMessageU8)
{
    LLMessageTemplate messageTemplate = defaultTemplate();
    messageTemplate.addBlock(defaultTemplateBlock(MVT_U8, 1));
    U8 inValue = 2;
    LLTemplateMessageBuilder* template_builder = defaultTemplateBuilder(messageTemplate);
    template_builder->addU8(_PREHASH_Test0, inValue);

    LLSDMessageBuilder builder;
    builder.copyFromMessageData(*template_builder->getCurrentMessage());
    LLSD output = builder.getMessage();

    EXPECT_EQ(output["Test0"][0]["Test0"].asInteger(), 2);

}

TEST_F(LLSDMessageBuilderTest, CopyFromTemplateMessageString)
{
    LLMessageTemplate messageTemplate = defaultTemplate();
    messageTemplate.addBlock(defaultTemplateBlock(MVT_VARIABLE, 1));
    std::string inValue = "testing";
    LLTemplateMessageBuilder* builder = defaultTemplateBuilder(messageTemplate);
    builder->addString(_PREHASH_Test0, inValue.c_str());

    LLSDMessageBuilder sd_builder;
    sd_builder.copyFromMessageData(*builder->getCurrentMessage());
    LLSD output = sd_builder.getMessage();

    EXPECT_EQ(output["Test0"][0]["Test0"].asString(), std::string("testing"));
}
