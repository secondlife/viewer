/**
 * @file httprequest_test.cpp
 * @brief unit tests for the LLCore::HttpRequest class
 *
 * $LicenseInfo:firstyear=2012&license=viewerlgpl$
 * Second Life Viewer Source Code
 * Copyright (C) 2012-2013, Linden Research, Inc.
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
#include "support/llcorehttp_test.h"

#include "httprequest.h"
#include "bufferarray.h"
#include "httphandler.h"
#include "httpheaders.h"
#include "httpresponse.h"
#include "httpoptions.h"
#include "_httpservice.h"
#include "_httprequestqueue.h"

#include <curl/curl.h>
#include <boost/regex.hpp>
#include <cstring>
#include <sstream>
#include <string>
#include <utility>
#include <vector>


using namespace LLCore;
using namespace LLCoreInt;

// Note on the conversion from tut:  tut's ensure() threw, so the try/catch
// blocks in these tests stopped the worker thread and tore down the service
// before the failure propagated.  ASSERT_*/FAIL() would return from the test
// body without passing through those catch blocks, so the test bodies use
// EXPECT_* (the test carries on through its normal teardown) and checks that
// must abort, in the handler, use llgtest::fail(), which throws like
// tut::failure did.

namespace
{

// spin/sleep waiting times for client/server exchange tests
//
// These are now fairly generous to try to get around timeout
// ('reasonable time') failures during execution on a heavily-
// loaded system where the unit test is in competition with
// other programs.
const int LOOP_SLEEP_INTERVAL(10000);
const int LOOP_COUNT_SHORT(500);         // 5-second dwell time
const int LOOP_COUNT_LONG(3000);         // 30-second dwell time

typedef std::vector<std::pair<boost::regex, boost::regex> > regex_container_t;

} // namespace

class HttpRequestTest : public ::testing::Test
{
public:
    // TestHandler2 reports back through these.
    int             mHandlerCalls{ 0 };
    HttpStatus      mStatus;
};

namespace
{

class TestHandler2 : public LLCore::HttpHandler
{
public:
    TestHandler2(HttpRequestTest * state,
                 const std::string & name)
        : mState(state),
          mName(name),
          mExpectHandle(LLCORE_HTTP_HANDLE_INVALID)
        {}

    // Called from HttpRequest::update() on the test thread.
    virtual void onCompleted(HttpHandle handle, HttpResponse * response)
        {
            if (LLCORE_HTTP_HANDLE_INVALID != mExpectHandle)
            {
                EXPECT_EQ(mExpectHandle, handle) << "Expected handle received in handler";
            }
            EXPECT_NE(nullptr, response) << "Handler got a response";
            if (response && mState)
            {
                const HttpStatus actual_status(response->getStatus());
                std::ostringstream test;
                test << "Expected HttpStatus received in response.  Wanted:  "
                     << mState->mStatus.toHex() << " Received:  " << actual_status.toHex();
                EXPECT_TRUE(actual_status == mState->mStatus) << test.str();
            }
            if (mState)
            {
                mState->mHandlerCalls++;
            }
            if (! mHeadersRequired.empty() || ! mHeadersDisallowed.empty())
            {
                if (response == NULL)
                {
                    llgtest::fail("Response required with header check");
                }
                HttpHeaders::ptr_t header(response->getHeaders());  // Will not hold onto this
                if (header == NULL)
                {
                    llgtest::fail("Some quantity of headers returned");
                }

                if (! mHeadersRequired.empty())
                {
                    for (int i(0); i < mHeadersRequired.size(); ++i)
                    {
                        bool found = false;
                        for (HttpHeaders::const_iterator iter(header->begin());
                             header->end() != iter;
                             ++iter)
                        {
                            // std::cerr << "Header: " << (*iter).first
                            //        << ": " << (*iter).second << std::endl;

                            if (boost::regex_match((*iter).first,
                                                   mHeadersRequired[i].first) &&
                                boost::regex_match((*iter).second,
                                                   mHeadersRequired[i].second))
                            {
                                found = true;
                                break;
                            }
                        }
                        std::ostringstream str;
                        str << "Required header #" << i << " "
                            << mHeadersRequired[i].first << "=" << mHeadersRequired[i].second
                            << " not found in response";
                        EXPECT_TRUE(found) << str.str();
                    }
                }

                if (! mHeadersDisallowed.empty())
                {
                    for (int i(0); i < mHeadersDisallowed.size(); ++i)
                    {
                        for (HttpHeaders::const_iterator iter(header->begin());
                             header->end() != iter;
                             ++iter)
                        {
                            if (boost::regex_match((*iter).first,
                                                   mHeadersDisallowed[i].first) &&
                                boost::regex_match((*iter).second,
                                                   mHeadersDisallowed[i].second))
                            {
                                std::ostringstream str;
                                str << "Disallowed header #" << i << " "
                                    << mHeadersDisallowed[i].first << "=" << mHeadersDisallowed[i].second
                                    << " found in response";
                                ADD_FAILURE() << str.str();
                            }
                        }
                    }
                }
            }

            if (! mCheckContentType.empty())
            {
                if (response == NULL)
                {
                    llgtest::fail("Response required with content type check");
                }
                std::string con_type(response->getContentType());
                EXPECT_EQ(mCheckContentType, con_type)
                    << "Content-Type as expected (" + mCheckContentType + ")";
            }

            // std::cout << "TestHandler2::onCompleted() invoked" << std::endl;
        }

    HttpRequestTest * mState;
    std::string mName;
    HttpHandle mExpectHandle;
    std::string mCheckContentType;
    regex_container_t mHeadersRequired;
    regex_container_t mHeadersDisallowed;
};

} // namespace

TEST_F(HttpRequestTest, Construction)
{
    ScopedCurlInit ready;

    HttpRequest * req = NULL;

    try
    {
        // Get singletons created
        HttpRequest::createService();

        // create a new ref counted object with an implicit reference
        req = new HttpRequest();

        // release the request object
        delete req;
        req = NULL;

        HttpRequest::destroyService();
    }
    catch (...)
    {
        delete req;
        HttpRequest::destroyService();
        throw;
    }
}

TEST_F(HttpRequestTest, NullOpQueued)
{
    ScopedCurlInit ready;

    HttpRequest * req = NULL;

    try
    {
        // Get singletons created
        HttpRequest::createService();

        // create a new ref counted object with an implicit reference
        req = new HttpRequest();

        // Issue a NoOp
        HttpHandle handle = req->requestNoOp(LLCore::HttpHandler::ptr_t());
        EXPECT_TRUE(handle != LLCORE_HTTP_HANDLE_INVALID) << "Request issued";

        // release the request object
        delete req;
        req = NULL;

        // Request queue should have two references:  global singleton & service object
        EXPECT_EQ(2, HttpRequestQueue::instanceOf()->getRefCount()) << "Two references to request queue";

        // Okay, tear it down
        HttpRequest::destroyService();
    }
    catch (...)
    {
        stop_thread(req);
        delete req;
        HttpRequest::destroyService();
        throw;
    }
}

namespace
{
    void NoOpDeletor(LLCore::HttpHandler *) { }
}

TEST_F(HttpRequestTest, NoOpAndStopExecution)
{
    ScopedCurlInit ready;

    // Handler can be stack-allocated *if* there are no dangling
    // references to it after completion of this method.
    // Create before memory record as the string copy will bump numbers.
    TestHandler2 handler(this, "handler");
    LLCore::HttpHandler::ptr_t handlerp(&handler, NoOpDeletor);
    mHandlerCalls = 0;

    HttpRequest * req = NULL;

    try
    {
        // Get singletons created
        HttpRequest::createService();

        // Start threading early so that thread memory is invariant
        // over the test.
        HttpRequest::startThread();

        // create a new ref counted object with an implicit reference
        req = new HttpRequest();

        // Issue a NoOp
        HttpHandle handle = req->requestNoOp(handlerp);
        EXPECT_TRUE(handle != LLCORE_HTTP_HANDLE_INVALID) << "Valid handle returned for first request";

        // Run the notification pump.
        int count(0);
        int limit(LOOP_COUNT_SHORT);
        while (count++ < limit && mHandlerCalls < 1)
        {
            req->update(1000000);
            usleep(LOOP_SLEEP_INTERVAL);
        }
        EXPECT_LT(count, limit) << "Request executed in reasonable time";
        EXPECT_EQ(mHandlerCalls, 1) << "One handler invocation for request";

        // Okay, request a shutdown of the servicing thread
        handle = req->requestStopThread(handlerp);
        EXPECT_TRUE(handle != LLCORE_HTTP_HANDLE_INVALID) << "Valid handle returned for second request";

        // Run the notification pump again
        count = 0;
        limit = LOOP_COUNT_LONG;
        while (count++ < limit && mHandlerCalls < 2)
        {
            req->update(1000000);
            usleep(LOOP_SLEEP_INTERVAL);
        }
        EXPECT_LT(count, limit) << "Second request executed in reasonable time";
        EXPECT_EQ(mHandlerCalls, 2) << "Second handler invocation";

        // See that we actually shutdown the thread
        count = 0;
        limit = LOOP_COUNT_SHORT;
        while (count++ < limit && ! HttpService::isStopped())
        {
            usleep(LOOP_SLEEP_INTERVAL);
        }
        EXPECT_TRUE(HttpService::isStopped()) << "Thread actually stopped running";

        // release the request object
        delete req;
        req = NULL;

        // Shut down service
        HttpRequest::destroyService();

        EXPECT_EQ(2, mHandlerCalls) << "Two handler calls on the way out";
    }
    catch (...)
    {
        stop_thread(req);
        delete req;
        HttpRequest::destroyService();
        throw;
    }
}

TEST_F(HttpRequestTest, TwoInstancesOneThread)
{
    ScopedCurlInit ready;

    // Handler can be stack-allocated *if* there are no dangling
    // references to it after completion of this method.
    TestHandler2 handler1(this, "handler1");
    TestHandler2 handler2(this, "handler2");

    LLCore::HttpHandler::ptr_t handler1p(&handler1, NoOpDeletor);
    LLCore::HttpHandler::ptr_t handler2p(&handler2, NoOpDeletor);
    mHandlerCalls = 0;

    HttpRequest * req1 = NULL;
    HttpRequest * req2 = NULL;

    try
    {

        // Get singletons created
        HttpRequest::createService();

        // Start threading early so that thread memory is invariant
        // over the test.
        HttpRequest::startThread();

        // create a new ref counted object with an implicit reference
        req1 = new HttpRequest();
        req2 = new HttpRequest();

        // Issue some NoOps
        HttpHandle handle = req1->requestNoOp(handler1p);
        EXPECT_TRUE(handle != LLCORE_HTTP_HANDLE_INVALID) << "Valid handle returned for first request";
        handler1.mExpectHandle = handle;

        handle = req2->requestNoOp(handler2p);
        EXPECT_TRUE(handle != LLCORE_HTTP_HANDLE_INVALID) << "Valid handle returned for first request";
        handler2.mExpectHandle = handle;

        // Run the notification pump.
        int count(0);
        int limit(LOOP_COUNT_LONG);
        while (count++ < limit && mHandlerCalls < 2)
        {
            req1->update(1000000);
            req2->update(1000000);
            usleep(LOOP_SLEEP_INTERVAL);
        }
        EXPECT_LT(count, limit) << "Request executed in reasonable time";
        EXPECT_EQ(mHandlerCalls, 2) << "One handler invocation for request";

        // Okay, request a shutdown of the servicing thread
        handle = req2->requestStopThread(handler2p);
        EXPECT_TRUE(handle != LLCORE_HTTP_HANDLE_INVALID) << "Valid handle returned for second request";
        handler2.mExpectHandle = handle;

        // Run the notification pump again
        count = 0;
        limit = LOOP_COUNT_LONG;
        while (count++ < limit && mHandlerCalls < 3)
        {
            req1->update(1000000);
            req2->update(1000000);
            usleep(LOOP_SLEEP_INTERVAL);
        }
        EXPECT_LT(count, limit) << "Second request executed in reasonable time";
        EXPECT_EQ(mHandlerCalls, 3) << "Second handler invocation";

        // See that we actually shutdown the thread
        count = 0;
        limit = LOOP_COUNT_SHORT;
        while (count++ < limit && ! HttpService::isStopped())
        {
            usleep(LOOP_SLEEP_INTERVAL);
        }
        EXPECT_TRUE(HttpService::isStopped()) << "Thread actually stopped running";

        // release the request object
        delete req1;
        req1 = NULL;
        delete req2;
        req2 = NULL;

        // Shut down service
        HttpRequest::destroyService();

        EXPECT_EQ(3, mHandlerCalls) << "Two handler calls on the way out";
    }
    catch (...)
    {
        stop_thread(req1);
        delete req1;
        delete req2;
        HttpRequest::destroyService();
        throw;
    }
}

