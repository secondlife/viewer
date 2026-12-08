/**
 * @file lldir_test.cpp
 * @brief Unit tests of LLDir (lldir.cpp).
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

// These tests use an LLDir whose "filesystem" is a set of pathnames in
// memory, with "/" as the delimiter, so they don't depend on the platform
// LLDir subclass or touch the real filesystem.

#include "linden_common.h"

#include "llgtest.h"

#include "lldir.h"
#include "llstring.h"

#include <set>
#include <string>
#include <vector>

namespace
{

using StringVec = std::vector<std::string>;

class LLDir_Dummy : public LLDir
{
public:
    LLDir_Dummy()
    {
        mDirDelimiter          = "/";
        mExecutableDir         = "install";
        mExecutableFilename    = "test";
        mExecutablePathAndName = add(mExecutableDir, mExecutableFilename);
        mWorkingDir            = mExecutableDir;
        mAppRODataDir          = "install";
        mSkinBaseDir           = add(mAppRODataDir, "skins");
        mOSUserDir             = "user";
        mOSUserAppDir          = mOSUserDir;
        mLindenUserDir         = "";

        // Make the dummy filesystem look more or less like the real one.
        static const char* preload[] =
        {
            // Grouped by basename, rather than sorted by full path, because
            // the outcome of each test strongly depends on which
            // skins/languages provide a given basename.
            "install/skins/default/colors.xml",
            "install/skins/steam/colors.xml",
            "user/skins/default/colors.xml",
            "user/skins/steam/colors.xml",

            "install/skins/default/xui/en/strings.xml",
            "install/skins/default/xui/fr/strings.xml",
            "install/skins/steam/xui/en/strings.xml",
            "install/skins/steam/xui/fr/strings.xml",
            "user/skins/default/xui/en/strings.xml",
            "user/skins/default/xui/fr/strings.xml",
            "user/skins/steam/xui/en/strings.xml",
            "user/skins/steam/xui/fr/strings.xml",

            "install/skins/default/xui/en/floater.xml",
            "install/skins/default/xui/fr/floater.xml",
            "user/skins/default/xui/fr/floater.xml",

            "install/skins/default/xui/en/newfile.xml",
            "install/skins/default/xui/fr/newfile.xml",
            "user/skins/default/xui/en/newfile.xml",

            "install/skins/default/html/en-us/welcome.html",
            "install/skins/default/html/fr/welcome.html",

            "install/skins/default/textures/only_default.jpeg",
            "install/skins/steam/textures/only_steam.jpeg",
            "user/skins/default/textures/only_user_default.jpeg",
            "user/skins/steam/textures/only_user_steam.jpeg",

            "install/skins/default/future/somefile.txt",

            // Only for SkinnedFilenamesRemembersWhatIsLocalized.
            "install/skins/default/probe_en/en/strings.xml",
            "install/skins/default/probe_en_us/en-us/welcome.html",
            "install/skins/default/probe_unlocalized/somefile.txt"
        };
        for (const char* path : preload)
        {
            buildFilesystem(path);
        }
    }

    void initAppDirs(const std::string&, const std::string&) override {}
    std::string getCurPath() override { return ""; }
    std::string getLLPluginLauncher() override { return ""; }
    std::string getLLPluginFilename(std::string) override { return ""; }

    bool fileExists(const std::string& pathname) const override
    {
        // Record each check so tests can see whether LLDir caches what it
        // has already learned about a directory.
        mChecked.insert(pathname);
        return mFilesystem.find(pathname) != mFilesystem.end();
    }

    bool wasChecked(const std::string& pathname) const { return mChecked.find(pathname) != mChecked.end(); }
    void clearChecked() { mChecked.clear(); }

private:
    void buildFilesystem(const std::string& path)
    {
        // Add an entry for every level of the path.
        StringVec components;
        LLStringUtil::getTokens(path, components, "/");
        std::string partial;
        for (const std::string& component : components)
        {
            append(partial, component);
            mFilesystem.insert(partial);
        }
    }

    std::set<std::string>         mFilesystem;
    mutable std::set<std::string> mChecked;
};

class LLDirTest : public ::testing::Test
{
protected:
    LLDir_Dummy mDir;
};

} // namespace

/*------------------------------ path parsing ------------------------------*/

