/**
 * @file llagentaccess_test.cpp
 * @brief Unit tests of LLAgentAccess (llagentaccess.cpp).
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

#include "llagentaccess.h"

#include "indra_constants.h"
#include "llcontrol.h"

#include <string>

// LLAgentAccess reads and writes the "PreferredMaturity" setting.  These
// LLControlGroup methods (llxml) stand in for the settings: they keep that
// one value here.
//
// (llagentaccess.cpp has HACKED_GODLIKE_VIEWER variants in which everyone is
// a god; nothing defines it, and these tests are of the normal viewer.)

namespace
{

U32 sPreferredMaturity = SIM_ACCESS_PG;

void expectPreferredMaturity(std::string_view name)
{
    EXPECT_EQ(name, "PreferredMaturity") << "LLAgentAccess used a setting the test doesn't provide";
}

} // namespace

LLControlGroup::LLControlGroup(const std::string& name) :
    LLInstanceTracker<LLControlGroup, std::string>(name)
{
}

LLControlGroup::~LLControlGroup()
{
}

LLControlVariable* LLControlGroup::declareU32(const std::string& name, U32 initial_val, const std::string&,
                                              LLControlVariable::ePersist)
{
    expectPreferredMaturity(name);
    sPreferredMaturity = initial_val;
    return nullptr;
}

void LLControlGroup::setU32(std::string_view name, U32 val)
{
    expectPreferredMaturity(name);
    sPreferredMaturity = val;
}

U32 LLControlGroup::getU32(std::string_view name)
{
    expectPreferredMaturity(name);
    return sPreferredMaturity;
}

namespace
{

class LLAgentAccessTest : public ::testing::Test
{
protected:
    LLAgentAccessTest()
    {
        mSettings.declareU32("PreferredMaturity", SIM_ACCESS_PG, "declared for test", LLControlVariable::PERSIST_NO);
    }

    void setPreferred(U32 maturity) { mSettings.setU32("PreferredMaturity", maturity); }
    U32 preferred() { return mSettings.getU32("PreferredMaturity"); }

    // wantsPGOnly(), canAccessMature(), canAccessAdult()
    void expectAccess(bool pg_only, bool mature, bool adult, const std::string& when)
    {
        EXPECT_EQ(mAccess.wantsPGOnly(), pg_only) << when;
        EXPECT_EQ(mAccess.canAccessMature(), mature) << when;
        EXPECT_EQ(mAccess.canAccessAdult(), adult) << when;
    }

    LLControlGroup mSettings{ "test" };
    LLAgentAccess  mAccess{ mSettings };
};

} // namespace

TEST_F(LLAgentAccessTest, PreferencesFollowTheSetting)
{
    struct Case
    {
        U32  preferred;
        bool pg, mature, adult;
    };
    for (const Case& c : { Case{ SIM_ACCESS_PG, true, false, false },
                           Case{ SIM_ACCESS_MATURE, false, true, false },
                           Case{ SIM_ACCESS_ADULT, false, true, true } })
    {
        setPreferred(c.preferred);
        EXPECT_EQ(mAccess.prefersPG(), c.pg) << "preferred " << c.preferred;
        EXPECT_EQ(mAccess.prefersMature(), c.mature) << "preferred " << c.preferred;
        EXPECT_EQ(mAccess.prefersAdult(), c.adult) << "preferred " << c.preferred;
    }
}

TEST_F(LLAgentAccessTest, ConvertTextToMaturity)
{
    EXPECT_EQ(LLAgentAccess::convertTextToMaturity('P'), SIM_ACCESS_PG);
    EXPECT_EQ(LLAgentAccess::convertTextToMaturity('M'), SIM_ACCESS_MATURE);
    EXPECT_EQ(LLAgentAccess::convertTextToMaturity('A'), SIM_ACCESS_ADULT);
    EXPECT_EQ(LLAgentAccess::convertTextToMaturity('Q'), SIM_ACCESS_MIN) << "an unknown rating";
}

// An agent's maturity starts at PG.
TEST_F(LLAgentAccessTest, Maturity)
{
    struct Case
    {
        char rating;
        bool teen, mature, adult;
    };
    EXPECT_TRUE(mAccess.isTeen());
    EXPECT_FALSE(mAccess.isMature());
    EXPECT_FALSE(mAccess.isAdult());

    for (const Case& c : { Case{ 'P', true, false, false },
                           Case{ 'M', false, true, false },
                           Case{ 'A', false, true, true },
                           Case{ 'Q', true, false, false } })
    {
        mAccess.setMaturity(c.rating);
        EXPECT_EQ(mAccess.isTeen(), c.teen) << "rating " << c.rating;
        EXPECT_EQ(mAccess.isMature(), c.mature) << "rating " << c.rating;
        EXPECT_EQ(mAccess.isAdult(), c.adult) << "rating " << c.rating;
    }
}

// An admin override makes an agent godlike, whatever its god level.
TEST_F(LLAgentAccessTest, Godlike)
{
    EXPECT_FALSE(mAccess.isGodlike()) << "starts normal";
    mAccess.setGodLevel(GOD_NOT);
    EXPECT_FALSE(mAccess.isGodlike()) << "stays normal";
    mAccess.setGodLevel(GOD_FULL);
    EXPECT_TRUE(mAccess.isGodlike()) << "full god";
    EXPECT_EQ(mAccess.getGodLevel(), GOD_FULL);
    mAccess.setGodLevel(GOD_NOT);
    EXPECT_FALSE(mAccess.isGodlike()) << "back to normal";

    mAccess.setAdminOverride(true);
    EXPECT_TRUE(mAccess.getAdminOverride());
    EXPECT_TRUE(mAccess.isGodlike()) << "admin override";
    EXPECT_FALSE(mAccess.isGodlikeWithoutAdminMenuFakery()) << "the override isn't a god level";
    EXPECT_EQ(mAccess.getGodLevel(), GOD_FULL) << "the override reports full god";

    mAccess.setGodLevel(GOD_FULL);
    mAccess.setAdminOverride(false);
    EXPECT_FALSE(mAccess.getAdminOverride());
    EXPECT_TRUE(mAccess.isGodlike()) << "still a god without the override";
    EXPECT_TRUE(mAccess.isGodlikeWithoutAdminMenuFakery());
}

TEST_F(LLAgentAccessTest, GodsCanAccessEverything)
{
    expectAccess(true, false, false, "PG to start");

    mAccess.setGodLevel(GOD_FULL);
    expectAccess(false, true, true, "full god");

    mAccess.setGodLevel(GOD_NOT);
    mAccess.setAdminOverride(true);
    expectAccess(false, true, true, "admin override");
}

// Access takes both the agent's maturity and its preference.
TEST_F(LLAgentAccessTest, AccessNeedsMaturityAndPreference)
{
    mAccess.setMaturity('M');
    expectAccess(true, false, false, "mature, preferring PG");

    setPreferred(SIM_ACCESS_MATURE);
    expectAccess(false, true, false, "mature, preferring mature");

    setPreferred(SIM_ACCESS_PG);
    mAccess.setMaturity('A');
    expectAccess(true, false, false, "adult, preferring PG");

    setPreferred(SIM_ACCESS_ADULT);
    expectAccess(false, true, true, "adult, preferring adult");

    // A preference above the agent's maturity shouldn't happen (setMaturity()
    // lowers it), but mustn't grant access if it does.
    mAccess.setMaturity('P');
    setPreferred(SIM_ACCESS_ADULT);
    expectAccess(true, false, false, "PG, preferring adult");
}

// setMaturity() lowers the preference to what the agent may have...
TEST_F(LLAgentAccessTest, SetMaturityLowersThePreference)
{
    setPreferred(SIM_ACCESS_ADULT);
    mAccess.setMaturity('M');
    EXPECT_EQ(preferred(), U32(SIM_ACCESS_MATURE));

    mAccess.setMaturity('P');
    EXPECT_EQ(preferred(), U32(SIM_ACCESS_PG));

    // An unknown preference becomes PG.
    setPreferred(SIM_ACCESS_DOWN);
    mAccess.setMaturity('M');
    EXPECT_EQ(preferred(), U32(SIM_ACCESS_PG));
}

// ...but leaves it alone for adults and gods.
TEST_F(LLAgentAccessTest, SetMaturityKeepsAllowedPreferences)
{
    setPreferred(SIM_ACCESS_ADULT);
    mAccess.setMaturity('A');
    EXPECT_EQ(preferred(), U32(SIM_ACCESS_ADULT)) << "adult";

    setPreferred(SIM_ACCESS_MATURE);
    mAccess.setMaturity('M');
    EXPECT_EQ(preferred(), U32(SIM_ACCESS_MATURE)) << "mature";

    mAccess.setGodLevel(GOD_FULL);
    setPreferred(SIM_ACCESS_ADULT);
    mAccess.setMaturity('P');
    EXPECT_EQ(preferred(), U32(SIM_ACCESS_ADULT)) << "god";
}
