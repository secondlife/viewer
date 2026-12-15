/**
 * @file llhttpnode_test.cpp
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

#include "llhttpnode.h"
#include "llsdhttpserver.h"

#include <sstream>

using ::testing::HasSubstr;

class LLHTTPNodeTest : public ::testing::Test
{
protected:
    LLHTTPNode mRoot;
    LLSD mContext;

    const LLSD& context() { return mContext; }

    std::string remainderPath()
    {
        std::ostringstream pathOutput;
        bool addSlash = false;

        LLSD& remainder = mContext[CONTEXT_REQUEST]["remainder"];
        for (LLSD::array_const_iterator i = remainder.beginArray();
            i != remainder.endArray();
            ++i)
        {
            if (addSlash) { pathOutput << '/'; }
            pathOutput << i->asString();
            addSlash = true;
        }

        return pathOutput.str();
    }

    ::testing::AssertionResult ensureRootTraversal(const std::string& path,
        const LLHTTPNode* expectedNode,
        const char* expectedRemainder)
    {
        mContext.clear();

        const LLHTTPNode* actualNode = mRoot.traverse(path, mContext);

        if (actualNode != expectedNode)
        {
            return ::testing::AssertionFailure()
                << "traverse " << path << " node: "
                << actualNode << " != expected " << expectedNode;
        }
        std::string actualRemainder = remainderPath();
        if (actualRemainder != expectedRemainder)
        {
            return ::testing::AssertionFailure()
                << "traverse " << path << " remainder: '"
                << actualRemainder << "' != expected '" << expectedRemainder << "'";
        }
        return ::testing::AssertionSuccess();
    }

    class Response : public LLHTTPNode::Response
    {
    public:
        static LLPointer<Response> create() {return new Response();}

        LLSD mResult;

        void result(const LLSD& result) { mResult = result; }
        void status(S32 code, const std::string& message) { }
        void extendedResult(S32 code, const std::string& message, const LLSD& headers) { }
        void extendedResult(S32 code, const LLSD& result, const LLSD& headers) { }

    private:
        Response() {;} // Must be accessed through LLPointer.
    };

    typedef LLPointer<Response> ResponsePtr;

    LLSD get(const std::string& path)
    {
        mContext.clear();
        const LLHTTPNode* node = mRoot.traverse(path, mContext);
        if (node == NULL)
        {
            llgtest::fail(path + " found");
        }

        ResponsePtr response = Response::create();
        node->get(LLHTTPNode::ResponsePtr(response), mContext);
        return response->mResult;
    }

    LLSD post(const std::string& path, const LLSD& input)
    {
        mContext.clear();
        const LLHTTPNode* node = mRoot.traverse(path, mContext);
        if (node == NULL)
        {
            llgtest::fail(path + " found");
        }

        ResponsePtr response = Response::create();
        node->post(LLHTTPNode::ResponsePtr(response), mContext, input);
        return response->mResult;
    }

    ::testing::AssertionResult ensureMemberString(const std::string& name,
        const LLSD& actualMap, const std::string& member,
        const std::string& expectedValue)
    {
        std::string actual = actualMap[member].asString();
        if (actual != expectedValue)
        {
            return ::testing::AssertionFailure()
                << name << " " << member << ": '" << actual
                << "' != expected '" << expectedValue << "'";
        }
        return ::testing::AssertionSuccess();
    }


    ::testing::AssertionResult ensureInArray(const LLSD& actualArray,
        const std::string& expectedValue)
    {
        LLSD::array_const_iterator i = actualArray.beginArray();
        LLSD::array_const_iterator end = actualArray.endArray();

        for (; i != end; ++i)
        {
            std::string path = i->asString();

            if (path == expectedValue)
            {
                return ::testing::AssertionSuccess();
            }
        }

        return ::testing::AssertionFailure() << "didn't find " << expectedValue;
    }

};

TEST_F(LLHTTPNodeTest, LoneNodeTraversal)
{
    // traversal of the lone node

    ASSERT_TRUE(ensureRootTraversal("", &mRoot, ""));
    ASSERT_TRUE(ensureRootTraversal("/", &mRoot, ""));
    ASSERT_TRUE(ensureRootTraversal("foo", NULL, "foo"));
    ASSERT_TRUE(ensureRootTraversal("foo/bar", NULL, "foo/bar"));

    EXPECT_EQ(mRoot.rootNode(), &mRoot) << "root of root";
}

TEST_F(LLHTTPNodeTest, SingleNodeTraversal)
{
    // simple traversal of a single node

    LLHTTPNode* helloNode = new LLHTTPNode;
    mRoot.addNode("hello", helloNode);

    ASSERT_TRUE(ensureRootTraversal("hello", helloNode, ""));
    ASSERT_TRUE(ensureRootTraversal("/hello", helloNode, ""));
    ASSERT_TRUE(ensureRootTraversal("hello/", helloNode, ""));
    ASSERT_TRUE(ensureRootTraversal("/hello/", helloNode, ""));

    ASSERT_TRUE(ensureRootTraversal("hello/there", NULL, "there"));

    EXPECT_EQ(helloNode->rootNode(), &mRoot) << "root of hello";
}

TEST_F(LLHTTPNodeTest, MultiBranchedTreeTraversal)
{
    // traversal of mutli-branched tree

    LLHTTPNode* greekNode = new LLHTTPNode;
    LLHTTPNode* alphaNode = new LLHTTPNode;
    LLHTTPNode* betaNode = new LLHTTPNode;
    LLHTTPNode* gammaNode = new LLHTTPNode;

    greekNode->addNode("alpha", alphaNode);
    greekNode->addNode("beta", betaNode);
    greekNode->addNode("gamma", gammaNode);
    mRoot.addNode("greek", greekNode);

    LLHTTPNode* hebrewNode = new LLHTTPNode;
    LLHTTPNode* alephNode = new LLHTTPNode;

    hebrewNode->addNode("aleph", alephNode);
    mRoot.addNode("hebrew", hebrewNode);

    ASSERT_TRUE(ensureRootTraversal("greek/alpha", alphaNode, ""));
    ASSERT_TRUE(ensureRootTraversal("greek/beta", betaNode, ""));
    ASSERT_TRUE(ensureRootTraversal("greek/delta", NULL, "delta"));
    ASSERT_TRUE(ensureRootTraversal("greek/gamma", gammaNode, ""));
    ASSERT_TRUE(ensureRootTraversal("hebrew/aleph", alephNode, ""));

    EXPECT_EQ(greekNode->rootNode(), &mRoot) << "root of greek";
    EXPECT_EQ(alphaNode->rootNode(), &mRoot) << "root of alpha";
    EXPECT_EQ(betaNode->rootNode(), &mRoot) << "root of beta";
    EXPECT_EQ(gammaNode->rootNode(), &mRoot) << "root of gamma";
    EXPECT_EQ(hebrewNode->rootNode(), &mRoot) << "root of hebrew";
    EXPECT_EQ(alephNode->rootNode(), &mRoot) << "root of aleph";
}

TEST_F(LLHTTPNodeTest, AutoCreateParentsWithoutOverriding)
{
    // automatic creation of parent nodes and not overriding existing nodes

    LLHTTPNode* alphaNode = new LLHTTPNode;
    LLHTTPNode* betaNode = new LLHTTPNode;
    LLHTTPNode* gammaNode = new LLHTTPNode;
    LLHTTPNode* gamma2Node = new LLHTTPNode;

    mRoot.addNode("greek/alpha", alphaNode);
    mRoot.addNode("greek/beta", betaNode);

    mRoot.addNode("greek/gamma", gammaNode);
    mRoot.addNode("greek/gamma", gamma2Node);

    LLHTTPNode* alephNode = new LLHTTPNode;

    mRoot.addNode("hebrew/aleph", alephNode);

    ASSERT_TRUE(ensureRootTraversal("greek/alpha", alphaNode, ""));
    ASSERT_TRUE(ensureRootTraversal("greek/beta", betaNode, ""));
    ASSERT_TRUE(ensureRootTraversal("greek/delta", NULL, "delta"));
    ASSERT_TRUE(ensureRootTraversal("greek/gamma", gammaNode, ""));
    ASSERT_TRUE(ensureRootTraversal("hebrew/aleph", alephNode, ""));

    EXPECT_EQ(alphaNode->rootNode(), &mRoot) << "root of alpha";
    EXPECT_EQ(betaNode->rootNode(), &mRoot) << "root of beta";
    EXPECT_EQ(gammaNode->rootNode(), &mRoot) << "root of gamma";
    EXPECT_EQ(alephNode->rootNode(), &mRoot) << "root of aleph";
}

namespace
{

class IntegerNode : public LLHTTPNode
{
public:
    virtual void get(ResponsePtr response, const LLSD& context) const
    {
        int n = context["extra"]["value"];

        LLSD info;
        info["value"] = n;
        info["positive"] = n > 0;
        info["zero"] = n == 0;
        info["negative"] = n < 0;

        response->result(info);
    }

    virtual bool validate(const std::string& name, LLSD& context) const
    {
        int n;
        std::istringstream i_stream(name);
        i_stream >> n;

        if (i_stream.fail()  ||  i_stream.get() != EOF)
        {
            return false;
        }

        context["extra"]["value"] = n;
        return true;
    }
};

class SquareNode : public LLHTTPNode
{
public:
    virtual void get(ResponsePtr response, const LLSD& context) const
    {
        int n = context["extra"]["value"];
        response->result(n*n);
    }
};

} // anonymous namespace

TEST_F(LLHTTPNodeTest, WildcardNodes)
{
    // wildcard nodes

    LLHTTPNode* miscNode = new LLHTTPNode;
    LLHTTPNode* iNode = new IntegerNode;
    LLHTTPNode* sqNode = new SquareNode;

    mRoot.addNode("test/misc", miscNode);
    mRoot.addNode("test/<int>", iNode);
    mRoot.addNode("test/<int>/square", sqNode);

    ASSERT_TRUE(ensureRootTraversal("test/42", iNode, ""));
    EXPECT_EQ(context()["extra"]["value"].asInteger(), 42) << "stored integer";

    ASSERT_TRUE(ensureRootTraversal("test/bob", NULL, "bob"));
    EXPECT_TRUE(context()["extra"]["value"].isUndefined()) << "nothing stored";

    ASSERT_TRUE(ensureRootTraversal("test/3/square", sqNode, ""));
    ResponsePtr response = Response::create();
    sqNode->get(LLHTTPNode::ResponsePtr(response), context());
    EXPECT_EQ(response->mResult.asInteger(), 9) << "square result";
}

namespace
{

class AlphaNode : public LLHTTPNode
{
public:
    virtual bool handles(const LLSD& remainder, LLSD& context) const
    {
        LLSD::array_const_iterator i = remainder.beginArray();
        LLSD::array_const_iterator end = remainder.endArray();

        for (; i != end; ++i)
        {
            std::string s = i->asString();
            if (s.empty() || s[0] != 'a')
            {
                return false;
            }
        }

        return true;
    }
};

} // anonymous namespace

TEST_F(LLHTTPNodeTest, NodesThatHandleRemainders)
{
    // nodes that handle remainders

    LLHTTPNode* miscNode = new LLHTTPNode;
    LLHTTPNode* aNode = new AlphaNode;
    LLHTTPNode* zNode = new LLHTTPNode;

    mRoot.addNode("test/misc", miscNode);
    mRoot.addNode("test/alpha", aNode);
    mRoot.addNode("test/alpha/zebra", zNode);

    ASSERT_TRUE(ensureRootTraversal("test/alpha", aNode, ""));
    ASSERT_TRUE(ensureRootTraversal("test/alpha/abe", aNode, "abe"));
    ASSERT_TRUE(ensureRootTraversal("test/alpha/abe/amy", aNode, "abe/amy"));
    ASSERT_TRUE(ensureRootTraversal("test/alpha/abe/bea", NULL, "abe/bea"));
    ASSERT_TRUE(ensureRootTraversal("test/alpha/bob", NULL, "bob"));
    ASSERT_TRUE(ensureRootTraversal("test/alpha/zebra", zNode, ""));
}

TEST_F(LLHTTPNodeTest, AutoRegistration)
{
    // test auto registration

    LLHTTPStandardServices::useServices();
    LLHTTPRegistrar::buildAllServices(mRoot);

    {
        LLSD result = get("web/hello");
        ASSERT_EQ(result.asString(), "hello") << "hello result";
    }
    {
        LLSD stuff = 3.14159;
        LLSD result = post("web/echo", stuff);
        EXPECT_LLSD_EQ(result, stuff) << "echo result";
    }
}

TEST_F(LLHTTPNodeTest, Introspection)
{
    // test introspection

    LLHTTPRegistrar::buildAllServices(mRoot);

    mRoot.addNode("test/misc", new LLHTTPNode);
    mRoot.addNode("test/<int>", new IntegerNode);
    mRoot.addNode("test/<int>/square", new SquareNode);

    const LLSD result = get("web/server/api");

    ASSERT_TRUE(result.isArray()) << "result is array";
    ASSERT_TRUE(result.size() >= 2) << "result size";

    ASSERT_TRUE(ensureInArray(result, "web/echo"));
    ASSERT_TRUE(ensureInArray(result, "web/hello"));
    ASSERT_TRUE(ensureInArray(result, "test/misc"));
    ASSERT_TRUE(ensureInArray(result, "test/<int>"));
    ASSERT_TRUE(ensureInArray(result, "test/<int>/square"));
}

TEST_F(LLHTTPNodeTest, IntrospectionDetails)
{
    // test introspection details

    LLHTTPRegistrar::buildAllServices(mRoot);

    const LLSD helloDetails = get("web/server/api/web/hello");

    EXPECT_THAT(helloDetails["description"].asString(), HasSubstr("hello")) << "hello description";
    EXPECT_EQ(helloDetails["api"][0].asString(), std::string("GET")) << "method name";
    EXPECT_TRUE(ensureMemberString("hello", helloDetails, "output", "\"hello\""));
    EXPECT_THAT(helloDetails["__file__"].asString(), HasSubstr("llsdhttpserver.cpp")) << "hello __file__";
    EXPECT_TRUE(helloDetails["__line__"].isInteger()) << "hello line";


    const LLSD echoDetails = get("web/server/api/web/echo");

    EXPECT_THAT(echoDetails["description"].asString(), HasSubstr("echo")) << "echo description";
    EXPECT_EQ(echoDetails["api"][0].asString(), std::string("POST")) << "method name";
    EXPECT_TRUE(ensureMemberString("echo", echoDetails, "input", "<any>"));
    EXPECT_TRUE(ensureMemberString("echo", echoDetails, "output", "<the input>"));
    EXPECT_THAT(echoDetails["__file__"].asString(), HasSubstr("llsdhttpserver.cpp")) << "echo __file__";
    EXPECT_TRUE(echoDetails["__line__"].isInteger()) << "echo";
}
