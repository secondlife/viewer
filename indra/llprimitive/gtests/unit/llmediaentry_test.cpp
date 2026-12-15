/**
 * @file llmediaentry_test.cpp
 * @brief Unit tests of LLMediaEntry (llmediaentry.cpp).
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

#include "linden_common.h"

#include "llgtest.h"

#include "llmediaentry.h"

#include "indra_constants.h"
#include "lllslconstants.h"
#include "llsdserialize.h"
#include "llsdutil.h"
#include "llstring.h"

#include <sstream>
#include <string>
#include <vector>

namespace
{

// LLMediaEntry::asLLSD() of an entry with every value the default, apart
// from 'perms' and 'current_url'.
LLSD mediaEntryLLSD(int perms, const std::string& current_url = "")
{
    std::ostringstream xml;
    xml << "<llsd><map>"
           "<key>alt_image_enable</key><boolean>0</boolean>"
           "<key>auto_loop</key><boolean>0</boolean>"
           "<key>auto_play</key><boolean>0</boolean>"
           "<key>auto_scale</key><boolean>0</boolean>"
           "<key>auto_zoom</key><boolean>0</boolean>"
           "<key>controls</key><integer>0</integer>"
           "<key>current_url</key><string>" << current_url << "</string>"
           "<key>first_click_interact</key><boolean>0</boolean>"
           "<key>height_pixels</key><integer>0</integer>"
           "<key>home_url</key><string />"
           "<key>perms_control</key><integer>" << perms << "</integer>"
           "<key>perms_interact</key><integer>" << perms << "</integer>"
           "<key>whitelist_enable</key><boolean>0</boolean>"
           "<key>width_pixels</key><integer>0</integer>"
           "</map></llsd>";
    std::istringstream in(xml.str());
    LLSD sd;
    LLSDSerialize::fromXML(sd, in);
    return sd;
}

// A new entry's permissions are all set; one read from LLSD without them has
// none.
LLSD defaultEntry() { return mediaEntryLLSD(7); }
LLSD emptyEntry() { return mediaEntryLLSD(0); }

::testing::AssertionResult llsdEquals(const LLSD& expected, const LLSD& actual)
{
    if (llsd_equals(expected, actual))
    {
        return ::testing::AssertionSuccess();
    }
    return ::testing::AssertionFailure() << "actual: " << ll_pretty_print_sd(actual)
                                         << "\nexpected: " << ll_pretty_print_sd(expected);
}

const std::string URL_OK      = "http://www.example.com";
// Longer than MAX_URL_LENGTH.
const std::string URL_TOO_BIG = "http://www.example.com." + std::string(LLMediaEntry::MAX_URL_LENGTH, 'q');

using StringVec = std::vector<std::string>;

} // namespace

TEST(LLMediaEntryTest, DefaultEntry)
{
    LLMediaEntry entry;
    EXPECT_TRUE(llsdEquals(defaultEntry(), entry.asLLSD()));
}

TEST(LLMediaEntryTest, FromEmptyLLSD)
{
    LLMediaEntry entry;
    entry.fromLLSD(LLSD());
    EXPECT_TRUE(llsdEquals(emptyEntry(), entry.asLLSD()));
}

TEST(LLMediaEntryTest, FromPartialLLSD)
{
    LLMediaEntry entry;
    LLSD sd;
    sd[LLMediaEntry::CURRENT_URL_KEY] = "http://www.example.com";
    entry.fromLLSD(sd);
    EXPECT_TRUE(llsdEquals(mediaEntryLLSD(0, "http://www.example.com"), entry.asLLSD()));
}

// asLLSD(sd) replaces what was in sd; an empty whitelist isn't written.
TEST(LLMediaEntryTest, AsLLSDReplacesContents)
{
    LLMediaEntry entry;
    LLSD sd;
    sd[LLMediaEntry::CURRENT_URL_KEY] = "http://www.example.com";
    sd[LLMediaEntry::WHITELIST_KEY].append("*.example.com");
    entry.asLLSD(sd);
    EXPECT_TRUE(llsdEquals(defaultEntry(), sd));
}

// Reading an entry with no whitelist clears the whitelist.
TEST(LLMediaEntryTest, RoundTripClearsWhitelist)
{
    LLMediaEntry with_whitelist, without;
    with_whitelist.setWhiteList(StringVec{ "*.example.com" });
    LLSD sd;
    without.asLLSD(sd);
    with_whitelist.fromLLSD(sd);
    EXPECT_TRUE(llsdEquals(defaultEntry(), with_whitelist.asLLSD()));
}

TEST(LLMediaEntryTest, RoundTripPreservesValues)
{
    LLMediaEntry entry;
    entry.setAutoLoop(true);
    entry.setControls(LLMediaEntry::MINI);
    entry.setCurrentURL("http://current.example.com");
    entry.setHomeURL("http://home.example.com");
    entry.setWidthPixels(640);
    entry.setHeightPixels(480);
    entry.setWhiteListEnable(true);
    entry.setWhiteList(StringVec{ "*.example.com", "secondlife.com" });

    LLMediaEntry copy;
    copy.fromLLSD(entry.asLLSD());
    EXPECT_TRUE(llsdEquals(entry.asLLSD(), copy.asLLSD()));
    EXPECT_EQ(copy.getWhiteList(), (StringVec{ "*.example.com", "secondlife.com" }));
}

/*--------------------------------- limits ---------------------------------*/