TEST_F(HttpRequestTest, SoftSpinNoOpHardTermination)
{
#ifndef LL_WINDOWS
    GTEST_SKIP() << "Skip due to issues with testing pthread cancellation";
#endif

    ScopedCurlInit ready;

    // Handler can be stack-allocated *if* there are no dangling
    // references to it after completion of this method.
    // Create before memory record as the string copy will bump numbers.
    TestHandler2 handler(this, "handler");
    LLCore::HttpHandler::ptr_t handlerp(&handler, NoOpDeletor);
    mHandlerCalls = 0;

    HttpRequest * req = NULL;

    try
    {
        // Get singletons created
        HttpRequest::createService();

        // Start threading early so that thread memory is invariant
        // over the test.
        HttpRequest::startThread();

        // create a new ref counted object with an implicit reference
        req = new HttpRequest();

        // Issue a Spin
        HttpHandle handle = req->requestSpin(1);
        EXPECT_TRUE(handle != LLCORE_HTTP_HANDLE_INVALID) << "Valid handle returned for spin request";

        // Issue a NoOp
        handle = req->requestNoOp(handlerp);
        EXPECT_TRUE(handle != LLCORE_HTTP_HANDLE_INVALID) << "Valid handle returned for no-op request";

        // Run the notification pump.
        int count(0);
        int limit(LOOP_COUNT_SHORT);
        while (count++ < limit && mHandlerCalls < 1)
        {
            req->update(1000000);
            usleep(LOOP_SLEEP_INTERVAL);
        }
        EXPECT_EQ(mHandlerCalls, 1) << "NoOp notification received";

        // release the request object
        delete req;
        req = NULL;

        // Shut down service
        HttpRequest::destroyService();
    }
    catch (...)
    {
        stop_thread(req);
        delete req;
        HttpRequest::destroyService();
        throw;
    }
}


TEST_F(HttpRequestTest, SpinNoOpHardTermination)
{
#ifndef LL_WINDOWS
    GTEST_SKIP() << "Skip due to issues with testing pthread cancellation";
#endif
    ScopedCurlInit ready;

    // Handler can be stack-allocated *if* there are no dangling
    // references to it after completion of this method.
    // Create before memory record as the string copy will bump numbers.
    TestHandler2 handler(this, "handler");
    mHandlerCalls = 0;

    HttpRequest * req = NULL;

    try
    {
        LLCore::HttpHandler::ptr_t handlerp(&handler, NoOpDeletor);

        // Get singletons created
        HttpRequest::createService();

        // Start threading early so that thread memory is invariant
        // over the test.
        HttpRequest::startThread();

        // create a new ref counted object with an implicit reference
        req = new HttpRequest();

        // Issue a Spin
        HttpHandle handle = req->requestSpin(0);        // Hard spin
        EXPECT_TRUE(handle != LLCORE_HTTP_HANDLE_INVALID) << "Valid handle returned for spin request";

        // Issue a NoOp
        handle = req->requestNoOp(handlerp);
        EXPECT_TRUE(handle != LLCORE_HTTP_HANDLE_INVALID) << "Valid handle returned for no-op request";

        // Run the notification pump.
        int count(0);
        int limit(LOOP_COUNT_SHORT);
        while (count++ < limit && mHandlerCalls < 1)
        {
            req->update(1000000);
            usleep(LOOP_SLEEP_INTERVAL);
        }
        EXPECT_EQ(mHandlerCalls, 0) << "No notifications received";

        // release the request object
        delete req;
        req = NULL;

        // Shut down service
        HttpRequest::destroyService();
    }
    catch (...)
    {
        stop_thread(req);
        delete req;
        HttpRequest::destroyService();
        throw;
    }
}


TEST_F(HttpRequestTest, GetToDeadPortAndStopExecution)
{
    ScopedCurlInit ready;

    // Handler can be stack-allocated *if* there are no dangling
    // references to it after completion of this method.
    // Create before memory record as the string copy will bump numbers.
    TestHandler2 handler(this, "handler");

    LLCore::HttpHandler::ptr_t handlerp(&handler, NoOpDeletor);
    mHandlerCalls = 0;

    HttpRequest * req = NULL;
    HttpOptions::ptr_t opts;

    try
    {
        // Get singletons created
        HttpRequest::createService();

        // Start threading early so that thread memory is invariant
        // over the test.
        HttpRequest::startThread();

        // create a new ref counted object with an implicit reference
        req = new HttpRequest();

        opts = HttpOptions::ptr_t(new HttpOptions());
        opts->setRetries(1);            // Don't try for too long - default retries take about 18S

        // Issue a GET that can't connect
        mStatus = HttpStatus(HttpStatus::EXT_CURL_EASY, CURLE_COULDNT_CONNECT);
        HttpHandle handle = req->requestGetByteRange(HttpRequest::DEFAULT_POLICY_ID,
                                                     "http://127.0.0.1:2/nothing/here",
                                                     0,
                                                     0,
                                                     opts,
                                                     HttpHeaders::ptr_t(),
                                                     handlerp);
        EXPECT_TRUE(handle != LLCORE_HTTP_HANDLE_INVALID) << "Valid handle returned for ranged request";

        // Run the notification pump.
        int count(0);
        int limit(LOOP_COUNT_LONG);
        while (count++ < limit && mHandlerCalls < 1)
        {
            req->update(1000000);
            usleep(LOOP_SLEEP_INTERVAL);
        }
        EXPECT_LT(count, limit) << "Request executed in reasonable time";
        EXPECT_EQ(mHandlerCalls, 1) << "One handler invocation for request";

        // Okay, request a shutdown of the servicing thread
        mStatus = HttpStatus();
        handle = req->requestStopThread(handlerp);
        EXPECT_TRUE(handle != LLCORE_HTTP_HANDLE_INVALID) << "Valid handle returned for second request";

        // Run the notification pump again
        count = 0;
        limit = LOOP_COUNT_LONG;
        while (count++ < limit && mHandlerCalls < 2)
        {
            req->update(1000000);
            usleep(LOOP_SLEEP_INTERVAL);
        }
        EXPECT_LT(count, limit) << "Second request executed in reasonable time";
        EXPECT_EQ(mHandlerCalls, 2) << "Second handler invocation";

        // See that we actually shutdown the thread
        count = 0;
        limit = LOOP_COUNT_SHORT;
        while (count++ < limit && ! HttpService::isStopped())
        {
            usleep(LOOP_SLEEP_INTERVAL);
        }
        EXPECT_TRUE(HttpService::isStopped()) << "Thread actually stopped running";

        // release options
        opts.reset();

        // release the request object
        delete req;
        req = NULL;

        // Shut down service
        HttpRequest::destroyService();

        EXPECT_EQ(2, mHandlerCalls) << "Two handler calls on the way out";
    }
    catch (...)
    {
        stop_thread(req);
        opts.reset();
        delete req;
        HttpRequest::destroyService();
        throw;
    }
}


TEST_F(HttpRequestTest, GetToRealService)
{
    ScopedCurlInit ready;

    std::string url_base(get_base_url());
    // std::cerr << "Base:  "  << url_base << std::endl;

    // Handler can be stack-allocated *if* there are no dangling
    // references to it after completion of this method.
    // Create before memory record as the string copy will bump numbers.
    TestHandler2 handler(this, "handler");
    LLCore::HttpHandler::ptr_t handlerp(&handler, NoOpDeletor);
    mHandlerCalls = 0;

    HttpRequest * req = NULL;

    try
    {
        // Get singletons created
        HttpRequest::createService();

        // Start threading early so that thread memory is invariant
        // over the test.
        HttpRequest::startThread();

        // create a new ref counted object with an implicit reference
        req = new HttpRequest();

        // Issue a GET that *can* connect
        mStatus = HttpStatus(200);
        HttpHandle handle = req->requestGet(HttpRequest::DEFAULT_POLICY_ID,
                                            url_base,
                                            HttpOptions::ptr_t(),
                                            HttpHeaders::ptr_t(),
                                            handlerp);
        EXPECT_TRUE(handle != LLCORE_HTTP_HANDLE_INVALID) << "Valid handle returned for ranged request";

        // Run the notification pump.
        int count(0);
        int limit(LOOP_COUNT_LONG);
        while (count++ < limit && mHandlerCalls < 1)
        {
            req->update(1000000);
            usleep(LOOP_SLEEP_INTERVAL);
        }
        EXPECT_LT(count, limit) << "Request executed in reasonable time";
        EXPECT_EQ(mHandlerCalls, 1) << "One handler invocation for request";

        // Okay, request a shutdown of the servicing thread
        mStatus = HttpStatus();
        handle = req->requestStopThread(handlerp);
        EXPECT_TRUE(handle != LLCORE_HTTP_HANDLE_INVALID) << "Valid handle returned for second request";

        // Run the notification pump again
        count = 0;
        limit = LOOP_COUNT_LONG;
        while (count++ < limit && mHandlerCalls < 2)
        {
            req->update(1000000);
            usleep(LOOP_SLEEP_INTERVAL);
        }
        EXPECT_LT(count, limit) << "Second request executed in reasonable time";
        EXPECT_EQ(mHandlerCalls, 2) << "Second handler invocation";

        // See that we actually shutdown the thread
        count = 0;
        limit = LOOP_COUNT_SHORT;
        while (count++ < limit && ! HttpService::isStopped())
        {
            usleep(LOOP_SLEEP_INTERVAL);
        }
        EXPECT_TRUE(HttpService::isStopped()) << "Thread actually stopped running";

        // release the request object
        delete req;
        req = NULL;

        // Shut down service
        HttpRequest::destroyService();

        EXPECT_EQ(2, mHandlerCalls) << "Two handler calls on the way out";
    }
    catch (...)
    {
        stop_thread(req);
        delete req;
        HttpRequest::destroyService();
        throw;
    }
}


TEST_F(HttpRequestTest, GetWithRangeHeaderToRealService)
{
    ScopedCurlInit ready;

    std::string url_base(get_base_url());
    // std::cerr << "Base:  "  << url_base << std::endl;

    // Handler can be stack-allocated *if* there are no dangling
    // references to it after completion of this method.
    // Create before memory record as the string copy will bump numbers.
    TestHandler2 handler(this, "handler");
    LLCore::HttpHandler::ptr_t handlerp(&handler, NoOpDeletor);
    mHandlerCalls = 0;

    HttpRequest * req = NULL;

    try
    {
        // Get singletons created
        HttpRequest::createService();

        // Start threading early so that thread memory is invariant
        // over the test.
        HttpRequest::startThread();

        // create a new ref counted object with an implicit reference
        req = new HttpRequest();

        // Issue a GET that *can* connect
        mStatus = HttpStatus(200);
        HttpHandle handle = req->requestGetByteRange(HttpRequest::DEFAULT_POLICY_ID,
                                                     url_base,
                                                     0,
                                                     0,
                                                     HttpOptions::ptr_t(),
                                                     HttpHeaders::ptr_t(),
                                                     handlerp);
        EXPECT_TRUE(handle != LLCORE_HTTP_HANDLE_INVALID) << "Valid handle returned for ranged request";

        // Run the notification pump.
        int count(0);
        int limit(LOOP_COUNT_LONG);
        while (count++ < limit && mHandlerCalls < 1)
        {
            req->update(1000000);
            usleep(LOOP_SLEEP_INTERVAL);
        }
        EXPECT_LT(count, limit) << "Request executed in reasonable time";
        EXPECT_EQ(mHandlerCalls, 1) << "One handler invocation for request";

        // Okay, request a shutdown of the servicing thread
        mStatus = HttpStatus();
        handle = req->requestStopThread(handlerp);
        EXPECT_TRUE(handle != LLCORE_HTTP_HANDLE_INVALID) << "Valid handle returned for second request";

        // Run the notification pump again
        count = 0;
        limit = LOOP_COUNT_LONG;
        while (count++ < limit && mHandlerCalls < 2)
        {
            req->update(1000000);
            usleep(LOOP_SLEEP_INTERVAL);
        }
        EXPECT_LT(count, limit) << "Second request executed in reasonable time";
        EXPECT_EQ(mHandlerCalls, 2) << "Second handler invocation";

        // See that we actually shutdown the thread
        count = 0;
        limit = LOOP_COUNT_SHORT;
        while (count++ < limit && ! HttpService::isStopped())
        {
            usleep(LOOP_SLEEP_INTERVAL);
        }
        EXPECT_TRUE(HttpService::isStopped()) << "Thread actually stopped running";

        // release the request object
        delete req;
        req = NULL;

        // Shut down service
        HttpRequest::destroyService();

        EXPECT_EQ(2, mHandlerCalls) << "Two handler calls on the way out";
    }
    catch (...)
    {
        stop_thread(req);
        delete req;
        HttpRequest::destroyService();
        throw;
    }
}


