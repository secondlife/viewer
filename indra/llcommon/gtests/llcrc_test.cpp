/**
 * @file llcrc_test.cpp
 * @author Phoenix
 * @date 2005-09-26
 * @brief Tests for LLCRC.
 *
 * $LicenseInfo:firstyear=2005&license=viewerlgpl$
 * Second Life Viewer Source Code
 * Copyright (C) 2010, Linden Research, Inc.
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

#include "llcrc.h"

// Test buffer update and individual char update
TEST(LLCrc, BufferUpdateMatchesPerCharUpdate)
{
    const char TEST_BUFFER[] = "hello &#$)$&Nd0";
    LLCRC c1, c2;
    c1.update((U8*)TEST_BUFFER, sizeof(TEST_BUFFER) - 1);
    char* rh = (char*)TEST_BUFFER;
    while (*rh != '\0')
    {
        c2.update(*rh);
        ++rh;
    }
    EXPECT_EQ(c1.getCRC(), c2.getCRC()) << "crc update 1";
}

// Test mixing of buffer and individual char update
TEST(LLCrc, MixedBufferAndPerCharUpdatesMatch)
{
    const char TEST_BUFFER1[] = "Split Buffer one $^%$%#@$";
    const char TEST_BUFFER2[] = "Split Buffer two )(8723#5dsds";
    LLCRC c1, c2;
    c1.update((U8*)TEST_BUFFER1, sizeof(TEST_BUFFER1) - 1);
    char* rh = (char*)TEST_BUFFER2;
    while (*rh != '\0')
    {
        c1.update(*rh);
        ++rh;
    }

    rh = (char*)TEST_BUFFER1;
    while (*rh != '\0')
    {
        c2.update(*rh);
        ++rh;
    }
    c2.update((U8*)TEST_BUFFER2, sizeof(TEST_BUFFER2) - 1);

    EXPECT_EQ(c1.getCRC(), c2.getCRC()) << "crc update 2";
}
