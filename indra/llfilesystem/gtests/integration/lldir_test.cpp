/**
 * @file lldir_test.cpp
 * @brief Integration tests of the platform's LLDir, gDirUtilp.
 *
 * $LicenseInfo:firstyear=2008&license=viewerlgpl$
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

#include "fsyspath.h"
#include "lldir.h"

#include <filesystem>
#include <fstream>
#include <random>
#include <string>

TEST(LLDirIntegrationTest, DelimiterIsThePlatforms)
{
#if LL_WINDOWS
    EXPECT_EQ(gDirUtilp->getDirDelimiter(), "\\");
#else
    EXPECT_EQ(gDirUtilp->getDirDelimiter(), "/");
#endif
}

// Path parsing uses the platform's delimiter (the unit tests cover the cases
// with "/").
TEST(LLDirIntegrationTest, PathPartsUseThePlatformDelimiter)
{
    const std::string delim = gDirUtilp->getDirDelimiter();
    const std::string dir   = "aa" + delim + "bb.cc" + delim + "dd";
    const std::string path  = dir + delim + "ee.eXt";

    EXPECT_EQ(gDirUtilp->getDirName(path), dir);
    EXPECT_EQ(gDirUtilp->getBaseFileName(path, false), "ee.eXt");
    EXPECT_EQ(gDirUtilp->getBaseFileName(path, true), "ee");
    EXPECT_EQ(gDirUtilp->getExtension(path), "ext");
    EXPECT_EQ(gDirUtilp->add("aa", "bb"), "aa" + delim + "bb");
}

// deleteFilesInDir() finds the files through LLDirIterator.
TEST(LLDirIntegrationTest, DeleteFilesInDir)
{
    std::random_device random;
    std::filesystem::path dir = std::filesystem::temp_directory_path() / ("lldir_test_" + std::to_string(random()));
    ASSERT_TRUE(std::filesystem::create_directories(dir));
    for (const char* name : { "file1.abc", "file2.abc", "file1.xyz" })
    {
        std::ofstream(dir / name) << "test file";
    }

    EXPECT_EQ(gDirUtilp->deleteFilesInDir(fsyspath(dir).string(), "*.abc"), 2);
    EXPECT_FALSE(std::filesystem::exists(dir / "file1.abc"));
    EXPECT_FALSE(std::filesystem::exists(dir / "file2.abc"));
    EXPECT_TRUE(std::filesystem::exists(dir / "file1.xyz"));

    std::error_code ec;
    std::filesystem::remove_all(dir, ec);
}
