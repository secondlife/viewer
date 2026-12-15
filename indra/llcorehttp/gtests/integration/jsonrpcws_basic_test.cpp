/**
 * @file jsonrpcws_basic_test.cpp
 * @brief unit tests for LLJSONRPCConnection helpers and dispatch behavior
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

#include "linden_common.h"

#include "lljsonrpcws.h"
#include "lltimer.h"

#include "support/llcommontest.h"

namespace
{
class TestJSONRPCConnection : public LLJSONRPCConnection
{
public:
    TestJSONRPCConnection()
        : LLJSONRPCConnection(LLWebsocketMgr::WSServer::ptr_t(), LLWebsocketMgr::connection_h())
    {
    }

    using LLJSONRPCConnection::processMessage;
    using LLJSONRPCConnection::validateMessage;
    using LLJSONRPCConnection::testInjectPendingRequest;
    using LLJSONRPCConnection::testPendingRequestCount;
    using LLJSONRPCConnection::testSweepTimeouts;
    using LLJSONRPCConnection::setAuthenticated;
};
}

// makeEnvelope notification omits id
TEST(LLJSONRPCConnectionBasic, MakeEnvelopeNotificationOmitsId)
{
    LLSD params;
    params["value"] = 42;
    LLSD env = LLJSONRPCConnection::makeEnvelope(LLSD(), "runtime.debug", params, LLSD(), LLSD());

    EXPECT_TRUE(env.has("jsonrpc")) << "jsonrpc field should exist";
    EXPECT_EQ(env["jsonrpc"].asString(), "2.0") << "jsonrpc version";
    EXPECT_FALSE(env.has("id")) << "notification should omit id";
    EXPECT_EQ(env["method"].asString(), "runtime.debug") << "method";
    EXPECT_EQ(env["params"]["value"].asInteger(), 42) << "param round trip";
}

// makeEnvelope response keeps id slot
TEST(LLJSONRPCConnectionBasic, MakeEnvelopeResponseKeepsIdSlot)
{
    LLSD env = LLJSONRPCConnection::makeEnvelope(LLSD(), std::string(), LLSD(), LLSD("ok"), LLSD());

    EXPECT_TRUE(env.has("id")) << "response should include id";
    EXPECT_FALSE(env.has("method")) << "response should not include method";
    EXPECT_EQ(env["result"].asString(), "ok") << "result";
}

// validateMessage accepts valid request and rejects invalid params
TEST(LLJSONRPCConnectionBasic, ValidateMessageAcceptsValidRejectsInvalidParams)
{
    TestJSONRPCConnection conn;

    LLSD valid;
    valid["jsonrpc"] = "2.0";
    valid["method"] = "session.ping";
    LLSD params = LLSD::emptyMap();
    params["timestamp"] = 123;
    valid["params"] = params;
    EXPECT_TRUE(conn.validateMessage(valid, true)) << "valid request should pass";

    LLSD invalid = valid;
    invalid["params"] = "not-an-array-or-object";
    EXPECT_FALSE(conn.validateMessage(invalid, true)) << "invalid params type should fail";
}

// processMessage dispatches notification handler
TEST(LLJSONRPCConnectionBasic, ProcessMessageDispatchesNotification)
{
    TestJSONRPCConnection conn;
    conn.setAuthenticated(true);

    bool called = false;
    LLSD seen_id;
    LLSD seen_params;
    conn.registerMethod("runtime.debug",
        [&](const std::string& method, const LLSD& id, const LLSD& params) -> LLSD
        {
            called = true;
            EXPECT_EQ(method, "runtime.debug") << "method propagated";
            seen_id = id;
            seen_params = params;
            return LLSD();
        });

    LLSD params;
    params["message"] = "hello";
    LLSD notification = LLJSONRPCConnection::makeEnvelope(LLSD(), "runtime.debug", params, LLSD(), LLSD());
    conn.processMessage(notification);

    EXPECT_TRUE(called) << "handler should be called";
    EXPECT_TRUE(seen_id.isUndefined()) << "notification id should be undefined";
    EXPECT_EQ(seen_params["message"].asString(), "hello") << "payload should be forwarded";
}

// sweepTimeouts expires overdue callbacks
TEST(LLJSONRPCConnectionBasic, SweepTimeoutsExpiresOverdueCallbacks)
{
    TestJSONRPCConnection conn;
    conn.setAuthenticated(true);

    bool callback_called = false;
    conn.testInjectPendingRequest(
        "req_1",
        LLTimer::getTotalSeconds() - 1.0,
        [&](const LLSD& result, const LLSD& error)
        {
            callback_called = true;
            EXPECT_TRUE(result.isUndefined()) << "timed out result should be undefined";
            EXPECT_EQ(error["code"].asInteger(), LLJSONRPCConnection::RPCError::REQUEST_TIMEOUT) << "timeout code";
        });

    EXPECT_EQ(conn.testPendingRequestCount(), (size_t)1) << "pending request should be tracked";
    conn.testSweepTimeouts();
    EXPECT_TRUE(callback_called) << "timeout callback should be called";
    EXPECT_EQ(conn.testPendingRequestCount(), (size_t)0) << "pending request should be removed";
}

// a connection not yet authenticated dispatches nothing, and everything once it is
TEST(LLJSONRPCConnectionBasic, UnauthenticatedDispatchesNothingUntilAuthenticated)
{
    TestJSONRPCConnection conn;
    EXPECT_FALSE(conn.isAuthenticated()) << "unauthenticated unless told otherwise";

    int calls = 0;
    conn.registerMethod("object.list",
        [&](const std::string&, const LLSD&, const LLSD&) -> LLSD
        {
            ++calls;
            return LLSD();
        });

    conn.setAuthenticated(false);
    EXPECT_FALSE(conn.isAuthenticated()) << "not authenticated";
    const LLSD request = LLJSONRPCConnection::makeEnvelope(LLSD("req_1"), "object.list", LLSD::emptyMap(), LLSD(), LLSD());
    conn.processMessage(request);
    const LLSD notification = LLJSONRPCConnection::makeEnvelope(LLSD(), "object.list", LLSD::emptyMap(), LLSD(), LLSD());
    conn.processMessage(notification);
    EXPECT_EQ(calls, 0) << "neither a request nor a notification reaches the handler";

    conn.setAuthenticated(true);
    conn.processMessage(request);
    EXPECT_EQ(calls, 1) << "dispatched once authenticated";
}

// a connection not yet authenticated still takes the answers to its own calls
TEST(LLJSONRPCConnectionBasic, UnauthenticatedStillTakesAnswers)
{
    TestJSONRPCConnection conn;
    conn.setAuthenticated(false);

    LLSD answer;
    conn.testInjectPendingRequest(
        "rpc_1",
        LLTimer::getTotalSeconds() + 60.0,
        [&](const LLSD& result, const LLSD& error)
        {
            EXPECT_TRUE(error.isUndefined()) << "no error";
            answer = result;
        });

    LLSD result;
    result["challenge_response"] = "secret";
    conn.processMessage(LLJSONRPCConnection::makeEnvelope(LLSD("rpc_1"), std::string(), LLSD(), result, LLSD()));
    EXPECT_EQ(answer["challenge_response"].asString(), std::string("secret")) << "the answer reached the caller";
    EXPECT_TRUE(conn.testPendingRequestCount() == 0) << "and it is answered";
}
