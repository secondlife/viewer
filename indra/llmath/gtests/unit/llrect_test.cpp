/**
 * @file   llrect_test.cpp
 * @author Martin Reddy
 * @date   2009-06-25
 * @brief  Tests for llrect.h.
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

#include "llrect.h"
#include "llsd.h"
#include "llsdutil.h" // deep operator==() for LLSD

// Test the LLRect default constructor.
TEST(LLRect, DefaultConstructor)
{
    LLSD zero;
    zero.append(0); zero.append(0); zero.append(0); zero.append(0);

    LLRect rect1;
    EXPECT_EQ(rect1.getValue(), zero) << "Empty rect";
    EXPECT_EQ(rect1.mLeft, 0) << "Empty rect left";
    EXPECT_EQ(rect1.mTop, 0) << "Empty rect top";
    EXPECT_EQ(rect1.mRight, 0) << "Empty rect right";
    EXPECT_EQ(rect1.mBottom, 0) << "Empty rect bottom";
    EXPECT_EQ(rect1.getWidth(), 0) << "Empty rect width";
    EXPECT_EQ(rect1.getHeight(), 0) << "Empty rect height";
    EXPECT_EQ(rect1.getCenterX(), 0) << "Empty rect centerx";
    EXPECT_EQ(rect1.getCenterY(), 0) << "Empty rect centery";
}

// Test the LLRectf default constructor.
TEST(LLRect, RectfDefaultConstructor)
{
    LLSD zerof;
    zerof.append(0.0f); zerof.append(0.0f); zerof.append(0.0f); zerof.append(0.0f);

    LLRectf rect2;
    EXPECT_EQ(rect2.getValue(), zerof) << "Empty rectf";
    EXPECT_EQ(rect2.mLeft, 0.0f) << "Empty rectf left";
    EXPECT_EQ(rect2.mTop, 0.0f) << "Empty rectf top";
    EXPECT_EQ(rect2.mRight, 0.0f) << "Empty rectf right";
    EXPECT_EQ(rect2.mBottom, 0.0f) << "Empty rectf bottom";
    EXPECT_EQ(rect2.getWidth(), 0.0f) << "Empty rectf width";
    EXPECT_EQ(rect2.getHeight(), 0.0f) << "Empty rectf height";
    EXPECT_EQ(rect2.getCenterX(), 0.0f) << "Empty rectf centerx";
    EXPECT_EQ(rect2.getCenterY(), 0.0f) << "Empty rectf centery";
}

// Test the LLRect constructor from another LLRect.
TEST(LLRect, ConstructFromOtherRect)
{
    LLRect rect3(LLRect(1, 6, 7, 2));
    EXPECT_EQ(rect3.mLeft, 1) << "Default rect left";
    EXPECT_EQ(rect3.mTop, 6) << "Default rect top";
    EXPECT_EQ(rect3.mRight, 7) << "Default rect right";
    EXPECT_EQ(rect3.mBottom, 2) << "Default rect bottom";
    EXPECT_EQ(rect3.getWidth(), 6) << "Default rect width";
    EXPECT_EQ(rect3.getHeight(), 4) << "Default rect height";
    EXPECT_EQ(rect3.getCenterX(), 4) << "Default rect centerx";
    EXPECT_EQ(rect3.getCenterY(), 4) << "Default rect centery";
}

// Test the LLRectf four-float constructor.
TEST(LLRect, RectfFourFloatConstructor)
{
    LLRectf rect4(1.0f, 5.0f, 6.0f, 2.0f);
    EXPECT_EQ(rect4.mLeft, 1.0f) << "Default rectf left";
    EXPECT_EQ(rect4.mTop, 5.0f) << "Default rectf top";
    EXPECT_EQ(rect4.mRight, 6.0f) << "Default rectf right";
    EXPECT_EQ(rect4.mBottom, 2.0f) << "Default rectf bottom";
    EXPECT_EQ(rect4.getWidth(), 5.0f) << "Default rectf width";
    EXPECT_EQ(rect4.getHeight(), 3.0f) << "Default rectf height";
    EXPECT_EQ(rect4.getCenterX(), 3.5f) << "Default rectf centerx";
    EXPECT_EQ(rect4.getCenterY(), 3.5f) << "Default rectf centery";
}

// Test the LLRectf LLSD constructor.
TEST(LLRect, RectfLLSDConstructor)
{
    LLSD array;
    array.append(-1.0f); array.append(0.0f); array.append(0.0f); array.append(-1.0f);
    LLRectf rect5(array);
    EXPECT_EQ(rect5.mLeft, -1.0f) << "LLSD rectf left";
    EXPECT_EQ(rect5.mTop, 0.0f) << "LLSD rectf top";
    EXPECT_EQ(rect5.mRight, 0.0f) << "LLSD rectf right";
    EXPECT_EQ(rect5.mBottom, -1.0f) << "LLSD rectf bottom";
    EXPECT_EQ(rect5.getWidth(), 1.0f) << "LLSD rectf width";
    EXPECT_EQ(rect5.getHeight(), 1.0f) << "LLSD rectf height";
    EXPECT_EQ(rect5.getCenterX(), -0.5f) << "LLSD rectf centerx";
    EXPECT_EQ(rect5.getCenterY(), -0.5f) << "LLSD rectf centery";
}

// Test directly setting the member variables for dimensions.
TEST(LLRect, SetMembersDirectly)
{
    LLRectf rectf;

    rectf.mLeft = -1.0f;
    rectf.mTop = 1.0f;
    rectf.mRight = 1.0f;
    rectf.mBottom = -1.0f;
    EXPECT_EQ(rectf.mLeft, -1.0f) << "Member-set rectf left";
    EXPECT_EQ(rectf.mTop, 1.0f) << "Member-set rectf top";
    EXPECT_EQ(rectf.mRight, 1.0f) << "Member-set rectf right";
    EXPECT_EQ(rectf.mBottom, -1.0f) << "Member-set rectf bottom";
    EXPECT_EQ(rectf.getWidth(), 2.0f) << "Member-set rectf width";
    EXPECT_EQ(rectf.getHeight(), 2.0f) << "Member-set rectf height";
    EXPECT_EQ(rectf.getCenterX(), 0.0f) << "Member-set rectf centerx";
    EXPECT_EQ(rectf.getCenterY(), 0.0f) << "Member-set rectf centery";
}

// Test the setValue() method.
TEST(LLRect, SetValue)
{
    LLRectf rectf;

    LLSD array;
    array.append(-1.0f); array.append(0.0f); array.append(0.0f); array.append(-1.0f);
    rectf.setValue(array);
    EXPECT_EQ(rectf.mLeft, -1.0f) << "setValue() rectf left";
    EXPECT_EQ(rectf.mTop, 0.0f) << "setValue() rectf top";
    EXPECT_EQ(rectf.mRight, 0.0f) << "setValue() rectf right";
    EXPECT_EQ(rectf.mBottom, -1.0f) << "setValue() rectf bottom";
    EXPECT_EQ(rectf.getWidth(), 1.0f) << "setValue() rectf width";
    EXPECT_EQ(rectf.getHeight(), 1.0f) << "setValue() rectf height";
    EXPECT_EQ(rectf.getCenterX(), -0.5f) << "setValue() rectf centerx";
    EXPECT_EQ(rectf.getCenterY(), -0.5f) << "setValue() rectf centery";
}

// Test the set() method.
TEST(LLRect, Set)
{
    LLRect rect;

    rect.set(10, 90, 70, 10);
    EXPECT_EQ(rect.mLeft, 10) << "set() rectf left";
    EXPECT_EQ(rect.mTop, 90) << "set() rectf top";
    EXPECT_EQ(rect.mRight, 70) << "set() rectf right";
    EXPECT_EQ(rect.mBottom, 10) << "set() rectf bottom";
    EXPECT_EQ(rect.getWidth(), 60) << "set() rectf width";
    EXPECT_EQ(rect.getHeight(), 80) << "set() rectf height";
    EXPECT_EQ(rect.getCenterX(), 40) << "set() rectf centerx";
    EXPECT_EQ(rect.getCenterY(), 50) << "set() rectf centery";
}

// Test the setOriginAndSize() method.
TEST(LLRect, SetOriginAndSize)
{
    LLRectf rectf;

    rectf.setOriginAndSize(0.0f, 0.0f, 2.0f, 1.0f);
    EXPECT_EQ(rectf.mLeft, 0.0f) << "setOriginAndSize() rectf left";
    EXPECT_EQ(rectf.mTop, 1.0f) << "setOriginAndSize() rectf top";
    EXPECT_EQ(rectf.mRight, 2.0f) << "setOriginAndSize() rectf right";
    EXPECT_EQ(rectf.mBottom, 0.0f) << "setOriginAndSize() rectf bottom";
    EXPECT_EQ(rectf.getWidth(), 2.0f) << "setOriginAndSize() rectf width";
    EXPECT_EQ(rectf.getHeight(), 1.0f) << "setOriginAndSize() rectf height";
    EXPECT_EQ(rectf.getCenterX(), 1.0f) << "setOriginAndSize() rectf centerx";
    EXPECT_EQ(rectf.getCenterY(), 0.5f) << "setOriginAndSize() rectf centery";
}

// Test the setLeftTopAndSize() method.
TEST(LLRect, SetLeftTopAndSize)
{
    LLRectf rectf;

    rectf.setLeftTopAndSize(0.0f, 0.0f, 2.0f, 1.0f);
    EXPECT_EQ(rectf.mLeft, 0.0f) << "setLeftTopAndSize() rectf left";
    EXPECT_EQ(rectf.mTop, 0.0f) << "setLeftTopAndSize() rectf top";
    EXPECT_EQ(rectf.mRight, 2.0f) << "setLeftTopAndSize() rectf right";
    EXPECT_EQ(rectf.mBottom, -1.0f) << "setLeftTopAndSize() rectf bottom";
    EXPECT_EQ(rectf.getWidth(), 2.0f) << "setLeftTopAndSize() rectf width";
    EXPECT_EQ(rectf.getHeight(), 1.0f) << "setLeftTopAndSize() rectf height";
    EXPECT_EQ(rectf.getCenterX(), 1.0f) << "setLeftTopAndSize() rectf centerx";
    EXPECT_EQ(rectf.getCenterY(), -0.5f) << "setLeftTopAndSize() rectf centery";
}

// Test the setCenterAndSize() method.
TEST(LLRect, SetCenterAndSize)
{
    LLRectf rectf;

    rectf.setCenterAndSize(0.0f, 0.0f, 2.0f, 1.0f);
    EXPECT_EQ(rectf.mLeft, -1.0f) << "setCenterAndSize() rectf left";
    EXPECT_EQ(rectf.mTop, 0.5f) << "setCenterAndSize() rectf top";
    EXPECT_EQ(rectf.mRight, 1.0f) << "setCenterAndSize() rectf right";
    EXPECT_EQ(rectf.mBottom, -0.5f) << "setCenterAndSize() rectf bottom";
    EXPECT_EQ(rectf.getWidth(), 2.0f) << "setCenterAndSize() rectf width";
    EXPECT_EQ(rectf.getHeight(), 1.0f) << "setCenterAndSize() rectf height";
    EXPECT_EQ(rectf.getCenterX(), 0.0f) << "setCenterAndSize() rectf centerx";
    EXPECT_EQ(rectf.getCenterY(), 0.0f) << "setCenterAndSize() rectf centery";
}

// Test the validity checking methods.
TEST(LLRect, IsValidAndMakeValid)
{
    LLRectf rectf;

    rectf.set(-1.0f, 1.0f, 1.0f, -1.0f);
    EXPECT_TRUE(rectf.isValid()) << "BBox is valid";

    rectf.mLeft = 2.0f;
    EXPECT_TRUE(! rectf.isValid()) << "BBox is not valid";

    rectf.makeValid();
    EXPECT_TRUE(rectf.isValid()) << "BBox forced valid";

    rectf.set(-1.0f, -1.0f, -1.0f, -1.0f);
    EXPECT_TRUE(rectf.isValid()) << "BBox(0,0,0,0) is valid";
}

// Test the null checking methods.
TEST(LLRect, IsEmptyAndNotEmpty)
{
    LLRectf rectf;

    rectf.set(-1.0f, 1.0f, 1.0f, -1.0f);
    EXPECT_TRUE(! rectf.isEmpty()) << "BBox is not Null";
    EXPECT_TRUE(rectf.notEmpty()) << "BBox notNull";

    rectf.mLeft = 2.0f;
    rectf.makeValid();
    EXPECT_TRUE(rectf.isEmpty()) << "BBox is now Null";

    rectf.set(-1.0f, -1.0f, -1.0f, -1.0f);
    EXPECT_TRUE(rectf.isEmpty()) << "BBox(0,0,0,0) is Null";
}

// Test the (in)equality operators.
TEST(LLRect, EqualityOperators)
{
    LLRectf rect1, rect2;

    rect1.set(-1.0f, 1.0f, 1.0f, -1.0f);
    rect2.set(-1.0f, 0.9f, 1.0f, -1.0f);

    EXPECT_TRUE(! (rect1 == rect2)) << "rect1 == rect2 (false)";
    EXPECT_TRUE(rect1 != rect2) << "rect1 != rect2 (true)";

    EXPECT_TRUE(rect1 == rect1) << "rect1 == rect1 (true)";
    EXPECT_TRUE(! (rect1 != rect1)) << "rect1 != rect1 (false)";
}

// Test the copy constructor.
TEST(LLRect, CopyConstructor)
{
    LLRectf rect1, rect2(rect1);

    EXPECT_TRUE(rect1 == rect2) << "rect1 == rect2 (true)";
    EXPECT_TRUE(! (rect1 != rect2)) << "rect1 != rect2 (false)";
}

// Test the translate() method.
TEST(LLRect, Translate)
{
    LLRectf rect1(-1.0f, 1.0f, 1.0f, -1.0f);
    LLRectf rect2(rect1);

    rect1.translate(0.0f, 0.0f);

    EXPECT_TRUE(rect1 == rect2) << "translate(0, 0)";

    rect1.translate(100.0f, 100.0f);
    rect1.translate(-100.0f, -100.0f);

    EXPECT_TRUE(rect1 == rect2) << "translate(100, 100) + translate(-100, -100)";

    rect1.translate(10.0f, 0.0f);
    rect2.set(9.0f, 1.0f, 11.0f, -1.0f);
    EXPECT_TRUE(rect1 == rect2) << "translate(10, 0)";

    rect1.translate(0.0f, 10.0f);
    rect2.set(9.0f, 11.0f, 11.0f, 9.0f);
    EXPECT_TRUE(rect1 == rect2) << "translate(0, 10)";

    rect1.translate(-10.0f, -10.0f);
    rect2.set(-1.0f, 1.0f, 1.0f, -1.0f);
    EXPECT_TRUE(rect1 == rect2) << "translate(-10, -10)";
}

// Test the stretch() method.
TEST(LLRect, Stretch)
{
    LLRectf rect1(-1.0f, 1.0f, 1.0f, -1.0f);
    LLRectf rect2(rect1);

    rect1.stretch(0.0f);
    EXPECT_TRUE(rect1 == rect2) << "stretch(0)";

    rect1.stretch(0.0f, 0.0f);
    EXPECT_TRUE(rect1 == rect2) << "stretch(0, 0)";

    rect1.stretch(10.0f);
    rect1.stretch(-10.0f);
    EXPECT_TRUE(rect1 == rect2) << "stretch(10) + stretch(-10)";

    rect1.stretch(2.0f, 1.0f);
    rect2.set(-3.0f, 2.0f, 3.0f, -2.0f);
    EXPECT_TRUE(rect1 == rect2) << "stretch(2, 1)";
}

// Test the unionWith() method.
TEST(LLRect, UnionWith)
{
    LLRectf rect1, rect2, rect3;

    rect1.set(-1.0f, 1.0f, 1.0f, -1.0f);
    rect2.set(-1.0f, 1.0f, 1.0f, -1.0f);
    rect3 = rect1;
    rect3.unionWith(rect2);
    EXPECT_EQ(rect3, rect1) << "union with self";

    rect1.set(-1.0f, 1.0f, 1.0f, -1.0f);
    rect2.set(-2.0f, 2.0f, 0.0f, 0.0f);
    rect3 = rect1;
    rect3.unionWith(rect2);
    EXPECT_EQ(rect3, LLRectf(-2.0f, 2.0f, 1.0f, -1.0f)) << "union - overlap";

    rect1.set(-1.0f, 1.0f, 1.0f, -1.0f);
    rect2.set(5.0f, 10.0f, 10.0f, 5.0f);
    rect3 = rect1;
    rect3.unionWith(rect2);
    EXPECT_EQ(rect3, LLRectf(-1.0f, 10.0f, 10.0f, -1.0f)) << "union - no overlap";
}

// Test the intersectWith() method.
TEST(LLRect, IntersectWith)
{
    LLRectf rect1, rect2, rect3;

    rect1.set(-1.0f, 1.0f, 1.0f, -1.0f);
    rect2.set(-1.0f, 1.0f, 1.0f, -1.0f);
    rect3 = rect1;
    rect3.intersectWith(rect2);
    EXPECT_EQ(rect3, rect1) << "intersect with self";

    rect1.set(-1.0f, 1.0f, 1.0f, -1.0f);
    rect2.set(-2.0f, 2.0f, 0.0f, 0.0f);
    rect3 = rect1;
    rect3.intersectWith(rect2);
    EXPECT_EQ(rect3, LLRectf(-1.0f, 1.0f, 0.0f, 0.0f)) << "intersect - overlap";

    rect1.set(-1.0f, 1.0f, 1.0f, -1.0f);
    rect2.set(5.0f, 10.0f, 10.0f, 5.0f);
    rect3 = rect1;
    rect3.intersectWith(rect2);
    EXPECT_TRUE(rect3.isEmpty()) << "intersect - no overlap";
}

// Test the pointInRect() method. The top and right edges are exclusive.
TEST(LLRect, PointInRect)
{
    LLRectf rect(1.0f, 3.0f, 3.0f, 1.0f);

    EXPECT_TRUE(rect.pointInRect(0.0f, 0.0f) == false) << "(0,0) not in rect";
    EXPECT_TRUE(rect.pointInRect(2.0f, 2.0f) == true) << "(2,2) in rect";
    EXPECT_TRUE(rect.pointInRect(1.0f, 1.0f) == true) << "(1,1) in rect";
    EXPECT_TRUE(rect.pointInRect(3.0f, 3.0f) == false) << "(3,3) not in rect";
    EXPECT_TRUE(rect.pointInRect(2.999f, 2.999f) == true) << "(2.999,2.999) in rect";
    EXPECT_TRUE(rect.pointInRect(2.999f, 3.0f) == false) << "(2.999,3.0) not in rect";
    EXPECT_TRUE(rect.pointInRect(3.0f, 2.999f) == false) << "(3.0,2.999) not in rect";
}

// Test the localPointInRect() method.
TEST(LLRect, LocalPointInRect)
{
    LLRectf rect(1.0f, 3.0f, 3.0f, 1.0f);

    EXPECT_TRUE(rect.localPointInRect(0.0f, 0.0f) == true) << "(0,0) in local rect";
    EXPECT_TRUE(rect.localPointInRect(-0.0001f, -0.001f) == false) << "(-0.0001,-0.0001) not in local rect";
    EXPECT_TRUE(rect.localPointInRect(1.0f, 1.0f) == true) << "(1,1) in local rect";
    EXPECT_TRUE(rect.localPointInRect(2.0f, 2.0f) == false) << "(2,2) not in local rect";
    EXPECT_TRUE(rect.localPointInRect(1.999f, 1.999f) == true) << "(1.999,1.999) in local rect";
    EXPECT_TRUE(rect.localPointInRect(1.999f, 2.0f) == false) << "(1.999,2.0) not in local rect";
    EXPECT_TRUE(rect.localPointInRect(2.0f, 1.999f) == false) << "(2.0,1.999) not in local rect";
}

// Test the clampPointToRect() method.
TEST(LLRect, ClampPointToRect)
{
    LLRectf rect(1.0f, 3.0f, 3.0f, 1.0f);
    F32 x, y;

    x = 2.0f; y = 2.0f;
    rect.clampPointToRect(x, y);
    EXPECT_EQ(x, 2.0f) << "clamp x-coord within rect";
    EXPECT_EQ(y, 2.0f) << "clamp y-coord within rect";

    x = -100.0f; y = 100.0f;
    rect.clampPointToRect(x, y);
    EXPECT_EQ(x, 1.0f) << "clamp x-coord outside rect";
    EXPECT_EQ(y, 3.0f) << "clamp y-coord outside rect";

    x = 3.0f; y = 1.0f;
    rect.clampPointToRect(x, y);
    EXPECT_EQ(x, 3.0f) << "clamp x-coord edge rect";
    EXPECT_EQ(y, 1.0f) << "clamp y-coord edge rect";
}
