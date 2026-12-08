/**
 * @file lltrustedmessageservice_test.cpp
 * @brief Unit tests of LLTrustedMessageService (lltrustedmessageservice.cpp).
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

// LLTrustedMessageService passes messages POSTed to it on to
// LLMessageSystem, unless they ought to come from a trusted sender and
// don't.  The LLMessageSystem and LLMessageConfig functions it calls are
// defined here, to see what it does.
//
// LLHost (llhost.cpp, net.cpp) is built in as a value type.

#include "linden_common.h"

#include "llgtest.h"

#include "lltrustedmessageservice.h"

#include "llhost.h"
#include "llhttpconstants.h"
#include "llmessageconfig.h"
#include "llpounceable.h"
#include "message.h"

#include <string>

// The service only calls non-virtual LLMessageSystem methods, and the ones
// below don't use 'this', so gMessageSystem needn't point to one.
LLPounceable<LLMessageSystem*, LLPounceableStatic> gMessageSystem;

namespace
{

// What the service asked, and what it did.
struct MessageSystemDouble
{
    LLMessageConfig::SenderTrust trust{ LLMessageConfig::NOT_SET };
    bool                         trusted_message{ false };
    bool                         trusted_sender{ false };

    std::string trust_asked_for;
    LLHost      sender_checked;
    bool        received_from_trusted{ false };
    int         dispatched{ 0 };
    int         dispatched_as_template{ 0 };
    std::string dispatched_name;
    LLSD        dispatched_message;
};

MessageSystemDouble sMessageSystem;

} // namespace

LLMessageConfig::SenderTrust LLMessageConfig::getSenderTrustedness(const std::string& msg_name)
{
    sMessageSystem.trust_asked_for = msg_name;
    return sMessageSystem.trust;
}

bool LLMessageSystem::isTrustedMessage(const std::string&) const
{
    return sMessageSystem.trusted_message;
}

bool LLMessageSystem::isTrustedSender(const LLHost& host) const
{
    sMessageSystem.sender_checked = host;
    return sMessageSystem.trusted_sender;
}

void LLMessageSystem::receivedMessageFromTrustedSender()
{
    sMessageSystem.received_from_trusted = true;
}

void LLMessageSystem::dispatch(const std::string& msg_name, const LLSD& message, LLHTTPNode::ResponsePtr)
{
    ++sMessageSystem.dispatched;
    sMessageSystem.dispatched_name    = msg_name;
    sMessageSystem.dispatched_message = message;
}

void LLMessageSystem::dispatchTemplate(const std::string& msg_name, const LLSD& message, LLHTTPNode::ResponsePtr)
{
    ++sMessageSystem.dispatched_as_template;
    sMessageSystem.dispatched_name    = msg_name;
    sMessageSystem.dispatched_message = message;
}

namespace
{

// Records the status the service responds with, if any.
class TestResponse : public LLHTTPNode::Response
{
public:
    void result(const LLSD&) override { ADD_FAILURE() << "unexpected result()"; }
    void extendedResult(S32, const std::string&, const LLSD&) override { ADD_FAILURE() << "unexpected extendedResult()"; }
    void extendedResult(S32, const LLSD&, const LLSD&) override { ADD_FAILURE() << "unexpected extendedResult()"; }
    void status(S32 code, const std::string& message) override
    {
        mStatus  = code;
        mMessage = message;
    }

    S32         mStatus{ 0 };
    std::string mMessage;
};

class LLTrustedMessageServiceTest : public ::testing::Test
{
protected:
    void SetUp() override { sMessageSystem = MessageSystemDouble(); }

    // POSTs 'input' as message 'name' from 192.168.1.2:13000.
    void post(const LLSD& input, const std::string& name = "TestMessage")
    {
        LLSD context;
        context[CONTEXT_REQUEST][CONTEXT_WILDCARD]["message-name"]                  = name;
        context[CONTEXT_REQUEST][CONTEXT_REMOTE_HOST]                               = "192.168.1.2";
        context[CONTEXT_REQUEST][CONTEXT_HEADERS]["x-secondlife-udp-listen-port"] = "13000";
        mService.post(mResponse, context, input);
    }

    static LLSD body()
    {
        LLSD input;
        input["key"] = "value";
        return input;
    }

    bool forbidden() const { return mResponse->mStatus == HTTP_FORBIDDEN; }

    LLTrustedMessageService    mService;
    LLPointer<TestResponse>    mResponse{ new TestResponse };
};

} // namespace

// An LLSD message is dispatched as LLSD, wrapped with its sender.
TEST_F(LLTrustedMessageServiceTest, LLSDMessageIsDispatched)
{
    post(body());

    EXPECT_EQ(sMessageSystem.dispatched, 1);
    EXPECT_EQ(sMessageSystem.dispatched_as_template, 0);
    EXPECT_EQ(sMessageSystem.dispatched_name, "TestMessage");
    EXPECT_EQ(sMessageSystem.dispatched_message["body"]["key"].asString(), "value");
    EXPECT_EQ(sMessageSystem.dispatched_message["sender"].asString(), "192.168.1.2:13000");
    EXPECT_TRUE(sMessageSystem.received_from_trusted);
    EXPECT_EQ(mResponse->mStatus, 0) << "the dispatcher responds, not the service";
}

// A message carrying binary template data is dispatched as a template
// message.
TEST_F(LLTrustedMessageServiceTest, TemplateMessageIsDispatchedAsTemplate)
{
    LLSD input;
    input["binary-template-data"] = "10001010110";
    post(input);

    EXPECT_EQ(sMessageSystem.dispatched, 0);
    EXPECT_EQ(sMessageSystem.dispatched_as_template, 1);
    EXPECT_EQ(sMessageSystem.dispatched_message["body"]["binary-template-data"].asString(), "10001010110");
}

// A message configured as trusted from a sender that isn't is refused.
TEST_F(LLTrustedMessageServiceTest, TrustedMessageFromUntrustedSenderIsForbidden)
{
    sMessageSystem.trust = LLMessageConfig::TRUSTED;
    post(body(), "SecretMessage");

    EXPECT_EQ(sMessageSystem.trust_asked_for, "SecretMessage");
    EXPECT_EQ(sMessageSystem.sender_checked, LLHost("192.168.1.2", 13000));
    EXPECT_TRUE(forbidden());
    EXPECT_EQ(sMessageSystem.dispatched, 0);
    EXPECT_FALSE(sMessageSystem.received_from_trusted);
}

TEST_F(LLTrustedMessageServiceTest, TrustedMessageFromTrustedSenderIsDispatched)
{
    sMessageSystem.trust          = LLMessageConfig::TRUSTED;
    sMessageSystem.trusted_sender = true;
    post(body());

    EXPECT_FALSE(forbidden());
    EXPECT_EQ(sMessageSystem.dispatched, 1);
    EXPECT_TRUE(sMessageSystem.received_from_trusted);
}

// With no configured trust, the message template decides.
TEST_F(LLTrustedMessageServiceTest, UnconfiguredMessageTrustedByTemplateNeedsTrustedSender)
{
    sMessageSystem.trusted_message = true;
    post(body());

    EXPECT_TRUE(forbidden());
    EXPECT_EQ(sMessageSystem.dispatched, 0);
}

// A message configured as untrusted can come from anyone, whatever its
// template says.
TEST_F(LLTrustedMessageServiceTest, UntrustedMessageFromAnySender)
{
    sMessageSystem.trust           = LLMessageConfig::UNTRUSTED;
    sMessageSystem.trusted_message = true;
    post(body());

    EXPECT_FALSE(forbidden());
    EXPECT_EQ(sMessageSystem.dispatched, 1);
}
