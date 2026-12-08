/**
 * @file llversioninfo_test.cpp
 * @brief Unit tests of LLVersionInfo (llversioninfo.cpp).
 *
 * $LicenseInfo:firstyear=2010&license=viewerlgpl$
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

#include "linden_common.h"

#include "llgtest.h"

#include "llversioninfo.h"

#include "llversioninfovars.h"

#include <sstream>
#include <string>

// LL_VIEWER_CHANNEL is the channel name without quotes; LL_TO_STRING()
// quotes it.
#define ll_viewer_channel LL_TO_STRING(LL_VIEWER_CHANNEL)

namespace
{

std::string expectedVersion()
{
    std::ostringstream out;
    out << LL_VIEWER_VERSION_MAJOR << "." << LL_VIEWER_VERSION_MINOR << "." << LL_VIEWER_VERSION_PATCH << "."
        << LL_VIEWER_VERSION_BUILD;
    return out.str();
}

std::string expectedShortVersion()
{
    std::ostringstream out;
    out << LL_VIEWER_VERSION_MAJOR << "." << LL_VIEWER_VERSION_MINOR << "." << LL_VIEWER_VERSION_PATCH;
    return out.str();
}

LLVersionInfo& info() { return LLVersionInfo::instance(); }

} // namespace

// The version parts are the ones the build was configured with.
TEST(LLVersionInfoTest, VersionFromBuild)
{
    EXPECT_EQ(info().getMajor(), LL_VIEWER_VERSION_MAJOR);
    EXPECT_EQ(info().getMinor(), LL_VIEWER_VERSION_MINOR);
    EXPECT_EQ(info().getPatch(), LL_VIEWER_VERSION_PATCH);
    EXPECT_EQ(info().getBuild(), LL_VIEWER_VERSION_BUILD);
    EXPECT_EQ(info().getVersion(), expectedVersion());
    EXPECT_EQ(info().getShortVersion(), expectedShortVersion());
}

// LLVersionInfo is a singleton, so this test puts back the channel it
// changes.
TEST(LLVersionInfoTest, ResetChannel)
{
    const std::string original = info().getChannel();
    EXPECT_EQ(original, ll_viewer_channel) << "the channel starts as the build's";
    EXPECT_EQ(info().getChannelAndVersion(), original + " " + expectedVersion());

    info().resetChannel("Reset Channel");
    EXPECT_EQ(info().getChannel(), "Reset Channel");
    EXPECT_EQ(info().getChannelAndVersion(), "Reset Channel " + expectedVersion());

    info().resetChannel(original);
    EXPECT_EQ(info().getChannel(), original);
}

// The viewer's maturity comes from the words in its channel name, with
// Release winning over Beta (or Develop) over Project over Test.
TEST(LLVersionInfoTest, MaturityFromChannel)
{
    struct Case
    {
        const char*                   channel;
        LLVersionInfo::ViewerMaturity maturity;
    };
    const Case cases[] = {
        { "Second Life Release", LLVersionInfo::RELEASE_VIEWER },
        { "Second Life Beta Viewer", LLVersionInfo::BETA_VIEWER },
        { "Second Life Develop", LLVersionInfo::BETA_VIEWER },
        { "Second Life Project Foo", LLVersionInfo::PROJECT_VIEWER },
        { "Second Life Test", LLVersionInfo::TEST_VIEWER },
        { "Second Life Release Project", LLVersionInfo::RELEASE_VIEWER },
        // Whole words only.
        { "Second Life Releases", LLVersionInfo::TEST_VIEWER },
        // Anything else is assumed to be a test viewer.
        { "Something Else", LLVersionInfo::TEST_VIEWER },
    };

    const std::string original = info().getChannel();
    for (const Case& c : cases)
    {
        info().resetChannel(c.channel);
        EXPECT_EQ(info().getViewerMaturity(), c.maturity) << "channel '" << c.channel << "'";
    }
    info().resetChannel(original);
}
