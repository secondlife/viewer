/**
 * @file llslurl_test.cpp
 * @author Roxie
 * @date 2009-02-10
 * @brief Test the sec api functionality
 *
 * $LicenseInfo:firstyear=2009&license=viewerlgpl$
 * Second Life Viewer Source Code
 * Copyright (C) 2014, Linden Research, Inc.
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

#include "llviewerprecompiledheaders.h"

#include "support/llcommontest.h"

#include "llviewernetwork.h"
#include "llslurl.h"
#include "llcontrol.h"
#include "llsdserialize.h"

namespace
{

// Should not collide with other test programs creating temp files.
static const char * const TEST_FILENAME("llslurl_test.xml");

}

//
// Stub implementation for LLTrans
//
class LLTrans
{
public:
    static std::string getString(std::string_view xml_desc, const LLStringUtil::format_map_t& args, bool def_string = false);
};

std::string LLTrans::getString(std::string_view xml_desc, const LLStringUtil::format_map_t& args, bool def_string)
{
    return std::string();
}

//----------------------------------------------------------------------------
// Mock objects for the dependencies of the code we're testing

LLControlGroup::LLControlGroup(const std::string& name)
: LLInstanceTracker<LLControlGroup, std::string>(name) {}
LLControlGroup::~LLControlGroup() {}
LLControlVariable* LLControlGroup::declareString(const std::string& name,
                                   const std::string& initial_val,
                                   const std::string& comment,
                                   LLControlVariable::ePersist persist) {return NULL;}
void LLControlGroup::setString(std::string_view name, const std::string& val){}

std::string gCmdLineLoginURI;
std::string gCmdLineGridChoice;
std::string gCmdLineHelperURI;
std::string gLoginPage;
std::string gCurrentGrid;
std::string LLControlGroup::getString(std::string_view name)
{
    if (name == "CmdLineGridChoice")
        return gCmdLineGridChoice;
    else if (name == "CmdLineHelperURI")
        return gCmdLineHelperURI;
    else if (name == "LoginPage")
        return gLoginPage;
    else if (name == "CurrentGrid")
        return gCurrentGrid;
    return "";
}

LLSD LLControlGroup::getLLSD(std::string_view name)
{
    if (name == "CmdLineLoginURI")
    {
        if(!gCmdLineLoginURI.empty())
        {
            return LLSD(gCmdLineLoginURI);
        }
    }
    return LLSD();
}

LLPointer<LLControlVariable> LLControlGroup::getControl(std::string_view name)
{
    ctrl_name_table_t::iterator iter = mNameTable.find(name.data());
    return iter == mNameTable.end() ? LLPointer<LLControlVariable>() : iter->second;
}

LLControlGroup gSavedSettings("test");
const char *gSampleGridFile =
    "<?xml version=\"1.0\"?>"
    "<llsd>"
    "  <map>"
    "    <key>foo.bar.com</key>"
    "    <map>"
    "      <key>helper_uri</key><string>https://foobar/helpers/</string>"
    "      <key>label</key><string>Foobar Grid</string>"
    "      <key>login_page</key><string>foobar/loginpage</string>"
    "      <key>login_uri</key>"
    "      <array>"
    "        <string>foobar/loginuri</string>"
    "      </array>"
    "      <key>keyname</key><string>foo.bar.com</string>"
    "      <key>credential_type</key><string>agent</string>"
    "      <key>grid_login_id</key><string>FooBar</string>"
    "    </map>"
    "    <key>my.grid.com</key>"
    "    <map>"
    "      <key>helper_uri</key><string>https://mygrid/helpers/</string>"
    "      <key>label</key><string>My Grid</string>"
    "      <key>login_page</key><string>mygrid/loginpage</string>"
    "      <key>login_uri</key>"
    "      <array>"
    "        <string>mygrid/loginuri</string>"
    "      </array>"
    "      <key>keyname</key><string>my.grid.com</string>"
    "      <key>credential_type</key><string>agent</string>"
    "      <key>grid_login_id</key><string>MyGrid</string>"
    "    </map>"
    "  </map>"
    "</llsd>"
    ;

// -------------------------------------------------------------------------------------------
// Tests
// -------------------------------------------------------------------------------------------
class LLSLURLTest : public ::testing::Test
{
protected:
    LLSLURLTest()
    {
        LLGridManager::createInstance();
        LLGridManager::getInstance()->initialize(std::string(""));
    }
    ~LLSLURLTest() override
    {
        LLGridManager::deleteSingleton();
    }
};

// construction from slurl string
TEST_F(LLSLURLTest, ConstructFromString)
{
    llofstream gridfile(TEST_FILENAME);
    gridfile << gSampleGridFile;
    gridfile.close();

    LLGridManager::getInstance()->initialize(TEST_FILENAME);

    LLGridManager::getInstance()->setGridChoice("util.agni.lindenlab.com");

    LLSLURL slurl = LLSLURL("");
    EXPECT_EQ((int)slurl.getType(), LLSLURL::LAST_LOCATION) << "null slurl";

    slurl = LLSLURL("https://slurl.com/secondlife/myregion");
    EXPECT_EQ(slurl.getType(), LLSLURL::LOCATION) << "slurl.com slurl, region only - type";
    EXPECT_EQ(slurl.getSLURLString(),
              "https://maps.secondlife.com/secondlife/myregion/128/128/0") << "slurl.com slurl, region only";

    slurl = LLSLURL("https://maps.secondlife.com/secondlife/myregion/1/2/3");
    EXPECT_EQ(slurl.getType(), LLSLURL::LOCATION) << "maps.secondlife.com slurl, region + coords - type";
    EXPECT_EQ(slurl.getSLURLString(),
              "https://maps.secondlife.com/secondlife/myregion/1/2/3") << "maps.secondlife.com slurl, region + coords";

    slurl = LLSLURL("secondlife://");
    EXPECT_EQ(slurl.getType(), LLSLURL::EMPTY) << "secondlife: slurl, empty - type";

    slurl = LLSLURL("secondlife:///");
    EXPECT_EQ(slurl.getType(), LLSLURL::EMPTY) << "secondlife: slurl, root - type";

    slurl = LLSLURL("secondlife://myregion");
    EXPECT_EQ(slurl.getType(), LLSLURL::LOCATION) << "secondlife: slurl, region only - type";
    EXPECT_EQ(slurl.getSLURLString(),
              "https://maps.secondlife.com/secondlife/myregion/128/128/0") << "secondlife: slurl, region only";

    slurl = LLSLURL("secondlife://myregion/1/2/3");
    EXPECT_EQ(slurl.getType(), LLSLURL::LOCATION) << "secondlife: slurl, region + coords - type";
    EXPECT_EQ(slurl.getSLURLString(),
              "https://maps.secondlife.com/secondlife/myregion/1/2/3") << "secondlife slurl, region + coords";

    slurl = LLSLURL("/myregion");
    EXPECT_EQ(slurl.getType(), LLSLURL::LOCATION) << "/region slurl, region- type";
    EXPECT_EQ(slurl.getSLURLString(),
              "https://maps.secondlife.com/secondlife/myregion/128/128/0") << "/region slurl, region ";

    slurl = LLSLURL("/myregion/1/2/3");
    EXPECT_EQ(slurl.getType(), LLSLURL::LOCATION) << "/: slurl, region + coords - type";
    EXPECT_EQ(slurl.getSLURLString(),
              "https://maps.secondlife.com/secondlife/myregion/1/2/3") << "/ slurl, region + coords";

    slurl = LLSLURL("my region/1/2/3");
    EXPECT_EQ(slurl.getType(), LLSLURL::LOCATION) << " slurl, region + coords - type";
    EXPECT_EQ(slurl.getSLURLString(),
              "https://maps.secondlife.com/secondlife/my%20region/1/2/3") << " slurl, region + coords";

    LLGridManager::getInstance()->setGridChoice("my.grid.com");
    slurl = LLSLURL("https://my.grid.com/region/my%20region/1/2/3");
    EXPECT_EQ(slurl.getType(), LLSLURL::LOCATION) << "grid slurl, region + coords - type";
    EXPECT_EQ(slurl.getSLURLString(),
              "https://my.grid.com/region/my%20region/1/2/3") << "grid slurl, region + coords";

    slurl = LLSLURL("https://my.grid.com/region/my region");
    EXPECT_EQ(slurl.getType(), LLSLURL::LOCATION) << "grid slurl, region + coords - type";
    EXPECT_EQ(slurl.getSLURLString(),
              "https://my.grid.com/region/my%20region/128/128/0") << "grid slurl, region + coords";

    LLGridManager::getInstance()->setGridChoice("foo.bar.com");
    slurl = LLSLURL("/myregion/1/2/3");
    EXPECT_EQ(slurl.getType(), LLSLURL::LOCATION) << "/: slurl, region + coords - type";
    EXPECT_EQ(slurl.getSLURLString(),
              "https://foo.bar.com/region/myregion/1/2/3") << "/ slurl, region + coords";

    slurl = LLSLURL("myregion/1/2/3");
    EXPECT_EQ(slurl.getType(), LLSLURL::LOCATION) << ": slurl, region + coords - type";
    EXPECT_EQ(slurl.getSLURLString(),
              "https://foo.bar.com/region/myregion/1/2/3") << " slurl, region + coords";

    slurl = LLSLURL(LLSLURL::SIM_LOCATION_HOME);
    EXPECT_EQ(slurl.getType(), LLSLURL::HOME_LOCATION) << "home";

    slurl = LLSLURL(LLSLURL::SIM_LOCATION_LAST);
    EXPECT_EQ(slurl.getType(), LLSLURL::LAST_LOCATION) << "last";

    slurl = LLSLURL("secondlife:///app/foo/bar?12345");
    EXPECT_EQ(slurl.getType(), LLSLURL::APP) << "app";
    EXPECT_EQ(slurl.getAppCmd(), "foo") << "appcmd";
    ASSERT_EQ(slurl.getAppPath().size(), 1) << "apppath";
    EXPECT_EQ(slurl.getAppPath()[0].asString(), "bar") << "apppath2";
    EXPECT_EQ(slurl.getAppQuery(), "12345") << "appquery";
    EXPECT_EQ(slurl.getGrid(), "FooBar") << "grid1";

    slurl = LLSLURL("secondlife://Aditi/app/foo/bar?12345");
    EXPECT_EQ(slurl.getType(), LLSLURL::APP) << "app";
    EXPECT_EQ(slurl.getAppCmd(), "foo") << "appcmd";
    ASSERT_EQ(slurl.getAppPath().size(), 1) << "apppath";
    EXPECT_EQ(slurl.getAppPath()[0].asString(), "bar") << "apppath2";
    EXPECT_EQ(slurl.getAppQuery(), "12345") << "appquery";
    EXPECT_EQ(slurl.getGrid(), "Aditi") << "grid2";

    LLGridManager::getInstance()->setGridChoice("foo.bar.com");
    slurl = LLSLURL("secondlife:///secondlife/myregion/1/2/3");
    EXPECT_EQ(slurl.getType(), LLSLURL::LOCATION) << "/: slurl, region + coords - type";
    EXPECT_EQ(slurl.getType(), LLSLURL::LOCATION) << "location";
    EXPECT_EQ("myregion", slurl.getRegion()) << "region";
    EXPECT_EQ(slurl.getGrid(), "util.agni.lindenlab.com") << "grid3";

    slurl = LLSLURL("secondlife://Aditi/secondlife/myregion/1/2/3");
    EXPECT_EQ(slurl.getType(), LLSLURL::LOCATION) << "/: slurl, region + coords - type";
    EXPECT_EQ(slurl.getType(), LLSLURL::LOCATION) << "location";
    EXPECT_EQ("myregion", slurl.getRegion()) << "region";
    EXPECT_EQ(slurl.getGrid(), "Aditi" ) << "grid4";

    LLGridManager::getInstance()->setGridChoice("my.grid.com");
    slurl = LLSLURL("https://my.grid.com/app/foo/bar?12345");
    EXPECT_EQ(slurl.getType(), LLSLURL::APP) << "app";
    EXPECT_EQ(slurl.getAppCmd(), "foo") << "appcmd";
    ASSERT_EQ(slurl.getAppPath().size(), 1) << "apppath";
    EXPECT_EQ(slurl.getAppPath()[0].asString(), "bar") << "apppath2";
    EXPECT_EQ(slurl.getAppQuery(), "12345") << "appquery";

}

// construction from grid/region/vector combos
TEST_F(LLSLURLTest, ConstructFromGridRegionVector)
{
    llofstream gridfile(TEST_FILENAME);
    gridfile << gSampleGridFile;
    gridfile.close();

    LLGridManager::getInstance()->initialize(TEST_FILENAME);

    LLSLURL slurl = LLSLURL("my.grid.com", "my region");
    EXPECT_EQ(slurl.getType(), LLSLURL::LOCATION) << "grid/region - type";
    EXPECT_EQ(slurl.getSLURLString(),
              "https://my.grid.com/region/my%20region/128/128/0") << "grid/region";

    slurl = LLSLURL("my.grid.com", "my region", LLVector3(1,2,3));
    EXPECT_EQ(slurl.getType(), LLSLURL::LOCATION) << "grid/region/vector - type";
    EXPECT_EQ(slurl.getSLURLString(),
              "https://my.grid.com/region/my%20region/1/2/3") << " grid/region/vector";

    LLGridManager::getInstance()->setGridChoice("util.agni.lindenlab.com");
    slurl = LLSLURL("my region", LLVector3(1,2,3));
    EXPECT_EQ(slurl.getType(), LLSLURL::LOCATION) << "default grid/region/vector - type";
    EXPECT_EQ(slurl.getSLURLString(),
              "https://maps.secondlife.com/secondlife/my%20region/1/2/3") << " default grid/region/vector";

    LLGridManager::getInstance()->setGridChoice("MyGrid");
    slurl = LLSLURL("my region", LLVector3(1,2,3));
    EXPECT_EQ(slurl.getType(), LLSLURL::LOCATION) << "default grid/region/vector - type";
    EXPECT_EQ(slurl.getSLURLString(),
              "https://my.grid.com/region/my%20region/1/2/3") << " default grid/region/vector";

}

// Accessors
TEST_F(LLSLURLTest, Accessors)
{
    llofstream gridfile(TEST_FILENAME);
    gridfile << gSampleGridFile;
    gridfile.close();

    LLGridManager::getInstance()->initialize(TEST_FILENAME);

    LLGridManager::getInstance()->setGridChoice("my.grid.com");
    LLSLURL slurl = LLSLURL("https://my.grid.com/region/my%20region/1/2/3");
    EXPECT_EQ(slurl.getLoginString(), "uri:my region&amp;1&amp;2&amp;3") << "login string";
    EXPECT_EQ(slurl.getLocationString(), "my region/1/2/3") << "location string";
    EXPECT_EQ(slurl.getGrid(), "my.grid.com") << "grid";
    EXPECT_EQ(slurl.getRegion(), "my region") << "region";
    EXPECT_EQ(slurl.getPosition(), LLVector3(1, 2, 3)) << "position";

}
