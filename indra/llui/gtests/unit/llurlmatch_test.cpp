/**
 * @file llurlmatch_test.cpp
 * @brief Unit tests of LLUrlMatch (llurlmatch.cpp).
 *
 * $LicenseInfo:firstyear=2009&license=viewerlgpl$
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

// LLUrlMatch keeps an LLStyle::Params, whose defaults need the UI: the
// stubs give it one with nothing set.

#include "linden_common.h"

#include "llgtest.h"

#include "llurlmatch.h"

#include <string>

namespace
{

using Underline = LLUrlMatch::e_underline;

// setValues() with everything empty, as the old tests reset a match.
void clear(LLUrlMatch& match)
{
    match.setValues(10, 20, "", "", "", "", "", LLStyle::Params(), "", "", LLUUID::null);
}

} // namespace

TEST(LLUrlMatchTest, NewMatchIsEmpty)
{
    LLUrlMatch match;
    EXPECT_TRUE(match.empty());
    EXPECT_EQ(match.getStart(), 0u);
    EXPECT_EQ(match.getEnd(), 0u);
    EXPECT_EQ(match.getUrl(), "");
    EXPECT_EQ(match.getLabel(), "");
    EXPECT_EQ(match.getQuery(), "");
    EXPECT_EQ(match.getTooltip(), "");
    EXPECT_EQ(match.getIcon(), "");
    EXPECT_EQ(match.getMenuName(), "");
    EXPECT_EQ(match.getLocation(), "");
    EXPECT_EQ(match.getID(), LLUUID::null);
    EXPECT_EQ(match.getUnderline(), Underline::UNDERLINE_ALWAYS);
    EXPECT_FALSE(match.isTrusted());
    EXPECT_FALSE(match.getSkipProfileIcon());
}

// A match is empty exactly when it has no URL.
TEST(LLUrlMatchTest, EmptyMeansNoUrl)
{
    LLUrlMatch match;
    match.setValues(0, 1, "http://secondlife.com", "", "Second Life", "", "", LLStyle::Params(), "", "", LLUUID::null);
    EXPECT_FALSE(match.empty());

    match.setValues(0, 1, "", "Label", "Query", "Tooltip", "Icon", LLStyle::Params(), "menu.xml", "Paris", LLUUID::null);
    EXPECT_TRUE(match.empty());
}

TEST(LLUrlMatchTest, SetValues)
{
    const LLUUID id = LLUUID::generateNewID();
    LLUrlMatch   match;
    match.setValues(10, 20, "http://slurl.com/", "Label", "Query", "Info", "Icon", LLStyle::Params(), "xui_file.xml", "Paris",
                    id, Underline::UNDERLINE_ON_HOVER, true, true);

    EXPECT_EQ(match.getStart(), 10u);
    EXPECT_EQ(match.getEnd(), 20u);
    EXPECT_EQ(match.getUrl(), "http://slurl.com/");
    EXPECT_EQ(match.getLabel(), "Label");
    EXPECT_EQ(match.getQuery(), "Query");
    EXPECT_EQ(match.getTooltip(), "Info");
    EXPECT_EQ(match.getIcon(), "Icon");
    EXPECT_EQ(match.getMenuName(), "xui_file.xml");
    EXPECT_EQ(match.getLocation(), "Paris");
    EXPECT_EQ(match.getID(), id);
    EXPECT_EQ(match.getUnderline(), Underline::UNDERLINE_ON_HOVER);
    EXPECT_TRUE(match.isTrusted());
    EXPECT_TRUE(match.getSkipProfileIcon());
}

// Setting values again replaces all of them, and the optional ones go back
// to their defaults.
TEST(LLUrlMatchTest, SetValuesReplacesEverything)
{
    LLUrlMatch match;
    match.setValues(1, 2, "http://slurl.com/", "Label", "Query", "Info", "Icon", LLStyle::Params(), "xui_file.xml", "Paris",
                    LLUUID::generateNewID(), Underline::UNDERLINE_NEVER, true, true);
    clear(match);

    EXPECT_EQ(match.getStart(), 10u);
    EXPECT_EQ(match.getEnd(), 20u);
    EXPECT_EQ(match.getUrl(), "");
    EXPECT_EQ(match.getLabel(), "");
    EXPECT_EQ(match.getQuery(), "");
    EXPECT_EQ(match.getTooltip(), "");
    EXPECT_EQ(match.getIcon(), "");
    EXPECT_EQ(match.getMenuName(), "");
    EXPECT_EQ(match.getLocation(), "");
    EXPECT_EQ(match.getID(), LLUUID::null);
    EXPECT_EQ(match.getUnderline(), Underline::UNDERLINE_ALWAYS);
    EXPECT_FALSE(match.isTrusted());
    EXPECT_FALSE(match.getSkipProfileIcon());
}

// The match's style links to its URL, whatever the style passed in says.
TEST(LLUrlMatchTest, StyleLinksToTheUrl)
{
    LLStyle::Params style;
    style.link_href = "http://elsewhere.com/";

    LLUrlMatch match;
    match.setValues(0, 1, "http://slurl.com/", "", "", "", "", style, "", "", LLUUID::null);
    EXPECT_EQ(match.getStyle().link_href(), "http://slurl.com/");
}
