/**
 * @file llmessageconfig_test.cpp
 * @date   March 2007
 * @brief LLMessageConfig unit tests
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

#include "llmessageconfig.h"
#include "llsdserialize.h"
#include "llfile.h"
#include "lltimer.h"
#include "llframetimer.h"
#include "llsdutil.h"

#include <sstream>

class LLMessageConfigTest : public ::testing::Test
{
protected:
    std::string mTestConfigDir;

    void SetUp() override
    {
        LLUUID random;
        random.generate();
        // generate temp dir
        std::ostringstream oStr;
#if LL_WINDOWS
        oStr << "llmessage-config-test-" << random;
#else
        oStr << "/tmp/llmessage-config-test-" << random;
#endif
        mTestConfigDir = oStr.str();
        LLFile::mkdir(mTestConfigDir);
        writeConfigFile(LLSD());
        LLMessageConfig::initClass("simulator", mTestConfigDir);
    }

    void TearDown() override
    {
        // rm contents of temp dir
        int rmfile = LLFile::remove((mTestConfigDir + "/message.xml"));
        EXPECT_EQ(rmfile, 0) << "rmfile value";
        // rm temp dir
        int rmdir = LLFile::remove(mTestConfigDir);
        EXPECT_EQ(rmdir, 0) << "rmdir value";
    }

    void writeConfigFile(const LLSD& config)
    {
        llofstream file((mTestConfigDir + "/message.xml").c_str());
        if (file.is_open())
        {
            LLSDSerialize::toPrettyXML(config, file);
        }
        file.close();
    }
};

// tests server defaults
TEST_F(LLMessageConfigTest, ServerDefaults)
{
    LLSD config;
    config["serverDefaults"]["simulator"] = "template";
    LLMessageConfig::useConfig(config);
    EXPECT_EQ(LLMessageConfig::getServerDefaultFlavor(),
              LLMessageConfig::TEMPLATE_FLAVOR)
        << "Ensure server default is not template";
}

// tests message flavors
TEST_F(LLMessageConfigTest, MessageFlavors)
{
    LLSD config;
    config["serverDefaults"]["simulator"] = "template";
    config["messages"]["msg1"]["flavor"] = "template";
    config["messages"]["msg2"]["flavor"] = "llsd";
    LLMessageConfig::useConfig(config);
    ASSERT_EQ(LLMessageConfig::getMessageFlavor("msg1"),
              LLMessageConfig::TEMPLATE_FLAVOR)
        << "Ensure msg template flavor";
    EXPECT_EQ(LLMessageConfig::getMessageFlavor("msg2"),
              LLMessageConfig::LLSD_FLAVOR)
        << "Ensure msg llsd flavor";
}

// (tut defined test<4> before test<3> but ran them in numeric order;
// they're in run order here.)

// tests trusted/untrusted senders
TEST_F(LLMessageConfigTest, TrustedAndUntrustedSenders)
{
    LLSD config;
    config["serverDefaults"]["simulator"] = "template";
    config["messages"]["msg1"]["flavor"] = "llsd";
    config["messages"]["msg1"]["trusted-sender"] = false;
    config["messages"]["msg2"]["flavor"] = "llsd";
    config["messages"]["msg2"]["trusted-sender"] = true;
    LLMessageConfig::useConfig(config);
    ASSERT_EQ(LLMessageConfig::getSenderTrustedness("msg1"),
              LLMessageConfig::UNTRUSTED)
        << "Ensure untrusted is untrusted";
    ASSERT_EQ(LLMessageConfig::getSenderTrustedness("msg2"),
              LLMessageConfig::TRUSTED)
        << "Ensure trusted is trusted";
    EXPECT_EQ(LLMessageConfig::getSenderTrustedness("msg3"),
              LLMessageConfig::NOT_SET)
        << "Ensure missing trustedness is NOT_SET";
}

// tests message flavor defaults
TEST_F(LLMessageConfigTest, MessageFlavorDefaults)
{
    LLSD config;
    config["serverDefaults"]["simulator"] = "llsd";
    config["messages"]["msg1"]["trusted-sender"] = true;
    LLMessageConfig::useConfig(config);
    ASSERT_EQ(LLMessageConfig::getMessageFlavor("Test"),
              LLMessageConfig::NO_FLAVOR)
        << "Ensure missing message gives no flavor";
    ASSERT_EQ(LLMessageConfig::getMessageFlavor("msg1"),
              LLMessageConfig::NO_FLAVOR)
        << "Ensure missing flavor is NO_FLAVOR even with sender trustedness set";
    EXPECT_EQ(LLMessageConfig::getServerDefaultFlavor(),
              LLMessageConfig::LLSD_FLAVOR)
        << "Ensure server default is llsd";
}

// tests trusted/untrusted without flag, only flavor
TEST_F(LLMessageConfigTest, FlavorWithoutTrustedFlag)
{
    LLSD config;
    config["serverDefaults"]["simulator"] = "template";
    config["messages"]["msg1"]["flavor"] = "llsd";
    LLMessageConfig::useConfig(config);
    ASSERT_EQ(LLMessageConfig::getMessageFlavor("msg1"),
              LLMessageConfig::LLSD_FLAVOR)
        << "Ensure msg1 exists, has llsd flavor";
    EXPECT_EQ(LLMessageConfig::getSenderTrustedness("msg1"),
              LLMessageConfig::NOT_SET)
        << "Ensure missing trusted is not set";
}

TEST_F(LLMessageConfigTest, CapBans)
{
    LLSD config;
    config["capBans"]["MapLayer"] = true;
    config["capBans"]["MapLayerGod"] = false;
    LLMessageConfig::useConfig(config);
    ASSERT_EQ(LLMessageConfig::isCapBanned("MapLayer"),
              true)
        << "Ensure cap ban true MapLayer";
    EXPECT_EQ(LLMessageConfig::isCapBanned("MapLayerGod"),
              false)
        << "Ensure cap ban false";
}

// tests that config changes are picked up/refreshed periodically
TEST_F(LLMessageConfigTest, ConfigFileReloadedPeriodically)
{
    LLSD config;
    config["serverDefaults"]["simulator"] = "llsd";
    writeConfigFile(config);

    // wait for it to reload after N seconds
    ms_sleep(6*1000);
    LLFrameTimer::updateFrameTime();
    EXPECT_EQ(LLMessageConfig::getServerDefaultFlavor(),
              LLMessageConfig::LLSD_FLAVOR)
        << "Ensure reload after 6 seconds";
}

// tests that config changes are picked up/refreshed periodically
// (this one tests only-send-latest)
TEST_F(LLMessageConfigTest, OnlySendLatest)
{
    LLSD config;
    config["serverDefaults"]["simulator"] = "template";
    config["messages"]["msg1"]["flavor"] = "llsd";
    config["messages"]["msg1"]["only-send-latest"] = true;
    config["messages"]["msg2"]["flavor"] = "llsd";
    config["messages"]["msg2"]["only-send-latest"] = false;
    LLMessageConfig::useConfig(config);
    ASSERT_EQ(LLMessageConfig::onlySendLatest("msg1"),
              true)
        << "Ensure msg1 exists, sent latest-only";
    EXPECT_EQ(LLMessageConfig::onlySendLatest("msg2"),
              false)
        << "Ensure msg2 exists, sent latest-only";
}

// tests that event queue max is reloaded
TEST_F(LLMessageConfigTest, MaxQueuedEvents)
{
    LLSD config;
    config["maxQueuedEvents"] = 200;
    LLMessageConfig::useConfig(config);
    ASSERT_EQ(LLMessageConfig::getMaxQueuedEvents(),
              200)
        << "Ensure setting maxQueuedEvents";

    LLMessageConfig::useConfig(LLSD());
    EXPECT_EQ(LLMessageConfig::getMaxQueuedEvents(),
              100)
        << "Ensure default of event queue max 100";
}
