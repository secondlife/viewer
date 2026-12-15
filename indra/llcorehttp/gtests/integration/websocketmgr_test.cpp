/**
 * @file websocketmgr_test.cpp
 * @brief A WebSocket server lets programs in and turns pages away.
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

#include <boost/asio/io_context.hpp>
#include <boost/asio/ip/tcp.hpp>
#include <boost/asio/read_until.hpp>
#include <boost/asio/streambuf.hpp>
#include <boost/asio/write.hpp>

#include <chrono>
#include <istream>
#include <random>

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
    // nothing answered at all. The request is what a browser or a program
    // sends, written out, so that what is tested is what the server says.
    int upgradeFrom(U16 port, const std::string& origin)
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
        if (!origin.empty())
        {
            request += "Origin: " + origin + "\r\n";
        }
        request += "\r\n";
        boost::asio::write(socket, boost::asio::buffer(request), ec);
        if (ec)
        {
            return -1;
        }

        // The status line, or nothing within the time.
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

    // Removes the named server however the test exits, so a failed check
    // doesn't leave it listening for the tests that follow.
    class ScopedServerRemoval
    {
    public:
        explicit ScopedServerRemoval(const std::string& name) : mName(name) {}
        ~ScopedServerRemoval() { LLWebsocketMgr::instance().removeServer(mName); }

        ScopedServerRemoval(const ScopedServerRemoval&) = delete;
        ScopedServerRemoval& operator=(const ScopedServerRemoval&) = delete;

    private:
        std::string mName;
    };
}

// a program, which sends no origin, is let in; a page, which always does, is refused
TEST(LLWebsocketMgr, ProgramIsLetInAndPagesAreRefused)
{
    const U16 port = unusedPort();
    if (!port)
    {
        GTEST_SKIP() << "no port free to listen on";
    }
    const std::string name = "origin_test";
    LLWebsocketMgr&   manager = LLWebsocketMgr::instance();
    ScopedServerRemoval cleanup(name);
    ASSERT_TRUE(manager.addServer(std::make_shared<LLWebsocketMgr::WSServer>(name, port, true))) << "added";
    ASSERT_TRUE(manager.startServer(name)) << "started";

    const int program = upgradeFrom(port, std::string());
    const int page    = upgradeFrom(port, "https://example.com");
    const int opaque  = upgradeFrom(port, "null");
    const int local   = upgradeFrom(port, "http://127.0.0.1:8080");
    manager.removeServer(name);

    EXPECT_EQ(program, 101) << "no origin: in";
    EXPECT_EQ(page, 403) << "a web page: refused";
    EXPECT_EQ(opaque, 403) << "a page with an opaque origin, a sandboxed frame or a file: refused";
    EXPECT_EQ(local, 403) << "a page served from this machine: refused";
}
