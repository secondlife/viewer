/**
 * @file llviewernetwork_test.cpp
 * @author Roxie
 * @date 2009-03-9
 * @brief Test the viewernetwork functionality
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
#include "llcontrol.h"
#include "llfile.h"

namespace
{

// Should not collide with other test programs creating temp files.
static const char * const TEST_FILENAME("llviewernetwork_test.xml");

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
    std::string grid_label = std::string();
    if(xml_desc == "AgniGridLabel")
    {
        grid_label = "Second Life Main Grid (Agni)";
    }
    else if(xml_desc == "AditiGridLabel")
    {
        grid_label = "Second Life Beta Test Grid (Aditi)";
    }

    return grid_label;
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
    "    <key>altgrid.long.name</key>"
    "    <map>"
    "      <key>helper_uri</key><string>https://helper1/helpers/</string>"
    "      <key>label</key><string>Alternative Grid</string>"
    "      <key>login_page</key><string>altgrid/loginpage</string>"
    "      <key>login_uri</key>"
    "      <array>"
    "        <string>altgrid/myloginuri1</string>"
    "        <string>altgrid/myloginuri2</string>"
    "      </array>"
    "      <key>keyname</key><string>altgrid.long.name</string>"
    "      <key>credential_type</key><string>agent</string>"
    "      <key>grid_login_id</key><string>AltGrid</string>"
    "    </map>"
    "    <key>minimal.long.name</key>"
    "    <map>"
    "      <key>keyname</key><string>minimal.long.name</string>"
    "    </map>"
    "    <!-- Note that the values for agni and aditi below are deliberately"
    "         incorrect to test that they are not overwritten -->"
    "    <key>util.agni.lindenlab.com</key> <!-- conflict -->"
    "    <map>"
    "      <key>helper_uri</key><string>https://helper1/helpers/</string>"
    "      <key>grid_login_id</key><string>mylabel</string>"
    "      <key>label</key><string>mylabel</string>"
    "      <key>login_page</key><string>loginpage</string>"
    "      <key>login_uri</key>"
    "      <array>"
    "        <string>myloginuri</string>"
    "      </array>"
    "      <key>keyname</key><string>util.agni.lindenlab.com</string> <!-- conflict -->"
    "    </map>"
    "    <key>util.foobar.lindenlab.com</key>"
    "    <map>"
    "      <key>helper_uri</key><string>https://helper1/helpers/</string>"
    "      <key>grid_login_id</key><string>Aditi</string> <!-- conflict -->"
    "      <key>label</key><string>mylabel</string>"
    "      <key>login_page</key><string>loginpage</string>"
    "      <key>login_uri</key>"
    "      <array>"
    "        <string>myloginuri</string>"
    "      </array>"
    "      <key>update_query_url_base</key><string>https://update.secondlife.com/update</string>"
    "      <key>keyname</key><string>util.foobar.lindenlab.com</string>"
    "    </map>"
    "  </map>"
    "</llsd>"
    ;
// -------------------------------------------------------------------------------------------
// Tests
// -------------------------------------------------------------------------------------------
class LLViewerNetworkTest : public ::testing::Test
{
protected:
    LLViewerNetworkTest()
    {
        LLGridManager::createInstance();
        LLFile::remove(TEST_FILENAME);
        gCmdLineLoginURI.clear();
        gCmdLineGridChoice.clear();
        gCmdLineHelperURI.clear();
        gLoginPage.clear();
        gCurrentGrid.clear();
    }
    ~LLViewerNetworkTest() override
    {
        LLFile::remove(TEST_FILENAME);
        LLGridManager::deleteSingleton();
    }
};

// initialization without a grid file
TEST_F(LLViewerNetworkTest, InitializeWithoutGridFile)
{
    LLGridManager *manager = LLGridManager::getInstance();
    // grid file doesn't exist
    manager->initialize(TEST_FILENAME);
    // validate that some of the defaults are available.
    std::map<std::string, std::string> known_grids = manager->getKnownGrids();
    EXPECT_EQ(known_grids.size(), 2U) << "Known grids is a string-string map of size 2";
    EXPECT_EQ(known_grids[std::string("util.agni.lindenlab.com")],
              std::string("Second Life Main Grid (Agni)")) << "Agni has the right name and label";
    EXPECT_EQ(known_grids[std::string("util.aditi.lindenlab.com")],
              std::string("Second Life Beta Test Grid (Aditi)")) << "Aditi has the right name and label";
    EXPECT_EQ(LLGridManager::getInstance()->getGrid("util.agni.lindenlab.com"),
              std::string("util.agni.lindenlab.com")) << "name for agni";
    EXPECT_EQ(std::string("Agni"),
              LLGridManager::getInstance()->getGridId("util.agni.lindenlab.com")) << "id for agni";
    EXPECT_EQ(std::string("https://update.secondlife.com/update"),
              LLGridManager::getInstance()->getUpdateServiceURL())
        << "update url base for Agni"; // relies on agni being the default
    EXPECT_EQ(LLGridManager::getInstance()->getGridLabel("util.agni.lindenlab.com"),
              std::string("Second Life Main Grid (Agni)")) << "label for agni";

    std::vector<std::string> login_uris;
    LLGridManager::getInstance()->getLoginURIs(std::string("util.agni.lindenlab.com"), login_uris);
    ASSERT_EQ(1U, login_uris.size()) << "Number of login uris for agni";
    EXPECT_EQ(login_uris[0],
              std::string("https://login.agni.lindenlab.com/cgi-bin/login.cgi")) << "Agni login uri";
    EXPECT_EQ(LLGridManager::getInstance()->getHelperURI("util.agni.lindenlab.com"),
              std::string("https://secondlife.com/helpers/")) << "Agni helper uri";
    EXPECT_EQ(LLGridManager::getInstance()->getLoginPage("util.agni.lindenlab.com"),
              std::string("https://viewer-splash-v2.secondlife.com/")) << "Agni login page";
    EXPECT_TRUE(LLGridManager::getInstance()->isSystemGrid("util.agni.lindenlab.com"))
        << "Agni is a system grid";

    EXPECT_EQ(LLGridManager::getInstance()->getGrid("util.aditi.lindenlab.com"),
              std::string("util.aditi.lindenlab.com")) << "name for aditi";
    EXPECT_EQ(LLGridManager::getInstance()->getGridId("util.aditi.lindenlab.com"),
              std::string("Aditi")) << "id for aditi";
    EXPECT_EQ(LLGridManager::getInstance()->getGridLabel("util.aditi.lindenlab.com"),
              std::string("Second Life Beta Test Grid (Aditi)")) << "label for aditi";

    LLGridManager::getInstance()->getLoginURIs(std::string("util.aditi.lindenlab.com"), login_uris);

    ASSERT_EQ(1U, login_uris.size()) << "Number of login uris for aditi";
    EXPECT_EQ(login_uris[0],
              std::string("https://login.aditi.lindenlab.com/cgi-bin/login.cgi")) << "Aditi login uri";
    EXPECT_EQ(LLGridManager::getInstance()->getHelperURI("util.aditi.lindenlab.com"),
              std::string("https://secondlife.aditi.lindenlab.com/helpers/")) << "Aditi helper uri";
    EXPECT_EQ(LLGridManager::getInstance()->getLoginPage("util.aditi.lindenlab.com"),
              std::string("https://viewer-splash-v2.secondlife.com/")) << "Aditi login page";
    EXPECT_TRUE(LLGridManager::getInstance()->isSystemGrid("util.aditi.lindenlab.com"))
        << "Aditi is a system grid";
}

// initialization with a grid file
TEST_F(LLViewerNetworkTest, InitializeWithGridFile)
{
    llofstream gridfile(TEST_FILENAME);
    gridfile << gSampleGridFile;
    gridfile.close();

    LLGridManager::getInstance()->initialize(TEST_FILENAME);
    std::map<std::string, std::string> known_grids = LLGridManager::getInstance()->getKnownGrids();
    EXPECT_EQ(4U, known_grids.size()) << "adding a grid via a grid file increases known grid size";

    // Verify that Agni and Aditi were not overwritten
    EXPECT_EQ(known_grids[std::string("util.agni.lindenlab.com")],
              std::string("Second Life Main Grid (Agni)")) << "Agni has the right name and label";
    EXPECT_EQ(known_grids[std::string("util.aditi.lindenlab.com")],
              std::string("Second Life Beta Test Grid (Aditi)")) << "Aditi has the right name and label";
    EXPECT_EQ(LLGridManager::getInstance()->getGrid("util.agni.lindenlab.com"),
              std::string("util.agni.lindenlab.com")) << "name for agni";
    EXPECT_EQ(LLGridManager::getInstance()->getGridId("util.agni.lindenlab.com"),
              std::string("Agni")) << "id for agni";
    EXPECT_EQ(std::string("https://update.secondlife.com/update"),
              LLGridManager::getInstance()->getUpdateServiceURL())
        << "update url base for Agni"; // relies on agni being the default
    EXPECT_EQ(LLGridManager::getInstance()->getGridLabel("util.agni.lindenlab.com"),
              std::string("Second Life Main Grid (Agni)")) << "label for agni";
    std::vector<std::string> login_uris;
    LLGridManager::getInstance()->getLoginURIs(std::string("util.agni.lindenlab.com"), login_uris);
    ASSERT_EQ(1U, login_uris.size()) << "Number of login uris for agni";
    EXPECT_EQ(login_uris[0],
              std::string("https://login.agni.lindenlab.com/cgi-bin/login.cgi")) << "Agni login uri";
    EXPECT_EQ(LLGridManager::getInstance()->getHelperURI("util.agni.lindenlab.com"),
              std::string("https://secondlife.com/helpers/")) << "Agni helper uri";
    EXPECT_EQ(LLGridManager::getInstance()->getLoginPage("util.agni.lindenlab.com"),
              std::string("https://viewer-splash-v2.secondlife.com/")) << "Agni login page";
    EXPECT_TRUE(LLGridManager::getInstance()->isSystemGrid("util.agni.lindenlab.com"))
        << "Agni is a system grid";

    EXPECT_EQ(LLGridManager::getInstance()->getGrid("util.aditi.lindenlab.com"),
              std::string("util.aditi.lindenlab.com")) << "name for aditi";
    EXPECT_EQ(LLGridManager::getInstance()->getGridId("util.aditi.lindenlab.com"),
              std::string("Aditi")) << "id for aditi";
    EXPECT_EQ(LLGridManager::getInstance()->getGridLabel("util.aditi.lindenlab.com"),
              std::string("Second Life Beta Test Grid (Aditi)")) << "label for aditi";

    LLGridManager::getInstance()->getLoginURIs(std::string("util.aditi.lindenlab.com"), login_uris);
    ASSERT_EQ(1U, login_uris.size()) << "Number of login uris for aditi";
    EXPECT_EQ(login_uris[0],
              std::string("https://login.aditi.lindenlab.com/cgi-bin/login.cgi")) << "Aditi login uri";
    EXPECT_EQ(LLGridManager::getInstance()->getHelperURI("util.aditi.lindenlab.com"),
              std::string("https://secondlife.aditi.lindenlab.com/helpers/")) << "Aditi helper uri";
    EXPECT_EQ(LLGridManager::getInstance()->getLoginPage("util.aditi.lindenlab.com"),
              std::string("https://viewer-splash-v2.secondlife.com/")) << "Aditi login page";
    EXPECT_TRUE(LLGridManager::getInstance()->isSystemGrid("util.aditi.lindenlab.com"))
        << "Aditi is a system grid";

    // Check the additional grid from the file
    EXPECT_EQ(known_grids["altgrid.long.name"],
              std::string("Alternative Grid")) << "alternative grid is in name<->label map";
    EXPECT_EQ(LLGridManager::getInstance()->getGrid("altgrid.long.name"),
              std::string("altgrid.long.name")) << "alternative grid name is set";
    EXPECT_EQ(LLGridManager::getInstance()->getGridId("altgrid.long.name"),
              std::string("AltGrid")) << "alternative grid id";
    EXPECT_EQ(LLGridManager::getInstance()->getGridLabel("altgrid.long.name"),
              std::string("Alternative Grid")) << "alternative grid label";
    std::vector<std::string> alt_login_uris;
    LLGridManager::getInstance()->getLoginURIs(std::string("altgrid.long.name"), alt_login_uris);
    ASSERT_EQ(2U, alt_login_uris.size()) << "Number of login uris for altgrid";
    EXPECT_EQ(alt_login_uris[0],
              std::string("altgrid/myloginuri1")) << "alternative grid first login uri";
    EXPECT_EQ(alt_login_uris[1],
              std::string("altgrid/myloginuri2")) << "alternative grid second login uri";
    EXPECT_EQ(LLGridManager::getInstance()->getHelperURI("altgrid.long.name"),
              std::string("https://helper1/helpers/")) << "alternative grid helper uri";
    EXPECT_EQ(LLGridManager::getInstance()->getLoginPage("altgrid.long.name"),
              std::string("altgrid/loginpage")) << "alternative grid login page";
    EXPECT_TRUE(! LLGridManager::getInstance()->isSystemGrid("altgrid.long.name"))
        << "alternative grid is NOT a system grid";

    EXPECT_EQ(known_grids["minimal.long.name"],
              std::string("minimal.long.name")) << "minimal grid is in name<->label map";
    EXPECT_EQ(LLGridManager::getInstance()->getGrid("minimal.long.name"),
              std::string("minimal.long.name")) << "minimal grid name is set";
    EXPECT_EQ(LLGridManager::getInstance()->getGridId("minimal.long.name"),
              std::string("minimal.long.name")) << "minimal grid id";
    EXPECT_EQ(LLGridManager::getInstance()->getGridLabel("minimal.long.name"),
              std::string("minimal.long.name")) << "minimal grid label";

    LLGridManager::getInstance()->getLoginURIs(std::string("minimal.long.name"), alt_login_uris);
    ASSERT_EQ(1U, alt_login_uris.size()) << "Number of login uris for altgrid";
    EXPECT_EQ(alt_login_uris[0],
              std::string("https://minimal.long.name/cgi-bin/login.cgi")) << "minimal grid login uri";
    EXPECT_EQ(LLGridManager::getInstance()->getHelperURI("minimal.long.name"),
              std::string("https://minimal.long.name/helpers/")) << "minimal grid helper uri";
    EXPECT_EQ(LLGridManager::getInstance()->getLoginPage("minimal.long.name"),
              std::string("https://minimal.long.name/app/login/")) << "minimal grid login page";

}


// validate grid selection
TEST_F(LLViewerNetworkTest, GridSelection)
{
    // adding a grid with simply a name will populate the values.
    llofstream gridfile(TEST_FILENAME);
    gridfile << gSampleGridFile;
    gridfile.close();

    LLGridManager::getInstance()->initialize(TEST_FILENAME);

    LLGridManager::getInstance()->setGridChoice("util.agni.lindenlab.com");
    EXPECT_EQ(LLGridManager::getInstance()->getGridLabel(),
              std::string("Second Life Main Grid (Agni)")) << "getGridLabel";
    EXPECT_EQ(LLGridManager::getInstance()->getGridId(),
              std::string("Agni")) << "getGridId";
    EXPECT_EQ(LLGridManager::getInstance()->getGrid(),
              std::string("util.agni.lindenlab.com")) << "getGrid";
    EXPECT_EQ(LLGridManager::getInstance()->getHelperURI(),
              std::string("https://secondlife.com/helpers/")) << "getHelperURI";
    EXPECT_EQ(LLGridManager::getInstance()->getLoginPage(),
              std::string("https://viewer-splash-v2.secondlife.com/")) << "getLoginPage";
    EXPECT_EQ(std::string("https://update.secondlife.com/update"),
              LLGridManager::getInstance()->getUpdateServiceURL())
        << "update url base for Agni"; // relies on agni being the default
    EXPECT_TRUE(LLGridManager::getInstance()->isInProductionGrid()) << "Is Agni a production grid";
    std::vector<std::string> uris;
    LLGridManager::getInstance()->getLoginURIs(uris);
    ASSERT_EQ(1U, uris.size()) << "getLoginURIs size";
    EXPECT_EQ(uris[0],
              std::string("https://login.agni.lindenlab.com/cgi-bin/login.cgi")) << "getLoginURIs";

    LLGridManager::getInstance()->setGridChoice("altgrid.long.name");
    EXPECT_EQ(LLGridManager::getInstance()->getGridLabel(),
              std::string("Alternative Grid")) << "getGridLabel";
    EXPECT_EQ(LLGridManager::getInstance()->getGridId(),
              std::string("AltGrid")) << "getGridId";
    EXPECT_TRUE(!LLGridManager::getInstance()->isSystemGrid())
        << "alternative grid is not a system grid";
    EXPECT_TRUE(!LLGridManager::getInstance()->isInProductionGrid())
        << "alternative grid is not a production grid";
}