TEST_F(HttpRequestTest, PutToRealService)
{
    ScopedCurlInit ready;

    std::string url_base(get_base_url());
    // std::cerr << "Base:  "  << url_base << std::endl;

    // Handler can be stack-allocated *if* there are no dangling
    // references to it after completion of this method.
    // Create before memory record as the string copy will bump numbers.
    TestHandler2 handler(this, "handler");
    LLCore::HttpHandler::ptr_t handlerp(&handler, NoOpDeletor);
    mHandlerCalls = 0;

    HttpRequest * req = NULL;
    BufferArray * body = new BufferArray;

    try
    {
        // Get singletons created
        HttpRequest::createService();

        // Start threading early so that thread memory is invariant
        // over the test.
        HttpRequest::startThread();

        // create a new ref counted object with an implicit reference
        req = new HttpRequest();

        // Issue a GET that *can* connect
        static const char * body_text("Now is the time for all good men...");
        body->append(body_text, strlen(body_text));
        mStatus = HttpStatus(200);
        HttpHandle handle = req->requestPut(HttpRequest::DEFAULT_POLICY_ID,
                                            url_base,
                                            body,
                                            HttpOptions::ptr_t(),
                                            HttpHeaders::ptr_t(),
                                            handlerp);
        EXPECT_TRUE(handle != LLCORE_HTTP_HANDLE_INVALID) << "Valid handle returned for ranged request";

        // Run the notification pump.
        int count(0);
        int limit(LOOP_COUNT_LONG);
        while (count++ < limit && mHandlerCalls < 1)
        {
            req->update(1000000);
            usleep(LOOP_SLEEP_INTERVAL);
        }
        EXPECT_LT(count, limit) << "Request executed in reasonable time";
        EXPECT_EQ(mHandlerCalls, 1) << "One handler invocation for request";

        // Okay, request a shutdown of the servicing thread
        mStatus = HttpStatus();
        handle = req->requestStopThread(handlerp);
        EXPECT_TRUE(handle != LLCORE_HTTP_HANDLE_INVALID) << "Valid handle returned for second request";

        // Run the notification pump again
        count = 0;
        limit = LOOP_COUNT_LONG;
        while (count++ < limit && mHandlerCalls < 2)
        {
            req->update(1000000);
            usleep(LOOP_SLEEP_INTERVAL);
        }
        EXPECT_LT(count, limit) << "Second request executed in reasonable time";
        EXPECT_EQ(mHandlerCalls, 2) << "Second handler invocation";

        // See that we actually shutdown the thread
        count = 0;
        limit = LOOP_COUNT_SHORT;
        while (count++ < limit && ! HttpService::isStopped())
        {
            usleep(LOOP_SLEEP_INTERVAL);
        }
        EXPECT_TRUE(HttpService::isStopped()) << "Thread actually stopped running";

        // Lose the request body
        body->release();
        body = NULL;

        // release the request object
        delete req;
        req = NULL;

        // Shut down service
        HttpRequest::destroyService();

        EXPECT_EQ(2, mHandlerCalls) << "Two handler calls on the way out";
    }
    catch (...)
    {
        if (body)
        {
            body->release();
        }
        stop_thread(req);
        delete req;
        HttpRequest::destroyService();
        throw;
    }
}

TEST_F(HttpRequestTest, PostToRealService)
{
    ScopedCurlInit ready;

    std::string url_base(get_base_url());
    // std::cerr << "Base:  "  << url_base << std::endl;

    // Handler can be stack-allocated *if* there are no dangling
    // references to it after completion of this method.
    // Create before memory record as the string copy will bump numbers.
    TestHandler2 handler(this, "handler");
    LLCore::HttpHandler::ptr_t handlerp(&handler, NoOpDeletor);
    mHandlerCalls = 0;

    HttpRequest * req = NULL;
    BufferArray * body = new BufferArray;

    try
    {
        // Get singletons created
        HttpRequest::createService();

        // Start threading early so that thread memory is invariant
        // over the test.
        HttpRequest::startThread();

        // create a new ref counted object with an implicit reference
        req = new HttpRequest();

        // Issue a GET that *can* connect
        static const char * body_text("Now is the time for all good men...");
        body->append(body_text, strlen(body_text));
        mStatus = HttpStatus(200);
        HttpHandle handle = req->requestPost(HttpRequest::DEFAULT_POLICY_ID,
                                             url_base,
                                             body,
                                             HttpOptions::ptr_t(),
                                             HttpHeaders::ptr_t(),
                                             handlerp);
        EXPECT_TRUE(handle != LLCORE_HTTP_HANDLE_INVALID) << "Valid handle returned for ranged request";

        // Run the notification pump.
        int count(0);
        int limit(LOOP_COUNT_LONG);
        while (count++ < limit && mHandlerCalls < 1)
        {
            req->update(1000000);
            usleep(LOOP_SLEEP_INTERVAL);
        }
        EXPECT_LT(count, limit) << "Request executed in reasonable time";
        EXPECT_EQ(mHandlerCalls, 1) << "One handler invocation for request";

        // Okay, request a shutdown of the servicing thread
        mStatus = HttpStatus();
        handle = req->requestStopThread(handlerp);
        EXPECT_TRUE(handle != LLCORE_HTTP_HANDLE_INVALID) << "Valid handle returned for second request";

        // Run the notification pump again
        count = 0;
        limit = LOOP_COUNT_LONG;
        while (count++ < limit && mHandlerCalls < 2)
        {
            req->update(1000000);
            usleep(LOOP_SLEEP_INTERVAL);
        }
        EXPECT_LT(count, limit) << "Second request executed in reasonable time";
        EXPECT_EQ(mHandlerCalls, 2) << "Second handler invocation";

        // See that we actually shutdown the thread
        count = 0;
        limit = LOOP_COUNT_SHORT;
        while (count++ < limit && ! HttpService::isStopped())
        {
            usleep(LOOP_SLEEP_INTERVAL);
        }
        EXPECT_TRUE(HttpService::isStopped()) << "Thread actually stopped running";

        // Lose the request body
        body->release();
        body = NULL;

        // release the request object
        delete req;
        req = NULL;

        // Shut down service
        HttpRequest::destroyService();

        EXPECT_EQ(2, mHandlerCalls) << "Two handler calls on the way out";
    }
    catch (...)
    {
        if (body)
        {
            body->release();
        }
        stop_thread(req);
        delete req;
        HttpRequest::destroyService();
        throw;
    }
}

TEST_F(HttpRequestTest, GetWithSomeTracing)
{
    ScopedCurlInit ready;

    std::string url_base(get_base_url());
    // std::cerr << "Base:  "  << url_base << std::endl;

    // Handler can be stack-allocated *if* there are no dangling
    // references to it after completion of this method.
    // Create before memory record as the string copy will bump numbers.
    TestHandler2 handler(this, "handler");
    LLCore::HttpHandler::ptr_t handlerp(&handler, NoOpDeletor);
    mHandlerCalls = 0;

    HttpRequest * req = NULL;

    try
    {
        // Get singletons created
        HttpRequest::createService();

        // Enable tracing
        HttpRequest::setStaticPolicyOption(HttpRequest::PO_TRACE, HttpRequest::DEFAULT_POLICY_ID, 2, NULL);

        // Start threading early so that thread memory is invariant
        // over the test.
        HttpRequest::startThread();

        // create a new ref counted object with an implicit reference
        req = new HttpRequest();

        // Issue a GET that *can* connect
        mStatus = HttpStatus(200);
        HttpHandle handle = req->requestGetByteRange(HttpRequest::DEFAULT_POLICY_ID,
                                                     url_base,
                                                     0,
                                                     0,
                                                     HttpOptions::ptr_t(),
                                                     HttpHeaders::ptr_t(),
                                                     handlerp);
        EXPECT_TRUE(handle != LLCORE_HTTP_HANDLE_INVALID) << "Valid handle returned for ranged request";

        // Run the notification pump.
        int count(0);
        int limit(LOOP_COUNT_LONG);
        while (count++ < limit && mHandlerCalls < 1)
        {
            req->update(1000000);
            usleep(LOOP_SLEEP_INTERVAL);
        }
        EXPECT_LT(count, limit) << "Request executed in reasonable time";
        EXPECT_EQ(mHandlerCalls, 1) << "One handler invocation for request";

        // Okay, request a shutdown of the servicing thread
        mStatus = HttpStatus();
        handle = req->requestStopThread(handlerp);
        EXPECT_TRUE(handle != LLCORE_HTTP_HANDLE_INVALID) << "Valid handle returned for second request";

        // Run the notification pump again
        count = 0;
        limit = LOOP_COUNT_LONG;
        while (count++ < limit && mHandlerCalls < 2)
        {
            req->update(1000000);
            usleep(LOOP_SLEEP_INTERVAL);
        }
        EXPECT_LT(count, limit) << "Second request executed in reasonable time";
        EXPECT_EQ(mHandlerCalls, 2) << "Second handler invocation";

        // See that we actually shutdown the thread
        count = 0;
        limit = LOOP_COUNT_SHORT;
        while (count++ < limit && ! HttpService::isStopped())
        {
            usleep(LOOP_SLEEP_INTERVAL);
        }
        EXPECT_TRUE(HttpService::isStopped()) << "Thread actually stopped running";

        // release the request object
        delete req;
        req = NULL;

        // Shut down service
        HttpRequest::destroyService();

        EXPECT_EQ(2, mHandlerCalls) << "Two handler calls on the way out";
    }
    catch (...)
    {
        stop_thread(req);
        delete req;
        HttpRequest::destroyService();
        throw;
    }
}


TEST_F(HttpRequestTest, GetWithReturnedHeaders)
{
    ScopedCurlInit ready;

    // Warmup boost::regex to pre-alloc memory for memory size tests
    boost::regex warmup("askldjflasdj;f", boost::regex::icase);
    boost::regex_match("akl;sjflajfk;ajsk", warmup);

    std::string url_base(get_base_url());
    // std::cerr << "Base:  "  << url_base << std::endl;

    // Handler can be stack-allocated *if* there are no dangling
    // references to it after completion of this method.
    // Create before memory record as the string copy will bump numbers.
    TestHandler2 handler(this, "handler");
    handler.mHeadersRequired.reserve(20);               // Avoid memory leak test failure
    LLCore::HttpHandler::ptr_t handlerp(&handler, NoOpDeletor);
    mHandlerCalls = 0;

    HttpRequest * req = NULL;
    HttpOptions::ptr_t opts;

    try
    {
        // Get singletons created
        HttpRequest::createService();

        // Enable tracing
        HttpRequest::setStaticPolicyOption(HttpRequest::PO_TRACE, HttpRequest::DEFAULT_POLICY_ID, 2, NULL);

        // Start threading early so that thread memory is invariant
        // over the test.
        HttpRequest::startThread();

        // create a new ref counted object with an implicit reference
        req = new HttpRequest();

        opts = HttpOptions::ptr_t(new HttpOptions());
        opts->setWantHeaders(true);

        // Issue a GET that succeeds
        mStatus = HttpStatus(200);
        handler.mHeadersRequired.push_back(
            regex_container_t::value_type(boost::regex("X-LL-Special", boost::regex::icase),
                                          boost::regex(".*", boost::regex::icase)));
        HttpHandle handle = req->requestGetByteRange(HttpRequest::DEFAULT_POLICY_ID,
                                                     url_base,
                                                     0,
                                                 0,
                                                     opts,
                                                     HttpHeaders::ptr_t(),
                                                     handlerp);
        EXPECT_TRUE(handle != LLCORE_HTTP_HANDLE_INVALID) << "Valid handle returned for ranged request";

        // release options
        opts.reset();

        // Run the notification pump.
        int count(0);
        int limit(LOOP_COUNT_LONG);
        while (count++ < limit && mHandlerCalls < 1)
        {
            req->update(1000000);
            usleep(LOOP_SLEEP_INTERVAL);
        }
        EXPECT_LT(count, limit) << "Request executed in reasonable time";
        EXPECT_EQ(mHandlerCalls, 1) << "One handler invocation for request";

        // Okay, request a shutdown of the servicing thread
        mStatus = HttpStatus();
        handler.mHeadersRequired.clear();
        handle = req->requestStopThread(handlerp);
        EXPECT_TRUE(handle != LLCORE_HTTP_HANDLE_INVALID) << "Valid handle returned for second request";

        // Run the notification pump again
        count = 0;
        limit = LOOP_COUNT_LONG;
        while (count++ < limit && mHandlerCalls < 2)
        {
            req->update(1000000);
            usleep(LOOP_SLEEP_INTERVAL);
        }
        EXPECT_LT(count, limit) << "Second request executed in reasonable time";
        EXPECT_EQ(mHandlerCalls, 2) << "Second handler invocation";

        // See that we actually shutdown the thread
        count = 0;
        limit = LOOP_COUNT_SHORT;
        while (count++ < limit && ! HttpService::isStopped())
        {
            usleep(LOOP_SLEEP_INTERVAL);
        }
        EXPECT_TRUE(HttpService::isStopped()) << "Thread actually stopped running";

        // release the request object
        delete req;
        req = NULL;

        // Shut down service
        HttpRequest::destroyService();

        EXPECT_EQ(2, mHandlerCalls) << "Two handler calls on the way out";
    }
    catch (...)
    {
        stop_thread(req);
        opts.reset();
        delete req;
        HttpRequest::destroyService();
        throw;
    }
}


