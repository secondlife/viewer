/**
 * @file   lllogin_test.cpp
 * @brief  Unit tests of lllogin.cpp.
 *
 * $LicenseInfo:firstyear=2009&license=viewerlgpl$
 * Second Life Viewer Source Code
 * Copyright (C) 2009-2026, Linden Research, Inc.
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

// LLLogin runs the login in a coroutine: it posts the login request to the
// "LLXMLRPCTransaction" event pump and waits for replies on the pump named in
// the request's "reply", reporting progress on its own event pump.  These
// tests stand in for the XMLRPC transaction on that pump, and run the
// coroutine by suspending the test (main) coroutine until LLLogin has posted
// what they're waiting for.

#include "linden_common.h"

#include "llgtest.h"

#include "lllogin.h"

#include "../../../../test/lltestapp.h"
#include "lleventcoro.h"
#include "llevents.h"
#include "llsd.h"

#include <boost/bind.hpp>

#include <chrono>
#include <string>
#include <vector>

namespace
{

// Records every event LLLogin posts on its event pump.
class LoginListener
{
public:
    LLBoundListener listenTo(LLEventPump& pump)
    {
        return pump.listen("test_login_listener", boost::bind(&LoginListener::call, this, _1));
    }

    const std::vector<LLSD>& events() const { return mEvents; }
    LLSD lastEvent() const { return mEvents.empty() ? LLSD() : mEvents.back(); }

    // The "change" of each event, in order.
    std::vector<std::string> changes() const
    {
        std::vector<std::string> result;
        for (const LLSD& event : mEvents)
        {
            result.push_back(event["change"].asString());
        }
        return result;
    }

private:
    bool call(const LLSD& event)
    {
        mEvents.push_back(event);
        return false;
    }

    std::vector<LLSD> mEvents;
};

// Stands in for LLXMLRPCTransaction: records each login request, and replies
// to it when told to (or at once, before the post returns, if asked to).
class FakeXMLRPC
{
public:
    // Replies with 'response' to each request before the post returns.
    void replyImmediately(const LLSD& response)
    {
        mReplyImmediately = true;
        mImmediateReply   = response;
    }

    LLBoundListener listenTo(LLEventPump& pump)
    {
        return pump.listen("test_xmlrpc", boost::bind(&FakeXMLRPC::handleRequest, this, _1));
    }

    const std::vector<LLSD>& requests() const { return mRequests; }
    LLSD lastRequest() const { return mRequests.empty() ? LLSD() : mRequests.back(); }

    // Replies to the last request.
    void reply(const LLSD& response) const
    {
        LLEventPumps::instance().obtain(lastRequest()["reply"].asString()).post(response);
    }

    // A reply as LLXMLRPCTransaction posts it.  LLLogin rejects (LL_ERRS) any
    // reply without all of status, errorcode, error and transfer_rate.
    static LLSD statusReply(const std::string& status)
    {
        LLSD response;
        response["status"]        = status;
        response["errorcode"]     = 0;
        response["error"]         = "dummy response";
        response["transfer_rate"] = 0;
        return response;
    }

    // A completed request whose "login" response is 'login'.
    static LLSD completeReply(const LLSD& login)
    {
        LLSD response = statusReply("Complete");
        response["responses"]["login"] = login;
        return response;
    }

private:
    bool handleRequest(const LLSD& request)
    {
        mRequests.push_back(request);
        if (mReplyImmediately)
        {
            reply(mImmediateReply);
        }
        return false;
    }

    bool              mReplyImmediately{ false };
    LLSD              mImmediateReply;
    std::vector<LLSD> mRequests;
};

class LLLoginTest : public ::testing::Test
{
protected:
    void TearDown() override
    {
        // A login coroutine left waiting for a reply keeps the process from
        // exiting, so end any login a test left pending.
        if (!mXMLRPC.requests().empty() && !loginEnded())
        {
            mXMLRPC.reply(FakeXMLRPC::statusReply("OtherError"));
            EXPECT_TRUE(waitFor([this] { return loginEnded(); })) << "login didn't end";
        }
        LLEventPumps::instance().clear();
    }

    bool loginEnded() const
    {
        std::string change = mListener.lastEvent()["change"].asString();
        return change == "connect" || change == "fail.login";
    }

    // Lets the login coroutine run until 'pred' holds, or 'seconds' pass.
    template <typename PRED>
    static bool waitFor(PRED pred, double seconds = 2.0)
    {
        auto start = std::chrono::steady_clock::now();
        while (!pred())
        {
            if (std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count() > seconds)
            {
                return false;
            }
            llcoro::suspend();
        }
        return true;
    }

    bool waitForEvents(size_t count) const
    {
        return waitFor([this, count] { return mListener.events().size() >= count; });
    }

    bool waitForRequests(size_t count) const
    {
        return waitFor([this, count] { return mXMLRPC.requests().size() >= count; });
    }

    // Starts a login, connected to an XMLRPC stand-in.
    void connect(const LLSD& credentials = defaultCredentials(), const std::string& uri = "https://login.bar.com/")
    {
        mXMLRPCListener = mXMLRPC.listenTo(mXMLRPCPump);
        mLoginListener  = mListener.listenTo(mLogin.getEventPump());
        mLogin.connect(uri, credentials);
    }

    static LLSD defaultCredentials()
    {
        LLSD credentials;
        credentials["first"]  = "foo";
        credentials["last"]   = "bar";
        credentials["passwd"] = "secret";
        return credentials;
    }

    LLTestApp            mTestApp; // coroutines need an LLApp
    LLEventStream        mXMLRPCPump{ "LLXMLRPCTransaction" };
    LLLogin              mLogin;
    LoginListener        mListener;
    FakeXMLRPC           mXMLRPC;
    LLTempBoundListener  mXMLRPCListener;
    LLTempBoundListener  mLoginListener;
};

} // namespace

// The reply can arrive before LLLogin's post of the request returns.
TEST_F(LLLoginTest, ImmediateReplyGoesOnline)
{
    mXMLRPC.replyImmediately(FakeXMLRPC::completeReply(true));
    connect();

    ASSERT_TRUE(waitFor([this] { return mListener.lastEvent()["state"].asString() == "online"; }))
        << "never went online; last event " << mListener.lastEvent();
}

TEST_F(LLLoginTest, SuccessfulLoginGoesOnlineWithTheResponses)
{
    connect();
    ASSERT_TRUE(waitForRequests(1));

    LLSD reply = FakeXMLRPC::completeReply("true");
    reply["responses"]["agent_id"] = "a0000000-0000-0000-0000-00000000000a";
    mXMLRPC.reply(reply);
    ASSERT_TRUE(waitForEvents(2));

    LLSD event = mListener.lastEvent();
    EXPECT_EQ(event["state"].asString(), "online");
    EXPECT_EQ(event["change"].asString(), "connect");
    EXPECT_EQ(event["data"]["agent_id"].asString(), "a0000000-0000-0000-0000-00000000000a");
}

TEST_F(LLLoginTest, RequestCarriesTheCredentialsAndURI)
{
    connect();
    ASSERT_TRUE(waitForRequests(1));

    LLSD request = mXMLRPC.lastRequest();
    EXPECT_EQ(request["uri"].asString(), "https://login.bar.com/");
    EXPECT_EQ(request["first"].asString(), "foo");
    EXPECT_EQ(request["last"].asString(), "bar");
    EXPECT_EQ(request["passwd"].asString(), "secret");
    EXPECT_FALSE(request["reply"].asString().empty()) << "no pump named to reply on";

    ASSERT_GE(mListener.events().size(), 1u);
    LLSD event = mListener.events()[0];
    EXPECT_EQ(event["state"].asString(), "offline");
    EXPECT_EQ(event["change"].asString(), "authenticating");
    EXPECT_EQ(event["data"]["attempt"].asInteger(), 1);
}

// The password in the request's params is sent, but not reported in the
// progress events (which the viewer may log).
TEST_F(LLLoginTest, AuthenticatingEventHidesThePassword)
{
    LLSD credentials = defaultCredentials();
    credentials["params"]["passwd"] = "secret";
    connect(credentials);
    ASSERT_TRUE(waitForRequests(1));

    EXPECT_EQ(mXMLRPC.lastRequest()["params"]["passwd"].asString(), "secret");
    ASSERT_GE(mListener.events().size(), 1u);
    EXPECT_EQ(mListener.events()[0]["data"]["request"]["params"]["passwd"].asString(), "*******");
}

// A completed request can still be a failed login (e.g. bad credentials).
TEST_F(LLLoginTest, CompletedReplyWithFailedLoginGoesOffline)
{
    connect();
    ASSERT_TRUE(waitForRequests(1));
    EXPECT_EQ(mListener.lastEvent()["change"].asString(), "authenticating");

    LLSD reply = FakeXMLRPC::completeReply("false");
    reply["responses"]["reason"] = "key";
    mXMLRPC.reply(reply);
    ASSERT_TRUE(waitForEvents(2));

    LLSD event = mListener.lastEvent();
    EXPECT_EQ(event["state"].asString(), "offline");
    EXPECT_EQ(event["change"].asString(), "fail.login");
    EXPECT_EQ(event["data"]["reason"].asString(), "key");
}

// A request that didn't complete ends the attempt, with the error reported
// in the same form as a failed login's.
TEST_F(LLLoginTest, IncompleteReplyGoesOfflineWithTheError)
{
    connect();
    ASSERT_TRUE(waitForRequests(1));
    EXPECT_EQ(mListener.lastEvent()["change"].asString(), "authenticating");

    LLSD reply         = FakeXMLRPC::statusReply("OtherError");
    reply["errorcode"] = 7;
    reply["error"]     = "it went wrong";
    mXMLRPC.reply(reply);
    ASSERT_TRUE(waitForEvents(2));

    LLSD event = mListener.lastEvent();
    EXPECT_EQ(event["state"].asString(), "offline");
    EXPECT_EQ(event["change"].asString(), "fail.login");
    EXPECT_EQ(event["data"]["reason"].asString(), "OtherError");
    EXPECT_EQ(event["data"]["errorcode"].asInteger(), 7);
    EXPECT_EQ(event["data"]["message"].asString(), "it went wrong");
    EXPECT_FALSE(event["data"].has("certificate"));
}

// A certificate problem's certificate is passed on, so the viewer can show it.
TEST_F(LLLoginTest, CertificateIsPassedOnWithTheError)
{
    connect();
    ASSERT_TRUE(waitForRequests(1));

    LLSD reply           = FakeXMLRPC::statusReply("CURLError");
    reply["certificate"] = "-----BEGIN CERTIFICATE-----";
    mXMLRPC.reply(reply);
    ASSERT_TRUE(waitForEvents(2));

    EXPECT_EQ(mListener.lastEvent()["data"]["reason"].asString(), "CURLError");
    EXPECT_EQ(mListener.lastEvent()["data"]["certificate"].asString(), "-----BEGIN CERTIFICATE-----");
}

// Any number of "Downloading" replies can come before the final one; each is
// reported as progress.
TEST_F(LLLoginTest, DownloadingRepliesAreReportedAsProgress)
{
    connect();
    ASSERT_TRUE(waitForRequests(1));

    mXMLRPC.reply(FakeXMLRPC::statusReply("Downloading"));
    ASSERT_TRUE(waitForEvents(2));
    mXMLRPC.reply(FakeXMLRPC::statusReply("Downloading"));
    ASSERT_TRUE(waitForEvents(3));
    mXMLRPC.reply(FakeXMLRPC::completeReply("true"));
    ASSERT_TRUE(waitForEvents(4));

    EXPECT_THAT(mListener.changes(), testing::ElementsAre("authenticating", "downloading", "downloading", "connect"));
    EXPECT_EQ(mXMLRPC.requests().size(), 1u) << "downloading doesn't post the request again";
}

// An "indeterminate" login redirects to another login URI, with its own
// method.
TEST_F(LLLoginTest, IndeterminateLoginFollowsTheRedirect)
{
    connect();
    ASSERT_TRUE(waitForRequests(1));

    LLSD redirect = FakeXMLRPC::completeReply("indeterminate");
    redirect["responses"]["next_url"]    = "https://login.other.com/";
    redirect["responses"]["next_method"] = "login_to_simulator_mfa";
    mXMLRPC.reply(redirect);
    ASSERT_TRUE(waitForRequests(2));

    LLSD request = mXMLRPC.lastRequest();
    EXPECT_EQ(request["uri"].asString(), "https://login.other.com/");
    EXPECT_EQ(request["method"].asString(), "login_to_simulator_mfa");
    EXPECT_EQ(request["first"].asString(), "foo") << "the credentials are sent again";

    mXMLRPC.reply(FakeXMLRPC::completeReply("true"));
    ASSERT_TRUE(waitFor([this] { return mListener.lastEvent()["state"].asString() == "online"; }));

    EXPECT_THAT(mListener.changes(), testing::ElementsAre("authenticating", "indeterminate", "authenticating", "connect"));
    EXPECT_EQ(mListener.events()[1]["data"]["next_url"].asString(), "https://login.other.com/");
    EXPECT_EQ(mListener.events()[2]["data"]["attempt"].asInteger(), 2);
}

TEST_F(LLLoginTest, DisconnectGoesOffline)
{
    mLoginListener = mListener.listenTo(mLogin.getEventPump());
    mLogin.disconnect();

    ASSERT_EQ(mListener.events().size(), 1u);
    EXPECT_EQ(mListener.lastEvent()["state"].asString(), "offline");
    EXPECT_EQ(mListener.lastEvent()["change"].asString(), "disconnect");
}
