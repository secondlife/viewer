/**
 * @file lldiriterator_test.cpp
 * @brief Unit tests of LLDirIterator (lldiriterator.cpp).
 *
 * $LicenseInfo:firstyear=2011&license=viewerlgpl$
 * Second Life Viewer Source Code
 * Copyright (C) 2011-2026, Linden Research, Inc.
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

#include "fsyspath.h"
#include "lldiriterator.h"

#include <filesystem>
#include <fstream>
#include <random>
#include <set>
#include <string>

namespace
{

using StringSet = std::set<std::string>;

// A scratch directory holding a few files, removed when the test ends.
class LLDirIteratorTest : public ::testing::Test
{
protected:
    void SetUp() override
    {
        std::random_device random;
        mDir = std::filesystem::temp_directory_path() / ("lldiriterator_test_" + std::to_string(random()));
        ASSERT_TRUE(std::filesystem::create_directories(mDir)) << "couldn't create " << mDir;
        for (const char* name : { "file1.abc", "file2.abc", "file1.xyz", "file2.xyz", "file1.mno" })
        {
            std::ofstream(mDir / name) << "test file";
            ASSERT_TRUE(std::filesystem::exists(mDir / name)) << "couldn't create " << (mDir / name);
        }
    }

    void TearDown() override
    {
        std::error_code ec;
        std::filesystem::remove_all(mDir, ec);
    }

    // Every name the iterator returns for 'mask', failing on any duplicate.
    StringSet scan(const std::string& mask) const
    {
        StringSet found;
        LLDirIterator iter(fsyspath(mDir).string(), mask);
        std::string name;
        while (iter.next(name))
        {
            EXPECT_TRUE(found.insert(name).second) << "'" << mask << "' returned '" << name << "' twice";
            if (found.size() > 10)
            {
                ADD_FAILURE() << "'" << mask << "' returned too many names";
                break;
            }
        }
        return found;
    }

    std::filesystem::path mDir;
};

} // namespace

TEST_F(LLDirIteratorTest, Star)
{
    EXPECT_EQ(scan("*"), (StringSet{ "file1.abc", "file2.abc", "file1.xyz", "file2.xyz", "file1.mno" }));
    EXPECT_EQ(scan("*.xyz"), (StringSet{ "file1.xyz", "file2.xyz" }));
    EXPECT_EQ(scan("*.mno"), (StringSet{ "file1.mno" }));
    EXPECT_EQ(scan("file1.*"), (StringSet{ "file1.abc", "file1.xyz", "file1.mno" }));
    EXPECT_EQ(scan("*.foo"), StringSet{});
}

TEST_F(LLDirIteratorTest, QuestionMark)
{
    EXPECT_EQ(scan("file?.abc"), (StringSet{ "file1.abc", "file2.abc" }));
    EXPECT_EQ(scan("file?.x?z"), (StringSet{ "file1.xyz", "file2.xyz" }));
    EXPECT_EQ(scan("file?.??c"), (StringSet{ "file1.abc", "file2.abc" }));
    EXPECT_EQ(scan("*.??c"), (StringSet{ "file1.abc", "file2.abc" }));
    EXPECT_EQ(scan("*.?n?"), (StringSet{ "file1.mno" }));
    EXPECT_EQ(scan("??l??.xyz"), (StringSet{ "file1.xyz", "file2.xyz" }));
    EXPECT_EQ(scan("?????.*"), (StringSet{ "file1.abc", "file2.abc", "file1.xyz", "file2.xyz", "file1.mno" }));
    // ? is exactly one character.
    EXPECT_EQ(scan("*.????"), StringSet{});
}

TEST_F(LLDirIteratorTest, Alternatives)
{
    EXPECT_EQ(scan("file1.{abc,xyz}"), (StringSet{ "file1.abc", "file1.xyz" }));
}

TEST_F(LLDirIteratorTest, CharacterSets)
{
    EXPECT_EQ(scan("file[0-9].abc"), (StringSet{ "file1.abc", "file2.abc" }));
    EXPECT_EQ(scan("file[!a-z].abc"), (StringSet{ "file1.abc", "file2.abc" }));
    EXPECT_EQ(scan("file[1].abc"), (StringSet{ "file1.abc" }));
    EXPECT_EQ(scan("file[!1].abc"), (StringSet{ "file2.abc" }));
}

// A directory that doesn't exist has no entries.
TEST_F(LLDirIteratorTest, MissingDirectory)
{
    LLDirIterator iter(fsyspath(mDir / "missing").string(), "*");
    std::string name;
    EXPECT_FALSE(iter.next(name));
}

// A leading * doesn't match names starting with a dot.
TEST_F(LLDirIteratorTest, LeadingStarSkipsDotFiles)
{
    std::ofstream(mDir / ".hidden.abc") << "test file";
    EXPECT_EQ(scan("*.abc"), (StringSet{ "file1.abc", "file2.abc" }));
    EXPECT_EQ(scan("?hidden.abc"), StringSet{ ".hidden.abc" });
}

// CHOP-662: characters that mean something in a regex, but not in a glob,
// must be matched literally.  These masks come from bad group names in crash
// reports (when looking for old chat logs); an invalid regex would make the
// iterator find nothing.
TEST_F(LLDirIteratorTest, RegexCharactersInMaskAreLiteral)
{
    const char* group1 = "+bad-group-name]+12-34.txt";
    const char* group3 = "__^v--x)Cuide d sua vida(x--v^__12-34.txt";
    std::ofstream(mDir / group1) << "test file";
    std::ofstream(mDir / group3) << "test file";

    EXPECT_EQ(scan("+bad-group-name]+?\?-??.*"), StringSet{ group1 });
    EXPECT_EQ(scan("__^v--x)Cuide d sua vida(x--v^__?\?-??.*"), StringSet{ group3 });
    // This one wants a literal backslash before ".txt", which no file here
    // (or on Windows) has; it just mustn't throw.
    EXPECT_NO_THROW(EXPECT_EQ(scan("))--@---bad-group-name2((?\?-??.*\\.txt"), StringSet{}));
}
