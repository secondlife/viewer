/**
 * @file lltemplatemessagereader_stub.cpp
 * @brief Unit-test stub of LLTemplateMessageReader (lltemplatemessagereader.cpp, llmessagereader.cpp).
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

// Only the reader's constructor and destructor: tests that use a reader
// define the methods they expect the module to call (validateMessage(),
// readMessage()) themselves, to see how they're called.  Its virtual methods
// fail.

#include "linden_common.h"

#include "llmessage_stub.h"

#include "lltemplatemessagereader.h"

LLMessageReader::~LLMessageReader() {}

LLTemplateMessageReader::LLTemplateMessageReader(message_template_number_map_t& numbers) :
    mReceiveSize(0),
    mCurrentRMessageTemplate(nullptr),
    mCurrentRMessageData(nullptr),
    mOwnsCurrentRMessageData(false),
    mMessageNumbers(numbers)
{
}

LLTemplateMessageReader::~LLTemplateMessageReader() {}

#define LL_READER_STUB(function) LL_UNIT_STUB("lltemplatemessagereader", "LLTemplateMessageReader::" function)

void LLTemplateMessageReader::getBinaryData(const char*, const char*, void*, S32, S32, S32) { LL_READER_STUB("getBinaryData()"); }
void LLTemplateMessageReader::getBOOL(const char*, const char*, bool&, S32) { LL_READER_STUB("getBOOL()"); }
void LLTemplateMessageReader::getS8(const char*, const char*, S8&, S32) { LL_READER_STUB("getS8()"); }
void LLTemplateMessageReader::getU8(const char*, const char*, U8&, S32) { LL_READER_STUB("getU8()"); }
void LLTemplateMessageReader::getS16(const char*, const char*, S16&, S32) { LL_READER_STUB("getS16()"); }
void LLTemplateMessageReader::getU16(const char*, const char*, U16&, S32) { LL_READER_STUB("getU16()"); }
void LLTemplateMessageReader::getS32(const char*, const char*, S32&, S32) { LL_READER_STUB("getS32()"); }
void LLTemplateMessageReader::getF32(const char*, const char*, F32&, S32) { LL_READER_STUB("getF32()"); }
void LLTemplateMessageReader::getU32(const char*, const char*, U32&, S32) { LL_READER_STUB("getU32()"); }
void LLTemplateMessageReader::getU64(const char*, const char*, U64&, S32) { LL_READER_STUB("getU64()"); }
void LLTemplateMessageReader::getF64(const char*, const char*, F64&, S32) { LL_READER_STUB("getF64()"); }
void LLTemplateMessageReader::getVector3(const char*, const char*, LLVector3&, S32) { LL_READER_STUB("getVector3()"); }
void LLTemplateMessageReader::getVector4(const char*, const char*, LLVector4&, S32) { LL_READER_STUB("getVector4()"); }
void LLTemplateMessageReader::getVector3d(const char*, const char*, LLVector3d&, S32) { LL_READER_STUB("getVector3d()"); }
void LLTemplateMessageReader::getQuat(const char*, const char*, LLQuaternion&, S32) { LL_READER_STUB("getQuat()"); }
void LLTemplateMessageReader::getUUID(const char*, const char*, LLUUID&, S32) { LL_READER_STUB("getUUID()"); }
void LLTemplateMessageReader::getIPAddr(const char*, const char*, U32&, S32) { LL_READER_STUB("getIPAddr()"); }
void LLTemplateMessageReader::getIPPort(const char*, const char*, U16&, S32) { LL_READER_STUB("getIPPort()"); }
void LLTemplateMessageReader::getString(const char*, const char*, S32, char*, S32) { LL_READER_STUB("getString(buffer)"); }
void LLTemplateMessageReader::getString(const char*, const char*, std::string&, S32) { LL_READER_STUB("getString(std::string)"); }
S32 LLTemplateMessageReader::getNumberOfBlocks(const char*) { LL_READER_STUB("getNumberOfBlocks()"); return 0; }
S32 LLTemplateMessageReader::getSize(const char*, const char*) { LL_READER_STUB("getSize()"); return 0; }
S32 LLTemplateMessageReader::getSize(const char*, S32, const char*) { LL_READER_STUB("getSize(blocknum)"); return 0; }
void LLTemplateMessageReader::clearMessage() { LL_READER_STUB("clearMessage()"); }
const char* LLTemplateMessageReader::getMessageName() const { LL_READER_STUB("getMessageName()"); return ""; }
S32 LLTemplateMessageReader::getMessageSize() const { LL_READER_STUB("getMessageSize()"); return 0; }
void LLTemplateMessageReader::copyToBuilder(LLMessageBuilder&) const { LL_READER_STUB("copyToBuilder()"); }
