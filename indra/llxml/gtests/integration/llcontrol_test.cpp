/**
 * @file llcontrol_test.cpp
 * @date   February 2008
 * @brief control group unit tests
 *
 * $LicenseInfo:firstyear=2008&license=viewerlgpl$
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

#include "llsdserialize.h"
#include "llfile.h"
#include "stringize.h"

#include "llcontrol.h"

#include <memory>
#include <vector>

class LLControlGroupTest : public ::testing::Test
{
protected:
    std::unique_ptr<LLControlGroup> mCG;
    std::string mTestConfigDir;
    std::string mTestConfigFile;
    std::vector<std::string> mCleanups;
    static bool mListenerFired;

    LLControlGroupTest()
    {
        mCG.reset(new LLControlGroup("foo"));
        LLUUID random;
        random.generate();
        // generate temp dir
        mTestConfigDir = STRINGIZE(LLFile::tmpdir() << "llcontrol-test-" << random << "/");
        mTestConfigFile = mTestConfigDir + "settings.xml";
        LLFile::mkdir(mTestConfigDir);
        LLSD config;
        config["TestSetting"]["Comment"] = "Dummy setting used for testing";
        config["TestSetting"]["Persist"] = 1;
        config["TestSetting"]["Type"] = "U32";
        config["TestSetting"]["Value"] = 12;
        writeSettingsFile(config);
    }

    ~LLControlGroupTest() override
    {
        //Remove test files
        for (auto filename : mCleanups)
        {
            LLFile::remove(filename);
        }
        LLFile::remove(mTestConfigFile);
        LLFile::remove(mTestConfigDir);
    }

    void writeSettingsFile(const LLSD& config)
    {
        llofstream file(mTestConfigFile.c_str());
        if (file.is_open())
        {
            LLSDSerialize::toPrettyXML(config, file);
        }
        file.close();
    }

    static bool handleListenerTest()
    {
        LLControlGroupTest::mListenerFired = true;
        return true;
    }
};

bool LLControlGroupTest::mListenerFired = false;

//load settings from files - LLSD
TEST_F(LLControlGroupTest, LoadFromFile)
{
    int results = mCG->loadFromFile(mTestConfigFile.c_str());
    EXPECT_EQ(results, 1) << "number of settings";
    EXPECT_EQ(mCG->getU32("TestSetting"), 12u) << "value of setting";
}

//save settings to files
TEST_F(LLControlGroupTest, SaveToFile)
{
    int results = mCG->loadFromFile(mTestConfigFile.c_str());
    mCG->setU32("TestSetting", 13);
    EXPECT_EQ(mCG->getU32("TestSetting"), 13u) << "value of changed setting";
    LLControlGroup test_cg("foo2");
    std::string temp_test_file = (mTestConfigDir + "setting_llsd_temp.xml");
    mCleanups.push_back(temp_test_file);
    mCG->saveToFile(temp_test_file.c_str(), true);
    results = test_cg.loadFromFile(temp_test_file.c_str());
    EXPECT_EQ(results, 1) << "number of changed settings loaded";
    EXPECT_EQ(test_cg.getU32("TestSetting"), 13u) << "value of changed settings loaded";
}

//priorities
TEST_F(LLControlGroupTest, NonPersistedChangesAreNotSaved)
{
    // Pass default_values = true. This tells loadFromFile() we're loading
    // a default settings file that declares variables, rather than a user
    // settings file. When loadFromFile() encounters an unrecognized user
    // settings variable, it forcibly preserves it (CHOP-962).
    int results = mCG->loadFromFile(mTestConfigFile.c_str(), true);
    LLControlVariable* control = mCG->getControl("TestSetting");
    ASSERT_NE(control, nullptr) << "TestSetting loaded";
    LLSD new_value = 13;
    control->setValue(new_value, false);
    EXPECT_EQ(mCG->getU32("TestSetting"), 13u) << "value of changed setting";
    LLControlGroup test_cg("foo3");
    std::string temp_test_file = (mTestConfigDir + "setting_llsd_persist_temp.xml");
    mCleanups.push_back(temp_test_file);
    mCG->saveToFile(temp_test_file.c_str(), true);
    results = test_cg.loadFromFile(temp_test_file.c_str());
    //If we haven't changed any settings, then we shouldn't have any settings to load
    EXPECT_EQ(results, 0) << "number of non-persisted changed settings loaded";
}

//listeners
TEST_F(LLControlGroupTest, ListenerFiresOnChange)
{
    int results = mCG->loadFromFile(mTestConfigFile.c_str());
    ASSERT_EQ(results, 1) << "number of settings";
    mCG->getControl("TestSetting")->getSignal()->connect(boost::bind(&LLControlGroupTest::handleListenerTest));
    mCG->setU32("TestSetting", 13);
    EXPECT_TRUE(mListenerFired) << "listener fired on changed setting";
}
