/**
 * @file wsserver_test.cpp
 * @brief Security-focused unit tests for LLWebsocketMgr::WSServer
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

#include "llwebsocketmgr.h"

#include "support/llcommontest.h"

#include "support/testwsclient.h"

#include <boost/asio/io_context.hpp>
#include <boost/asio/ip/tcp.hpp>
#include <boost/asio/ip/udp.hpp>
#include <boost/asio/read_until.hpp>
#include <boost/asio/streambuf.hpp>
#include <boost/asio/write.hpp>

#include <atomic>
#include <chrono>
#include <istream>
#include <random>
#include <thread>

namespace
{
    // A port nothing on this machine is listening on, as far as can be
    // told; zero where none turned up.
    U16 unusedPort()
    {
        std::random_device random;
        for (int tries = 0; tries < 20; ++tries)
        {
            const U16                      port = static_cast<U16>(40000 + random() % 20000);
            boost::asio::io_context        io;
            boost::asio::ip::tcp::acceptor acceptor(io);
            boost::system::error_code      ec;
            acceptor.open(boost::asio::ip::tcp::v4(), ec);
            if (!ec)
            {
                acceptor.bind(boost::asio::ip::tcp::endpoint(boost::asio::ip::make_address("127.0.0.1"), port), ec);
            }
            if (!ec)
            {
                return port;
            }
        }
        return 0;
    }

    // The HTTP status a WebSocket upgrade request from this origin -- none,
    // where empty -- is answered with: 101 where it would open, -1 where
    // nothing answered at all.
    // force_origin_header sends "Origin:" with an empty value instead of
    // omitting the header entirely, for origin.empty().
    int upgradeFrom(U16 port, const std::string& origin, bool force_origin_header = false)
    {
        boost::asio::io_context      io;
        boost::asio::ip::tcp::socket socket(io);
        boost::system::error_code    ec;
        socket.connect(boost::asio::ip::tcp::endpoint(boost::asio::ip::make_address("127.0.0.1"), port), ec);
        if (ec)
        {
            return -1;
        }

        std::string request = "GET / HTTP/1.1\r\n"
                              "Host: 127.0.0.1:" + std::to_string(port) + "\r\n"
                              "Upgrade: websocket\r\n"
                              "Connection: Upgrade\r\n"
                              "Sec-WebSocket-Key: dGhlIHNhbXBsZSBub25jZQ==\r\n"
                              "Sec-WebSocket-Version: 13\r\n";
        if (!origin.empty() || force_origin_header)
        {
            request += "Origin: " + origin + "\r\n";
        }
        request += "\r\n";
        boost::asio::write(socket, boost::asio::buffer(request), ec);
        if (ec)
        {
            return -1;
        }

        boost::asio::streambuf response;
        bool                   answered = false;
        boost::asio::async_read_until(socket, response, "\r\n",
                                      [&](const boost::system::error_code& error, std::size_t) { answered = !error; });
        io.run_for(std::chrono::seconds(10));
        socket.close(ec);
        if (!answered)
        {
            return -1;
        }
        std::istream line(&response);
        std::string  version;
        int          status = -1;
        line >> version >> status;
        return status;
    }

    // Polls a predicate until it is true or the deadline passes. A client
    // seeing its own handshake complete says nothing about whether the
    // server's own thread has finished its side of onOpen bookkeeping yet.
    template <typename Predicate>
    bool waitUntil(Predicate predicate, std::chrono::milliseconds timeout = std::chrono::milliseconds(2000))
    {
        const auto deadline = std::chrono::steady_clock::now() + timeout;
        while (!predicate())
        {
            if (std::chrono::steady_clock::now() >= deadline)
            {
                return false;
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(10));
        }
        return true;
    }

    // The machine's own non-loopback IPv4 address, as seen when routing
    // toward the internet (no packet is actually sent); empty where none
    // could be found, such as a loopback-only sandbox.
    std::string localNonLoopbackAddress()
    {
        boost::asio::io_context      io;
        boost::asio::ip::udp::socket socket(io);
        boost::system::error_code    ec;
        socket.connect(boost::asio::ip::udp::endpoint(boost::asio::ip::make_address("8.8.8.8"), 53), ec);
        if (ec)
        {
            return std::string();
        }
        return socket.local_endpoint(ec).address().to_string();
    }

    // Whether a TCP connection to host:port succeeds within a short time;
    // refused or silently dropped are both treated as "no".
    bool canConnect(const std::string& host, U16 port)
    {
        boost::asio::io_context      io;
        boost::asio::ip::tcp::socket socket(io);
        boost::system::error_code    result = boost::asio::error::would_block;
        socket.async_connect(
            boost::asio::ip::tcp::endpoint(boost::asio::ip::make_address(host), port),
            [&](const boost::system::error_code& ec) { result = ec; });
        io.run_for(std::chrono::seconds(3));
        boost::system::error_code close_ec;
        socket.close(close_ec);
        return !result;
    }

    // Records what a server actually did, so tests can assert on lifecycle
    // callbacks the base class leaves as no-ops.
    class TestWSServer : public LLWebsocketMgr::WSServer
    {
    public:
        using LLWebsocketMgr::WSServer::WSServer;

        std::atomic<int> mOpenedCount{ 0 };
        std::atomic<int> mClosedCount{ 0 };

        // Empty where the base policy (reject any Origin) should apply;
        // otherwise the one origin this test server lets in.
        std::string mAllowedOrigin;

        void onConnectionOpened(const LLWebsocketMgr::WSConnection::ptr_t&) override
        {
            ++mOpenedCount;
        }

        void onConnectionClosed(const LLWebsocketMgr::WSConnection::ptr_t&) override
        {
            ++mClosedCount;
        }

        bool acceptOrigin(const std::string& origin) const override
        {
            if (!mAllowedOrigin.empty() && origin == mAllowedOrigin)
            {
                return true;
            }
            return WSServer::acceptOrigin(origin);
        }
    };
}

namespace
{
    class WSServerTest : public ::testing::Test
    {
    protected:
        U16         mPort;
        std::string mName;

        WSServerTest() :
            mPort(unusedPort()),
            mName("wsserver_test")
        {
        }

        ~WSServerTest() override
        {
            LLWebsocketMgr::instance().removeServer(mName);
        }
    };
}

// a program, which sends no Origin header, is let in
TEST_F(WSServerTest, NoOriginHeaderIsLetIn)
{
    if (!mPort)
    {
        GTEST_SKIP() << "no port free to listen on";
    }

    LLWebsocketMgr& manager = LLWebsocketMgr::instance();
    auto server = std::make_shared<LLWebsocketMgr::WSServer>(mName, mPort, true);
    ASSERT_TRUE(manager.addServer(server)) << "added";
    ASSERT_TRUE(manager.startServer(mName)) << "started";

    EXPECT_EQ(upgradeFrom(mPort, std::string()), 101) << "no origin: connection opens";
    ASSERT_TRUE(waitUntil([&]() { return server->getConnectionCount() == 0; })) << "server clears the abruptly closed raw connection";

    TestWSClient client;
    ASSERT_TRUE(client.connect(mPort, std::string())) << "no origin: client connects over the network";
    EXPECT_TRUE(waitUntil([&]() { return server->getConnectionCount() == 1; })) << "server sees the open connection";

    client.close();
    manager.removeServer(mName);
}

// a page, which sends an Origin header, is refused
TEST_F(WSServerTest, OriginHeaderIsRefused)
{
    if (!mPort)
    {
        GTEST_SKIP() << "no port free to listen on";
    }

    LLWebsocketMgr& manager = LLWebsocketMgr::instance();
    auto server = std::make_shared<LLWebsocketMgr::WSServer>(mName, mPort, true);
    ASSERT_TRUE(manager.addServer(server)) << "added";
    ASSERT_TRUE(manager.startServer(mName)) << "started";

    EXPECT_EQ(upgradeFrom(mPort, "https://example.com"), 403) << "a web page: refused";

    TestWSClient client;
    EXPECT_FALSE(client.connect(mPort, "https://example.com")) << "a web page: client never opens over the network";
    EXPECT_EQ(server->getConnectionCount(), (size_t)0) << "server never sees a connection";

    manager.removeServer(mName);
}

// a page with an opaque origin (a sandboxed frame or a file) is refused
TEST_F(WSServerTest, OpaqueOriginIsRefused)
{
    if (!mPort)
    {
        GTEST_SKIP() << "no port free to listen on";
    }

    LLWebsocketMgr& manager = LLWebsocketMgr::instance();
    auto server = std::make_shared<LLWebsocketMgr::WSServer>(mName, mPort, true);
    ASSERT_TRUE(manager.addServer(server)) << "added";
    ASSERT_TRUE(manager.startServer(mName)) << "started";

    EXPECT_EQ(upgradeFrom(mPort, "null"), 403) << "an opaque origin: refused";

    TestWSClient client;
    EXPECT_FALSE(client.connect(mPort, "null")) << "an opaque origin: client never opens over the network";
    EXPECT_EQ(server->getConnectionCount(), (size_t)0) << "server never sees a connection";

    manager.removeServer(mName);
}

// a page served from this machine is refused
TEST_F(WSServerTest, LocalPageIsRefused)
{
    if (!mPort)
    {
        GTEST_SKIP() << "no port free to listen on";
    }

    LLWebsocketMgr& manager = LLWebsocketMgr::instance();
    auto server = std::make_shared<LLWebsocketMgr::WSServer>(mName, mPort, true);
    ASSERT_TRUE(manager.addServer(server)) << "added";
    ASSERT_TRUE(manager.startServer(mName)) << "started";

    EXPECT_EQ(upgradeFrom(mPort, "http://127.0.0.1:8080"), 403) << "a page on this machine: refused";

    TestWSClient client;
    EXPECT_FALSE(client.connect(mPort, "http://127.0.0.1:8080")) << "a page on this machine: client never opens over the network";
    EXPECT_EQ(server->getConnectionCount(), (size_t)0) << "server never sees a connection";

    manager.removeServer(mName);
}

// an Origin header present but empty is treated the same as none
TEST_F(WSServerTest, EmptyOriginHeaderIsTreatedAsNone)
{
    if (!mPort)
    {
        GTEST_SKIP() << "no port free to listen on";
    }

    LLWebsocketMgr& manager = LLWebsocketMgr::instance();
    auto server = std::make_shared<LLWebsocketMgr::WSServer>(mName, mPort, true);
    ASSERT_TRUE(manager.addServer(server)) << "added";
    ASSERT_TRUE(manager.startServer(mName)) << "started";

    EXPECT_EQ(upgradeFrom(mPort, std::string(), true), 101) << "empty origin: connection opens";
    ASSERT_TRUE(waitUntil([&]() { return server->getConnectionCount() == 0; })) << "server clears the abruptly closed raw connection";

    TestWSClient client;
    ASSERT_TRUE(client.connect(mPort, std::string(), true)) << "empty origin: client connects over the network";
    EXPECT_TRUE(waitUntil([&]() { return server->getConnectionCount() == 1; })) << "server sees the open connection";

    client.close();
    manager.removeServer(mName);
}

// local_only binds to loopback only; the machine's own LAN address is unreachable
TEST_F(WSServerTest, LocalOnlyBindsToLoopbackOnly)
{
    if (!mPort)
    {
        GTEST_SKIP() << "no port free to listen on";
    }

    const std::string lan_address = localNonLoopbackAddress();
    if (lan_address.empty())
    {
        GTEST_SKIP() << "no non-loopback network interface to test against";
    }

    LLWebsocketMgr& manager = LLWebsocketMgr::instance();
    auto server = std::make_shared<LLWebsocketMgr::WSServer>(mName, mPort, true);
    ASSERT_TRUE(manager.addServer(server)) << "added";
    ASSERT_TRUE(manager.startServer(mName)) << "started";

    EXPECT_TRUE(canConnect("127.0.0.1", mPort)) << "loopback: reachable";
    EXPECT_FALSE(canConnect(lan_address, mPort)) << "LAN address: unreachable";

    manager.removeServer(mName);
}

// a refused connection never reaches onConnectionOpened, and an accepted one does
TEST_F(WSServerTest, RefusedConnectionNeverReachesOnConnectionOpened)
{
    if (!mPort)
    {
        GTEST_SKIP() << "no port free to listen on";
    }

    LLWebsocketMgr& manager = LLWebsocketMgr::instance();
    auto server = std::make_shared<TestWSServer>(mName, mPort, true);
    ASSERT_TRUE(manager.addServer(server)) << "added";
    ASSERT_TRUE(manager.startServer(mName)) << "started";

    EXPECT_EQ(upgradeFrom(mPort, "https://example.com"), 403) << "a web page: refused";
    EXPECT_EQ(server->mOpenedCount.load(), 0) << "refused: onConnectionOpened never fires";

    TestWSClient client;
    ASSERT_TRUE(client.connect(mPort, std::string())) << "no origin: client connects over the network";
    EXPECT_TRUE(waitUntil([&]() { return server->mOpenedCount.load() == 1; })) << "accepted: onConnectionOpened fires once";

    client.close();
    manager.removeServer(mName);
}

// multiple simultaneous connections are each tracked independently
TEST_F(WSServerTest, SimultaneousConnectionsAreTrackedIndependently)
{
    if (!mPort)
    {
        GTEST_SKIP() << "no port free to listen on";
    }

    LLWebsocketMgr& manager = LLWebsocketMgr::instance();
    auto server = std::make_shared<TestWSServer>(mName, mPort, true);
    ASSERT_TRUE(manager.addServer(server)) << "added";
    ASSERT_TRUE(manager.startServer(mName)) << "started";

    TestWSClient client_a;
    TestWSClient client_b;
    TestWSClient client_c;
    ASSERT_TRUE(client_a.connect(mPort, std::string())) << "first client connects";
    ASSERT_TRUE(client_b.connect(mPort, std::string())) << "second client connects";
    ASSERT_TRUE(client_c.connect(mPort, std::string())) << "third client connects";

    EXPECT_TRUE(waitUntil([&]() { return server->getConnectionCount() == 3; })) << "server counts all three connections";
    EXPECT_TRUE(waitUntil([&]() { return server->mOpenedCount.load() == 3; })) << "onConnectionOpened fires once per connection";

    client_a.close();
    client_b.close();
    client_c.close();
    manager.removeServer(mName);
}