TEST_F(HttpRequestTest, GetTimeout)
{
    ScopedCurlInit ready;

    // Handler can be stack-allocated *if* there are no dangling
    // references to it after completion of this method.
    // Create before memory record as the string copy will bump numbers.
    TestHandler2 handler(this, "handler");
    LLCore::HttpHandler::ptr_t handlerp(&handler, NoOpDeletor);
    std::string url_base(get_base_url() + "/sleep/");   // path to a 30-second sleep
    mHandlerCalls = 0;

    HttpRequest * req = NULL;
    HttpOptions::ptr_t opts;

    try
    {
        // Get singletons created
        HttpRequest::createService();

        // Start threading early so that thread memory is invariant
        // over the test.
        HttpRequest::startThread();

        // create a new ref counted object with an implicit reference
        req = new HttpRequest();

        opts = HttpOptions::ptr_t(new HttpOptions);
        opts->setRetries(0);            // Don't retry
        opts->setTimeout(2);

        // Issue a GET that sleeps
        mStatus = HttpStatus(HttpStatus::EXT_CURL_EASY, CURLE_OPERATION_TIMEDOUT);
        HttpHandle handle = req->requestGetByteRange(HttpRequest::DEFAULT_POLICY_ID,
                                                     url_base,
                                                     0,
                                                     0,
                                                     opts,
                                                     HttpHeaders::ptr_t(),
                                                     handlerp);
        EXPECT_TRUE(handle != LLCORE_HTTP_HANDLE_INVALID) << "Valid handle returned for ranged request";

        // Run the notification pump.
        int count(0);
        int limit(LOOP_COUNT_LONG);
        while (count++ < limit && mHandlerCalls < 1)
        {
            req->update(1000000);
            usleep(LOOP_SLEEP_INTERVAL);
        }
        EXPECT_LT(count, limit) << "Request executed in reasonable time";
        EXPECT_EQ(mHandlerCalls, 1) << "One handler invocation for request";

        // Okay, request a shutdown of the servicing thread
        mStatus = HttpStatus();
        handle = req->requestStopThread(handlerp);
        EXPECT_TRUE(handle != LLCORE_HTTP_HANDLE_INVALID) << "Valid handle returned for second request";

        // Run the notification pump again
        count = 0;
        limit = LOOP_COUNT_LONG;
        while (count++ < limit && mHandlerCalls < 2)
        {
            req->update(1000000);
            usleep(LOOP_SLEEP_INTERVAL);
        }
        EXPECT_LT(count, limit) << "Second request executed in reasonable time";
        EXPECT_EQ(mHandlerCalls, 2) << "Second handler invocation";

        // See that we actually shutdown the thread
        count = 0;
        limit = LOOP_COUNT_SHORT;
        while (count++ < limit && ! HttpService::isStopped())
        {
            usleep(LOOP_SLEEP_INTERVAL);
        }
        EXPECT_TRUE(HttpService::isStopped()) << "Thread actually stopped running";

        // release options
        opts.reset();

        // release the request object
        delete req;
        req = NULL;

        // Shut down service
        HttpRequest::destroyService();

        EXPECT_EQ(2, mHandlerCalls) << "Two handler calls on the way out";
    }
    catch (...)
    {
        stop_thread(req);
        opts.reset();
        delete req;
        HttpRequest::destroyService();
        throw;
    }
}

// Test retrieval of Content-Type/Content-Encoding headers
TEST_F(HttpRequestTest, GetWithContentType)
{
    ScopedCurlInit ready;

    std::string url_base(get_base_url());
    // std::cerr << "Base:  "  << url_base << std::endl;

    // Handler can be stack-allocated *if* there are no dangling
    // references to it after completion of this method.
    // Create before memory record as the string copy will bump numbers.
    TestHandler2 handler(this, "handler");
    LLCore::HttpHandler::ptr_t handlerp(&handler, NoOpDeletor);

    // Load and clear the string setting to preload std::string object
    // for memory return tests.
    handler.mCheckContentType = "application/llsd+xml";
    handler.mCheckContentType.clear();
    mHandlerCalls = 0;

    HttpRequest * req = NULL;

    try
    {
        // Get singletons created
        HttpRequest::createService();

        // Start threading early so that thread memory is invariant
        // over the test.
        HttpRequest::startThread();

        // create a new ref counted object with an implicit reference
        req = new HttpRequest();

        // Issue a GET that *can* connect
        mStatus = HttpStatus(200);
        handler.mCheckContentType = "application/llsd+xml";
        HttpHandle handle = req->requestGet(HttpRequest::DEFAULT_POLICY_ID,
                                            url_base,
                                            HttpOptions::ptr_t(),
                                            HttpHeaders::ptr_t(),
                                            handlerp);
        EXPECT_TRUE(handle != LLCORE_HTTP_HANDLE_INVALID) << "Valid handle returned for ranged request";

        // Run the notification pump.
        int count(0);
        int limit(LOOP_COUNT_LONG);
        while (count++ < limit && mHandlerCalls < 1)
        {
            req->update(1000000);
            usleep(LOOP_SLEEP_INTERVAL);
        }
        EXPECT_LT(count, limit) << "Request executed in reasonable time";
        EXPECT_EQ(mHandlerCalls, 1) << "One handler invocation for request";

        // Okay, request a shutdown of the servicing thread
        mStatus = HttpStatus();
        handler.mCheckContentType.clear();
        handle = req->requestStopThread(handlerp);
        EXPECT_TRUE(handle != LLCORE_HTTP_HANDLE_INVALID) << "Valid handle returned for second request";

        // Run the notification pump again
        count = 0;
        limit = LOOP_COUNT_LONG;
        while (count++ < limit && mHandlerCalls < 2)
        {
            req->update(1000000);
            usleep(LOOP_SLEEP_INTERVAL);
        }
        EXPECT_LT(count, limit) << "Second request executed in reasonable time";
        EXPECT_EQ(mHandlerCalls, 2) << "Second handler invocation";

        // See that we actually shutdown the thread
        count = 0;
        limit = LOOP_COUNT_SHORT;
        while (count++ < limit && ! HttpService::isStopped())
        {
            usleep(LOOP_SLEEP_INTERVAL);
        }
        EXPECT_TRUE(HttpService::isStopped()) << "Thread actually stopped running";

        // release the request object
        delete req;
        req = NULL;

        // Shut down service
        HttpRequest::destroyService();

        EXPECT_EQ(2, mHandlerCalls) << "Two handler calls on the way out";
    }
    catch (...)
    {
        stop_thread(req);
        delete req;
        HttpRequest::destroyService();
        throw;
    }
}


// Test header generation on GET requests
TEST_F(HttpRequestTest, HeaderGenerationForGet)
{
    ScopedCurlInit ready;

    // Warmup boost::regex to pre-alloc memory for memory size tests
    boost::regex warmup("askldjflasdj;f", boost::regex::icase);
    boost::regex_match("akl;sjflajfk;ajsk", warmup);

    std::string url_base(get_base_url());

    // Handler can be stack-allocated *if* there are no dangling
    // references to it after completion of this method.
    // Create before memory record as the string copy will bump numbers.
    TestHandler2 handler(this, "handler");
    LLCore::HttpHandler::ptr_t handlerp(&handler, NoOpDeletor);
    mHandlerCalls = 0;

    HttpRequest * req = NULL;
    HttpOptions::ptr_t options;
    HttpHeaders::ptr_t headers;

    try
    {
        // Get singletons created
        HttpRequest::createService();

        // Start threading early so that thread memory is invariant
        // over the test.
        HttpRequest::startThread();

        // create a new ref counted object with an implicit reference
        req = new HttpRequest();

        // options set
        options = HttpOptions::ptr_t(new HttpOptions());
        options->setWantHeaders(true);

        // Issue a GET that *can* connect
        mStatus = HttpStatus(200);
        handler.mHeadersRequired.push_back(
            regex_container_t::value_type(
                boost::regex("X-Reflect-connection", boost::regex::icase),
                boost::regex("keep-alive", boost::regex::icase)));
        handler.mHeadersRequired.push_back(
            regex_container_t::value_type(
                boost::regex("X-Reflect-accept", boost::regex::icase),
                boost::regex("\\*/\\*", boost::regex::icase)));
        handler.mHeadersRequired.push_back(
            regex_container_t::value_type(
                boost::regex("X-Reflect-accept-encoding", boost::regex::icase),
                boost::regex("((gzip|deflate),\\s*)+(gzip|deflate)", boost::regex::icase))); // close enough
        handler.mHeadersRequired.push_back(
            regex_container_t::value_type(
                boost::regex("X-Reflect-keep-alive", boost::regex::icase),
                boost::regex("\\d+", boost::regex::icase)));
        handler.mHeadersRequired.push_back(
            regex_container_t::value_type(
                boost::regex("X-Reflect-host", boost::regex::icase),
                boost::regex(".*", boost::regex::icase)));
        handler.mHeadersDisallowed.push_back(
            regex_container_t::value_type(
                boost::regex("X-Reflect-cache-control", boost::regex::icase),
                boost::regex(".*", boost::regex::icase)));
        handler.mHeadersDisallowed.push_back(
            regex_container_t::value_type(
                boost::regex("X-Reflect-pragma", boost::regex::icase),
                boost::regex(".*", boost::regex::icase)));
        handler.mHeadersDisallowed.push_back(
            regex_container_t::value_type(
                boost::regex("X-Reflect-range", boost::regex::icase),
                boost::regex(".*", boost::regex::icase)));
        handler.mHeadersDisallowed.push_back(
            regex_container_t::value_type(
                boost::regex("X-Reflect-transfer-encoding", boost::regex::icase),
                boost::regex(".*", boost::regex::icase)));
        handler.mHeadersDisallowed.push_back(
            regex_container_t::value_type(
                boost::regex("X-Reflect-referer", boost::regex::icase),
                boost::regex(".*", boost::regex::icase)));
        handler.mHeadersDisallowed.push_back(
            regex_container_t::value_type(
                boost::regex("X-Reflect-content-type", boost::regex::icase),
                boost::regex(".*", boost::regex::icase)));
        handler.mHeadersDisallowed.push_back(
            regex_container_t::value_type(
                boost::regex("X-Reflect-content-encoding", boost::regex::icase),
                boost::regex(".*", boost::regex::icase)));
        HttpHandle handle = req->requestGet(HttpRequest::DEFAULT_POLICY_ID,
                                            url_base + "reflect/",
                                            options,
                                            HttpHeaders::ptr_t(),
                                            handlerp);
        EXPECT_TRUE(handle != LLCORE_HTTP_HANDLE_INVALID) << "Valid handle returned for get request";

        // Run the notification pump.
        int count(0);
        int limit(LOOP_COUNT_LONG);
        while (count++ < limit && mHandlerCalls < 1)
        {
            req->update(1000000);
            usleep(LOOP_SLEEP_INTERVAL);
        }
        EXPECT_LT(count, limit) << "Request executed in reasonable time";
        EXPECT_EQ(mHandlerCalls, 1) << "One handler invocation for request";

        // Do a texture-style fetch
        headers = HttpHeaders::ptr_t(new HttpHeaders);
        headers->append("Accept", "image/x-j2c");

        mStatus = HttpStatus(200);
        handler.mHeadersRequired.clear();
        handler.mHeadersDisallowed.clear();
        handler.mHeadersRequired.push_back(
            regex_container_t::value_type(
                boost::regex("X-Reflect-connection", boost::regex::icase),
                boost::regex("keep-alive", boost::regex::icase)));
        handler.mHeadersRequired.push_back(
            regex_container_t::value_type(
                boost::regex("X-Reflect-accept", boost::regex::icase),
                boost::regex("image/x-j2c", boost::regex::icase)));
        handler.mHeadersRequired.push_back(
            regex_container_t::value_type(
                boost::regex("X-Reflect-accept-encoding", boost::regex::icase),
                boost::regex("((gzip|deflate),\\s*)+(gzip|deflate)", boost::regex::icase))); // close enough
        handler.mHeadersRequired.push_back(
            regex_container_t::value_type(
                boost::regex("X-Reflect-keep-alive", boost::regex::icase),
                boost::regex("\\d+", boost::regex::icase)));
        handler.mHeadersRequired.push_back(
            regex_container_t::value_type(
                boost::regex("X-Reflect-host", boost::regex::icase),
                boost::regex(".*", boost::regex::icase)));
        handler.mHeadersRequired.push_back(
            regex_container_t::value_type(
                boost::regex("\\W*X-Reflect-range", boost::regex::icase),
                boost::regex(".*", boost::regex::icase)));

        handler.mHeadersDisallowed.push_back(
            regex_container_t::value_type(
                boost::regex("X-Reflect-cache-control", boost::regex::icase),
                boost::regex(".*", boost::regex::icase)));
        handler.mHeadersDisallowed.push_back(
            regex_container_t::value_type(
                boost::regex("X-Reflect-pragma", boost::regex::icase),
                boost::regex(".*", boost::regex::icase)));
        handler.mHeadersDisallowed.push_back(
            regex_container_t::value_type(
                boost::regex("X-Reflect-transfer-encoding", boost::regex::icase),
                boost::regex(".*", boost::regex::icase)));
        handler.mHeadersDisallowed.push_back(
            regex_container_t::value_type(
                boost::regex("X-Reflect-referer", boost::regex::icase),
                boost::regex(".*", boost::regex::icase)));
        handler.mHeadersDisallowed.push_back(
            regex_container_t::value_type(
                boost::regex("X-Reflect-content-type", boost::regex::icase),
                boost::regex(".*", boost::regex::icase)));
        handler.mHeadersDisallowed.push_back(
            regex_container_t::value_type(
                boost::regex("X-Reflect-content-encoding", boost::regex::icase),
                boost::regex(".*", boost::regex::icase)));
        handle = req->requestGetByteRange(HttpRequest::DEFAULT_POLICY_ID,
                                          url_base + "reflect/",
                                          0,
                                          47,
                                          options,
                                          headers,
                                          handlerp);
        EXPECT_TRUE(handle != LLCORE_HTTP_HANDLE_INVALID) << "Valid handle returned for ranged request";

        // Run the notification pump.
        count = 0;
        limit = LOOP_COUNT_LONG;
        while (count++ < limit && mHandlerCalls < 2)
        {
            req->update(1000000);
            usleep(LOOP_SLEEP_INTERVAL);
        }
        EXPECT_LT(count, limit) << "Request executed in reasonable time";
        EXPECT_EQ(mHandlerCalls, 2) << "One handler invocation for request";


        // Okay, request a shutdown of the servicing thread
        mStatus = HttpStatus();
        handler.mHeadersRequired.clear();
        handler.mHeadersDisallowed.clear();
        handle = req->requestStopThread(handlerp);
        EXPECT_TRUE(handle != LLCORE_HTTP_HANDLE_INVALID) << "Valid handle returned for second request";

        // Run the notification pump again
        count = 0;
        limit = LOOP_COUNT_LONG;
        while (count++ < limit && mHandlerCalls < 3)
        {
            req->update(1000000);
            usleep(LOOP_SLEEP_INTERVAL);
        }
        EXPECT_LT(count, limit) << "Second request executed in reasonable time";
        EXPECT_EQ(mHandlerCalls, 3) << "Second handler invocation";

        // See that we actually shutdown the thread
        count = 0;
        limit = LOOP_COUNT_SHORT;
        while (count++ < limit && ! HttpService::isStopped())
        {
            usleep(LOOP_SLEEP_INTERVAL);
        }
        EXPECT_TRUE(HttpService::isStopped()) << "Thread actually stopped running";

        // release options & headers
        options.reset();
        headers.reset();

        // release the request object
        delete req;
        req = NULL;

        // Shut down service
        HttpRequest::destroyService();
    }
    catch (...)
    {
        stop_thread(req);
        options.reset();
        headers.reset();

        delete req;
        HttpRequest::destroyService();
        throw;
    }
}


