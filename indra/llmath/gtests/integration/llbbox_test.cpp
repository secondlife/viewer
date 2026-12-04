/**
 * @file   llbbox_test.cpp
 * @author Martin Reddy
 * @date   2009-06-25
 * @brief Integration tests: llbbox together with the rest of llmath.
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

namespace
{

const F32 ANGLE = 3.14159265f / 2.0f;

bool approxEqual(const LLVector3& a, const LLVector3& b)
{
    return dist_vec_squared(a, b) < 1e-10;
}

} // namespace

TEST(LLBBox, GetCenterLocal)
{
    EXPECT_EQ(LLBBox().getCenterLocal(), LLVector3(0.0f, 0.0f, 0.0f)) << "Default bbox local center";

    LLBBox bbox1(LLVector3(1.0f, 2.0f, 3.0f), LLQuaternion(),
                 LLVector3(2.0f, 4.0f, 6.0f), LLVector3(4.0f, 6.0f, 8.0f));

    EXPECT_EQ(bbox1.getCenterLocal(), LLVector3(3.0f, 5.0f, 7.0f)) << "Custom bbox center local";

    LLBBox bbox2(LLVector3(1.0f, 1.0f, 1.0f), LLQuaternion(ANGLE, LLVector3(0.0f, 0.0f, 1.0f)),
                 LLVector3(2.0f, 2.0f, 2.0f), LLVector3(4.0f, 4.0f, 4.0f));

    EXPECT_EQ(bbox2.getCenterLocal(), LLVector3(3.0f, 3.0f, 3.0f)) << "Custom bbox center local with rot";
}

TEST(LLBBox, GetCenterAgent)
{
    EXPECT_EQ(LLBBox().getCenterAgent(), LLVector3(0.0f, 0.0f, 0.0f)) << "Default bbox agent center";

    LLBBox bbox1(LLVector3(1.0f, 2.0f, 3.0f), LLQuaternion(),
                 LLVector3(2.0f, 4.0f, 6.0f), LLVector3(4.0f, 6.0f, 8.0f));

    EXPECT_EQ(bbox1.getCenterAgent(), LLVector3(4.0f, 7.0f, 10.0f)) << "Custom bbox center agent";

    LLBBox bbox2(LLVector3(1.0f, 1.0f, 1.0f), LLQuaternion(ANGLE, LLVector3(0.0f, 0.0f, 1.0f)),
                 LLVector3(2.0f, 2.0f, 2.0f), LLVector3(4.0f, 4.0f, 4.0f));

    EXPECT_TRUE(approxEqual(bbox2.getCenterAgent(), LLVector3(-2.0f, 4.0f, 4.0f))) << "Custom bbox center agent with rot";
}

TEST(LLBBox, GetExtentLocal)
{
    EXPECT_EQ(LLBBox().getExtentLocal(), LLVector3(0.0f, 0.0f, 0.0f)) << "Default bbox local extent";

    LLBBox bbox1(LLVector3(1.0f, 2.0f, 3.0f), LLQuaternion(),
                 LLVector3(2.0f, 4.0f, 6.0f), LLVector3(4.0f, 6.0f, 8.0f));

    EXPECT_EQ(bbox1.getExtentLocal(), LLVector3(2.0f, 2.0f, 2.0f)) << "Custom bbox extent local";

    LLBBox bbox2(LLVector3(1.0f, 1.0f, 1.0f), LLQuaternion(ANGLE, LLVector3(0.0f, 0.0f, 1.0f)),
                 LLVector3(2.0f, 2.0f, 2.0f), LLVector3(4.0f, 4.0f, 4.0f));

    EXPECT_EQ(bbox2.getExtentLocal(), LLVector3(2.0f, 2.0f, 2.0f)) << "Custom bbox extent local with rot";
}

TEST(LLBBox, AddPointLocal)
{
    LLBBox bbox1;
    bbox1.addPointLocal(LLVector3(1.0f, 1.0f, 1.0f));
    bbox1.addPointLocal(LLVector3(3.0f, 3.0f, 3.0f));

    EXPECT_EQ(bbox1.getCenterLocal(), LLVector3(2.0f, 2.0f, 2.0f)) << "addPointLocal center local (1)";
    EXPECT_EQ(bbox1.getCenterAgent(), LLVector3(2.0f, 2.0f, 2.0f)) << "addPointLocal center agent (1)";
    EXPECT_EQ(bbox1.getMinLocal(), LLVector3(1.0f, 1.0f, 1.0f)) << "addPointLocal min (1)";
    EXPECT_EQ(bbox1.getMaxLocal(), LLVector3(3.0f, 3.0f, 3.0f)) << "addPointLocal max (1)";

    bbox1.addPointLocal(LLVector3(0.0f, 0.0f, 0.0f));
    bbox1.addPointLocal(LLVector3(1.0f, 1.0f, 1.0f));
    bbox1.addPointLocal(LLVector3(2.0f, 2.0f, 2.0f));

    EXPECT_EQ(bbox1.getCenterLocal(), LLVector3(1.5f, 1.5f, 1.5f)) << "addPointLocal center local (2)";
    EXPECT_EQ(bbox1.getMinLocal(), LLVector3(0.0f, 0.0f, 0.0f)) << "addPointLocal min (2)";
    EXPECT_EQ(bbox1.getMaxLocal(), LLVector3(3.0f, 3.0f, 3.0f)) << "addPointLocal max (2)";
}

TEST(LLBBox, AddBBoxLocal)
{
    LLBBox bbox1;
    bbox1.addBBoxLocal(LLBBox(LLVector3(), LLQuaternion(),
                              LLVector3(0.0f, 0.0f, 0.0f), LLVector3(3.0f, 3.0f, 3.0f)));

    EXPECT_EQ(bbox1.getCenterLocal(), LLVector3(1.5f, 1.5f, 1.5f)) << "addPointLocal center local (3)";
    EXPECT_EQ(bbox1.getMinLocal(), LLVector3(0.0f, 0.0f, 0.0f)) << "addPointLocal min (3)";
    EXPECT_EQ(bbox1.getMaxLocal(), LLVector3(3.0f, 3.0f, 3.0f)) << "addPointLocal max (3)";

    bbox1.addBBoxLocal(LLBBox(LLVector3(1.0f, 1.0f, 1.0f), LLQuaternion(),
                              LLVector3(5.0f, 5.0f, 5.0f), LLVector3(10.0f, 10.0f, 10.0f)));

    EXPECT_EQ(bbox1.getCenterLocal(), LLVector3(5.0f, 5.0f, 5.0f)) << "addPointLocal center local (4)";
    EXPECT_EQ(bbox1.getCenterAgent(), LLVector3(5.0f, 5.0f, 5.0f)) << "addPointLocal center agent (4)";
    EXPECT_EQ(bbox1.getMinLocal(), LLVector3(0.0f, 0.0f, 0.0f)) << "addPointLocal min (4)";
    EXPECT_EQ(bbox1.getMaxLocal(), LLVector3(10.0f, 10.0f, 10.0f)) << "addPointLocal max (4)";
}

TEST(LLBBox, AddPointAgent)
{
    LLBBox bbox1(LLVector3(1.0f, 1.0f, 1.0f), LLQuaternion(1.0, 0.0, 0.0, 1.0),
                 LLVector3(2.0f, 2.0f, 2.0f), LLVector3(4.0f, 4.0f, 4.0f));

    bbox1.addPointAgent(LLVector3(1.0f, 1.0f, 1.0f));
    bbox1.addPointAgent(LLVector3(3.0f, 3.0f, 3.0f));

    EXPECT_EQ(bbox1.getCenterLocal(), LLVector3(2.0f, 2.0f, -2.0f)) << "addPointAgent center local (1)";
    EXPECT_EQ(bbox1.getCenterAgent(), LLVector3(3.0f, 3.0f, 7.0f)) << "addPointAgent center agent (1)";
    EXPECT_EQ(bbox1.getMinLocal(), LLVector3(0.0f, 0.0f, -4.0f)) << "addPointAgent min (1)";
    EXPECT_EQ(bbox1.getMaxLocal(), LLVector3(4.0f, 4.0f, 0.0f)) << "addPointAgent max (1)";
}

// Adds agent points to a rotated box, then a local box.
TEST(LLBBox, AddPointAgentThenAddBBoxLocal)
{
    LLBBox bbox1(LLVector3(1.0f, 1.0f, 1.0f), LLQuaternion(1.0, 0.0, 0.0, 1.0),
                 LLVector3(2.0f, 2.0f, 2.0f), LLVector3(4.0f, 4.0f, 4.0f));

    bbox1.addPointAgent(LLVector3(1.0f, 1.0f, 1.0f));
    bbox1.addPointAgent(LLVector3(3.0f, 3.0f, 3.0f));

    bbox1.addBBoxLocal(LLBBox(LLVector3(1.0f, 1.0f, 1.0f), LLQuaternion(),
                              LLVector3(5.0f, 5.0f, 5.0f), LLVector3(10.0f, 10.0f, 10.0f)));

    EXPECT_EQ(bbox1.getCenterLocal(), LLVector3(5.0f, 5.0f, 3.0f)) << "addPointAgent center local (2)";
    EXPECT_EQ(bbox1.getCenterAgent(), LLVector3(6.0f, -10.0f, 8.0f)) << "addPointAgent center agent (2)";
    EXPECT_EQ(bbox1.getMinLocal(), LLVector3(0.0f, 0.0f, -4.0f)) << "addPointAgent min (2)";
    EXPECT_EQ(bbox1.getMaxLocal(), LLVector3(10.0f, 10.0f, 10.0f)) << "addPointAgent max (2)";
}

TEST(LLBBox, Expand)
{
    LLBBox bbox1;
    bbox1.expand(0.0);

    EXPECT_EQ(bbox1.getCenterLocal(), LLVector3(0.0f, 0.0f, 0.0f)) << "Zero-expanded Default BBox center";

    LLBBox bbox2(LLVector3(1.0f, 1.0f, 1.0f), LLQuaternion(),
                 LLVector3(1.0f, 1.0f, 1.0f), LLVector3(3.0f, 3.0f, 3.0f));
    bbox2.expand(0.0);

    EXPECT_EQ(bbox2.getCenterLocal(), LLVector3(2.0f, 2.0f, 2.0f)) << "Zero-expanded center local";
    EXPECT_EQ(bbox2.getCenterAgent(), LLVector3(3.0f, 3.0f, 3.0f)) << "Zero-expanded center agent";
    EXPECT_EQ(bbox2.getMinLocal(), LLVector3(1.0f, 1.0f, 1.0f)) << "Zero-expanded min";
    EXPECT_EQ(bbox2.getMaxLocal(), LLVector3(3.0f, 3.0f, 3.0f)) << "Zero-expanded max";

    bbox2.expand(0.5);

    EXPECT_EQ(bbox2.getCenterLocal(), LLVector3(2.0f, 2.0f, 2.0f)) << "Positive-expanded center";
    EXPECT_EQ(bbox2.getMinLocal(), LLVector3(0.5f, 0.5f, 0.5f)) << "Positive-expanded min";
    EXPECT_EQ(bbox2.getMaxLocal(), LLVector3(3.5f, 3.5f, 3.5f)) << "Positive-expanded max";

    bbox2.expand(-1.0);

    EXPECT_EQ(bbox2.getCenterLocal(), LLVector3(2.0f, 2.0f, 2.0f)) << "Negative-expanded center";
    EXPECT_EQ(bbox2.getMinLocal(), LLVector3(1.5f, 1.5f, 1.5f)) << "Negative-expanded min";
    EXPECT_EQ(bbox2.getMaxLocal(), LLVector3(2.5f, 2.5f, 2.5f)) << "Negative-expanded max";
}

TEST(LLBBox, LocalToAgent)
{
    LLBBox bbox1(LLVector3(1.0f, 1.0f, 1.0f), LLQuaternion(),
                 LLVector3(1.0f, 1.0f, 1.0f), LLVector3(3.0f, 3.0f, 3.0f));

    EXPECT_EQ(bbox1.localToAgent(LLVector3(1.0f, 2.0f, 3.0f)), LLVector3(2.0f, 3.0f, 4.0f)) << "localToAgent(1,2,3)";

    LLBBox bbox2(LLVector3(1.0f, 1.0f, 1.0f), LLQuaternion(ANGLE, LLVector3(1.0f, 0.0f, 0.0f)),
                 LLVector3(1.0f, 1.0f, 1.0f), LLVector3(3.0f, 3.0f, 3.0f));

    EXPECT_TRUE(approxEqual(bbox2.localToAgent(LLVector3(1.0f, 2.0f, 3.0f)), LLVector3(2.0f, -2.0f, 3.0f))) << "localToAgent(1,2,3) rot";
}

TEST(LLBBox, AgentToLocal)
{
    LLBBox bbox1(LLVector3(1.0f, 1.0f, 1.0f), LLQuaternion(),
                 LLVector3(1.0f, 1.0f, 1.0f), LLVector3(3.0f, 3.0f, 3.0f));

    EXPECT_EQ(bbox1.agentToLocal(LLVector3(1.0f, 2.0f, 3.0f)), LLVector3(0.0f, 1.0f, 2.0f)) << "agentToLocal(1,2,3)";
    EXPECT_EQ(bbox1.agentToLocal(bbox1.localToAgent(LLVector3(1.0f, 2.0f, 3.0f))),
              LLVector3(1.0f, 2.0f, 3.0f)) << "agentToLocal(localToAgent)";

    LLBBox bbox2(LLVector3(1.0f, 1.0f, 1.0f), LLQuaternion(ANGLE, LLVector3(1.0f, 0.0f, 0.0f)),
                 LLVector3(1.0f, 1.0f, 1.0f), LLVector3(3.0f, 3.0f, 3.0f));

    EXPECT_TRUE(approxEqual(bbox2.agentToLocal(LLVector3(1.0f, 2.0f, 3.0f)), LLVector3(0.0f, 2.0f, -1.0f))) << "agentToLocal(1,2,3) rot";
    EXPECT_TRUE(approxEqual(bbox2.agentToLocal(bbox2.localToAgent(LLVector3(1.0f, 2.0f, 3.0f))),
                            LLVector3(1.0f, 2.0f, 3.0f))) << "agentToLocal(localToAgent) rot";
}

TEST(LLBBox, ContainsPointAgent)
{
    LLBBox bbox1(LLVector3(1.0f, 1.0f, 1.0f), LLQuaternion(),
                 LLVector3(1.0f, 2.0f, 3.0f), LLVector3(3.0f, 4.0f, 5.0f));

    EXPECT_TRUE(bbox1.containsPointAgent(LLVector3(0.0f, 0.0f, 0.0f)) == false) << "containsPointAgent(0,0,0)";
    EXPECT_TRUE(bbox1.containsPointAgent(LLVector3(2.0f, 3.0f, 4.0f)) == true) << "containsPointAgent(2,3,4)";
    EXPECT_TRUE(bbox1.containsPointAgent(LLVector3(2.0f, 2.999f, 4.0f)) == false) << "containsPointAgent(2,2.999,4)";
    EXPECT_TRUE(bbox1.containsPointAgent(LLVector3(4.0f, 5.0f, 6.0f)) == true) << "containsPointAgent(4,5,6)";
    EXPECT_TRUE(bbox1.containsPointAgent(LLVector3(4.0f, 5.001f, 6.0f)) == false) << "containsPointAgent(4,5.001,6)";
}