struct PathCase
{
    const char* path;
    const char* base;         // getBaseFileName(path, false)
    const char* base_no_ext;  // getBaseFileName(path, true)
    const char* dir;          // getDirName(path)
    const char* ext;          // getExtension(path)
};

static const PathCase PATH_CASES[] = {
    // path                   base        base_no_ext  dir             ext
    { "foo",                  "foo",      "foo",       "",             ""    },
    { "foo.bAr",              "foo.bAr",  "foo",       "",             "bar" },
    { "foo.",                 "foo.",     "foo",       "",             ""    },
    // With no basename, ".bAr" IS the basename, not the extension.
    { ".bAr",                 ".bAr",     ".bAr",      "",             ""    },
    { ".",                    ".",        ".",         "",             ""    },
    { "aa/bb/cc/dd/ee",       "ee",       "ee",        "aa/bb/cc/dd",  ""    },
    { "aa/bb/cc/dd/ee.eXt",   "ee.eXt",   "ee",        "aa/bb/cc/dd",  "ext" },
    // A dot in a directory name isn't an extension.
    { "aa/bb/cc.dd/ee",       "ee",       "ee",        "aa/bb/cc.dd",  ""    },
    { "aa/bb/cc.dd/ee.eXt",   "ee.eXt",   "ee",        "aa/bb/cc.dd",  "ext" },
};

TEST_F(LLDirTest, GetBaseFileName)
{
    for (const PathCase& c : PATH_CASES)
    {
        EXPECT_EQ(mDir.getBaseFileName(c.path, false), c.base) << "path '" << c.path << "'";
        EXPECT_EQ(mDir.getBaseFileName(c.path, true), c.base_no_ext) << "path '" << c.path << "', stripping extension";
    }
}

TEST_F(LLDirTest, GetDirName)
{
    for (const PathCase& c : PATH_CASES)
    {
        EXPECT_EQ(mDir.getDirName(c.path), c.dir) << "path '" << c.path << "'";
    }
}

// Extensions are lowercased.
TEST_F(LLDirTest, GetExtension)
{
    for (const PathCase& c : PATH_CASES)
    {
        EXPECT_EQ(mDir.getExtension(c.path), c.ext) << "path '" << c.path << "'";
    }
    EXPECT_EQ(mDir.getExtension(""), "");
}

TEST_F(LLDirTest, Add)
{
    EXPECT_EQ(mDir.add("", ""), "") << "both empty";
    EXPECT_EQ(mDir.add("", "b"), "b") << "path empty";
    EXPECT_EQ(mDir.add("a", ""), "a") << "name empty";
    EXPECT_EQ(mDir.add("a", "b"), "a/b") << "both simple";
    EXPECT_EQ(mDir.add("a", "/b"), "a/b") << "name leading slash";
    EXPECT_EQ(mDir.add("a/", "b"), "a/b") << "path trailing slash";
    EXPECT_EQ(mDir.add("a/", "/b"), "a/b") << "both bring slashes";
}

/*------------------------- findSkinnedFilenames() -------------------------*/

// "default" means we shouldn't consider any "*/skins/steam" directories; "en"
// means we shouldn't consider any "xui/fr" directories.
TEST_F(LLDirTest, SkinnedFilenamesDefaultEnglish)
{
    mDir.setSkinFolder("default", "en");
    EXPECT_EQ(mDir.getSkinFolder(), "default");
    EXPECT_EQ(mDir.getLanguage(), "en");

    // The top-level directory of a skin isn't localized...
    EXPECT_EQ(mDir.findSkinnedFilenames(LLDir::SKINBASE, "colors.xml", LLDir::ALL_SKINS),
              (StringVec{ "install/skins/default/colors.xml", "user/skins/default/colors.xml" }));
    // ...and LLDir knows that without checking for skins/default/en.
    EXPECT_FALSE(mDir.wasChecked("install/skins/default/en"));

    // Nor are textures.
    EXPECT_EQ(mDir.findSkinnedFilenames(LLDir::TEXTURES, "only_default.jpeg"),
              StringVec{ "install/skins/default/textures/only_default.jpeg" });
    EXPECT_FALSE(mDir.wasChecked("install/skins/default/textures/en"));

    EXPECT_EQ(mDir.findSkinnedFilenames(LLDir::XUI, "strings.xml", LLDir::ALL_SKINS),
              (StringVec{ "install/skins/default/xui/en/strings.xml", "user/skins/default/xui/en/strings.xml" }));

    // When language is "en", an html file comes from "en-us" -- not because
    // "en" matches "en-us", but because there's no "en" localization and it
    // falls back on the default, "en-us".
    EXPECT_EQ(mDir.findSkinnedFilenames("html", "welcome.html"),
              StringVec{ "install/skins/default/html/en-us/welcome.html" });
}

