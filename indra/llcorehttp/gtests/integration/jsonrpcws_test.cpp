/**
 * @file jsonrpcws_test.cpp
 * @brief Security-focused unit tests for LLJSONRPCConnection / LLJSONRPCServer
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
#include "llsdjson.h"

#include "support/llcommontest.h"

#include <boost/json.hpp>
#include <vector>

namespace
{
    // Exposes the protected test-only members LLJSONRPCConnection provides
    // for exactly this purpose, on a connection with no real transport.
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

    // Minimal concrete server, used only to register the built-in
    // system.* methods on a connection via setupConnectionMethods() --
    // LLJSONRPCServer itself is abstract (handleGetVersion is pure virtual).
    // Never started, so port 0 is fine.
    class TestJSONRPCServer : public LLJSONRPCServer
    {
    public:
        TestJSONRPCServer() : LLJSONRPCServer("test_jsonrpcws_server", 0, true) {}

        using LLJSONRPCServer::setupConnectionMethods;

        LLSD handleGetVersion(const LLJSONRPCConnection::ptr_t&, const LLSD&) const override
        {
            return LLSD();
        }
    };

    // Captures what would be sent to the peer, since there is no real
    // transport to observe it on.
    class CapturingJSONRPCConnection : public TestJSONRPCConnection
    {
    public:
        mutable std::vector<std::string> mSent;

        bool sendMessage(const std::string& message) const override
        {
            mSent.push_back(message);
            return true;
        }
    };
}

// an unauthenticated connection dispatches neither requests nor notifications
TEST(LLJSONRPCConnection, UnauthenticatedDispatchesNothing)
{
    TestJSONRPCConnection conn;
    conn.setAuthenticated(false);

    int calls = 0;
    conn.registerMethod("object.list",
        [&](const std::string&, const LLSD&, const LLSD&) -> LLSD
        {
            ++calls;
            return LLSD();
        });

    const LLSD request = LLJSONRPCConnection::makeEnvelope(LLSD("req_1"), "object.list", LLSD::emptyMap(), LLSD(), LLSD());
    conn.processMessage(request);

    const LLSD notification = LLJSONRPCConnection::makeEnvelope(LLSD(), "object.list", LLSD::emptyMap(), LLSD(), LLSD());
    conn.processMessage(notification);

    EXPECT_EQ(calls, 0) << "neither a request nor a notification reaches the handler";
}

// once authenticated, requests and notifications dispatch normally
TEST(LLJSONRPCConnection, AuthenticatedDispatchesNormally)
{
    TestJSONRPCConnection conn;
    conn.setAuthenticated(true);
    EXPECT_TRUE(conn.isAuthenticated()) << "authenticated after the peer proves itself";

    int calls = 0;
    conn.registerMethod("object.list",
        [&](const std::string&, const LLSD&, const LLSD&) -> LLSD
        {
            ++calls;
            return LLSD();
        });

    const LLSD request = LLJSONRPCConnection::makeEnvelope(LLSD("req_1"), "object.list", LLSD::emptyMap(), LLSD(), LLSD());
    conn.processMessage(request);
    EXPECT_EQ(calls, 1) << "the request reaches the handler";

    const LLSD notification = LLJSONRPCConnection::makeEnvelope(LLSD(), "object.list", LLSD::emptyMap(), LLSD(), LLSD());
    conn.processMessage(notification);
    EXPECT_EQ(calls, 2) << "the notification also reaches the handler";
}

// an unauthenticated connection still receives the answers to its own calls
TEST(LLJSONRPCConnection, UnauthenticatedStillReceivesAnswers)
{
    TestJSONRPCConnection conn;
    EXPECT_FALSE(conn.isAuthenticated()) << "unauthenticated by default";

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

// an unauthenticated request is answered -32002; a notification gets nothing back
TEST(LLJSONRPCConnection, UnauthenticatedRequestAnsweredUnauthorized)
{
    CapturingJSONRPCConnection conn;
    EXPECT_FALSE(conn.isAuthenticated()) << "unauthenticated by default";

    const LLSD request = LLJSONRPCConnection::makeEnvelope(LLSD("req_1"), "object.list", LLSD::emptyMap(), LLSD(), LLSD());
    conn.processMessage(request);
    ASSERT_EQ(conn.mSent.size(), (size_t)1) << "exactly one message sent for the request";

    boost::system::error_code ec;
    const LLSD sent = LlsdFromJson(boost::json::parse(conn.mSent[0], ec));
    ASSERT_FALSE(ec) << "parsed without error";
    EXPECT_EQ(sent["error"]["code"].asInteger(), LLJSONRPCConnection::RPCError::UNAUTHORIZED) << "unauthorized error code";

    const LLSD notification = LLJSONRPCConnection::makeEnvelope(LLSD(), "object.list", LLSD::emptyMap(), LLSD(), LLSD());
    conn.processMessage(notification);
    EXPECT_EQ(conn.mSent.size(), (size_t)1) << "nothing sent for a notification";
}

// malformed JSON is answered with a parse error, and the connection survives
TEST(LLJSONRPCConnection, MalformedJsonAnsweredWithParseError)
{
    CapturingJSONRPCConnection conn;
    conn.setAuthenticated(true);

    conn.onMessage("{not valid json");
    ASSERT_EQ(conn.mSent.size(), (size_t)1) << "a parse error is sent";

    boost::system::error_code ec;
    const LLSD sent = LlsdFromJson(boost::json::parse(conn.mSent[0], ec));
    ASSERT_FALSE(ec) << "parsed without error";
    EXPECT_EQ(sent["error"]["code"].asInteger(), LLJSONRPCConnection::RPCError::PARSE_ERROR) << "parse error code";

    // The connection itself is unaffected: valid follow-up traffic still works.
    int calls = 0;
    conn.registerMethod("object.list",
        [&](const std::string&, const LLSD&, const LLSD&) -> LLSD
        {
            ++calls;
            return LLSD();
        });
    conn.onMessage(boost::json::serialize(LlsdToJson(LLJSONRPCConnection::makeEnvelope(LLSD("req_1"), "object.list", LLSD::emptyMap(), LLSD(), LLSD()))));
    EXPECT_EQ(calls, 1) << "a later valid request still dispatches";
}

// a batch request is rejected outright; batch support is intentionally disabled
TEST(LLJSONRPCConnection, BatchRequestRejected)
{
    CapturingJSONRPCConnection conn;
    conn.setAuthenticated(true);

    const LLSD one = LLJSONRPCConnection::makeEnvelope(LLSD("req_1"), "object.list", LLSD::emptyMap(), LLSD(), LLSD());
    LLSD batch = LLSD::emptyArray();
    batch.append(one);
    batch.append(one);

    conn.onMessage(boost::json::serialize(LlsdToJson(batch)));
    ASSERT_EQ(conn.mSent.size(), (size_t)1) << "a single error is sent for the whole batch";

    boost::system::error_code ec;
    const LLSD sent = LlsdFromJson(boost::json::parse(conn.mSent[0], ec));
    ASSERT_FALSE(ec) << "parsed without error";
    EXPECT_EQ(sent["error"]["code"].asInteger(), LLJSONRPCConnection::RPCError::INVALID_REQUEST) << "invalid request error code";
}

// a missing or wrong jsonrpc version is rejected by validateMessage
TEST(LLJSONRPCConnection, MissingOrWrongVersionRejected)
{
    TestJSONRPCConnection conn;

    LLSD missing_version;
    missing_version["method"] = "object.list";
    EXPECT_FALSE(conn.validateMessage(missing_version, true)) << "missing version fails validation";

    LLSD wrong_version = missing_version;
    wrong_version["jsonrpc"] = "1.0";
    EXPECT_FALSE(conn.validateMessage(wrong_version, true)) << "wrong version fails validation";

    LLSD correct_version = missing_version;
    correct_version["jsonrpc"] = "2.0";
    EXPECT_TRUE(conn.validateMessage(correct_version, true)) << "correct version passes validation";
}

// params of the wrong type are rejected; the handler is never invoked
TEST(LLJSONRPCConnection, WrongTypeParamsRejected)
{
    TestJSONRPCConnection conn;
    conn.setAuthenticated(true);

    LLSD bad_params;
    bad_params["jsonrpc"] = "2.0";
    bad_params["method"] = "object.list";
    bad_params["params"] = "not-an-array-or-object";
    EXPECT_FALSE(conn.validateMessage(bad_params, true)) << "string params fail validation";

    int calls = 0;
    conn.registerMethod("object.list",
        [&](const std::string&, const LLSD&, const LLSD&) -> LLSD
        {
            ++calls;
            return LLSD();
        });

    conn.processMessage(bad_params);
    EXPECT_EQ(calls, 0) << "the handler is never invoked";

    LLSD good_params = bad_params;
    good_params["params"] = LLSD::emptyMap();
    conn.processMessage(good_params);
    EXPECT_EQ(calls, 1) << "valid params do dispatch";
}

// a response for an unknown id is silently ignored
TEST(LLJSONRPCConnection, ResponseForUnknownIdIgnored)
{
    TestJSONRPCConnection conn;

    bool callback_called = false;
    conn.testInjectPendingRequest(
        "req_1",
        LLTimer::getTotalSeconds() + 60.0,
        [&](const LLSD&, const LLSD&)
        {
            callback_called = true;
        });

    LLSD result;
    result["value"] = "ok";
    conn.processMessage(LLJSONRPCConnection::makeEnvelope(LLSD("unknown_id"), std::string(), LLSD(), result, LLSD()));

    EXPECT_FALSE(callback_called) << "no callback fired for an unrelated id";
    EXPECT_EQ(conn.testPendingRequestCount(), (size_t)1) << "the real pending request is still tracked";

    conn.processMessage(LLJSONRPCConnection::makeEnvelope(LLSD("req_1"), std::string(), LLSD(), result, LLSD()));
    EXPECT_TRUE(callback_called) << "the callback fires for its own id";
    EXPECT_EQ(conn.testPendingRequestCount(), (size_t)0) << "and it is removed once answered";
}

// a response with both result and error, or with neither, is rejected as invalid
TEST(LLJSONRPCConnection, ResponseWithBothOrNeitherRejected)
{
    TestJSONRPCConnection conn;

    LLSD both;
    both["jsonrpc"] = "2.0";
    both["id"] = "req_1";
    both["result"] = "ok";
    both["error"]["code"] = -1;
    both["error"]["message"] = "bad";
    EXPECT_FALSE(conn.validateMessage(both, false)) << "result and error together fail validation";

    LLSD neither;
    neither["jsonrpc"] = "2.0";
    neither["id"] = "req_1";
    EXPECT_FALSE(conn.validateMessage(neither, false)) << "neither result nor error fails validation";

    LLSD result_only;
    result_only["jsonrpc"] = "2.0";
    result_only["id"] = "req_1";
    result_only["result"] = "ok";
    EXPECT_TRUE(conn.validateMessage(result_only, false)) << "result alone passes validation";

    bool callback_called = false;
    conn.testInjectPendingRequest(
        "req_1",
        LLTimer::getTotalSeconds() + 60.0,
        [&](const LLSD&, const LLSD&)
        {
            callback_called = true;
        });

    conn.processMessage(both);
    EXPECT_FALSE(callback_called) << "an invalid response never reaches the callback";
    EXPECT_EQ(conn.testPendingRequestCount(), (size_t)1) << "the pending request is still tracked";
}

// an unauthenticated peer is told unauthorized, never that the method doesn't exist
TEST(LLJSONRPCConnection, UnauthenticatedToldUnauthorizedNotMethodNotFound)
{
    CapturingJSONRPCConnection conn;

    const LLSD request = LLJSONRPCConnection::makeEnvelope(LLSD("req_1"), "no.such.method", LLSD::emptyMap(), LLSD(), LLSD());
    conn.processMessage(request);
    ASSERT_EQ(conn.mSent.size(), (size_t)1) << "one message sent";

    boost::system::error_code ec;
    LLSD sent = LlsdFromJson(boost::json::parse(conn.mSent[0], ec));
    ASSERT_FALSE(ec) << "parsed without error";
    EXPECT_EQ(sent["error"]["code"].asInteger(), LLJSONRPCConnection::RPCError::UNAUTHORIZED) << "unauthorized, not method-not-found";

    conn.setAuthenticated(true);
    conn.processMessage(request);
    ASSERT_EQ(conn.mSent.size(), (size_t)2) << "a second message sent once authenticated";

    sent = LlsdFromJson(boost::json::parse(conn.mSent[1], ec));
    ASSERT_FALSE(ec) << "parsed without error";
    EXPECT_EQ(sent["error"]["code"].asInteger(), LLJSONRPCConnection::RPCError::METHOD_NOT_FOUND) << "now it is method-not-found";
}

// unregisterMethod removes both sync and async handlers
TEST(LLJSONRPCConnection, UnregisterMethodRemovesSyncAndAsync)
{
    TestJSONRPCConnection conn;

    conn.registerMethod("sync.method",
        [](const std::string&, const LLSD&, const LLSD&) -> LLSD
        {
            return LLSD();
        });
    conn.registerAsyncMethod("async.method",
        [](const std::string&, const LLSD&, const LLSD&) -> LLSD
        {
            return LLSD();
        });

    EXPECT_EQ(conn.getMethods().count("sync.method"), (size_t)1) << "sync method registered";
    EXPECT_EQ(conn.getMethods().count("async.method"), (size_t)1) << "async method registered";

    conn.unregisterMethod("sync.method");
    conn.unregisterMethod("async.method");

    EXPECT_EQ(conn.getMethods().count("sync.method"), (size_t)0) << "sync method gone";
    EXPECT_EQ(conn.getMethods().count("async.method"), (size_t)0) << "async method gone";
}

// a handler throwing a plain std::exception is converted to a generic internal error
TEST(LLJSONRPCConnection, HandlerStdExceptionBecomesInternalError)
{
    CapturingJSONRPCConnection conn;
    conn.setAuthenticated(true);

    conn.registerMethod("boom",
        [](const std::string&, const LLSD&, const LLSD&) -> LLSD
        {
            throw std::runtime_error("boom detail");
        });

    conn.processMessage(LLJSONRPCConnection::makeEnvelope(LLSD("req_1"), "boom", LLSD::emptyMap(), LLSD(), LLSD()));
    ASSERT_EQ(conn.mSent.size(), (size_t)1) << "one message sent";

    boost::system::error_code ec;
    const LLSD sent = LlsdFromJson(boost::json::parse(conn.mSent[0], ec));
    ASSERT_FALSE(ec) << "parsed without error";
    EXPECT_EQ(sent["error"]["code"].asInteger(), LLJSONRPCConnection::RPCError::INTERNAL_ERROR) << "internal error code";

    // The exception's own message must never reach the client -- it can
    // carry paths, connection strings, or other internal detail.
    EXPECT_THAT(sent["error"]["message"].asString(), ::testing::Not(::testing::HasSubstr("boom detail")))
        << "the exception's own message is not forwarded to the client";
}

// call() with no way to send returns undefined and leaves nothing pending
TEST(LLJSONRPCConnection, CallWithNoTransportReturnsUndefined)
{
    TestJSONRPCConnection conn;

    bool callback_called = false;
    const LLSD id = conn.call("object.list", LLSD::emptyMap(),
        [&](const LLSD&, const LLSD&)
        {
            callback_called = true;
        });

    EXPECT_TRUE(id.isUndefined()) << "call() reports it could not send";
    EXPECT_EQ(conn.testPendingRequestCount(), (size_t)0) << "nothing left pending";
    EXPECT_FALSE(callback_called) << "the callback is never invoked for an unsent call";
}

// the built-in system.* methods are gated by authentication like any other method
TEST(LLJSONRPCConnection, BuiltInSystemMethodsGatedByAuthentication)
{
    TestJSONRPCServer server;
    auto conn = std::make_shared<CapturingJSONRPCConnection>();
    server.setupConnectionMethods(conn);

    EXPECT_EQ(conn->getMethods().count("system.listMethods"), (size_t)1) << "system.listMethods is registered";
    EXPECT_EQ(conn->getMethods().count("system.getStats"), (size_t)1) << "system.getStats is registered";

    conn->processMessage(LLJSONRPCConnection::makeEnvelope(LLSD("req_1"), "system.listMethods", LLSD::emptyMap(), LLSD(), LLSD()));
    ASSERT_EQ(conn->mSent.size(), (size_t)1) << "one message sent";

    boost::system::error_code ec;
    const LLSD sent = LlsdFromJson(boost::json::parse(conn->mSent[0], ec));
    ASSERT_FALSE(ec) << "parsed without error";
    EXPECT_EQ(sent["error"]["code"].asInteger(), LLJSONRPCConnection::RPCError::UNAUTHORIZED) << "unauthenticated, even a built-in method is refused";
}

// makeEnvelope includes id and method by the documented rules
TEST(LLJSONRPCConnection, MakeEnvelopeIdAndMethodRules)
{
    // Notification: id undefined, method non-empty -> id omitted.
    const LLSD notification = LLJSONRPCConnection::makeEnvelope(LLSD(), "object.list", LLSD::emptyMap(), LLSD(), LLSD());
    EXPECT_FALSE(notification.has("id")) << "notification omits id";
    EXPECT_EQ(notification["method"].asString(), std::string("object.list")) << "notification keeps method";

    // Request: id defined, method non-empty -> both kept.
    const LLSD request = LLJSONRPCConnection::makeEnvelope(LLSD("req_1"), "object.list", LLSD::emptyMap(), LLSD(), LLSD());
    EXPECT_TRUE(request.has("id")) << "request keeps id";
    EXPECT_EQ(request["method"].asString(), std::string("object.list")) << "request keeps method";

    // Success response: id defined, method empty -> id kept, method omitted.
    const LLSD response = LLJSONRPCConnection::makeEnvelope(LLSD("req_1"), std::string(), LLSD(), LLSD("ok"), LLSD());
    EXPECT_TRUE(response.has("id")) << "response keeps id";
    EXPECT_FALSE(response.has("method")) << "response omits method";
    EXPECT_EQ(response["result"].asString(), std::string("ok")) << "response keeps result";

    // Error response with an undefined id (e.g. a parse error): method
    // is empty, so id is kept even though undefined -- serializes as null.
    LLSD error_obj;
    error_obj["code"] = -32700;
    error_obj["message"] = "Parse error";
    const LLSD error_response = LLJSONRPCConnection::makeEnvelope(LLSD(), std::string(), LLSD(), LLSD(), error_obj);
    EXPECT_TRUE(error_response.has("id")) << "error response keeps id even when undefined";
    EXPECT_TRUE(error_response["id"].isUndefined()) << "that id is null";
    EXPECT_FALSE(error_response.has("method")) << "error response omits method";
}

// onClose fails every pending request with CONNECTION_CLOSED, exactly once
TEST(LLJSONRPCConnection, OnCloseFailsPendingRequestsOnce)
{
    TestJSONRPCConnection conn;

    int callback_count_a = 0;
    int callback_count_b = 0;
    conn.testInjectPendingRequest(
        "req_a",
        LLTimer::getTotalSeconds() + 60.0,
        [&](const LLSD& result, const LLSD& error)
        {
            ++callback_count_a;
            EXPECT_TRUE(result.isUndefined()) << "no result on connection close";
            EXPECT_EQ(error["code"].asInteger(), LLJSONRPCConnection::RPCError::CONNECTION_CLOSED) << "connection closed error code";
        });
    conn.testInjectPendingRequest(
        "req_b",
        LLTimer::getTotalSeconds() + 60.0,
        [&](const LLSD&, const LLSD& error)
        {
            ++callback_count_b;
            EXPECT_EQ(error["code"].asInteger(), LLJSONRPCConnection::RPCError::CONNECTION_CLOSED) << "connection closed error code";
        });
    EXPECT_EQ(conn.testPendingRequestCount(), (size_t)2) << "two requests pending";

    conn.onClose();

    EXPECT_EQ(callback_count_a, 1) << "first callback fires exactly once";
    EXPECT_EQ(callback_count_b, 1) << "second callback fires exactly once";
    EXPECT_EQ(conn.testPendingRequestCount(), (size_t)0) << "nothing left pending";
}
