/**
 * @file xform_test.cpp
 * @author Adroit
 * @date March 2007
 * @brief Unit tests for LLXform and LLXformMatrix (xform.cpp).
 *
 * $LicenseInfo:firstyear=2007&license=viewerlgpl$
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

#include "xform.h"

// Test case for init(), getParent(), getRotation(), getPositionW(), getWorldRotation() fns.
TEST(LLXForm, DefaultConstructorState)
{
    LLXform xform_obj;
    LLVector3 emptyVec(0.f, 0.f, 0.f);
    LLVector3 initialScaleVec(1.f, 1.f, 1.f);

    EXPECT_TRUE(!xform_obj.getParent() && !xform_obj.isChanged() &&
        xform_obj.getPosition() == emptyVec &&
        (xform_obj.getRotation()).isIdentity() &&
        xform_obj.getScale() == initialScaleVec &&
        xform_obj.getPositionW() == emptyVec &&
        (xform_obj.getWorldRotation()).isIdentity() &&
        !xform_obj.getScaleChildOffset()) << "LLXform empty constructor failed: ";
}

// Test cases for setParent(LLXform *parent), getParent(), getRoot(), isRoot() and isRootEdit().
TEST(LLXForm, ParentAndRootHierarchy)
{
    LLXform xform_obj;
    LLXform par;
    LLXform grandpar;
    xform_obj.setParent(&par);
    par.setParent(&grandpar);
    EXPECT_TRUE(&par == xform_obj.getParent()) << "setParent/getParent failed: ";
    EXPECT_TRUE(&grandpar == xform_obj.getRoot()) << "getRoot failed: ";
    EXPECT_TRUE(grandpar.isRoot() && !par.isRoot() && !xform_obj.isRoot()) << "isRoot failed: ";
    EXPECT_TRUE(grandpar.isRootEdit() && !par.isRootEdit() && !xform_obj.isRootEdit()) << "isRootEdit failed: ";
}

TEST(LLXForm, ChangedFlags)
{
    LLXform xform_obj;
    xform_obj.setChanged(LLXform::TRANSLATED | LLXform::ROTATED | LLXform::SCALED);
    EXPECT_TRUE(xform_obj.isChanged()) << "setChanged/isChanged failed: ";

    xform_obj.clearChanged(LLXform::TRANSLATED | LLXform::ROTATED | LLXform::SCALED);
    EXPECT_TRUE(!xform_obj.isChanged()) << "clearChanged failed: ";

    LLVector3 llvect3(12.4f, -5.6f, 0.34f);
    xform_obj.setScale(llvect3);
    EXPECT_TRUE(xform_obj.isChanged(LLXform::SCALED)) << "setScale did not set SCALED flag: ";
    xform_obj.setPosition(1.2f, 2.3f, 3.4f);
    EXPECT_TRUE(xform_obj.isChanged(LLXform::TRANSLATED)) << "setScale did not set TRANSLATED flag: ";
    EXPECT_TRUE(xform_obj.isChanged(LLXform::TRANSLATED | LLXform::SCALED)) << "TRANSLATED reset SCALED flag: ";
    xform_obj.clearChanged(LLXform::SCALED);
    EXPECT_TRUE(!xform_obj.isChanged(LLXform::SCALED)) << "reset SCALED failed: ";
    xform_obj.setRotation(1, 2, 3, 4);
    EXPECT_TRUE(xform_obj.isChanged(LLXform::TRANSLATED | LLXform::ROTATED)) << "ROTATION flag not set ";
    xform_obj.setScale(llvect3);
    EXPECT_TRUE(xform_obj.isChanged(LLXform::MOVED)) << "ROTATION flag not set ";
}

// Test init() and getWorldMatrix() fns.
TEST(LLXForm, MatrixInitGivesIdentityWorldMatrix)
{
    LLXformMatrix formMatrix_obj;
    formMatrix_obj.init();

    EXPECT_TRUE(1.f == formMatrix_obj.getWorldMatrix().mMatrix[0][0]) << "1. The value is not NULL";
    EXPECT_TRUE(0.f == formMatrix_obj.getWorldMatrix().mMatrix[0][1]) << "2. The value is not NULL";
    EXPECT_TRUE(0.f == formMatrix_obj.getWorldMatrix().mMatrix[0][2]) << "3. The value is not NULL";
    EXPECT_TRUE(0.f == formMatrix_obj.getWorldMatrix().mMatrix[0][3]) << "4. The value is not NULL";
    EXPECT_TRUE(0.f == formMatrix_obj.getWorldMatrix().mMatrix[1][0]) << "5. The value is not NULL";
    EXPECT_TRUE(1.f == formMatrix_obj.getWorldMatrix().mMatrix[1][1]) << "6. The value is not NULL";
    EXPECT_TRUE(0.f == formMatrix_obj.getWorldMatrix().mMatrix[1][2]) << "7. The value is not NULL";
    EXPECT_TRUE(0.f == formMatrix_obj.getWorldMatrix().mMatrix[1][3]) << "8. The value is not NULL";
    EXPECT_TRUE(0.f == formMatrix_obj.getWorldMatrix().mMatrix[2][0]) << "9. The value is not NULL";
    EXPECT_TRUE(0.f == formMatrix_obj.getWorldMatrix().mMatrix[2][1]) << "10. The value is not NULL";
    EXPECT_TRUE(1.f == formMatrix_obj.getWorldMatrix().mMatrix[2][2]) << "11. The value is not NULL";
    EXPECT_TRUE(0.f == formMatrix_obj.getWorldMatrix().mMatrix[2][3]) << "12. The value is not NULL";
    EXPECT_TRUE(0.f == formMatrix_obj.getWorldMatrix().mMatrix[3][0]) << "13. The value is not NULL";
    EXPECT_TRUE(0.f == formMatrix_obj.getWorldMatrix().mMatrix[3][1]) << "14. The value is not NULL";
    EXPECT_TRUE(0.f == formMatrix_obj.getWorldMatrix().mMatrix[3][2]) << "15. The value is not NULL";
    EXPECT_TRUE(1.f == formMatrix_obj.getWorldMatrix().mMatrix[3][3]) << "16. The value is not NULL";
}

// Test that init() clears mMin and mMax.
TEST(LLXForm, MatrixInitClearsMinMax)
{
    LLXformMatrix formMatrix_obj;
    formMatrix_obj.init();
    LLVector3 llmin_vec3;
    LLVector3 llmax_vec3;
    formMatrix_obj.getMinMax(llmin_vec3, llmax_vec3);
    EXPECT_TRUE(0.f == llmin_vec3.mV[0]) << "1. The value is not NULL";
    EXPECT_TRUE(0.f == llmin_vec3.mV[1]) << "2. The value is not NULL";
    EXPECT_TRUE(0.f == llmin_vec3.mV[2]) << "3. The value is not NULL";
    EXPECT_TRUE(0.f == llmax_vec3.mV[0]) << "4. The value is not NULL";
    EXPECT_TRUE(0.f == llmax_vec3.mV[1]) << "5. The value is not NULL";
    EXPECT_TRUE(0.f == llmax_vec3.mV[2]) << "6. The value is not NULL";
}