// Test header generation on POST requests
TEST_F(HttpRequestTest, HeaderGenerationForPost)
{
    ScopedCurlInit ready;

    // Warmup boost::regex to pre-alloc memory for memory size tests
    boost::regex warmup("askldjflasdj;f", boost::regex::icase);
    boost::regex_match("akl;sjflajfk;ajsk", warmup);

    std::string url_base(get_base_url());

    // Handler can be stack-allocated *if* there are no dangling
    // references to it after completion of this method.
    // Create before memory record as the string copy will bump numbers.
    TestHandler2 handler(this, "handler");
    LLCore::HttpHandler::ptr_t handlerp(&handler, NoOpDeletor);
    mHandlerCalls = 0;

    HttpRequest * req = NULL;
    HttpOptions::ptr_t options;
    HttpHeaders::ptr_t headers;
    BufferArray * ba = NULL;

    try
    {
        // Get singletons created
        HttpRequest::createService();

        // Start threading early so that thread memory is invariant
        // over the test.
        HttpRequest::startThread();

        // create a new ref counted object with an implicit reference
        req = new HttpRequest();

        // options set
        options = HttpOptions::ptr_t(new HttpOptions());
        options->setWantHeaders(true);

        // And a buffer array
        const char * msg("It was the best of times, it was the worst of times.");
        ba = new BufferArray;
        ba->append(msg, strlen(msg));

        // Issue a default POST
        mStatus = HttpStatus(200);
        handler.mHeadersRequired.push_back(
            regex_container_t::value_type(
                boost::regex("X-Reflect-connection", boost::regex::icase),
                boost::regex("keep-alive", boost::regex::icase)));
        handler.mHeadersRequired.push_back(
            regex_container_t::value_type(
                boost::regex("X-Reflect-accept", boost::regex::icase),
                boost::regex("\\*/\\*", boost::regex::icase)));
        handler.mHeadersRequired.push_back(
            regex_container_t::value_type(
                boost::regex("X-Reflect-accept-encoding", boost::regex::icase),
                boost::regex("((gzip|deflate),\\s*)+(gzip|deflate)", boost::regex::icase))); // close enough
        handler.mHeadersRequired.push_back(
            regex_container_t::value_type(
                boost::regex("X-Reflect-keep-alive", boost::regex::icase),
                boost::regex("\\d+", boost::regex::icase)));
        handler.mHeadersRequired.push_back(
            regex_container_t::value_type(
                boost::regex("X-Reflect-host", boost::regex::icase),
                boost::regex(".*", boost::regex::icase)));
        handler.mHeadersRequired.push_back(
            regex_container_t::value_type(
                boost::regex("X-Reflect-content-length", boost::regex::icase),
                boost::regex("\\d+", boost::regex::icase)));
        handler.mHeadersRequired.push_back(
            regex_container_t::value_type(
                boost::regex("X-Reflect-content-type", boost::regex::icase),
                boost::regex("application/x-www-form-urlencoded", boost::regex::icase)));

        handler.mHeadersDisallowed.push_back(
            regex_container_t::value_type(
                boost::regex("X-Reflect-cache-control", boost::regex::icase),
                boost::regex(".*", boost::regex::icase)));
        handler.mHeadersDisallowed.push_back(
            regex_container_t::value_type(
                boost::regex("X-Reflect-pragma", boost::regex::icase),
                boost::regex(".*", boost::regex::icase)));
        handler.mHeadersDisallowed.push_back(
            regex_container_t::value_type(
                boost::regex("X-Reflect-range", boost::regex::icase),
                boost::regex(".*", boost::regex::icase)));
        handler.mHeadersDisallowed.push_back(
            regex_container_t::value_type(
                boost::regex("X-Reflect-referer", boost::regex::icase),
                boost::regex(".*", boost::regex::icase)));
        handler.mHeadersDisallowed.push_back(
            regex_container_t::value_type(
                boost::regex("X-Reflect-content-encoding", boost::regex::icase),
                boost::regex(".*", boost::regex::icase)));
        handler.mHeadersDisallowed.push_back(
            regex_container_t::value_type(
                boost::regex("X-Reflect-expect", boost::regex::icase),
                boost::regex(".*", boost::regex::icase)));
        handler.mHeadersDisallowed.push_back(
            regex_container_t::value_type(
                boost::regex("X-Reflect-transfer_encoding", boost::regex::icase),
                boost::regex(".*chunked.*", boost::regex::icase)));
        HttpHandle handle = req->requestPost(HttpRequest::DEFAULT_POLICY_ID,
                                             url_base + "reflect/",
                                             ba,
                                             options,
                                             HttpHeaders::ptr_t(),
                                             handlerp);
        EXPECT_TRUE(handle != LLCORE_HTTP_HANDLE_INVALID) << "Valid handle returned for get request";
        ba->release();
        ba = NULL;

        // Run the notification pump.
        int count(0);
        int limit(LOOP_COUNT_LONG);
        while (count++ < limit && mHandlerCalls < 1)
        {
            req->update(1000000);
            usleep(LOOP_SLEEP_INTERVAL);
        }
        EXPECT_LT(count, limit) << "Request executed in reasonable time";
        EXPECT_EQ(mHandlerCalls, 1) << "One handler invocation for request";


        // Okay, request a shutdown of the servicing thread
        mStatus = HttpStatus();
        handler.mHeadersRequired.clear();
        handler.mHeadersDisallowed.clear();
        handle = req->requestStopThread(handlerp);
        EXPECT_TRUE(handle != LLCORE_HTTP_HANDLE_INVALID) << "Valid handle returned for second request";

        // Run the notification pump again
        count = 0;
        limit = LOOP_COUNT_LONG;
        while (count++ < limit && mHandlerCalls < 2)
        {
            req->update(1000000);
            usleep(LOOP_SLEEP_INTERVAL);
        }
        EXPECT_LT(count, limit) << "Second request executed in reasonable time";
        EXPECT_EQ(mHandlerCalls, 2) << "Second handler invocation";

        // See that we actually shutdown the thread
        count = 0;
        limit = LOOP_COUNT_SHORT;
        while (count++ < limit && ! HttpService::isStopped())
        {
            usleep(LOOP_SLEEP_INTERVAL);
        }
        EXPECT_TRUE(HttpService::isStopped()) << "Thread actually stopped running";

        // release options & headers
        options.reset();
        headers.reset();

        // release the request object
        delete req;
        req = NULL;

        // Shut down service
        HttpRequest::destroyService();
    }
    catch (...)
    {
        stop_thread(req);
        if (ba)
        {
            ba->release();
            ba = NULL;
        }
        options.reset();
        headers.reset();

        delete req;
        HttpRequest::destroyService();
        throw;
    }
}