TEST(LLMediaEntryTest, CurrentURLLength)
{
    LLMediaEntry entry;
    EXPECT_EQ(entry.setCurrentURL(URL_OK), LSL_STATUS_OK);
    EXPECT_EQ(entry.setCurrentURL(URL_TOO_BIG), LSL_STATUS_BOUNDS_ERROR);
    EXPECT_EQ(entry.getCurrentURL(), URL_OK) << "a URL that's too long isn't set";
}

TEST(LLMediaEntryTest, HomeURLLength)
{
    LLMediaEntry entry;
    EXPECT_EQ(entry.setHomeURL(URL_OK), LSL_STATUS_OK);
    EXPECT_EQ(entry.setHomeURL(URL_TOO_BIG), LSL_STATUS_BOUNDS_ERROR);
    EXPECT_EQ(entry.getHomeURL(), URL_OK) << "a URL that's too long isn't set";
}

// Both setWhiteList()s (std::vector and LLSD) behave the same.
TEST(LLMediaEntryTest, ValidWhitelist)
{
    LLMediaEntry from_vector, from_llsd;
    LLSD         llsd;
    llsd.append(URL_OK);
    EXPECT_EQ(from_vector.setWhiteList(StringVec{ URL_OK }), LSL_STATUS_OK);
    EXPECT_EQ(from_llsd.setWhiteList(llsd), LSL_STATUS_OK);
    EXPECT_EQ(from_vector.getWhiteList(), StringVec{ URL_OK });
    EXPECT_EQ(from_llsd.getWhiteList(), StringVec{ URL_OK });
}

// A whitelist with an entry that's too long isn't set at all.
TEST(LLMediaEntryTest, WhitelistEntryTooLong)
{
    LLMediaEntry from_vector, from_llsd;
    LLSD         llsd;
    llsd.append(URL_OK);
    llsd.append(URL_TOO_BIG);
    EXPECT_EQ(from_vector.setWhiteList(StringVec{ URL_OK, URL_TOO_BIG }), LSL_STATUS_BOUNDS_ERROR);
    EXPECT_EQ(from_llsd.setWhiteList(llsd), LSL_STATUS_BOUNDS_ERROR);
    EXPECT_EQ(from_vector.getWhiteList(), StringVec{});
    EXPECT_EQ(from_llsd.getWhiteList(), StringVec{});
}

// A whitelist with too many entries isn't set at all.
TEST(LLMediaEntryTest, WhitelistTooManyEntries)
{
    StringVec vec;
    LLSD      llsd;
    for (U32 i = 0; i < LLMediaEntry::MAX_WHITELIST_SIZE + 1; ++i)
    {
        vec.push_back("Q");
        llsd.append("Q");
    }
    LLMediaEntry from_vector, from_llsd;
    EXPECT_EQ(from_vector.setWhiteList(vec), LSL_STATUS_BOUNDS_ERROR);
    EXPECT_EQ(from_llsd.setWhiteList(llsd), LSL_STATUS_BOUNDS_ERROR);
    EXPECT_EQ(from_vector.getWhiteList(), StringVec{});
    EXPECT_EQ(from_llsd.getWhiteList(), StringVec{});
}

/*-------------------------- checkCandidateUrl() ---------------------------*/

struct WhitelistCase
{
    const char* whitelist; // comma-separated
    const char* url;
    bool        passes;
    bool        enabled = true;
};

std::ostream& operator<<(std::ostream& out, const WhitelistCase& c)
{
    return out << "whitelist '" << c.whitelist << "'" << (c.enabled ? "" : " (disabled)") << ", url '" << c.url << "'";
}

class LLMediaEntryWhitelistTest : public ::testing::TestWithParam<WhitelistCase>
{
};

