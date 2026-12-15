/**
 * @file   llheteromap_test.cpp
 * @author Nat Goodspeed
 * @date   2016-10-12
 * @brief  Test for llheteromap.
 *
 * $LicenseInfo:firstyear=2016&license=viewerlgpl$
 * Copyright (c) 2016, Linden Research, Inc.
 * $/LicenseInfo$
 */

// Precompiled header
#include "linden_common.h"
// associated header
#include "llheteromap.h"
// STL headers
#include <set>
// std headers
// external library headers
// other Linden headers
#include "support/llcommontest.h"

static std::string clog;
static std::set<std::string> dlog;

// unrelated test classes
struct Chalk
{
    int dummy;
    std::string name;

    Chalk():
        dummy(0)
    {
        clog.append("a");
    }

    ~Chalk()
    {
        dlog.insert("a");
    }

private:
    Chalk(const Chalk&);            // no implementation
};

struct Cheese
{
    std::string name;

    Cheese()
    {
        clog.append("e");
    }

    ~Cheese()
    {
        dlog.insert("e");
    }

private:
    Cheese(const Cheese&);          // no implementation
};

struct Chowdah
{
    char displace[17];
    std::string name;

    Chowdah()
    {
        displace[0] = '\0';
        clog.append("o");
    }

    ~Chowdah()
    {
        dlog.insert("o");
    }

private:
    Chowdah(const Chowdah&);        // no implementation
};

class LLHeteroMapTest : public ::testing::Test
{
protected:
    LLHeteroMapTest()
    {
        clog.erase();
        dlog.clear();
    }
};

TEST_F(LLHeteroMapTest, CreateGetDelete)
{
    {
        LLHeteroMap map;

        {
            // create each instance
            Chalk& chalk = map.obtain<Chalk>();
            chalk.name = "Chalk";

            Cheese& cheese = map.obtain<Cheese>();
            cheese.name = "Cheese";

            Chowdah& chowdah = map.obtain<Chowdah>();
            chowdah.name = "Chowdah";
        } // refs go out of scope

        {
            // verify each instance
            Chalk& chalk = map.obtain<Chalk>();
            EXPECT_EQ(chalk.name, "Chalk");

            Cheese& cheese = map.obtain<Cheese>();
            EXPECT_EQ(cheese.name, "Cheese");

            Chowdah& chowdah = map.obtain<Chowdah>();
            EXPECT_EQ(chowdah.name, "Chowdah");
        }
    } // destroy map

    // Chalk, Cheese and Chowdah should have been created in specific order
    EXPECT_EQ(clog, "aeo");

    // We don't care what order they're destroyed in, as long as each is
    // appropriately destroyed.
    std::set<std::string> dtorset;
    for (const char* cp = "aeo"; *cp; ++cp)
        dtorset.insert(std::string(1, *cp));
    EXPECT_EQ(dlog, dtorset);
}