// Test header generation on PUT requests
TEST_F(HttpRequestTest, HeaderGenerationForPut)
{
    ScopedCurlInit ready;

    // Warmup boost::regex to pre-alloc memory for memory size tests
    boost::regex warmup("askldjflasdj;f", boost::regex::icase);
    boost::regex_match("akl;sjflajfk;ajsk", warmup);

    std::string url_base(get_base_url());

    // Handler can be stack-allocated *if* there are no dangling
    // references to it after completion of this method.
    // Create before memory record as the string copy will bump numbers.
    TestHandler2 handler(this, "handler");
    LLCore::HttpHandler::ptr_t handlerp(&handler, NoOpDeletor);
    mHandlerCalls = 0;

    HttpRequest * req = NULL;
    HttpOptions::ptr_t options;
    HttpHeaders::ptr_t headers;
    BufferArray * ba = NULL;

    try
    {
        // Get singletons created
        HttpRequest::createService();

        // Start threading early so that thread memory is invariant
        // over the test.
        HttpRequest::startThread();

        // create a new ref counted object with an implicit reference
        req = new HttpRequest();

        // options set
        options = HttpOptions::ptr_t(new HttpOptions());
        options->setWantHeaders(true);

        // And a buffer array
        const char * msg("It was the best of times, it was the worst of times.");
        ba = new BufferArray;
        ba->append(msg, strlen(msg));

        // Issue a default PUT
        mStatus = HttpStatus(200);
        handler.mHeadersRequired.push_back(
            regex_container_t::value_type(
                boost::regex("X-Reflect-connection", boost::regex::icase),
                boost::regex("keep-alive", boost::regex::icase)));
        handler.mHeadersRequired.push_back(
            regex_container_t::value_type(
                boost::regex("X-Reflect-accept", boost::regex::icase),
                boost::regex("\\*/\\*", boost::regex::icase)));
        handler.mHeadersRequired.push_back(
            regex_container_t::value_type(
                boost::regex("X-Reflect-accept-encoding", boost::regex::icase),
                boost::regex("((gzip|deflate),\\s*)+(gzip|deflate)", boost::regex::icase))); // close enough
        handler.mHeadersRequired.push_back(
            regex_container_t::value_type(
                boost::regex("X-Reflect-keep-alive", boost::regex::icase),
                boost::regex("\\d+", boost::regex::icase)));
        handler.mHeadersRequired.push_back(
            regex_container_t::value_type(
                boost::regex("X-Reflect-host", boost::regex::icase),
                boost::regex(".*", boost::regex::icase)));
        handler.mHeadersRequired.push_back(
            regex_container_t::value_type(
                boost::regex("X-Reflect-content-length", boost::regex::icase),
                boost::regex("\\d+", boost::regex::icase)));

        handler.mHeadersDisallowed.push_back(
            regex_container_t::value_type(
                boost::regex("X-Reflect-cache-control", boost::regex::icase),
                boost::regex(".*", boost::regex::icase)));
        handler.mHeadersDisallowed.push_back(
            regex_container_t::value_type(
                boost::regex("X-Reflect-pragma", boost::regex::icase),
                boost::regex(".*", boost::regex::icase)));
        handler.mHeadersDisallowed.push_back(
            regex_container_t::value_type(
                boost::regex("X-Reflect-range", boost::regex::icase),
                boost::regex(".*", boost::regex::icase)));
        handler.mHeadersDisallowed.push_back(
            regex_container_t::value_type(
                boost::regex("X-Reflect-referer", boost::regex::icase),
                boost::regex(".*", boost::regex::icase)));
        handler.mHeadersDisallowed.push_back(
            regex_container_t::value_type(
                boost::regex("X-Reflect-content-encoding", boost::regex::icase),
                boost::regex(".*", boost::regex::icase)));
        handler.mHeadersDisallowed.push_back(
            regex_container_t::value_type(
                boost::regex("X-Reflect-expect", boost::regex::icase),
                boost::regex(".*", boost::regex::icase)));
        handler.mHeadersDisallowed.push_back(
            regex_container_t::value_type(
                boost::regex("X-Reflect-transfer-encoding", boost::regex::icase),
                boost::regex(".*chunked.*", boost::regex::icase)));
        handler.mHeadersDisallowed.push_back(
            regex_container_t::value_type(
                boost::regex("X-Reflect-content-type", boost::regex::icase),
                boost::regex(".*", boost::regex::icase)));

        HttpHandle handle = req->requestPut(HttpRequest::DEFAULT_POLICY_ID,
                                            url_base + "reflect/",
                                            ba,
                                            options,
                                            HttpHeaders::ptr_t(),
                                            handlerp);
        EXPECT_TRUE(handle != LLCORE_HTTP_HANDLE_INVALID) << "Valid handle returned for get request";
        ba->release();
        ba = NULL;

        // Run the notification pump.
        int count(0);
        int limit(LOOP_COUNT_LONG);
        while (count++ < limit && mHandlerCalls < 1)
        {
            req->update(1000000);
            usleep(LOOP_SLEEP_INTERVAL);
        }
        EXPECT_LT(count, limit) << "Request executed in reasonable time";
        EXPECT_EQ(mHandlerCalls, 1) << "One handler invocation for request";


        // Okay, request a shutdown of the servicing thread
        mStatus = HttpStatus();
        handler.mHeadersRequired.clear();
        handler.mHeadersDisallowed.clear();
        handle = req->requestStopThread(handlerp);
        EXPECT_TRUE(handle != LLCORE_HTTP_HANDLE_INVALID) << "Valid handle returned for second request";

        // Run the notification pump again
        count = 0;
        limit = LOOP_COUNT_LONG;
        while (count++ < limit && mHandlerCalls < 2)
        {
            req->update(1000000);
            usleep(LOOP_SLEEP_INTERVAL);
        }
        EXPECT_LT(count, limit) << "Second request executed in reasonable time";
        EXPECT_EQ(mHandlerCalls, 2) << "Second handler invocation";

        // See that we actually shutdown the thread
        count = 0;
        limit = LOOP_COUNT_SHORT;
        while (count++ < limit && ! HttpService::isStopped())
        {
            usleep(LOOP_SLEEP_INTERVAL);
        }
        EXPECT_TRUE(HttpService::isStopped()) << "Thread actually stopped running";

        // release options & headers
        options.reset();
        headers.reset();

        // release the request object
        delete req;
        req = NULL;

        // Shut down service
        HttpRequest::destroyService();
    }
    catch (...)
    {
        stop_thread(req);
        if (ba)
        {
            ba->release();
            ba = NULL;
        }
        options.reset();
        headers.reset();

        delete req;
        HttpRequest::destroyService();
        throw;
    }
}


// Test header generation on GET requests with overrides
TEST_F(HttpRequestTest, HeaderGenerationForGetWithHeaderOverrides)
{
    // It appears that HttpRequest is fully capable of sending duplicate header values in violation of
    // this test's expectations. Something needs to budge: is sending duplicate header values desired?
    //
    // Test server /reflect/ response headers (mirrored from request)
    //
    // X-Reflect-content-type: text/plain
    // X-Reflect-content-type: text/html
    // X-Reflect-content-type: application/llsd+xml
    //
    GTEST_SKIP() << "FIXME: Bad assertions or broken functionality.";

    ScopedCurlInit ready;

    // Warmup boost::regex to pre-alloc memory for memory size tests
    boost::regex warmup("askldjflasdj;f", boost::regex::icase);
    boost::regex_match("akl;sjflajfk;ajsk", warmup);

    std::string url_base(get_base_url());

    // Handler can be stack-allocated *if* there are no dangling
    // references to it after completion of this method.
    // Create before memory record as the string copy will bump numbers.
    TestHandler2 handler(this, "handler");
    LLCore::HttpHandler::ptr_t handlerp(&handler, NoOpDeletor);
    mHandlerCalls = 0;

    HttpRequest * req = NULL;
    HttpOptions::ptr_t options;
    HttpHeaders::ptr_t headers;

    try
    {
        // Get singletons created
        HttpRequest::createService();

        // Start threading early so that thread memory is invariant
        // over the test.
        HttpRequest::startThread();

        // create a new ref counted object with an implicit reference
        req = new HttpRequest();

        // options set
        options = HttpOptions::ptr_t(new HttpOptions());
        options->setWantHeaders(true);

        // headers
        headers = HttpHeaders::ptr_t(new HttpHeaders);
        headers->append("Keep-Alive", "120");
        headers->append("Accept-encoding", "deflate");
        headers->append("Accept", "text/plain");

        // Issue a GET with modified headers
        mStatus = HttpStatus(200);
        handler.mHeadersRequired.push_back(
            regex_container_t::value_type(
                boost::regex("X-Reflect-connection", boost::regex::icase),
                boost::regex("keep-alive", boost::regex::icase)));
        handler.mHeadersRequired.push_back(
            regex_container_t::value_type(
                boost::regex("X-Reflect-accept", boost::regex::icase),
                boost::regex("text/plain", boost::regex::icase)));
        handler.mHeadersRequired.push_back(
            regex_container_t::value_type(
                boost::regex("X-Reflect-accept-encoding", boost::regex::icase),
                boost::regex("deflate", boost::regex::icase))); // close enough
        handler.mHeadersRequired.push_back(
            regex_container_t::value_type(
                boost::regex("X-Reflect-keep-alive", boost::regex::icase),
                boost::regex("120", boost::regex::icase)));
        handler.mHeadersRequired.push_back(
            regex_container_t::value_type(
                boost::regex("X-Reflect-host", boost::regex::icase),
                boost::regex(".*", boost::regex::icase)));

        handler.mHeadersDisallowed.push_back(
            regex_container_t::value_type(
                boost::regex("X-Reflect-accept-encoding", boost::regex::icase),
                boost::regex("((gzip|deflate),\\s*)+(gzip|deflate)", boost::regex::icase))); // close enough
        handler.mHeadersDisallowed.push_back(
            regex_container_t::value_type(
                boost::regex("X-Reflect-keep-alive", boost::regex::icase),
                boost::regex("300", boost::regex::icase)));
        handler.mHeadersDisallowed.push_back(
            regex_container_t::value_type(
                boost::regex("X-Reflect-accept", boost::regex::icase),
                boost::regex("\\*/\\*", boost::regex::icase)));
        handler.mHeadersDisallowed.push_back(
            regex_container_t::value_type(
                boost::regex("X-Reflect-cache-control", boost::regex::icase),
                boost::regex(".*", boost::regex::icase)));
        handler.mHeadersDisallowed.push_back(
            regex_container_t::value_type(
                boost::regex("X-Reflect-pragma", boost::regex::icase),
                boost::regex(".*", boost::regex::icase)));
        handler.mHeadersDisallowed.push_back(
            regex_container_t::value_type(
                boost::regex("X-Reflect-range", boost::regex::icase),
                boost::regex(".*", boost::regex::icase)));
        handler.mHeadersDisallowed.push_back(
            regex_container_t::value_type(
                boost::regex("X-Reflect-transfer-encoding", boost::regex::icase),
                boost::regex(".*", boost::regex::icase)));
        handler.mHeadersDisallowed.push_back(
            regex_container_t::value_type(
                boost::regex("X-Reflect-referer", boost::regex::icase),
                boost::regex(".*", boost::regex::icase)));
        handler.mHeadersDisallowed.push_back(
            regex_container_t::value_type(
                boost::regex("X-Reflect-content-type", boost::regex::icase),
                boost::regex(".*", boost::regex::icase)));
        handler.mHeadersDisallowed.push_back(
            regex_container_t::value_type(
                boost::regex("X-Reflect-content-encoding", boost::regex::icase),
                boost::regex(".*", boost::regex::icase)));
        HttpHandle handle = req->requestGet(HttpRequest::DEFAULT_POLICY_ID,
                                            url_base + "reflect/",
                                            options,
                                            headers,
                                            handlerp);
        EXPECT_TRUE(handle != LLCORE_HTTP_HANDLE_INVALID) << "Valid handle returned for get request";

        // Run the notification pump.
        int count(0);
        int limit(LOOP_COUNT_LONG);
        while (count++ < limit && mHandlerCalls < 1)
        {
            req->update(1000000);
            usleep(LOOP_SLEEP_INTERVAL);
        }
        EXPECT_LT(count, limit) << "Request executed in reasonable time";
        EXPECT_EQ(mHandlerCalls, 1) << "One handler invocation for request";

        // Okay, request a shutdown of the servicing thread
        mStatus = HttpStatus();
        handler.mHeadersRequired.clear();
        handler.mHeadersDisallowed.clear();
        handle = req->requestStopThread(handlerp);
        EXPECT_TRUE(handle != LLCORE_HTTP_HANDLE_INVALID) << "Valid handle returned for second request";

        // Run the notification pump again
        count = 0;
        limit = LOOP_COUNT_LONG;
        while (count++ < limit && mHandlerCalls < 2)
        {
            req->update(1000000);
            usleep(LOOP_SLEEP_INTERVAL);
        }
        EXPECT_LT(count, limit) << "Second request executed in reasonable time";
        EXPECT_EQ(mHandlerCalls, 2) << "Second handler invocation";

        // See that we actually shutdown the thread
        count = 0;
        limit = LOOP_COUNT_SHORT;
        while (count++ < limit && ! HttpService::isStopped())
        {
            usleep(LOOP_SLEEP_INTERVAL);
        }
        EXPECT_TRUE(HttpService::isStopped()) << "Thread actually stopped running";

        // release options & headers
        options.reset();
        headers.reset();

        // release the request object
        delete req;
        req = NULL;

        // Shut down service
        HttpRequest::destroyService();
    }
    catch (...)
    {
        stop_thread(req);
        options.reset();
        headers.reset();

        delete req;
        HttpRequest::destroyService();
        throw;
    }
}


