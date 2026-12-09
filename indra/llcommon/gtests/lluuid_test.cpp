/**
 * @file lluuid_test.cpp
 * @author Phoenix
 * @date 2005-09-26
 * @brief Tests for LLUUID.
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

#include "lluuid.h"

#include <string>

class LLUUIDTest : public ::testing::Test
{
protected:
    LLUUID id;
};

TEST_F(LLUUIDTest, GenerateAndSetNull)
{
    EXPECT_TRUE(id.isNull()) << "uuid null";
    id.generate();
    EXPECT_TRUE(id.notNull()) << "generate not null";
    id.setNull();
    EXPECT_TRUE(id.isNull()) << "set null";
}

TEST_F(LLUUIDTest, CopyAndAssignment)
{
    id.generate();
    LLUUID a(id);
    EXPECT_EQ(id, a) << "copy equal";
    a.generate();
    EXPECT_NE(id, a) << "generate not equal";
    a = id;
    EXPECT_EQ(id, a) << "assignment equal";
}

TEST_F(LLUUIDTest, XorMaskRoundTrip)
{
    id.generate();
    LLUUID copy(id);
    LLUUID mask;
    mask.generate();
    copy ^= mask;
    EXPECT_NE(id, copy) << "mask not equal";
    copy ^= mask;
    EXPECT_EQ(id, copy) << "mask back";
}

TEST_F(LLUUIDTest, StringSerializationRoundTrip)
{
    id.generate();
    std::string id_str = id.asString();
    LLUUID copy(id_str.c_str());
    EXPECT_EQ(id, copy) << "string serialization";
}
