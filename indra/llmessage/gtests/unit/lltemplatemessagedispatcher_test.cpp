/**
 * @file lltemplatemessagedispatcher_test.cpp
 * @brief Unit tests of LLTemplateMessageDispatcher (lltemplatemessagedispatcher.cpp).
 *
 * $LicenseInfo:firstyear=2008&license=viewerlgpl$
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

// LLTemplateMessageDispatcher hands a message's binary template data to an
// LLTemplateMessageReader: to read if it's valid, otherwise clearing the
// message system's receive state.  The reader and message system functions
// it calls are defined here, to see what it does.
//
// LLHost (llhost.cpp, net.cpp) is built in as a value type.

#include "linden_common.h"

#include "llgtest.h"

#include "lltemplatemessagedispatcher.h"

#include "llhost.h"
#include "llhttpnode.h"
#include "llpounceable.h"
#include "llsd.h"
#include "lltemplatemessagereader.h"
#include "message.h"

#include <string>
#include <vector>

// The dispatcher only calls non-virtual LLMessageSystem methods, and the
// ones below don't use 'this', so gMessageSystem needn't point to one.
LLPounceable<LLMessageSystem*, LLPounceableStatic> gMessageSystem;

namespace
{

struct ReaderDouble
{
    bool valid{ false };

    int                      validated{ 0 };
    std::vector<U8>          validated_data;
    LLHost                   validated_sender;
    bool                     validated_trusted{ false };
    int                      read{ 0 };
    std::vector<U8>          read_data;
    LLHost                   read_sender;
    int                      cleared{ 0 };
};

ReaderDouble sReader;
LLHost       sSender("10.0.0.1", 12035);

} // namespace

const LLHost& LLMessageSystem::getSender() const
{
    return sSender;
}

void LLMessageSystem::clearReceiveState()
{
    ++sReader.cleared;
}

bool LLTemplateMessageReader::validateMessage(const U8* buffer, S32 buffer_size, const LLHost& sender, bool trusted)
{
    ++sReader.validated;
    sReader.validated_data.assign(buffer, buffer + buffer_size);
    sReader.validated_sender  = sender;
    sReader.validated_trusted = trusted;
    return sReader.valid;
}

bool LLTemplateMessageReader::readMessage(const U8* buffer, const LLHost& sender)
{
    ++sReader.read;
    // readMessage() isn't told the size: it's the one validateMessage() saw.
    sReader.read_data.assign(buffer, buffer + sReader.validated_data.size());
    sReader.read_sender = sender;
    return true;
}

namespace
{

class LLTemplateMessageDispatcherTest : public ::testing::Test
{
protected:
    void SetUp() override { sReader = ReaderDouble(); }

    void dispatch(const std::vector<U8>& data)
    {
        LLSD message;
        message["body"]["binary-template-data"] = data;
        mDispatcher.dispatch("MessageName", message, mResponse);
    }

    const std::vector<U8> DATA{ 'B', 'I', 'N', 'A', 'R', 'Y', 0, 1, 2, 0xff };

    LLTemplateMessageReader::message_template_number_map_t mNumbers;
    LLTemplateMessageReader                                mReader{ mNumbers };
    LLTemplateMessageDispatcher                            mDispatcher{ mReader };
    LLHTTPNode::ResponsePtr                                mResponse;
};

} // namespace

// With no data there's nothing to read, or to clear.
TEST_F(LLTemplateMessageDispatcherTest, EmptyMessageIsIgnored)
{
    dispatch({});
    EXPECT_EQ(sReader.validated, 0);
    EXPECT_EQ(sReader.read, 0);
    EXPECT_EQ(sReader.cleared, 0);
}

// A valid message is read, from the current sender, with all its data
// (including any zero bytes).
TEST_F(LLTemplateMessageDispatcherTest, ValidMessageIsRead)
{
    sReader.valid = true;
    dispatch(DATA);

    EXPECT_EQ(sReader.validated, 1);
    EXPECT_EQ(sReader.validated_data, DATA);
    EXPECT_EQ(sReader.validated_sender, sSender);
    EXPECT_TRUE(sReader.validated_trusted) << "messages dispatched this way come from trusted senders";

    EXPECT_EQ(sReader.read, 1);
    EXPECT_EQ(sReader.read_data, DATA);
    EXPECT_EQ(sReader.read_sender, sSender);
    EXPECT_EQ(sReader.cleared, 0);
}

// An invalid message isn't read, and the receive state is cleared.
TEST_F(LLTemplateMessageDispatcherTest, InvalidMessageIsCleared)
{
    sReader.valid = false;
    dispatch(DATA);

    EXPECT_EQ(sReader.validated, 1);
    EXPECT_EQ(sReader.read, 0);
    EXPECT_EQ(sReader.cleared, 1);
}
