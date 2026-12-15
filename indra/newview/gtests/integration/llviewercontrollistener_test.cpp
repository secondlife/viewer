/**
 * @file   llviewercontrollistener_test.cpp
 * @author Nat Goodspeed
 * @date   2022-06-09
 * @brief  Test for llviewercontrollistener.
 *
 * $LicenseInfo:firstyear=2022&license=viewerlgpl$
 * Copyright (c) 2022, Linden Research, Inc.
 * $/LicenseInfo$
 */

// Precompiled header
#include "../llviewerprecompiledheaders.h"
// associated header
#include "../llviewercontrollistener.h"
// STL headers
// std headers
// external library headers
// other Linden headers
#include "support/llcommontest.h"
#include "catch_and_store_what_in.h" // catch_what()
#include "commoncontrol.h"
#include "llcontrol.h"              // LLControlGroup
#include "llsdutil.h"               // llsd::map(), llsd::inArray()

/*****************************************************************************
*   GoogleTest
*****************************************************************************/
using ::testing::HasSubstr;

class LLViewerControlListenerTest : public ::testing::Test
{
protected:
    LLControlGroup Global{"FakeGlobal"};

    LLViewerControlListenerTest()
    {
        Global.declareString("strvar", "woof", "string variable");
        // together we will stroll the boolvar, ma cherie
        Global.declareBOOL("boolvar",  true, "bool variable");
    }
};

// (tut test 1, "CommonControl no listener", was empty:)
// Not implemented: the linker drags in LLViewerControlListener when
// we bring in LLViewerControl.

TEST_F(LLViewerControlListenerTest, CommonControlBadGroup)
{
    std::string threw{ catch_what<LL::CommonControl::ParamError>(
            [](){ LL::CommonControl::get("Nonexistent", "Variable"); }) };
    EXPECT_THAT(threw, HasSubstr("group")) << "Exception does not contain group";
    EXPECT_THAT(threw, HasSubstr("Nonexistent")) << "Exception does not contain Nonexistent";
}

TEST_F(LLViewerControlListenerTest, CommonControlBadVariable)
{
    std::string threw{ catch_what<LL::CommonControl::ParamError>(
            [](){ LL::CommonControl::get("FakeGlobal", "Nonexistent"); }) };
    EXPECT_THAT(threw, HasSubstr("key")) << "Exception does not contain key";
    EXPECT_THAT(threw, HasSubstr("Nonexistent")) << "Exception does not contain Nonexistent";
}

TEST_F(LLViewerControlListenerTest, CommonControlToggleString)
{
    std::string threw{ catch_what<LL::CommonControl::ParamError>(
            [](){ LL::CommonControl::toggle("FakeGlobal", "strvar"); }) };
    EXPECT_THAT(threw, HasSubstr("non-boolean")) << "Exception does not contain non-boolean";
    EXPECT_THAT(threw, HasSubstr("strvar")) << "Exception does not contain strvar";
}

TEST_F(LLViewerControlListenerTest, CommonControlListBadGroup)
{
    std::string threw{ catch_what<LL::CommonControl::ParamError>(
            [](){ LL::CommonControl::get_vars("Nonexistent"); }) };
    EXPECT_THAT(threw, HasSubstr("group")) << "Exception does not contain group";
    EXPECT_THAT(threw, HasSubstr("Nonexistent")) << "Exception does not contain Nonexistent";
}

TEST_F(LLViewerControlListenerTest, CommonControlGet)
{
    auto strvar{ LL::CommonControl::get("FakeGlobal", "strvar") };
    EXPECT_LLSD_EQ(strvar, LLSD("woof"));
    auto boolvar{ LL::CommonControl::get("FakeGlobal", "boolvar") };
    EXPECT_TRUE(boolvar);
}

TEST_F(LLViewerControlListenerTest, CommonControlSetSetDefaultToggle)
{
    std::string newstr{ LL::CommonControl::set("FakeGlobal", "strvar", "mouse").asString() };
    EXPECT_EQ(newstr, "mouse");
    EXPECT_EQ(LL::CommonControl::get("FakeGlobal", "strvar").asString(), "mouse");
    EXPECT_EQ(LL::CommonControl::set_default("FakeGlobal", "strvar").asString(), "woof");

    bool newbool{ LL::CommonControl::set("FakeGlobal", "boolvar", false) };
    EXPECT_TRUE(! newbool);
    EXPECT_TRUE(! LL::CommonControl::get("FakeGlobal", "boolvar").asBoolean());
    EXPECT_TRUE(LL::CommonControl::set_default("FakeGlobal", "boolvar").asBoolean());
    EXPECT_TRUE(! LL::CommonControl::toggle("FakeGlobal", "boolvar").asBoolean());
}

TEST_F(LLViewerControlListenerTest, CommonControlGetDef)
{
    LLSD def{ LL::CommonControl::get_def("FakeGlobal", "strvar") };
    EXPECT_LLSD_EQ(
        def,
        llsd::map("name", "strvar",
                  "type", "String",
                  "value", "woof",
                  "comment", "string variable"));
}

TEST_F(LLViewerControlListenerTest, CommonControlGetGroups)
{
    std::vector<std::string> groups{ LL::CommonControl::get_groups() };
    ASSERT_EQ(groups.size(), 1u);
    EXPECT_EQ(groups[0], "FakeGlobal");
}

TEST_F(LLViewerControlListenerTest, CommonControlGetVars)
{
    LLSD vars{ LL::CommonControl::get_vars("FakeGlobal") };
    // convert from array (unpredictable order) to map
    LLSD varsmap{ LLSD::emptyMap() };
    for (auto& var : llsd::inArray(vars))
    {
        varsmap[var["name"].asString()] = var;
    }
    // comparing maps is order-insensitive
    EXPECT_LLSD_EQ(
        varsmap,
        llsd::map(
            "strvar",
            llsd::map("name", "strvar",
                      "type", "String",
                      "value", "woof",
                      "comment", "string variable"),
            "boolvar",
            llsd::map("name", "boolvar",
                      "type", "Boolean",
                      "value", true,
                      "comment", "bool variable")));
}
