/**
 * @file xform_test.cpp
 * @author Adroit
 * @date March 2007
 * @brief Integration tests: xform together with the rest of llmath.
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

// Test cases for
// setScale(const LLVector3& scale)
// setScale(const F32 x, const F32 y, const F32 z)
// setRotation(const F32 x, const F32 y, const F32 z)
// setPosition(const F32 x, const F32 y, const F32 z)
TEST(LLXForm, SettersForScalePositionAndRotation)
{
    LLXform xform_obj;

    F32 x = 3.6f;
    F32 y = 5.5f;
    F32 z = 4.2f;
    F32 w = 0.f;
    F32 posz = z + 2.122f;
    LLVector3 vec(x, y, z);
    xform_obj.setScale(x, y, z);
    xform_obj.setPosition(x, y, posz);
    EXPECT_TRUE(xform_obj.getScale() == vec) << "setScale failed: ";

    vec.setVec(x, y, posz);
    EXPECT_TRUE(xform_obj.getPosition() == vec) << "getPosition failed: ";

    x = x * 2.f;
    y = y + 2.3f;
    z = posz * 4.f;
    vec.setVec(x, y, z);
    xform_obj.setPositionX(x);
    xform_obj.setPositionY(y);
    xform_obj.setPositionZ(z);
    EXPECT_TRUE(xform_obj.getPosition() == vec) << "setPositionX/Y/Z failed: ";

    xform_obj.setScaleChildOffset(true);
    EXPECT_TRUE(xform_obj.getScaleChildOffset()) << "setScaleChildOffset failed: ";

    vec.setVec(x, y, z);

    xform_obj.addPosition(vec);
    vec += vec;
    EXPECT_TRUE(xform_obj.getPosition() == vec) << "addPosition failed: ";

    xform_obj.setScale(vec);
    EXPECT_TRUE(xform_obj.getScale() == vec) << "setScale vector failed: ";

    LLQuaternion quat(x, y, z, w);
    xform_obj.setRotation(quat);
    EXPECT_TRUE(xform_obj.getRotation() == quat) << "setRotation quat failed: ";

    xform_obj.setRotation(x, y, z, w);
    EXPECT_TRUE(xform_obj.getRotation() == quat) << "getRotation 2 failed: ";

    xform_obj.setRotation(x, y, z);
    quat.setQuat(x, y, z);
    EXPECT_TRUE(xform_obj.getRotation() == quat) << "setRotation xyz failed: ";

    // LLXform::setRotation(const F32 x, const F32 y, const F32 z)
    //      Does normalization
    // LLXform::setRotation(const F32 x, const F32 y, const F32 z, const F32 s)
    //      Simply copies the individual values - does not do any normalization.
    // Is that the expected behavior?
}

// Test case of update() fn.
TEST(LLXForm, MatrixUpdateComputesWorldTransform)
{
    LLXformMatrix formMatrix_obj;

    LLXformMatrix parent;
    LLVector3 llvecpos(1.0, 2.0, 3.0);
    LLVector3 llvecpospar(10.0, 20.0, 30.0);
    formMatrix_obj.setPosition(llvecpos);
    parent.setPosition(llvecpospar);

    LLVector3 llvecparentscale(1.0, 2.0, 0);
    parent.setScaleChildOffset(true);
    parent.setScale(llvecparentscale);

    LLQuaternion quat(1, 2, 3, 4);
    LLQuaternion quatparent(5, 6, 7, 8);
    formMatrix_obj.setRotation(quat);
    parent.setRotation(quatparent);
    formMatrix_obj.setParent(&parent);

    parent.update();
    formMatrix_obj.update();

    LLVector3 worldPos = llvecpos;
    worldPos.scaleVec(llvecparentscale);
    worldPos *= quatparent;
    worldPos += llvecpospar;

    LLQuaternion worldRot = quat * quatparent;

    EXPECT_TRUE(formMatrix_obj.getWorldPosition() == worldPos) << "getWorldPosition failed: ";
    EXPECT_TRUE(formMatrix_obj.getWorldRotation() == worldRot) << "getWorldRotation failed: ";

    EXPECT_TRUE(parent.getWorldPosition() == llvecpospar) << "getWorldPosition for parent failed: ";
    EXPECT_TRUE(parent.getWorldRotation() == quatparent) << "getWorldRotation for parent failed: ";
}
