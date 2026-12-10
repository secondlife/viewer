/**
 * @file lldateutil_test.cpp
 * @brief Unit tests of LLDateUtil (lldateutil.cpp).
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

#include "lldateutil.h"

#include "lldate.h"
#include "llstring.h"
#include "lltrans.h"
#include "llui.h"

#include <map>
#include <string>
#include <unordered_map>
#include <utility>

// LLDateUtil formats ages through LLTrans's strings (llui); these stand in
// for them, with the English strings from strings.xml.

namespace
{

const std::unordered_map<std::string, std::string, ll::string_hash, std::equal_to<>> STRINGS = {
    { "YearsMonthsOld", "[AGEYEARS] [AGEMONTHS] old" },
    { "YearsOld", "[AGEYEARS] old" },
    { "MonthsOld", "[AGEMONTHS] old" },
    { "WeeksOld", "[AGEWEEKS] old" },
    { "DaysOld", "[AGEDAYS] old" },
    { "TodayOld", "Joined today" },
};

using CountKey = std::pair<std::string, int>;

// Ages of years or months look up both counts, even when one is 0 (and
// unused).
const std::map<CountKey, std::string> COUNT_STRINGS = {
    { { "AgeYears", 0 }, "0 years" },   { { "AgeMonths", 0 }, "0 months" },
    { { "AgeYears", 1 }, "1 year" },    { { "AgeYears", 2 }, "2 years" },
    { { "AgeMonths", 1 }, "1 month" },  { { "AgeMonths", 2 }, "2 months" },
    { { "AgeMonths", 11 }, "11 months" },
    { { "AgeWeeks", 1 }, "1 week" },    { { "AgeWeeks", 2 }, "2 weeks" },
    { { "AgeWeeks", 3 }, "3 weeks" },   { { "AgeWeeks", 4 }, "4 weeks" },
    { { "AgeDays", 1 }, "1 day" },      { { "AgeDays", 2 }, "2 days" },
};

} // namespace

std::string LLTrans::getString(const std::string_view xml_desc, const LLStringUtil::format_map_t& args, bool)
{
    auto it = STRINGS.find(xml_desc);
    if (it == STRINGS.end())
    {
        ADD_FAILURE() << "no test string " << xml_desc;
        return {};
    }
    std::string text = it->second;
    LLStringUtil::format(text, args);
    return text;
}

std::string LLTrans::getCountString(std::string_view language, std::string_view xml_desc, S32 count)
{
    EXPECT_EQ(language, "en");
    auto it = COUNT_STRINGS.find(CountKey(std::string(xml_desc), count));
    if (it == COUNT_STRINGS.end())
    {
        ADD_FAILURE() << "no test count string " << xml_desc << " " << count;
        return {};
    }
    return it->second;
}

std::string LLUI::getLanguage()
{
    return "en";
}

namespace
{

struct AgeCase
{
    const char* born; // month/day/year, Pacific time
    const char* now;  // ISO 8601, UTC
    const char* age;
};

std::ostream& operator<<(std::ostream& out, const AgeCase& c)
{
    return out << "born " << c.born << ", now " << c.now;
}

// 2009-12-31T00:00:00 Pacific: birth dates are in Pacific time.
constexpr const char* NEW_YEARS_EVE = "2009-12-31T08:00:00Z";

class LLDateUtilAgeTest : public ::testing::TestWithParam<AgeCase>
{
};

} // namespace

TEST_P(LLDateUtilAgeTest, AgeFromDate)
{
    const AgeCase& c = GetParam();
    EXPECT_EQ(LLDateUtil::ageFromDate(c.born, LLDate(std::string(c.now))), c.age) << c;
}

INSTANTIATE_TEST_SUITE_P(Years, LLDateUtilAgeTest, ::testing::Values(
    AgeCase{ "10/30/2007", NEW_YEARS_EVE, "2 years 2 months old" },
    AgeCase{ "12/31/2007", NEW_YEARS_EVE, "2 years old" },
    AgeCase{ "1/1/2008",   NEW_YEARS_EVE, "1 year 11 months old" },
    AgeCase{ "11/30/2008", NEW_YEARS_EVE, "1 year 1 month old" },
    AgeCase{ "12/12/2008", NEW_YEARS_EVE, "1 year old" },
    AgeCase{ "12/31/2008", NEW_YEARS_EVE, "1 year old" }
));

INSTANTIATE_TEST_SUITE_P(Months, LLDateUtilAgeTest, ::testing::Values(
    AgeCase{ "10/30/2009", NEW_YEARS_EVE, "2 months old" },
    AgeCase{ "10/31/2009", NEW_YEARS_EVE, "2 months old" },
    AgeCase{ "11/30/2009", NEW_YEARS_EVE, "1 month old" }
));

INSTANTIATE_TEST_SUITE_P(Weeks, LLDateUtilAgeTest, ::testing::Values(
    AgeCase{ "12/1/2009",  NEW_YEARS_EVE, "4 weeks old" },
    AgeCase{ "12/17/2009", NEW_YEARS_EVE, "2 weeks old" },
    AgeCase{ "12/24/2009", NEW_YEARS_EVE, "1 week old" }
));

INSTANTIATE_TEST_SUITE_P(Days, LLDateUtilAgeTest, ::testing::Values(
    AgeCase{ "12/29/2009", NEW_YEARS_EVE, "2 days old" },
    AgeCase{ "12/30/2009", NEW_YEARS_EVE, "1 day old" },
    AgeCase{ "12/31/2009", NEW_YEARS_EVE, "Joined today" }
));

// Borrowing days and months across the end of a year, and across February
// (whose length depends on leap years).
INSTANTIATE_TEST_SUITE_P(Rollover, LLDateUtilAgeTest, ::testing::Values(
    AgeCase{ "12/13/2009", "2010-01-04T12:00:00Z", "3 weeks old" },
    AgeCase{ "2/28/2008",  "2008-03-01T08:00:00Z", "2 days old" },
    AgeCase{ "2/28/2009",  "2009-03-01T08:00:00Z", "1 day old" }
));

TEST(LLDateUtilTest, UnparsableDate)
{
    EXPECT_EQ(LLDateUtil::ageFromDate("not a date", LLDate(std::string(NEW_YEARS_EVE))), "???");
    EXPECT_EQ(LLDateUtil::ageFromDate("2009-12-31", LLDate(std::string(NEW_YEARS_EVE))), "???") << "ISO dates aren't read";
}
