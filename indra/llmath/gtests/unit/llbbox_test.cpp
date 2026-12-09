/**
 * @file   llbbox_test.cpp
 * @author Martin Reddy
 * @date   2009-06-25
 * @brief  Unit tests for llbbox.cpp.
 *
 * $LicenseInfo:firstyear=2009&license=viewerlgpl$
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

#include "llbbox.h"

// Default constructor yields an empty box at the origin with identity rotation.
TEST(LLBBox, DefaultConstructor)
{
    LLBBox bbox1;

    EXPECT_EQ(bbox1.getMinLocal(), LLVector3(0.0f, 0.0f, 0.0f)) << "Default bbox min";
    EXPECT_EQ(bbox1.getMaxLocal(), LLVector3(0.0f, 0.0f, 0.0f)) << "Default bbox max";
    EXPECT_EQ(bbox1.getPositionAgent(), LLVector3(0.0f, 0.0f, 0.0f)) << "Default bbox pos agent";
    EXPECT_EQ(bbox1.getRotation(), LLQuaternion(0.0f, 0.0f, 0.0f, 1.0f)) << "Default bbox rotation";
}

// Non-default constructor stores position, rotation, min and max.
TEST(LLBBox, NonDefaultConstructor)
{
    LLBBox bbox2(LLVector3(1.0f, 2.0f, 3.0f), LLQuaternion(),
                 LLVector3(2.0f, 3.0f, 4.0f), LLVector3(4.0f, 5.0f, 6.0f));

    EXPECT_EQ(bbox2.getMinLocal(), LLVector3(2.0f, 3.0f, 4.0f)) << "Custom bbox min";
    EXPECT_EQ(bbox2.getMaxLocal(), LLVector3(4.0f, 5.0f, 6.0f)) << "Custom bbox max";
    EXPECT_EQ(bbox2.getPositionAgent(), LLVector3(1.0f, 2.0f, 3.0f)) << "Custom bbox pos agent";
    EXPECT_EQ(bbox2.getRotation(), LLQuaternion(0.0f, 0.0f, 0.0f, 1.0f)) << "Custom bbox rotation";
}

TEST(LLBBox, SetMinLocal)
{
    LLBBox bbox2;
    bbox2.setMinLocal(LLVector3(3.0f, 3.0f, 3.0f));
    EXPECT_EQ(bbox2.getMinLocal(), LLVector3(3.0f, 3.0f, 3.0f)) << "Custom bbox min (2)";
}

TEST(LLBBox, SetMaxLocal)
{
    LLBBox bbox2;
    bbox2.setMaxLocal(LLVector3(5.0f, 5.0f, 5.0f));
    EXPECT_EQ(bbox2.getMaxLocal(), LLVector3(5.0f, 5.0f, 5.0f)) << "Custom bbox max (2)";
}

TEST(LLBBox, ContainsPointLocal)
{
    LLBBox bbox1(LLVector3(1.0f, 1.0f, 1.0f), LLQuaternion(),
                 LLVector3(1.0f, 2.0f, 3.0f), LLVector3(3.0f, 4.0f, 5.0f));

    EXPECT_TRUE(bbox1.containsPointLocal(LLVector3(0.0f, 0.0f, 0.0f)) == false) << "containsPointLocal(0,0,0)";
    EXPECT_TRUE(bbox1.containsPointLocal(LLVector3(1.0f, 2.0f, 3.0f)) == true) << "containsPointLocal(1,2,3)";
    EXPECT_TRUE(bbox1.containsPointLocal(LLVector3(0.999f, 2.0f, 3.0f)) == false) << "containsPointLocal(0.999,2,3)";
    EXPECT_TRUE(bbox1.containsPointLocal(LLVector3(3.0f, 4.0f, 5.0f)) == true) << "containsPointLocal(3,4,5)";
    EXPECT_TRUE(bbox1.containsPointLocal(LLVector3(3.0f, 4.0f, 5.001f)) == false) << "containsPointLocal(3,4,5.001)";
}
