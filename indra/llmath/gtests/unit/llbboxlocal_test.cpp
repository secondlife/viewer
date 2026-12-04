/**
 * @file   llbboxlocal_test.cpp
 * @author Martin Reddy
 * @date   2009-06-25
 * @brief  LLBBoxLocal (llbboxlocal) tests.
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

#include "llbboxlocal.h"

TEST(LLBBoxLocal, DefaultConstructor)
{
    //
    // test the default constructor
    //

    LLBBoxLocal bbox1;

    EXPECT_EQ(bbox1.getMin(), LLVector3(0.0f, 0.0f, 0.0f)) << "Default bbox min";
    EXPECT_EQ(bbox1.getMax(), LLVector3(0.0f, 0.0f, 0.0f)) << "Default bbox max";
}

TEST(LLBBoxLocal, NonDefaultConstructor)
{
    //
    // test the non-default constructor
    //

    LLBBoxLocal bbox2(LLVector3(-1.0f, -2.0f, 0.0f), LLVector3(1.0f, 2.0f, 3.0f));

    EXPECT_EQ(bbox2.getMin(), LLVector3(-1.0f, -2.0f, 0.0f)) << "Custom bbox min";
    EXPECT_EQ(bbox2.getMax(), LLVector3(1.0f, 2.0f, 3.0f)) << "Custom bbox max";
}

TEST(LLBBoxLocal, SetMin)
{
    //
    // test the setMin()
    //
    // N.B. no validation is currently performed to ensure that the min
    // and max vectors are actually the min/max values.
    //

    LLBBoxLocal bbox2;
    bbox2.setMin(LLVector3(1.0f, 2.0f, 3.0f));

    EXPECT_EQ(bbox2.getMin(), LLVector3(1.0f, 2.0f, 3.0f)) << "Custom bbox min (2)";
}

TEST(LLBBoxLocal, SetMax)
{
    //
    // test the setMax()
    //
    // N.B. no validation is currently performed to ensure that the min
    // and max vectors are actually the min/max values.
    //

    LLBBoxLocal bbox2;
    bbox2.setMax(LLVector3(10.0f, 20.0f, 30.0f));

    EXPECT_EQ(bbox2.getMax(), LLVector3(10.0f, 20.0f, 30.0f)) << "Custom bbox max (2)";
}

TEST(LLBBoxLocal, GetCenter)
{
    //
    // test the getCenter() method
    //

    EXPECT_EQ(LLBBoxLocal().getCenter(), LLVector3(0.0f, 0.0f, 0.0f)) << "Default bbox center";

    LLBBoxLocal bbox1(LLVector3(-1.0f, -1.0f, -1.0f), LLVector3(0.0f, 0.0f, 0.0f));

    EXPECT_EQ(bbox1.getCenter(), LLVector3(-0.5f, -0.5f, -0.5f)) << "Custom bbox center";

    LLBBoxLocal bbox2(LLVector3(0.0f, 0.0f, 0.0f), LLVector3(-1.0f, -1.0f, -1.0f));

    EXPECT_EQ(bbox2.getCenter(), LLVector3(-0.5f, -0.5f, -0.5f)) << "Invalid bbox center";
}

TEST(LLBBoxLocal, GetExtent)
{
    //
    // test the getExtent() method
    //

    EXPECT_EQ(LLBBoxLocal().getExtent(), LLVector3(0.0f, 0.0f, 0.0f)) << "Default bbox extent";

    LLBBoxLocal bbox2(LLVector3(0.0f, 0.0f, 0.0f), LLVector3(-1.0f, -1.0f, -1.0f));

    EXPECT_EQ(bbox2.getExtent(), LLVector3(-1.0f, -1.0f, -1.0f)) << "Invalid bbox extent";

    LLBBoxLocal bbox3(LLVector3(-1.0f, -1.0f, -1.0f), LLVector3(1.0f, 2.0f, 0.0f));

    EXPECT_EQ(bbox3.getExtent(), LLVector3(2.0f, 3.0f, 1.0f)) << "Custom bbox extent";
}

TEST(LLBBoxLocal, AddPoint)
{
    //
    // test the addPoint() method
    //
    // N.B. if you create an empty bbox and then add points,
    // the vector (0, 0, 0) will always be part of the bbox.
    // (Fixing this would require adding a bool to the class size).
    //

    LLBBoxLocal bbox1;
    bbox1.addPoint(LLVector3(-1.0f, -2.0f, -3.0f));
    bbox1.addPoint(LLVector3(3.0f, 4.0f, 5.0f));

    EXPECT_EQ(bbox1.getCenter(), LLVector3(1.0f, 1.0f, 1.0f)) << "Custom BBox center (1)";
    EXPECT_EQ(bbox1.getMin(), LLVector3(-1.0f, -2.0f, -3.0f)) << "Custom BBox min (1)";
    EXPECT_EQ(bbox1.getMax(), LLVector3(3.0f, 4.0f, 5.0f)) << "Custom BBox max (1)";

    bbox1.addPoint(LLVector3(0.0f, 0.0f, 0.0f));
    bbox1.addPoint(LLVector3(1.0f, 2.0f, 3.0f));
    bbox1.addPoint(LLVector3(2.0f, 2.0f, 2.0f));

    EXPECT_EQ(bbox1.getCenter(), LLVector3(1.0f, 1.0f, 1.0f)) << "Custom BBox center (2)";
    EXPECT_EQ(bbox1.getMin(), LLVector3(-1.0f, -2.0f, -3.0f)) << "Custom BBox min (2)";
    EXPECT_EQ(bbox1.getMax(), LLVector3(3.0f, 4.0f, 5.0f)) << "Custom BBox max (2)";

    bbox1.addPoint(LLVector3(5.0f, 5.0f, 5.0f));

    EXPECT_EQ(bbox1.getCenter(), LLVector3(2.0f, 1.5f, 1.0f)) << "Custom BBox center (3)";
    EXPECT_EQ(bbox1.getMin(), LLVector3(-1.0f, -2.0f, -3.0f)) << "Custom BBox min (3)";
    EXPECT_EQ(bbox1.getMax(), LLVector3(5.0f, 5.0f, 5.0f)) << "Custom BBox max (3)";
}

TEST(LLBBoxLocal, AddBBox)
{
    //
    // test the addBBox() methods
    //
    // N.B. if you create an empty bbox and then add points,
    // the vector (0, 0, 0) will always be part of the bbox.
    // (Fixing this would require adding a bool to the class size).
    //

    LLBBoxLocal bbox2(LLVector3(1.0f, 1.0f, 1.0f), LLVector3(2.0f, 2.0f, 2.0f));
    bbox2.addBBox(LLBBoxLocal(LLVector3(1.5f, 1.5f, 1.5f), LLVector3(3.0f, 3.0f, 3.0f)));

    EXPECT_EQ(bbox2.getCenter(), LLVector3(2.0f, 2.0f, 2.0f)) << "Custom BBox center (4)";
    EXPECT_EQ(bbox2.getMin(), LLVector3(1.0f, 1.0f, 1.0f)) << "Custom BBox min (4)";
    EXPECT_EQ(bbox2.getMax(), LLVector3(3.0f, 3.0f, 3.0f)) << "Custom BBox max (4)";

    bbox2.addBBox(LLBBoxLocal(LLVector3(-1.0f, -1.0f, -1.0f), LLVector3(0.0f, 0.0f, 0.0f)));

    EXPECT_EQ(bbox2.getCenter(), LLVector3(1.0f, 1.0f, 1.0f)) << "Custom BBox center (5)";
    EXPECT_EQ(bbox2.getMin(), LLVector3(-1.0f, -1.0f, -1.0f)) << "Custom BBox min (5)";
    EXPECT_EQ(bbox2.getMax(), LLVector3(3.0f, 3.0f, 3.0f)) << "Custom BBox max (5)";
}

TEST(LLBBoxLocal, Expand)
{
    //
    // test the expand() method
    //

    LLBBoxLocal bbox1;
    bbox1.expand(0.0f);

    EXPECT_EQ(bbox1.getCenter(), LLVector3(0.0f, 0.0f, 0.0f)) << "Zero-expanded Default BBox center";

    LLBBoxLocal bbox2(LLVector3(1.0f, 2.0f, 3.0f), LLVector3(3.0f, 4.0f, 5.0f));
    bbox2.expand(0.0f);

    EXPECT_EQ(bbox2.getCenter(), LLVector3(2.0f, 3.0f, 4.0f)) << "Zero-expanded BBox center";
    EXPECT_EQ(bbox2.getMin(), LLVector3(1.0f, 2.0f, 3.0f)) << "Zero-expanded BBox min";
    EXPECT_EQ(bbox2.getMax(), LLVector3(3.0f, 4.0f, 5.0f)) << "Zero-expanded BBox max";

    bbox2.expand(0.5f);

    EXPECT_EQ(bbox2.getCenter(), LLVector3(2.0f, 3.0f, 4.0f)) << "Positive-expanded BBox center";
    EXPECT_EQ(bbox2.getMin(), LLVector3(0.5f, 1.5f, 2.5f)) << "Positive-expanded BBox min";
    EXPECT_EQ(bbox2.getMax(), LLVector3(3.5f, 4.5f, 5.5f)) << "Positive-expanded BBox max";

    bbox2.expand(-1.0f);

    EXPECT_EQ(bbox2.getCenter(), LLVector3(2.0f, 3.0f, 4.0f)) << "Negative-expanded BBox center";
    EXPECT_EQ(bbox2.getMin(), LLVector3(1.5f, 2.5f, 3.5f)) << "Negative-expanded BBox min";
    EXPECT_EQ(bbox2.getMax(), LLVector3(2.5f, 3.5f, 4.5f)) << "Negative-expanded BBox max";
}
