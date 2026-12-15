/**
 * @file llviewerhelputil_test.cpp
 * @brief Unit tests of LLViewerHelpUtil (llviewerhelputil.cpp).
 *
 * $LicenseInfo:firstyear=2001&license=viewerlgpl$
 * Second Life Viewer Source Code
 * Copyright (C) 2010-2026, Linden Research, Inc.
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

#include "llgtest.h"
#include "newview_stub.h"

#include "llviewerhelputil.h"

#include "llagent.h"
#include "llcontrol.h"
#include "llweb.h"

#include <string>
#include <tuple>

/*-------------------------------- doubles ---------------------------------*/

namespace
{
std::string sHelpURLFormat; // the "HelpURLFormat" setting
bool        sGodlike = false;

// What LLWeb::expandURLSubstitutions was asked to expand.
std::string sExpandedURL;
LLSD        sExpandedSubs;
} // namespace

LLControlGroup::LLControlGroup(const std::string& name) : LLInstanceTracker<LLControlGroup, std::string>(name) {}
LLControlGroup::~LLControlGroup() {}
std::string LLControlGroup::getString(std::string_view name)
{
    EXPECT_EQ(name, "HelpURLFormat") << "unexpected setting";
    return sHelpURLFormat;
}
LLControlGroup gSavedSettings("test");

LLAgent gAgent;
LLAgent::LLAgent() : mAgentAccess(nullptr) {}
LLAgent::~LLAgent() {}
bool LLAgent::isGodlike() const { return sGodlike; }

// Records the request, and expands only [TOPIC] and [DEBUG_MODE] (from the
// substitutions it's given): the rest ([LANGUAGE], [OS] and so on) is LLWeb's
// business, not LLViewerHelpUtil's.
std::string LLWeb::expandURLSubstitutions(const std::string& url, const LLSD& default_subs)
{
    sExpandedURL  = url;
    sExpandedSubs = default_subs;

    std::string expanded = url;
    LLStringUtil::replaceString(expanded, "[TOPIC]", default_subs["TOPIC"].asString());
    LLStringUtil::replaceString(expanded, "[DEBUG_MODE]", default_subs["DEBUG_MODE"].asString());
    return expanded;
}

/*--------------------------------- tests ----------------------------------*/

namespace
{

class LLViewerHelpUtilTest : public ::testing::Test
{
protected:
    void SetUp() override
    {
        sHelpURLFormat.clear();
        sGodlike = false;
        sExpandedURL.clear();
        sExpandedSubs = LLSD();
    }
};

} // namespace

// The URL is the HelpURLFormat setting, expanded by LLWeb.
TEST_F(LLViewerHelpUtilTest, ExpandsTheHelpURLFormat)
{
    sHelpURLFormat = "http://help.example.com/[LANGUAGE]/[TOPIC]";
    LLViewerHelpUtil::buildHelpURL("test_topic");
    EXPECT_EQ(sExpandedURL, sHelpURLFormat) << "not the setting";
}

TEST_F(LLViewerHelpUtilTest, BuildsTheURL)
{
    sHelpURLFormat = "http://help.example.com/[LANGUAGE]/[TOPIC][DEBUG_MODE]";
    EXPECT_EQ(LLViewerHelpUtil::buildHelpURL("test_topic"), "http://help.example.com/[LANGUAGE]/test_topic");

    sHelpURLFormat = "";
    EXPECT_EQ(LLViewerHelpUtil::buildHelpURL("test_topic"), "") << "blank format";
}

// Gods get the debug version of the help.
TEST_F(LLViewerHelpUtilTest, DebugModeIsForGods)
{
    LLViewerHelpUtil::buildHelpURL("topic");
    EXPECT_EQ(sExpandedSubs["DEBUG_MODE"].asString(), "");

    sGodlike = true;
    LLViewerHelpUtil::buildHelpURL("topic");
    EXPECT_EQ(sExpandedSubs["DEBUG_MODE"].asString(), "/debug");
}

// The topic is escaped for the URL: only RFC 3986 unreserved characters,
// less '~', are left alone.
class LLViewerHelpUtilEncodeTest :
    public LLViewerHelpUtilTest,
    public ::testing::WithParamInterface<std::tuple<std::string, std::string>>
{
};

TEST_P(LLViewerHelpUtilEncodeTest, TopicIsEscaped)
{
    const auto& [topic, expected] = GetParam();
    EXPECT_EQ(LLViewerHelpUtil::helpURLEncode(topic), expected);

    LLViewerHelpUtil::buildHelpURL(topic);
    EXPECT_EQ(sExpandedSubs["TOPIC"].asString(), expected) << "buildHelpURL didn't pass the escaped topic";
}

INSTANTIATE_TEST_SUITE_P(
    LLViewerHelpUtil, LLViewerHelpUtilEncodeTest,
    ::testing::Values(
        std::make_tuple("", ""),
        std::make_tuple("test_topic", "test_topic"),
        std::make_tuple("AZaz09-._", "AZaz09-._"),
        std::make_tuple("a b", "a%20b"),
        std::make_tuple("a/b?c&d=e#f", "a%2Fb%3Fc%26d%3De%23f"),
        std::make_tuple("~home", "%7Ehome"),
        std::make_tuple("[TOPIC]", "%5BTOPIC%5D"),
        std::make_tuple("caf\xC3\xA9", "caf%C3%A9")));