// LLDir has to check whether a subdirectory is localized the first time it's
// asked for, then remembers.  What it remembers is shared by every LLDir in
// the process, so this test uses subdirectories no other test asks for (and
// fails under --gtest_repeat).
TEST_F(LLDirTest, SkinnedFilenamesRemembersWhatIsLocalized)
{
    mDir.setSkinFolder("default", "en");

    // Localized with "en".
    const StringVec strings{ "install/skins/default/probe_en/en/strings.xml" };
    EXPECT_EQ(mDir.findSkinnedFilenames("probe_en", "strings.xml"), strings);
    EXPECT_TRUE(mDir.wasChecked("install/skins/default/probe_en/en"));
    mDir.clearChecked();
    EXPECT_EQ(mDir.findSkinnedFilenames("probe_en", "strings.xml"), strings);
    EXPECT_FALSE(mDir.wasChecked("install/skins/default/probe_en/en"));

    // Localized with "en-us" (as html is) rather than "en".
    const StringVec welcome{ "install/skins/default/probe_en_us/en-us/welcome.html" };
    EXPECT_EQ(mDir.findSkinnedFilenames("probe_en_us", "welcome.html"), welcome);
    EXPECT_TRUE(mDir.wasChecked("install/skins/default/probe_en_us/en"));
    EXPECT_TRUE(mDir.wasChecked("install/skins/default/probe_en_us/en-us"));
    mDir.clearChecked();
    EXPECT_EQ(mDir.findSkinnedFilenames("probe_en_us", "welcome.html"), welcome);
    EXPECT_FALSE(mDir.wasChecked("install/skins/default/probe_en_us/en"));
    EXPECT_FALSE(mDir.wasChecked("install/skins/default/probe_en_us/en-us"));

    // Not localized, and not one LLDir knows to be unlocalized.
    const StringVec somefile{ "install/skins/default/probe_unlocalized/somefile.txt" };
    EXPECT_EQ(mDir.findSkinnedFilenames("probe_unlocalized", "somefile.txt"), somefile);
    EXPECT_TRUE(mDir.wasChecked("install/skins/default/probe_unlocalized/en"));
    mDir.clearChecked();
    EXPECT_EQ(mDir.findSkinnedFilenames("probe_unlocalized", "somefile.txt"), somefile);
    EXPECT_FALSE(mDir.wasChecked("install/skins/default/probe_unlocalized/en"));
}

TEST_F(LLDirTest, SkinnedFilenamesUnknownUnlocalizedSubdir)
{
    mDir.setSkinFolder("default", "fr");
    EXPECT_EQ(mDir.findSkinnedFilenames("future", "somefile.txt"),
              StringVec{ "install/skins/default/future/somefile.txt" });
}

