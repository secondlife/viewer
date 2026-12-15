/**
 * @file lliohttpserver_test.cpp
 * @date   May 2006
 * @brief HTTP server unit tests
 *
 * $LicenseInfo:firstyear=2006&license=viewerlgpl$
 * Second Life Viewer Source Code
 * Copyright (C) 2010, Linden Research, Inc.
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

#include "llbufferstream.h"
#include "lliohttpserver.h"
#include "llsdhttpserver.h"
#include "llsdserialize.h"
#include "llcommon.h"

#include "support/llpipeutil.h"

#include <sstream>

using ::testing::HasSubstr;
using ::testing::StartsWith;

class LLIOHTTPServerTest : public ::testing::Test
{
protected:
    class DelayedEcho : public LLHTTPNode
    {
        LLIOHTTPServerTest* mTester;

    public:
        DelayedEcho(LLIOHTTPServerTest* tester) : mTester(tester) { }

        void post(ResponsePtr response, const LLSD& context, const LLSD& input) const
        {
            // Called from within the pump: record the failure rather than
            // throwing through LLPumpIO.
            EXPECT_TRUE(mTester->mResponse == ResponsePtr(NULL)) << "response already set";
            if (mTester->mResponse != ResponsePtr(NULL))
            {
                return;
            }
            mTester->mResponse = response;
            mTester->mResult = input;
        }
    };

    class WireHello : public LLIOPipe
    {
    protected:
        virtual EStatus process_impl(
            const LLChannelDescriptors& channels,
            buffer_ptr_t& buffer,
            bool& eos,
            LLSD& context,
            LLPumpIO* pump)
        {
            if(!eos) return STATUS_BREAK;
            LLSD sd = "yo!";
            LLBufferStream ostr(channels, buffer.get());
            ostr << LLSDXMLStreamer(sd);
            return STATUS_DONE;
        }
    };

    LLIOHTTPServerTest()
        : mResponse(NULL)
    {
        LLHTTPStandardServices::useServices();
        LLHTTPRegistrar::buildAllServices(mRoot);
        mRoot.addNode("/delayed/echo", new DelayedEcho(this));
        mRoot.addNode("/wire/hello", new LLHTTPNodeForPipe<WireHello>);
    }

    ~LLIOHTTPServerTest()
    {
    }

    LLHTTPNode mRoot;
    LLHTTPNode::ResponsePtr mResponse;
    LLSD mResult;

    void pumpPipe(LLPumpIO* pump, S32 iterations)
    {
        while(iterations > 0)
        {
            pump->pump();
            pump->callback();
            --iterations;
        }
    }

    std::string makeRequest(
        const std::string& name,
        const std::string& httpRequest,
        bool timeout = false)
    {
        LLPipeStringInjector* injector = new LLPipeStringInjector(httpRequest);
        LLPipeStringExtractor* extractor = new LLPipeStringExtractor();

        apr_pool_t* pool;
        apr_pool_create(&pool, NULL);

        LLPumpIO* pump;
        pump = new LLPumpIO(pool);

        LLPumpIO::chain_t chain;
        LLSD context;

        chain.push_back(LLIOPipe::ptr_t(injector));
        LLIOHTTPServer::createPipe(chain, mRoot, LLSD());
        chain.push_back(LLIOPipe::ptr_t(extractor));

        pump->addChain(chain, DEFAULT_CHAIN_EXPIRY_SECS);

        pumpPipe(pump, 10);
        if(mResponse.notNull() && (! timeout))
        {
            mResponse->result(mResult);
            mResponse = NULL;
        }
        pumpPipe(pump, 10);

        std::string httpResult = extractor->string();

        chain.clear();
        delete pump;
        apr_pool_destroy(pool);

        if(mResponse.notNull() && timeout)
        {
            mResponse->result(mResult);
            mResponse = NULL;
        }

        return httpResult;
    }

    std::string httpGET(const std::string& uri,
                        bool timeout = false)
    {
        std::string httpRequest = "GET " + uri + " HTTP/1.0\r\n\r\n";
        return makeRequest(uri, httpRequest, timeout);
    }

    std::string httpPOST(const std::string& uri,
        const std::string& body,
        bool timeout,
        const std::string& evilExtra = "")
    {
        std::ostringstream httpRequest;
        httpRequest << "POST " + uri + " HTTP/1.0\r\n";
        httpRequest << "Content-Length: " << body.size() << "\r\n";
        httpRequest << "\r\n";
        httpRequest << body;
        httpRequest << evilExtra;

        return makeRequest(uri, httpRequest.str(), timeout);
    }

    std::string httpPOST(const std::string& uri,
        const std::string& body,
        const std::string& evilExtra = "")
    {
        bool timeout = false;
        return httpPOST(uri, body, timeout, evilExtra);
    }
};

TEST_F(LLIOHTTPServerTest, GetWebHello)
{
    std::string result = httpGET("web/hello");

    EXPECT_THAT(result, StartsWith("HTTP/1.0 200 OK\r\n")) << "web/hello status";

    EXPECT_THAT(result, HasSubstr("Content-Type: application/llsd+xml\r\n")) << "web/hello content type";

    EXPECT_THAT(result, HasSubstr("Content-Length: 36\r\n")) << "web/hello content length";

    EXPECT_THAT(result, HasSubstr(
        "\r\n"
        "<llsd><string>hello</string></llsd>"
        )) << "web/hello content";
}

TEST_F(LLIOHTTPServerTest, HTTPErrors)
{
    // test various HTTP errors

    std::string actual;

    actual = httpGET("web/missing");
    EXPECT_THAT(actual, StartsWith("HTTP/1.0 404 Not Found\r\n")) << "web/missing 404";

    actual = httpGET("web/echo");
    EXPECT_THAT(actual, StartsWith("HTTP/1.0 405 Method Not Allowed\r\n")) << "web/echo 405";
}

TEST_F(LLIOHTTPServerTest, PostContentLength)
{
    // test POST & content-length handling

    std::string result;

    result = httpPOST("web/echo",
        "<llsd><integer>42</integer></llsd>");

    EXPECT_THAT(result, StartsWith("HTTP/1.0 200 OK\r\n")) << "web/echo status";

    EXPECT_THAT(result, HasSubstr("Content-Type: application/llsd+xml\r\n")) << "web/echo content type";

    EXPECT_THAT(result, HasSubstr("Content-Length: 35\r\n")) << "web/echo content length";

    EXPECT_THAT(result, HasSubstr(
        "\r\n"
        "<llsd><integer>42</integer></llsd>"
        )) << "web/hello content";

/* TO DO: this test doesn't pass!!

    result = httpPOST("web/echo",
        "<llsd><string>evil</string></llsd>",
        "really!  evil!!!");

    EXPECT_EQ(result,
        "HTTP/1.0 200 OK\r\n"
        "Content-Length: 34\r\n"
        "\r\n"
        "<llsd><string>evil</string></llsd>"
        ) << "web/echo evil result";
*/
}

