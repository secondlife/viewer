/**
 * @file llapp_test.cpp
 * @author Phoenix
 * @date 2006-09-12
 *
 * $LicenseInfo:firstyear=2006&license=viewerlgpl$
 * Second Life Viewer Source Code
 * Copyright (C) 2006-2011, Linden Research, Inc.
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

#include "llapp.h"

class LLAppTest : public ::testing::Test
{
protected:
    class LLTestApp : public LLApp
    {
    public:
        virtual bool init() { return true; }
        virtual bool cleanup() { return true; }
        virtual bool frame() { return true; }
    };
    LLTestApp* mApp;
    LLAppTest()
    {
        mApp = new LLTestApp;
    }
    ~LLAppTest()
    {
        delete mApp;
    }
};

TEST_F(LLAppTest, SetOptionDataDefaults)
{
    LLSD defaults;
    defaults["template"] = "../../../scripts/messages/message_template.msg";
    defaults["configdir"] = ".";
    defaults["datadir"] = "data";
    mApp->setOptionData(LLApp::PRIORITY_DEFAULT, defaults);

    LLSD datadir_sd = mApp->getOption("datadir");
    ASSERT_EQ(datadir_sd.type(), LLSD::TypeString) << "data type";
    EXPECT_EQ(datadir_sd.asString(), std::string("data")) << "data value";
}

TEST_F(LLAppTest, ParseCommandOptions)
{
    const int ARGC = 13;
    const char* ARGV[ARGC] =
    {
        "", // argv[0] is usually the application name
        "-crashcount",
        "2",
        "-space",
        "spaceserver.grid.lindenlab.com",
        "-db_host",
        "localhost",
        "--allowlslhttprequests",
        "-asset-uri",
        "http://test.lindenlab.com/assets",
        "-data",
        "127.0.0.1",
        "--smtp"
    };
    bool ok = mApp->parseCommandOptions(ARGC, const_cast<char**>(ARGV));
    ASSERT_TRUE(ok) << "command line parsed";
    EXPECT_EQ(mApp->getOption("crashcount").asInteger(), 2) << "crashcount";
    EXPECT_EQ(mApp->getOption("space").asString(),
              std::string("spaceserver.grid.lindenlab.com")) << "space";
    EXPECT_EQ(mApp->getOption("db_host").asString(),
              std::string("localhost")) << "db_host";
    EXPECT_TRUE(mApp->getOption("smtp")) << "allowlshlttprequests";
    EXPECT_EQ(mApp->getOption("asset-uri").asString(),
              std::string("http://test.lindenlab.com/assets")) << "asset-uri";
    EXPECT_EQ(mApp->getOption("data").asString(),
              std::string("127.0.0.1")) << "data";
    EXPECT_TRUE(mApp->getOption("smtp")) << "smtp";
}

TEST_F(LLAppTest, ParseCommandOptionsRejectsMissingDash)
{
    const int ARGC = 4;
    const char* ARGV[ARGC] =
    {
        "", // argv[0] is usually the application name
        "crashcount",
        "2",
        "--space"
    };
    bool ok = mApp->parseCommandOptions(ARGC, const_cast<char**>(ARGV));
    EXPECT_FALSE(ok) << "command line parse failure";
}

TEST_F(LLAppTest, ParseCommandOptionsRejectsStrayValue)
{
    const int ARGC = 4;
    const char* ARGV[ARGC] =
    {
        "", // argv[0] is usually the application name
        "--crashcount",
        "2",
        "space"
    };
    bool ok = mApp->parseCommandOptions(ARGC, const_cast<char**>(ARGV));
    EXPECT_FALSE(ok) << "command line parse failure";
}

TEST_F(LLAppTest, OptionPriorityOverride)
{
    LLSD options;
    options["boolean-test"] = true;
    mApp->setOptionData(LLApp::PRIORITY_GENERAL_CONFIGURATION, options);
    EXPECT_TRUE(mApp->getOption("boolean-test").asBoolean()) << "bool set";
    options["boolean-test"] = false;
    mApp->setOptionData(LLApp::PRIORITY_RUNTIME_OVERRIDE, options);
    EXPECT_FALSE(mApp->getOption("boolean-test").asBoolean()) << "bool unset";
}