// Test header generation on POST requests with overrides
TEST_F(HttpRequestTest, HeaderGenerationForPostWithHeaderOverrides)
{
    // It appears that HttpRequest is fully capable of sending duplicate header values in violation of
    // this test's expectations. Something needs to budge: is sending duplicate header values desired?
    //
    // Test server /reflect/ response headers (mirrored from request)
    //
    // X-Reflect-content-type: text/plain
    // X-Reflect-content-type: text/html
    // X-Reflect-content-type: application/llsd+xml
    //
    GTEST_SKIP() << "FIXME: Bad assertions or broken functionality.";

    ScopedCurlInit ready;

    // Warmup boost::regex to pre-alloc memory for memory size tests
    boost::regex warmup("askldjflasdj;f", boost::regex::icase);
    boost::regex_match("akl;sjflajfk;ajsk", warmup);

    std::string url_base(get_base_url());

    // Handler can be stack-allocated *if* there are no dangling
    // references to it after completion of this method.
    // Create before memory record as the string copy will bump numbers.
    TestHandler2 handler(this, "handler");
    LLCore::HttpHandler::ptr_t handlerp(&handler, NoOpDeletor);
    mHandlerCalls = 0;

    HttpRequest * req = NULL;
    HttpOptions::ptr_t options;
    HttpHeaders::ptr_t headers;
    BufferArray * ba = NULL;

    try
    {

        // Get singletons created
        HttpRequest::createService();

        // Start threading early so that thread memory is invariant
        // over the test.
        HttpRequest::startThread();

        // create a new ref counted object with an implicit reference
        req = new HttpRequest();

        // options set
        options = HttpOptions::ptr_t(new HttpOptions());
        options->setWantHeaders(true);

        // headers
        headers = HttpHeaders::ptr_t(new HttpHeaders());
        headers->append("keep-Alive", "120");
        headers->append("Accept", "text/html");
        headers->append("content-type", "application/llsd+xml");
        headers->append("cache-control", "no-store");

        // And a buffer array
        const char * msg("<xml><llsd><string>It was the best of times, it was the worst of times.</string></llsd></xml>");
        ba = new BufferArray;
        ba->append(msg, strlen(msg));

        // Issue a default POST
        mStatus = HttpStatus(200);
        handler.mHeadersRequired.push_back(
            regex_container_t::value_type(
                boost::regex("X-Reflect-connection", boost::regex::icase),
                boost::regex("keep-alive", boost::regex::icase)));
        handler.mHeadersRequired.push_back(
            regex_container_t::value_type(
                boost::regex("X-Reflect-accept", boost::regex::icase),
                boost::regex("text/html", boost::regex::icase)));
        handler.mHeadersRequired.push_back(
            regex_container_t::value_type(
                boost::regex("X-Reflect-accept-encoding", boost::regex::icase),
                boost::regex("((gzip|deflate),\\s*)+(gzip|deflate)", boost::regex::icase))); // close enough
        handler.mHeadersRequired.push_back(
            regex_container_t::value_type(
                boost::regex("X-Reflect-keep-alive", boost::regex::icase),
                boost::regex("120", boost::regex::icase)));
        handler.mHeadersRequired.push_back(
            regex_container_t::value_type(
                boost::regex("X-Reflect-host", boost::regex::icase),
                boost::regex(".*", boost::regex::icase)));
        handler.mHeadersRequired.push_back(
            regex_container_t::value_type(
                boost::regex("X-Reflect-content-length", boost::regex::icase),
                boost::regex("\\d+", boost::regex::icase)));
        handler.mHeadersRequired.push_back(
            regex_container_t::value_type(
                boost::regex("X-Reflect-content-type", boost::regex::icase),
                boost::regex("application/llsd\\+xml", boost::regex::icase)));
        handler.mHeadersRequired.push_back(
            regex_container_t::value_type(
                boost::regex("X-Reflect-cache-control", boost::regex::icase),
                boost::regex("no-store", boost::regex::icase)));

        handler.mHeadersDisallowed.push_back(
            regex_container_t::value_type(
                boost::regex("X-Reflect-content-type", boost::regex::icase),
                boost::regex("application/x-www-form-urlencoded", boost::regex::icase)));
        handler.mHeadersDisallowed.push_back(
            regex_container_t::value_type(
                boost::regex("X-Reflect-accept", boost::regex::icase),
                boost::regex("\\*/\\*", boost::regex::icase)));
        handler.mHeadersDisallowed.push_back(
            regex_container_t::value_type(
                boost::regex("X-Reflect-keep-alive", boost::regex::icase),
                boost::regex("300", boost::regex::icase)));
        handler.mHeadersDisallowed.push_back(
            regex_container_t::value_type(
                boost::regex("X-Reflect-pragma", boost::regex::icase),
                boost::regex(".*", boost::regex::icase)));
        handler.mHeadersDisallowed.push_back(
            regex_container_t::value_type(
                boost::regex("X-Reflect-range", boost::regex::icase),
                boost::regex(".*", boost::regex::icase)));
        handler.mHeadersDisallowed.push_back(
            regex_container_t::value_type(
                boost::regex("X-Reflect-referer", boost::regex::icase),
                boost::regex(".*", boost::regex::icase)));
        handler.mHeadersDisallowed.push_back(
            regex_container_t::value_type(
                boost::regex("X-Reflect-content-encoding", boost::regex::icase),
                boost::regex(".*", boost::regex::icase)));
        handler.mHeadersDisallowed.push_back(
            regex_container_t::value_type(
                boost::regex("X-Reflect-expect", boost::regex::icase),
                boost::regex(".*", boost::regex::icase)));
        handler.mHeadersDisallowed.push_back(
            regex_container_t::value_type(
                boost::regex("X-Reflect-transfer-encoding", boost::regex::icase),
                boost::regex(".*", boost::regex::icase)));

        HttpHandle handle = req->requestPost(HttpRequest::DEFAULT_POLICY_ID,
                                             url_base + "reflect/",
                                             ba,
                                             options,
                                             headers,
                                             handlerp);
        EXPECT_TRUE(handle != LLCORE_HTTP_HANDLE_INVALID) << "Valid handle returned for get request";
        ba->release();
        ba = NULL;

        // Run the notification pump.
        int count(0);
        int limit(LOOP_COUNT_LONG);
        while (count++ < limit && mHandlerCalls < 1)
        {
            req->update(1000000);
            usleep(LOOP_SLEEP_INTERVAL);
        }
        EXPECT_LT(count, limit) << "Request executed in reasonable time";
        EXPECT_EQ(mHandlerCalls, 1) << "One handler invocation for request";


        // Okay, request a shutdown of the servicing thread
        mStatus = HttpStatus();
        handler.mHeadersRequired.clear();
        handler.mHeadersDisallowed.clear();
        handle = req->requestStopThread(handlerp);
        EXPECT_TRUE(handle != LLCORE_HTTP_HANDLE_INVALID) << "Valid handle returned for second request";

        // Run the notification pump again
        count = 0;
        limit = LOOP_COUNT_LONG;
        while (count++ < limit && mHandlerCalls < 2)
        {
            req->update(1000000);
            usleep(LOOP_SLEEP_INTERVAL);
        }
        EXPECT_LT(count, limit) << "Second request executed in reasonable time";
        EXPECT_EQ(mHandlerCalls, 2) << "Second handler invocation";

        // See that we actually shutdown the thread
        count = 0;
        limit = LOOP_COUNT_SHORT;
        while (count++ < limit && ! HttpService::isStopped())
        {
            usleep(LOOP_SLEEP_INTERVAL);
        }
        EXPECT_TRUE(HttpService::isStopped()) << "Thread actually stopped running";

        // release options & headers
        options.reset();
        headers.reset();

        // release the request object
        delete req;
        req = NULL;

        // Shut down service
        HttpRequest::destroyService();
    }
    catch (...)
    {
        stop_thread(req);
        if (ba)
        {
            ba->release();
            ba = NULL;
        }
        options.reset();
        headers.reset();
        delete req;
        HttpRequest::destroyService();
        throw;
    }
}


// Test header generation on PUT requests with overrides
TEST_F(HttpRequestTest, HeaderGenerationForPutWithHeaderOverrides)
{
    // It appears that HttpRequest is fully capable of sending duplicate header values in violation of
    // this test's expectations. Something needs to budge: is sending duplicate header values desired?
    //
    // Test server /reflect/ response headers (mirrored from request)
    //
    // X-Reflect-content-type: text/plain
    // X-Reflect-content-type: text/html
    // X-Reflect-content-type: application/llsd+xml
    //
    GTEST_SKIP() << "FIXME: Bad assertions or broken functionality.";

    ScopedCurlInit ready;

    // Warmup boost::regex to pre-alloc memory for memory size tests
    boost::regex warmup("askldjflasdj;f", boost::regex::icase);
    boost::regex_match("akl;sjflajfk;ajsk", warmup);

    std::string url_base(get_base_url());

    // Handler can be stack-allocated *if* there are no dangling
    // references to it after completion of this method.
    // Create before memory record as the string copy will bump numbers.
    TestHandler2 handler(this, "handler");
    LLCore::HttpHandler::ptr_t handlerp(&handler, NoOpDeletor);
    mHandlerCalls = 0;

    HttpRequest * req = NULL;
    HttpOptions::ptr_t options;
    HttpHeaders::ptr_t headers;
    BufferArray * ba = NULL;

    try
    {
        // Get singletons created
        HttpRequest::createService();

        // Start threading early so that thread memory is invariant
        // over the test.
        HttpRequest::startThread();

        // create a new ref counted object with an implicit reference
        req = new HttpRequest();

        // options set
        options = HttpOptions::ptr_t(new HttpOptions());
        options->setWantHeaders(true);

        // headers
        headers = HttpHeaders::ptr_t(new HttpHeaders);
        headers->append("content-type", "text/plain");
        headers->append("content-type", "text/html");
        headers->append("content-type", "application/llsd+xml");

        // And a buffer array
        const char * msg("<xml><llsd><string>It was the best of times, it was the worst of times.</string></llsd></xml>");
        ba = new BufferArray;
        ba->append(msg, strlen(msg));

        // Issue a default PUT
        mStatus = HttpStatus(200);
        handler.mHeadersRequired.push_back(
            regex_container_t::value_type(
                boost::regex("X-Reflect-connection", boost::regex::icase),
                boost::regex("keep-alive", boost::regex::icase)));
        handler.mHeadersRequired.push_back(
            regex_container_t::value_type(
                boost::regex("X-Reflect-accept", boost::regex::icase),
                boost::regex("\\*/\\*", boost::regex::icase)));
        handler.mHeadersRequired.push_back(
            regex_container_t::value_type(
                boost::regex("X-Reflect-accept-encoding", boost::regex::icase),
                boost::regex("((gzip|deflate),\\s*)+(gzip|deflate)", boost::regex::icase))); // close enough
        handler.mHeadersRequired.push_back(
            regex_container_t::value_type(
                boost::regex("X-Reflect-keep-alive", boost::regex::icase),
                boost::regex("\\d+", boost::regex::icase)));
        handler.mHeadersRequired.push_back(
            regex_container_t::value_type(
                boost::regex("X-Reflect-host", boost::regex::icase),
                boost::regex(".*", boost::regex::icase)));
        handler.mHeadersRequired.push_back(
            regex_container_t::value_type(
                boost::regex("X-Reflect-content-length", boost::regex::icase),
                boost::regex("\\d+", boost::regex::icase)));
        handler.mHeadersRequired.push_back(
            regex_container_t::value_type(
                boost::regex("X-Reflect-content-type", boost::regex::icase),
                boost::regex("application/llsd\\+xml", boost::regex::icase)));

        handler.mHeadersDisallowed.push_back(
            regex_container_t::value_type(
                boost::regex("X-Reflect-cache-control", boost::regex::icase),
                boost::regex(".*", boost::regex::icase)));
        handler.mHeadersDisallowed.push_back(
            regex_container_t::value_type(
                boost::regex("X-Reflect-pragma", boost::regex::icase),
                boost::regex(".*", boost::regex::icase)));
        handler.mHeadersDisallowed.push_back(
            regex_container_t::value_type(
                boost::regex("X-Reflect-range", boost::regex::icase),
                boost::regex(".*", boost::regex::icase)));
        handler.mHeadersDisallowed.push_back(
            regex_container_t::value_type(
                boost::regex("X-Reflect-referer", boost::regex::icase),
                boost::regex(".*", boost::regex::icase)));
        handler.mHeadersDisallowed.push_back(
            regex_container_t::value_type(
                boost::regex("X-Reflect-content-encoding", boost::regex::icase),
                boost::regex(".*", boost::regex::icase)));
        handler.mHeadersDisallowed.push_back(
            regex_container_t::value_type(
                boost::regex("X-Reflect-expect", boost::regex::icase),
                boost::regex(".*", boost::regex::icase)));
        handler.mHeadersDisallowed.push_back(
            regex_container_t::value_type(
                boost::regex("X-Reflect-transfer-encoding", boost::regex::icase),
                boost::regex(".*", boost::regex::icase)));
        handler.mHeadersDisallowed.push_back(
            regex_container_t::value_type(
                boost::regex("X-Reflect-content-type", boost::regex::icase),
                boost::regex("text/plain", boost::regex::icase)));
        handler.mHeadersDisallowed.push_back(
            regex_container_t::value_type(
                boost::regex("X-Reflect-content-type", boost::regex::icase),
                boost::regex("text/html", boost::regex::icase)));
        HttpHandle handle = req->requestPut(HttpRequest::DEFAULT_POLICY_ID,
                                            url_base + "reflect/",
                                            ba,
                                            options,
                                            headers,
                                            handlerp);
        EXPECT_TRUE(handle != LLCORE_HTTP_HANDLE_INVALID) << "Valid handle returned for get request";
        ba->release();
        ba = NULL;

        // Run the notification pump.
        int count(0);
        int limit(LOOP_COUNT_LONG);
        while (count++ < limit && mHandlerCalls < 1)
        {
            req->update(1000000);
            usleep(LOOP_SLEEP_INTERVAL);
        }
        EXPECT_LT(count, limit) << "Request executed in reasonable time";
        EXPECT_EQ(mHandlerCalls, 1) << "One handler invocation for request";


        // Okay, request a shutdown of the servicing thread
        mStatus = HttpStatus();
        handler.mHeadersRequired.clear();
        handler.mHeadersDisallowed.clear();
        handle = req->requestStopThread(handlerp);
        EXPECT_TRUE(handle != LLCORE_HTTP_HANDLE_INVALID) << "Valid handle returned for second request";

        // Run the notification pump again
        count = 0;
        limit = LOOP_COUNT_LONG;
        while (count++ < limit && mHandlerCalls < 2)
        {
            req->update(1000000);
            usleep(LOOP_SLEEP_INTERVAL);
        }
        EXPECT_LT(count, limit) << "Second request executed in reasonable time";
        EXPECT_EQ(mHandlerCalls, 2) << "Second handler invocation";

        // See that we actually shutdown the thread
        count = 0;
        limit = LOOP_COUNT_SHORT;
        while (count++ < limit && ! HttpService::isStopped())
        {
            usleep(LOOP_SLEEP_INTERVAL);
        }
        EXPECT_TRUE(HttpService::isStopped()) << "Thread actually stopped running";

        // release options & headers
        options.reset();
        headers.reset();

        // release the request object
        delete req;
        req = NULL;

        // Shut down service
        HttpRequest::destroyService();
    }
    catch (...)
    {
        stop_thread(req);
        if (ba)
        {
            ba->release();
            ba = NULL;
        }
        options.reset();
        headers.reset();
        delete req;
        HttpRequest::destroyService();
        throw;
    }
}