TEST_F(LLIOHTTPServerTest, PipeBasedNode)
{
    // test calling things based on pipes

    std::string result;

    result = httpGET("wire/hello");

    EXPECT_THAT(result, HasSubstr("yo!")) << "wire/hello";
}

TEST_F(LLIOHTTPServerTest, TimeoutBeforeAsyncResponse)
{
    // test timeout before async response
    std::string result;

    bool timeout = true;
    result = httpPOST("delayed/echo",
        "<llsd><string>agent99</string></llsd>", timeout);

    EXPECT_EQ(result, std::string("")) << "timeout delayed/echo status";
}

TEST_F(LLIOHTTPServerTest, DelayedService)
{
    // test delayed service
    std::string result;

    result = httpPOST("delayed/echo",
        "<llsd><string>agent99</string></llsd>");

    EXPECT_THAT(result, StartsWith("HTTP/1.0 200 OK\r\n")) << "delayed/echo status";

    EXPECT_THAT(result, HasSubstr(
        "\r\n"
        "<llsd><string>agent99</string></llsd>"
        )) << "delayed/echo content";
}

TEST_F(LLIOHTTPServerTest, LargeRequest)
{
    // test large request
    std::stringstream stream;

    //U32 size = 36 * 1024 * 1024;
    //U32 size = 36 * 1024;
    //std::vector<char> data(size);
    //memset(&(data[0]), '1', size);
    //data[size - 1] = '\0';


    //std::string result = httpPOST("web/echo", &(data[0]));

    stream << "<llsd><array>";
    for(U32 i = 0; i < 1000000; ++i)
    {
        stream << "<integer>42</integer>";
    }
    stream << "</array></llsd>";
    LL_INFOS() << "LLIOHTTPServerTest.LargeRequest "
            << stream.str().length() << LL_ENDL;
    std::string result = httpPOST("web/echo", stream.str());
    EXPECT_THAT(result, StartsWith("HTTP/1.0 200 OK\r\n")) << "large echo status";
}

TEST_F(LLIOHTTPServerTest, OptionsMethod)
{
    // test the OPTIONS http method -- the default implementation
    // should return the X-Documentation-URL
    std::ostringstream http_request;
    http_request << "OPTIONS /  HTTP/1.0\r\nHost: localhost\r\n\r\n";
    bool timeout = false;
    std::string result = makeRequest("/", http_request.str(), timeout);
    EXPECT_THAT(result, StartsWith("HTTP/1.0 200 OK\r\n")) << "OPTIONS verb ok";
    EXPECT_THAT(
        result,
        HasSubstr("X-Documentation-URL: http://localhost")) << "Doc url header exists";
}


/* TO DO:
    test generation of not found and method not allowed errors
*/
