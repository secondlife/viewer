/**
* @file   llservicebuilder_test.cpp
* @brief  LLServiceBuilder unit tests
* @date   March 2007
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

#include "llsd.h"
#include "llservicebuilder.h"

class LLServiceBuilderTest : public ::testing::Test
{
protected:
    LLServiceBuilder mServiceBuilder;
};

TEST_F(LLServiceBuilderTest, BasicURLCreation)
{
    //Simple service build and reply with no mapping
    LLSD test_block;
    test_block["service-builder"] = "/agent/name";
    mServiceBuilder.createServiceDefinition("ServiceBuilderTest", test_block["service-builder"]);
    std::string test_url = mServiceBuilder.buildServiceURI("ServiceBuilderTest");
    EXPECT_EQ(test_url, "/agent/name") << "Basic URL Creation";
}

TEST_F(LLServiceBuilderTest, ReplacementURLCreation)
{
    //Simple replace test
    LLSD test_block;
    test_block["service-builder"] = "/agent/{$agent-id}/name";
    mServiceBuilder.createServiceDefinition("ServiceBuilderTest", test_block["service-builder"]);
    LLSD data_map;
    data_map["agent-id"] = "257c631f-a0c5-4f29-8a9f-9031feaae6c6";
    std::string test_url = mServiceBuilder.buildServiceURI("ServiceBuilderTest", data_map);
    EXPECT_EQ(test_url, "/agent/257c631f-a0c5-4f29-8a9f-9031feaae6c6/name") << "Replacement URL Creation";
}

TEST_F(LLServiceBuilderTest, NonexistentService)
{
    //Incorrect service test
    LLSD test_block;
    test_block["service-builder"] = "/agent/{$agent-id}/name";
    mServiceBuilder.createServiceDefinition("ServiceBuilderTest", test_block["service-builder"]);
    std::string test_url = mServiceBuilder.buildServiceURI("ServiceBuilder");
    EXPECT_EQ(test_url, "") << "Replacement URL Creation for Non-existant Service";
}

TEST_F(LLServiceBuilderTest, MissingReplacementKey)
{
    //Incorrect service test
    LLSD test_block;
    test_block["service-builder"] = "/agent/{$agent-id}/name";
    mServiceBuilder.createServiceDefinition("ServiceBuilderTest", test_block["service-builder"]);
    LLSD data_map;
    data_map["agent_id"] = "257c631f-a0c5-4f29-8a9f-9031feaae6c6";
    std::string test_url = mServiceBuilder.buildServiceURI("ServiceBuilderTest", data_map);
    EXPECT_EQ(test_url, "/agent/{$agent-id}/name") << "Replacement URL Creation for Non-existant Service";
}

TEST_F(LLServiceBuilderTest, TwoPartURLCreation)
{
    LLSD test_block;
    test_block["service-builder"] = "/proc/{$proc}{%params}";
    mServiceBuilder.createServiceDefinition("ServiceBuilderTest", test_block["service-builder"]);
    LLSD data_map;
    data_map["proc"] = "do/something/useful";
    data_map["params"]["estate_id"] = 1;
    data_map["params"]["query"] = "public";
    std::string test_url = mServiceBuilder.buildServiceURI("ServiceBuilderTest", data_map);
    EXPECT_EQ(
        test_url,
        "/proc/do/something/useful?estate_id=1&query=public") << "two part URL Creation";
}

TEST_F(LLServiceBuilderTest, RecursiveURLCreation)
{
    LLSD test_block;
    test_block["service-builder"] = "Which way to the {${$baz}}?";
    mServiceBuilder.createServiceDefinition(
        "ServiceBuilderTest",
        test_block["service-builder"]);

    LLSD data_map;
    data_map["foo"] = "bar";
    data_map["baz"] = "foo";
    std::string test_url = mServiceBuilder.buildServiceURI(
        "ServiceBuilderTest",
        data_map);
    EXPECT_EQ(
        test_url,
        "Which way to the bar?") << "recursive url creation";
}

TEST_F(LLServiceBuilderTest, FailsToDoReplacement)
{
    LLSD test_block;
    test_block["service-builder"] = "Which way to the {$foo}?";
    mServiceBuilder.createServiceDefinition(
        "ServiceBuilderTest",
        test_block["service-builder"]);

    LLSD data_map;
    data_map["baz"] = "foo";
    std::string test_url = mServiceBuilder.buildServiceURI(
        "ServiceBuilderTest",
        data_map);
    EXPECT_EQ(
        test_url,
        "Which way to the {$foo}?") << "fails to do replacement";
}

TEST_F(LLServiceBuilderTest, StripParams)
{
    LLSD test_block;
    test_block["service-builder"] = "/proc/{$proc}{%params}";
    mServiceBuilder.createServiceDefinition(
        "ServiceBuilderTest",
        test_block["service-builder"]);
    LLSD data_map;
    data_map["proc"] = "do/something/useful";
    data_map["params"] = LLSD();
    std::string test_url = mServiceBuilder.buildServiceURI(
        "ServiceBuilderTest",
        data_map);
    EXPECT_EQ(
        test_url,
        "/proc/do/something/useful") << "strip params";
}
