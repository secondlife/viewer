/**
 * @file lldir_platform_stub.cpp
 * @brief Unit-test stub of the platform LLDir subclass (lldir_win32/mac/linux.cpp).
 *
 * $LicenseInfo:firstyear=2026&license=viewerlgpl$
 * Second Life Viewer Source Code
 * Copyright (C) 2026, Linden Research, Inc.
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

// lldir.cpp defines the global gDirUtil as an instance of the platform's
// LLDir subclass, so a unit build of lldir.cpp needs that class.  Its
// constructor runs during static initialization, outside any test, so it
// only sets up what LLDir's own methods need; everything else fails the test
// that calls it.

#include "linden_common.h"

#include "llfilesystem_stub.h"

#if LL_WINDOWS
#include "lldir_win32.h"
#define LL_DIR_PLATFORM       LLDir_Win32
#define LL_DIR_PLATFORM_FILE  "lldir_win32"
#define LL_DIR_DELIMITER      "\\"
#elif LL_DARWIN
#include "lldir_mac.h"
#define LL_DIR_PLATFORM       LLDir_Mac
#define LL_DIR_PLATFORM_FILE  "lldir_mac"
#define LL_DIR_DELIMITER      "/"
#else
#include "lldir_linux.h"
#define LL_DIR_PLATFORM       LLDir_Linux
#define LL_DIR_PLATFORM_FILE  "lldir_linux"
#define LL_DIR_DELIMITER      "/"
#endif

LL_DIR_PLATFORM::LL_DIR_PLATFORM()
{
    mDirDelimiter = LL_DIR_DELIMITER;
}

LL_DIR_PLATFORM::~LL_DIR_PLATFORM()
{
}

void LL_DIR_PLATFORM::initAppDirs(const std::string&, const std::string&)
{
    LL_UNIT_STUB(LL_DIR_PLATFORM_FILE, "initAppDirs()");
}

std::string LL_DIR_PLATFORM::getCurPath()
{
    LL_UNIT_STUB(LL_DIR_PLATFORM_FILE, "getCurPath()");
    return {};
}

#if ! LL_DARWIN
U32 LL_DIR_PLATFORM::countFilesInDir(const std::string&, const std::string&)
{
    LL_UNIT_STUB(LL_DIR_PLATFORM_FILE, "countFilesInDir()");
    return 0;
}
#endif

std::string LL_DIR_PLATFORM::getLLPluginLauncher()
{
    LL_UNIT_STUB(LL_DIR_PLATFORM_FILE, "getLLPluginLauncher()");
    return {};
}

std::string LL_DIR_PLATFORM::getLLPluginFilename(std::string)
{
    LL_UNIT_STUB(LL_DIR_PLATFORM_FILE, "getLLPluginFilename()");
    return {};
}