// Localized subdirectories can be told from unlocalized ones once we ask for
// a language other than English.
TEST_F(LLDirTest, SkinnedFilenamesDefaultFrench)
{
    mDir.setSkinFolder("default", "fr");
    EXPECT_EQ(mDir.getLanguage(), "fr");

    // ALL_SKINS asks for this filename in every relevant skin...
    EXPECT_EQ(mDir.findSkinnedFilenames(LLDir::XUI, "strings.xml", LLDir::ALL_SKINS),
              (StringVec{ "install/skins/default/xui/en/strings.xml", "install/skins/default/xui/fr/strings.xml",
                          "user/skins/default/xui/en/strings.xml", "user/skins/default/xui/fr/strings.xml" }));

    // ...CURRENT_SKIN (the default) only in the most specific one.
    EXPECT_EQ(mDir.findSkinnedFilenames(LLDir::XUI, "strings.xml"),
              (StringVec{ "user/skins/default/xui/en/strings.xml", "user/skins/default/xui/fr/strings.xml" }));

    // floater.xml has a user localization (for "fr") but no English
    // override, so CURRENT_SKIN still returns paths from two skins.
    EXPECT_EQ(mDir.findSkinnedFilenames(LLDir::XUI, "floater.xml"),
              (StringVec{ "install/skins/default/xui/en/floater.xml", "user/skins/default/xui/fr/floater.xml" }));

    // newfile.xml has an English override but no user localization: also two
    // skins.
    EXPECT_EQ(mDir.findSkinnedFilenames(LLDir::XUI, "newfile.xml"),
              (StringVec{ "user/skins/default/xui/en/newfile.xml", "install/skins/default/xui/fr/newfile.xml" }));

    EXPECT_EQ(mDir.findSkinnedFilenames("html", "welcome.html"),
              (StringVec{ "install/skins/default/html/en-us/welcome.html", "install/skins/default/html/fr/welcome.html" }));
}

// With no localization for the language in any skin, the most localized
// version is the English one.
TEST_F(LLDirTest, SkinnedFilenamesFallBackToEnglish)
{
    mDir.setSkinFolder("default", "zh");
    EXPECT_EQ(mDir.findSkinnedFilenames(LLDir::XUI, "strings.xml"), StringVec{ "user/skins/default/xui/en/strings.xml" });
}

// A skin other than "default" is layered over "default".
TEST_F(LLDirTest, SkinnedFilenamesOtherSkinEnglish)
{
    mDir.setSkinFolder("steam", "en");

    EXPECT_EQ(mDir.findSkinnedFilenames(LLDir::SKINBASE, "colors.xml", LLDir::ALL_SKINS),
              (StringVec{ "install/skins/default/colors.xml", "install/skins/steam/colors.xml",
                          "user/skins/default/colors.xml", "user/skins/steam/colors.xml" }));

    EXPECT_EQ(mDir.findSkinnedFilenames(LLDir::TEXTURES, "only_default.jpeg"),
              StringVec{ "install/skins/default/textures/only_default.jpeg" });
    EXPECT_EQ(mDir.findSkinnedFilenames(LLDir::TEXTURES, "only_steam.jpeg"),
              StringVec{ "install/skins/steam/textures/only_steam.jpeg" });
    EXPECT_EQ(mDir.findSkinnedFilenames(LLDir::TEXTURES, "only_user_default.jpeg"),
              StringVec{ "user/skins/default/textures/only_user_default.jpeg" });
    EXPECT_EQ(mDir.findSkinnedFilenames(LLDir::TEXTURES, "only_user_steam.jpeg"),
              StringVec{ "user/skins/steam/textures/only_user_steam.jpeg" });

    EXPECT_EQ(mDir.findSkinnedFilenames(LLDir::XUI, "strings.xml"), StringVec{ "user/skins/steam/xui/en/strings.xml" });

    EXPECT_EQ(mDir.findSkinnedFilenames(LLDir::XUI, "strings.xml", LLDir::ALL_SKINS),
              (StringVec{ "install/skins/default/xui/en/strings.xml", "install/skins/steam/xui/en/strings.xml",
                          "user/skins/default/xui/en/strings.xml", "user/skins/steam/xui/en/strings.xml" }));
}

TEST_F(LLDirTest, SkinnedFilenamesOtherSkinFrench)
{
    mDir.setSkinFolder("steam", "fr");

    EXPECT_EQ(mDir.findSkinnedFilenames(LLDir::XUI, "strings.xml"),
              (StringVec{ "user/skins/steam/xui/en/strings.xml", "user/skins/steam/xui/fr/strings.xml" }));

    EXPECT_EQ(mDir.findSkinnedFilenames(LLDir::XUI, "strings.xml", LLDir::ALL_SKINS),
              (StringVec{ "install/skins/default/xui/en/strings.xml", "install/skins/default/xui/fr/strings.xml",
                          "install/skins/steam/xui/en/strings.xml", "install/skins/steam/xui/fr/strings.xml",
                          "user/skins/default/xui/en/strings.xml", "user/skins/default/xui/fr/strings.xml",
                          "user/skins/steam/xui/en/strings.xml", "user/skins/steam/xui/fr/strings.xml" }));
}
