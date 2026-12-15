/**
 * @file llmessagetemplateparser_test.cpp
 * @date April 2007
 * @brief LLMessageTemplateParser unit tests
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

#include "llmessagetemplateparser.h"

class LLMessageTemplateParserTest : public ::testing::Test
{
protected:
    LLMessageTemplateParserTest() : mMessage("unset message")
    {
    }

    ~LLMessageTemplateParserTest()
    {
    }

    void ensure_next(LLTemplateTokenizer & tokens,
                     std::string value,
                     U32 line)
    {
        std::string next = tokens.next();
        EXPECT_EQ(next, value) << mMessage + " token matches";
        EXPECT_EQ(tokens.line(), line) << mMessage + " line matches";
    }

    char * prehash(const char * name)
    {
        return LLMessageStringTable::getInstance()->getString(name);
    }

    // Call through ASSERT_NO_FATAL_FAILURE(): a missing block aborts the test.
    void ensure_block_attributes(std::string identifier,
                                 const LLMessageTemplate * message,
                                 const char * name,
                                 EMsgBlockType type,
                                 S32 number,
                                 S32 total_size)
    {
        const LLMessageBlock * block = message->getBlock(prehash(name));
        identifier = identifier + ":" + message->mName + ":" + name + " block";
        ASSERT_TRUE(block != NULL) << identifier + " exists";
        // char* comparison: block names are interned by LLMessageStringTable
        EXPECT_EQ(block->mName, prehash(name)) << identifier + " name";
        EXPECT_EQ(block->mType, type) << identifier + " type";
        EXPECT_EQ(block->mNumber, number) << identifier + " number";
        EXPECT_EQ(block->mTotalSize, total_size) << identifier + " total size";
    }

    void ensure_variable_attributes(std::string identifier,
                                    const LLMessageBlock * block,
                                    const char * name,
                                    EMsgVariableType type,
                                    S32 size)
    {
        const LLMessageVariable * var = block->getVariable(prehash(name));
        identifier = identifier + ":" + block->mName + ":" + name + " variable";
        ASSERT_TRUE(var != NULL) << identifier + " exists";
        EXPECT_EQ(var->getName(), prehash(name)) << identifier + " name";
        EXPECT_EQ(var->getType(), type) << identifier + " type";
        EXPECT_EQ(var->getSize(), size) << identifier + " size";
    }

    std::string mMessage;
};

TEST_F(LLMessageTemplateParserTest, TokenizerConstructorAndNext)
    // tests tokenizer constructor and next methods
{
    mMessage = "test method 1 walkthrough";
    LLTemplateTokenizer tokens("first line\nnext\t line\n\nfourth");
    ensure_next(tokens, "first", 1);
    ensure_next(tokens, "line", 1);
    ensure_next(tokens, "next", 2);
    ensure_next(tokens, "line", 2);
    ensure_next(tokens, "fourth", 4);

    tokens = LLTemplateTokenizer("\n\t{ \t   Test1 Fixed \n 523 }\n\n");
    EXPECT_TRUE(tokens.want("{"));
    ensure_next(tokens, "Test1", 2);
    ensure_next(tokens, "Fixed", 2);
    ensure_next(tokens, "523", 3);
    EXPECT_TRUE(tokens.want("}"));

    tokens = LLTemplateTokenizer("first line\nnext\t line\n\nfourth");
    EXPECT_TRUE(tokens.want("first"));
    ensure_next(tokens, "line", 1);
    ensure_next(tokens, "next", 2);
    ensure_next(tokens, "line", 2);
    EXPECT_TRUE(tokens.want("fourth"));
}

TEST_F(LLMessageTemplateParserTest, TokenizerWant)
    // tests tokenizer want method
{
    // *NOTE: order matters
    LLTemplateTokenizer tokens("first line\nnext\t line\n\nfourth");
    EXPECT_EQ(tokens.want("first"), true) << "wants first token";
    EXPECT_EQ(tokens.want("blar"), false) << "doesn't want blar token";
    EXPECT_EQ(tokens.want("line"), true) << "wants line token";
}

TEST_F(LLMessageTemplateParserTest, TokenizerEOF)
    // tests tokenizer eof methods
{
    LLTemplateTokenizer tokens("single\n\n");
    EXPECT_EQ(tokens.atEOF(), false) << "is not at eof at beginning";
    EXPECT_EQ(tokens.wantEOF(), false) << "doesn't want eof";
    EXPECT_EQ(tokens.want("single"), true) << "wants the first token just to consume it";
    EXPECT_EQ(tokens.atEOF(), false) << "is not at eof in middle";
    EXPECT_EQ(tokens.wantEOF(), true) << "wants eof";
    EXPECT_EQ(tokens.atEOF(), true) << "is at eof at end";
}

TEST_F(LLMessageTemplateParserTest, ParseVariable)
    // tests variable parsing method
{
    LLTemplateTokenizer tokens(std::string("{    Test0  \n\t\n   U32 \n\n }"));
    LLMessageVariable * var = LLTemplateParser::parseVariable(tokens);

    ASSERT_TRUE(var != 0) << "test0 var parsed";
    EXPECT_EQ(std::string(var->getName()), std::string("Test0")) << "name of variable";
    EXPECT_EQ(var->getType(), MVT_U32) << "type of variable is U32";
    EXPECT_EQ(var->getSize(), 4) << "size of variable";

    delete var;

    std::string message_string("\n\t{ \t   Test1 Fixed \n 523 }\n\n");
    tokens = LLTemplateTokenizer(message_string);
    var = LLTemplateParser::parseVariable(tokens);

    ASSERT_TRUE(var != 0) << "test1 var parsed";
    EXPECT_EQ(std::string(var->getName()), std::string("Test1")) << "name of variable";
    EXPECT_EQ(var->getType(), MVT_FIXED) << "type of variable is Fixed";
    EXPECT_EQ(var->getSize(), 523) << "size of variable";

    delete var;

    // *NOTE: the parsers call LL_ERRS() on invalid input, so we can't really
    // test that  :-(
}

TEST_F(LLMessageTemplateParserTest, ParseBlock)
    // tests block parsing method
{
    LLTemplateTokenizer tokens("{ BlockA Single { VarX F32 } }");
    LLMessageBlock * block = LLTemplateParser::parseBlock(tokens);

    ASSERT_TRUE(block != 0) << "blockA block parsed";
    EXPECT_EQ(std::string(block->mName), std::string("BlockA")) << "name of block";
    EXPECT_EQ(block->mType, MBT_SINGLE) << "type of block is Single";
    EXPECT_EQ(block->mTotalSize, 4) << "total size of block";
    EXPECT_EQ(block->mNumber, 1) << "number of block defaults to 1";
    EXPECT_EQ(block->getVariableType(prehash("VarX")), MVT_F32) << "variable type of VarX is F32";
    EXPECT_EQ(block->getVariableSize(prehash("VarX")), 4) << "variable size of VarX";

    delete block;

    tokens = LLTemplateTokenizer("{ Stuff Variable { Id LLUUID } }");
    block = LLTemplateParser::parseBlock(tokens);

    ASSERT_TRUE(block != 0) << "stuff block parsed";
    EXPECT_EQ(std::string(block->mName), std::string("Stuff")) << "name of block";
    EXPECT_EQ(block->mType, MBT_VARIABLE) << "type of block is Multiple";
    EXPECT_EQ(block->mTotalSize, 16) << "total size of block";
    EXPECT_EQ(block->mNumber, 1) << "number of block defaults to 1";
    EXPECT_EQ(block->getVariableType(prehash("Id")), MVT_LLUUID) << "variable type of Id is LLUUID";
    EXPECT_EQ(block->getVariableSize(prehash("Id")), 16) << "variable size of Id";

    delete block;

    tokens = LLTemplateTokenizer("{ Stuff2 Multiple 45 { Shid LLVector3d } }");
    block = LLTemplateParser::parseBlock(tokens);

    ASSERT_TRUE(block != 0) << "stuff2 block parsed";
    EXPECT_EQ(std::string(block->mName), std::string("Stuff2")) << "name of block";
    EXPECT_EQ(block->mType, MBT_MULTIPLE) << "type of block is Multiple";
    EXPECT_EQ(block->mTotalSize, 24) << "total size of block";
    EXPECT_EQ(block->mNumber, 45) << "number of blocks";
    EXPECT_EQ(block->getVariableType(prehash("Shid")), MVT_LLVector3d) << "variable type of Shid is Vector3d";
    EXPECT_EQ(block->getVariableSize(prehash("Shid")), 24) << "variable size of Shid";

    delete block;
}

TEST_F(LLMessageTemplateParserTest, ParseSimpleMessage)
    // tests message parsing method on a simple message
{
    std::string message_skel(
        "{\n"
        "TestMessage Low 1 NotTrusted Zerocoded\n"
        "// comment \n"
        "  {\n"
        "TestBlock1      Single\n"
        "      {   Test1       U32 }\n"
        "  }\n"
        "  {\n"
        "      NeighborBlock       Multiple        4\n"
        "      {   Test0       U32 }\n"
        "      {   Test1       U32 }\n"
        "      {   Test2       U32 }\n"
        "  }\n"
        "}");
    LLTemplateTokenizer tokens(message_skel);
    LLMessageTemplate * message = LLTemplateParser::parseMessage(tokens);

    ASSERT_TRUE(message != 0) << "simple message parsed";
    EXPECT_EQ(std::string(message->mName), std::string("TestMessage")) << "name of message";
    EXPECT_EQ(message->mFrequency, MFT_LOW) << "frequency is Low";
    EXPECT_EQ(message->mTrust, MT_NOTRUST) << "trust is untrusted";
    EXPECT_EQ(message->mMessageNumber, (U32)((255 << 24) | (255 << 16) | 1)) << "message number";
    EXPECT_EQ(message->mEncoding, ME_ZEROCODED) << "message encoding is zerocoded";
    EXPECT_EQ(message->mDeprecation, MD_NOTDEPRECATED) << "message deprecation is notdeprecated";

    LLMessageBlock * block = message->getBlock(prehash("NonexistantBlock"));
    EXPECT_TRUE(block == 0) << "Nonexistant block does not exist";

    delete message;
}

TEST_F(LLMessageTemplateParserTest, ParseDeprecatedMessage)
    // tests message parsing method on a deprecated message
{
    std::string message_skel(
        "{\n"
        "TestMessageDeprecated High 34 Trusted Unencoded Deprecated\n"
        "  {\n"
        "TestBlock2      Single\n"
        "      {   Test2       S32 }\n"
        "  }\n"
        "}");
    LLTemplateTokenizer tokens(message_skel);
    LLMessageTemplate * message = LLTemplateParser::parseMessage(tokens);

    ASSERT_TRUE(message != 0) << "deprecated message parsed";
    EXPECT_EQ(std::string(message->mName), std::string("TestMessageDeprecated")) << "name of message";
    EXPECT_EQ(message->mFrequency, MFT_HIGH) << "frequency is High";
    EXPECT_EQ(message->mTrust, MT_TRUST) << "trust is trusted";
    EXPECT_EQ(message->mMessageNumber, (U32)34) << "message number";
    EXPECT_EQ(message->mEncoding, ME_UNENCODED) << "message encoding is unencoded";
    EXPECT_EQ(message->mDeprecation, MD_DEPRECATED) << "message deprecation is deprecated";

    delete message;
}

TEST_F(LLMessageTemplateParserTest, ParseRezMultipleAttachmentsFromInv)
    // tests message parsing on RezMultipleAttachmentsFromInv, a possibly-faulty message
{
    std::string message_skel(
        "{\n\
            RezMultipleAttachmentsFromInv Low 452 NotTrusted Zerocoded\n\
            {\n\
                AgentData           Single\n\
                {   AgentID         LLUUID  }\n\
                {   SessionID       LLUUID  }\n\
            }   \n\
            {\n\
                HeaderData          Single\n\
                {   CompoundMsgID           LLUUID  }   // All messages a single \"compound msg\" must have the same id\n\
                {   TotalObjects            U8  }\n\
                {   FirstDetachAll          BOOL    }\n\
            }\n\
            {\n\
                ObjectData          Variable        // 1 to 4 of these per packet\n\
                {   ItemID                  LLUUID  }\n\
                {   OwnerID                 LLUUID  }\n\
                {   AttachmentPt            U8  }   // 0 for default\n\
                {   ItemFlags               U32 }\n\
                {   GroupMask               U32 }\n\
                {   EveryoneMask            U32 }\n\
                {   NextOwnerMask           U32 }\n\
                {   Name                    Variable    1   }\n\
                {   Description             Variable    1   }\n\
            }\n\
        }\n\
        ");
    LLTemplateTokenizer tokens(message_skel);
    LLMessageTemplate * message = LLTemplateParser::parseMessage(tokens);

    ASSERT_TRUE(message != 0) << "RezMultipleAttachmentsFromInv message parsed";
    // char* comparison: message names are interned by LLMessageStringTable
    EXPECT_EQ(message->mName, prehash("RezMultipleAttachmentsFromInv")) << "name of message";
    EXPECT_EQ(message->mFrequency, MFT_LOW) << "frequency is low";
    EXPECT_EQ(message->mTrust, MT_NOTRUST) << "trust is not trusted";
    EXPECT_EQ(message->mMessageNumber, (U32)((255 << 24) | (255 << 16) | 452)) << "message number";
    EXPECT_EQ(message->mEncoding, ME_ZEROCODED) << "message encoding is zerocoded";

    ASSERT_NO_FATAL_FAILURE(ensure_block_attributes(
        "RMAFI", message, "AgentData", MBT_SINGLE, 1, 16+16));
    LLMessageBlock * block = message->getBlock(prehash("AgentData"));
    ensure_variable_attributes("RMAFI",
                               block, "AgentID", MVT_LLUUID, 16);
    ensure_variable_attributes("RMAFI",
                               block, "SessionID", MVT_LLUUID, 16);

    ASSERT_NO_FATAL_FAILURE(ensure_block_attributes(
        "RMAFI", message, "HeaderData", MBT_SINGLE, 1, 16+1+1));
    block = message->getBlock(prehash("HeaderData"));
    ensure_variable_attributes(
        "RMAFI", block, "CompoundMsgID", MVT_LLUUID, 16);
    ensure_variable_attributes(
        "RMAFI", block, "TotalObjects", MVT_U8, 1);
    ensure_variable_attributes(
        "RMAFI", block, "FirstDetachAll", MVT_BOOL, 1);


    ASSERT_NO_FATAL_FAILURE(ensure_block_attributes(
        "RMAFI", message, "ObjectData", MBT_VARIABLE, 1, -1));
    block = message->getBlock(prehash("ObjectData"));
    ensure_variable_attributes("RMAFI", block, "ItemID", MVT_LLUUID, 16);
    ensure_variable_attributes("RMAFI", block, "OwnerID", MVT_LLUUID, 16);
    ensure_variable_attributes("RMAFI", block, "AttachmentPt", MVT_U8, 1);
    ensure_variable_attributes("RMAFI", block, "ItemFlags", MVT_U32, 4);
    ensure_variable_attributes("RMAFI", block, "GroupMask", MVT_U32, 4);
    ensure_variable_attributes("RMAFI", block, "EveryoneMask", MVT_U32, 4);
    ensure_variable_attributes("RMAFI", block, "NextOwnerMask", MVT_U32, 4);
    ensure_variable_attributes("RMAFI", block, "Name", MVT_VARIABLE, 1);
    ensure_variable_attributes("RMAFI", block, "Description", MVT_VARIABLE, 1);

    delete message;
}
