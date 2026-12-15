/**
 * @file llscripteditorws_test.cpp
 * @brief Headless test fixture for LLScriptEditorWSServer with fake connection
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

#include "../llviewerprecompiledheaders.h"
#include "../llscripteditorws.h"
#include "llgtest.h"

namespace
{
class FakeScriptEditorWSConnection : public LLScriptEditorWSConnection
{
public:
    explicit FakeScriptEditorWSConnection(const LLWebsocketMgr::WSServer::ptr_t& server)
        : LLScriptEditorWSConnection(server, LLWebsocketMgr::connection_h())
    {
    }

    using LLJSONRPCConnection::processMessage;
};

class HeadlessScriptEditorWSServer : public LLScriptEditorWSServer
{
public:
    HeadlessScriptEditorWSServer()
        : LLScriptEditorWSServer("script_editor_ws_test_server", 0, true)
    {
    }

    using LLScriptEditorWSServer::setupConnectionMethods;
};
}

namespace
{
    class LLScriptEditorWSServerTest : public ::testing::Test
    {
    protected:
        std::shared_ptr<HeadlessScriptEditorWSServer> mServer;
        std::shared_ptr<FakeScriptEditorWSConnection> mConnection;

        LLScriptEditorWSServerTest()
        {
            mServer = std::make_shared<HeadlessScriptEditorWSServer>();
            mConnection = std::make_shared<FakeScriptEditorWSConnection>(mServer);
            mServer->setupConnectionMethods(mConnection);
        }
    };

    TEST_F(LLScriptEditorWSServerTest, FixtureConstructsServerAndFakeConnection)
    {
        ASSERT_TRUE(mServer != nullptr) << "server should be created";
        ASSERT_TRUE(mConnection != nullptr) << "fake connection should be created";
    }

    TEST_F(LLScriptEditorWSServerTest, FakeConnectionDrivesNotificationDispatch)
    {
        bool called = false;
        mConnection->registerMethod(
            "fixture.echo",
            [&](const std::string& method, const LLSD& id, const LLSD& params) -> LLSD
            {
                called = true;
                EXPECT_EQ(method, "fixture.echo") << "method should match";
                EXPECT_TRUE(id.isUndefined()) << "notification id should be undefined";
                EXPECT_EQ(params["value"].asString(), "ok") << "payload should be forwarded";
                return LLSD();
            });

        LLSD params;
        params["value"] = "ok";
        LLSD notification = LLJSONRPCConnection::makeEnvelope(
            LLSD(),
            "fixture.echo",
            params,
            LLSD(),
            LLSD());

        mConnection->processMessage(notification);
        ASSERT_TRUE(called) << "fixture handler should be invoked";
    }

    TEST_F(LLScriptEditorWSServerTest, DefaultSessionPingHandler)
    {
        LLSD params;
        params["timestamp"] = 123;
        LLSD notification = LLJSONRPCConnection::makeEnvelope(
            LLSD(),
            "system.ping",
            params,
            LLSD(),
            LLSD());

        mConnection->processMessage(notification);
        SUCCEED() << "session.ping dispatch should complete in headless mode";
    }
} // anonymous namespace