TEST_P(LLMediaEntryWhitelistTest, CheckCandidateUrl)
{
    const WhitelistCase& c = GetParam();
    LLMediaEntry entry;
    entry.setWhiteListEnable(c.enabled);
    StringVec tokens;
    LLStringUtil::getTokens(std::string(c.whitelist), tokens, ",");
    entry.setWhiteList(tokens);
    EXPECT_EQ(entry.checkCandidateUrl(c.url), c.passes) << c;
}

INSTANTIATE_TEST_SUITE_P(Basics, LLMediaEntryWhitelistTest, ::testing::Values(
    WhitelistCase{ "", "http://www.example.com", true },                          // empty whitelist
    WhitelistCase{ "www.example.com", "http://www.example.com", true },           // missing scheme
    WhitelistCase{ "http://example.com", "http://example.com", true },            // exactly the same
    WhitelistCase{ "www.example.com", "http://www.secondlife.com", true, false }, // not enabled
    WhitelistCase{ "www.example.com", "http://www.secondlife.com", false }
));

INSTANTIATE_TEST_SUITE_P(TrailingSlash, LLMediaEntryWhitelistTest, ::testing::Values(
    WhitelistCase{ "http://www.example.com", "http://www.example.com/", true },
    WhitelistCase{ "http://www.example.com/", "http://www.example.com/", true },
    WhitelistCase{ "http://www.example.com/", "http://www.example.com", false },
    WhitelistCase{ "http://www.example.com", "http://www.example.com/foobar", true },
    WhitelistCase{ "http://www.example.com/", "http://www.example.com/foobar", false }
));

INSTANTIATE_TEST_SUITE_P(Hosts, LLMediaEntryWhitelistTest, ::testing::Values(
    WhitelistCase{ "http://example.com", "http://example.com/wiki", true },
    WhitelistCase{ "www.example.com", "http://www.example.com/help", true },
    WhitelistCase{ "http://www.example.com", "http://wwwexample.com", false },
    WhitelistCase{ "http://www.example.com", "http://www.example.com/wiki", true },
    WhitelistCase{ "example.com", "http://wwwexample.com", false },
    WhitelistCase{ "http://www.example.com/", "http://www.amazon.com/wiki", false },
    WhitelistCase{ "www.example.com", "http://www.amazon.com", false },
    WhitelistCase{ "example.com", "http://www.example.com", false },
    WhitelistCase{ "www.example.com", "http://www.example.com:80", false },
    WhitelistCase{ "www.example.com", "http://www.example.com", true },
    WhitelistCase{ "www.example.com/", "http://www.example.com", false }
));

INSTANTIATE_TEST_SUITE_P(Wildcards, LLMediaEntryWhitelistTest, ::testing::Values(
    WhitelistCase{ "*.example.com", "http://www.example.com", true },
    WhitelistCase{ "*.example.com", "http://www.amazon.com", false },
    WhitelistCase{ "*.example.com", "http://www.example.com/foo/bar", true },
    WhitelistCase{ "*.example.com", "http:/example.com/foo/bar", false },
    WhitelistCase{ "*example.com", "http://example.com/foo/bar", true },
    WhitelistCase{ "*example.com", "http://my.virus.com/foo/bar?example.com", false },
    WhitelistCase{ "example.com", "http://my.virus.com/foo/bar?example.com", false },
    WhitelistCase{ "*example.com", "http://my.virus.com/foo/bar?*example.com", false },
    WhitelistCase{ "http://*example.com", "http://www.example.com", true },
    WhitelistCase{ "http://*.example.com", "http://www.example.com", true },
    // Regex characters are literal.
    WhitelistCase{ "http://*.e$?^.com", "http://www.e$?^.com", true },
    WhitelistCase{ "*.example.com/foo/bar", "http://www.example.com/", false },
    WhitelistCase{ "*.example.com/foo/bar", "http://example.com/foo/bar", false },
    WhitelistCase{ "http://*.example.com/foo/bar", "http://www.example.com", false },
    WhitelistCase{ "http://*.example.com", "https://www.example.com", false },
    WhitelistCase{ "http*://*.example.com", "rtsp://www.example.com", false },
    WhitelistCase{ "http*://*.example.com", "https://www.example.com", true },
    WhitelistCase{ "www.example.com/foo/bar/*", "http://www.example.com/foo/bar/baz", true }
));

INSTANTIATE_TEST_SUITE_P(PathOnly, LLMediaEntryWhitelistTest, ::testing::Values(
    WhitelistCase{ "/foo/*/baz", "http://www.example.com/foo/bar/baz", true },
    WhitelistCase{ "/foo/*/baz", "http://www.example.com/foo/bar/", false }
));