// BUG-2295 Tests - Content-Range header received but no body
TEST_F(HttpRequestTest, Bug2295ContentRangeWithoutBody)
{
    ScopedCurlInit ready;

    std::string url_base(get_base_url());
    // std::cerr << "Base:  "  << url_base << std::endl;

    // Handler can be stack-allocated *if* there are no dangling
    // references to it after completion of this method.
    // Create before memory record as the string copy will bump numbers.
    TestHandler2 handler(this, "handler");
    LLCore::HttpHandler::ptr_t handlerp(&handler, NoOpDeletor);
    mHandlerCalls = 0;

    HttpOptions::ptr_t options;
    HttpRequest * req = NULL;

    try
    {
        // options set
        options = HttpOptions::ptr_t(new HttpOptions());
        options->setRetries(1);         // Partial_File is retryable and can timeout in here
        options->setDNSCacheTimeout(30);

        // Get singletons created
        HttpRequest::createService();

        // Start threading early so that thread memory is invariant
        // over the test.
        HttpRequest::startThread();

        // create a new ref counted object with an implicit reference
        req = new HttpRequest();

        // ======================================
        // Issue bug2295 GETs that will get a 206
        // ======================================
        mStatus = HttpStatus(206);
        static const int test_count(3);
        for (int i(0); i < test_count; ++i)
        {
            char buffer[128];
            snprintf(buffer, sizeof(buffer), "/bug2295/%d/", i);
            HttpHandle handle = req->requestGetByteRange(HttpRequest::DEFAULT_POLICY_ID,
                                                         url_base + buffer,
                                                         0,
                                                         25,
                                                         options,
                                                         HttpHeaders::ptr_t(),
                                                         handlerp);
            EXPECT_TRUE(handle != LLCORE_HTTP_HANDLE_INVALID) << "Valid handle returned for ranged request";
        }

        // Run the notification pump.
        int count(0);
        int limit(LOOP_COUNT_LONG);
        while (count++ < limit && mHandlerCalls < test_count)
        {
            req->update(1000000);
            usleep(LOOP_SLEEP_INTERVAL);
        }
        EXPECT_LT(count, limit) << "Request executed in reasonable time - ms1";
        EXPECT_EQ(mHandlerCalls, test_count) << "One handler invocation for each request - ms1";

        // ======================================
        // Issue bug2295 GETs that will get a libcurl 18 (PARTIAL_FILE)
        // ======================================
        mHandlerCalls = 0;
        mStatus = HttpStatus(HttpStatus::EXT_CURL_EASY, CURLE_PARTIAL_FILE);
        static const int test2_count(1);
        for (int i(0); i < test2_count; ++i)
        {
            char buffer[128];
            snprintf(buffer, sizeof(buffer), "/bug2295/00000012/%d/", i);
            HttpHandle handle = req->requestGetByteRange(HttpRequest::DEFAULT_POLICY_ID,
                                                         url_base + buffer,
                                                         0,
                                                         25,
                                                         options,
                                                         HttpHeaders::ptr_t(),
                                                         handlerp);
            EXPECT_TRUE(handle != LLCORE_HTTP_HANDLE_INVALID) << "Valid handle returned for ranged request";
        }

        // Run the notification pump.
        count = 0;
        limit = LOOP_COUNT_LONG;
        while (count++ < limit && mHandlerCalls < test2_count)
        {
            req->update(1000000);
            usleep(LOOP_SLEEP_INTERVAL);
        }
        EXPECT_LT(count, limit) << "Request executed in reasonable time - ms2";
        EXPECT_EQ(mHandlerCalls, test2_count) << "One handler invocation for each request - ms2";

        // ======================================
        // Issue bug2295 GETs that will get an llcorehttp HE_INV_CONTENT_RANGE_HDR status
        // ======================================
        mHandlerCalls = 0;
        mStatus = HttpStatus(HttpStatus::LLCORE, HE_INV_CONTENT_RANGE_HDR);
        static const int test3_count(1);
        for (int i(0); i < test3_count; ++i)
        {
            char buffer[128];
            snprintf(buffer, sizeof(buffer), "/bug2295/inv_cont_range/%d/", i);
            HttpHandle handle = req->requestGetByteRange(HttpRequest::DEFAULT_POLICY_ID,
                                                         url_base + buffer,
                                                         0,
                                                         25,
                                                         options,
                                                         HttpHeaders::ptr_t(),
                                                         handlerp);
            EXPECT_TRUE(handle != LLCORE_HTTP_HANDLE_INVALID) << "Valid handle returned for ranged request";
        }

        // Run the notification pump.
        count = 0;
        limit = LOOP_COUNT_LONG;
        while (count++ < limit && mHandlerCalls < test3_count)
        {
            req->update(1000000);
            usleep(LOOP_SLEEP_INTERVAL);
        }
        EXPECT_LT(count, limit) << "Request executed in reasonable time - ms3";
        EXPECT_EQ(mHandlerCalls, test3_count) << "One handler invocation for each request - ms3";

        // ======================================
        // Okay, request a shutdown of the servicing thread
        // ======================================
        mStatus = HttpStatus();
        mHandlerCalls = 0;
        HttpHandle handle = req->requestStopThread(handlerp);
        EXPECT_TRUE(handle != LLCORE_HTTP_HANDLE_INVALID) << "Valid handle returned for second request";

        // Run the notification pump again
        count = 0;
        limit = LOOP_COUNT_LONG;
        while (count++ < limit && mHandlerCalls < 1)
        {
            req->update(1000000);
            usleep(LOOP_SLEEP_INTERVAL);
        }
        EXPECT_LT(count, limit) << "Shutdown request executed in reasonable time";
        EXPECT_EQ(mHandlerCalls, 1) << "Shutdown handler invocation";

        // See that we actually shutdown the thread
        count = 0;
        limit = LOOP_COUNT_SHORT;
        while (count++ < limit && ! HttpService::isStopped())
        {
            usleep(LOOP_SLEEP_INTERVAL);
        }
        EXPECT_TRUE(HttpService::isStopped()) << "Thread actually stopped running";

        // release options
        options.reset();

        // release the request object
        delete req;
        req = NULL;

        // Shut down service
        HttpRequest::destroyService();
    }
    catch (...)
    {
        stop_thread(req);
        delete req;
        HttpRequest::destroyService();
        throw;
    }
}

TEST_F(HttpRequestTest, Get503sWithRetryAfter)
{
    ScopedCurlInit ready;

    // This tests mainly that the code doesn't fall over if
    // various well- and mis-formed Retry-After headers are
    // sent along with the response.  Direct inspection of
    // the parsing result isn't supported.

    // Handler can be stack-allocated *if* there are no dangling
    // references to it after completion of this method.
    // Create before memory record as the string copy will bump numbers.
    TestHandler2 handler(this, "handler");
    LLCore::HttpHandler::ptr_t handlerp(&handler, NoOpDeletor);
    std::string url_base(get_base_url() + "/503/"); // path to 503 generators
    mHandlerCalls = 0;

    HttpRequest * req = NULL;
    HttpOptions::ptr_t opts;

    try
    {
        // Get singletons created
        HttpRequest::createService();

        // Start threading early so that thread memory is invariant
        // over the test.
        HttpRequest::startThread();

        // create a new ref counted object with an implicit reference
        req = new HttpRequest();

        opts = HttpOptions::ptr_t(new HttpOptions());
        opts->setRetries(1);            // Retry once only
        opts->setUseRetryAfter(true);   // Try to parse the retry-after header

        // Issue a GET that 503s with valid retry-after
        mStatus = HttpStatus(503);
        int url_limit(6);
        for (int i(0); i < url_limit; ++i)
        {
            std::ostringstream url;
            url << url_base << i << "/";
            HttpHandle handle = req->requestGetByteRange(HttpRequest::DEFAULT_POLICY_ID,
                                                         url.str(),
                                                         0,
                                                         0,
                                                         opts,
                                                         HttpHeaders::ptr_t(),
                                                         handlerp);

            std::ostringstream testtag;
            testtag << "Valid handle returned for 503 request #" << i;
            EXPECT_TRUE(handle != LLCORE_HTTP_HANDLE_INVALID) << testtag.str();
        }


        // Run the notification pump.
        int count(0);
        int limit(LOOP_COUNT_LONG);
        while (count++ < limit && mHandlerCalls < url_limit)
        {
            req->update(0);
            usleep(LOOP_SLEEP_INTERVAL);
        }
        EXPECT_LT(count, limit) << "Request executed in reasonable time";
        EXPECT_EQ(mHandlerCalls, url_limit) << "One handler invocation for request";

        // Okay, request a shutdown of the servicing thread
        mStatus = HttpStatus();
        mHandlerCalls = 0;
        HttpHandle handle = req->requestStopThread(handlerp);
        EXPECT_TRUE(handle != LLCORE_HTTP_HANDLE_INVALID) << "Valid handle returned for second request";

        // Run the notification pump again
        count = 0;
        limit = LOOP_COUNT_LONG;
        while (count++ < limit && mHandlerCalls < 1)
        {
            req->update(1000000);
            usleep(LOOP_SLEEP_INTERVAL);
        }
        EXPECT_LT(count, limit) << "Second request executed in reasonable time";
        EXPECT_EQ(mHandlerCalls, 1) << "Second handler invocation";

        // See that we actually shutdown the thread
        count = 0;
        limit = LOOP_COUNT_SHORT;
        while (count++ < limit && ! HttpService::isStopped())
        {
            usleep(LOOP_SLEEP_INTERVAL);
        }
        EXPECT_TRUE(HttpService::isStopped()) << "Thread actually stopped running";

        // release options
        opts.reset();

        // release the request object
        delete req;
        req = NULL;

        // Shut down service
        HttpRequest::destroyService();
    }
    catch (...)
    {
        stop_thread(req);
        opts.reset();
        delete req;
        HttpRequest::destroyService();
        throw;
    }
}
