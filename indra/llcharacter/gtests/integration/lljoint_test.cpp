/**
 * @file lljoint_test.cpp
 * @author Adroit
 * @date 2007-03
 * @brief Integration tests: LLJoint together with llmath.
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

#include "lljoint.h"
#include "m4math.h"
#include "v3math.h"

TEST(LLJoint, NewJointIsItsOwnRoot)
{
    LLJoint lljoint;
    EXPECT_EQ(lljoint.getParent(), nullptr) << "getParent() failed";
    EXPECT_EQ(lljoint.getRoot(), &lljoint) << "getRoot() failed";
}

TEST(LLJoint, SetupSetsParent)
{
    std::string str = "LLJoint";
    LLJoint parent(str), child;
    child.setup(str, &parent);
    EXPECT_EQ(child.getParent(), &parent) << "setup() failed";
}

TEST(LLJoint, FindJointFindsChild)
{
    LLJoint parent, child;
    std::string str = "LLJoint";
    child.setup(str, &parent);
    EXPECT_EQ(parent.findJoint(str), &child) << "findJoint() failed";
}

TEST(LLJoint, SetName)
{
    LLJoint parent;
    std::string str1 = "LLJoint";
    parent.setName(str1);
    EXPECT_EQ(parent.getName(), str1) << "setName() failed";
}

TEST(LLJoint, SetPosition)
{
    LLJoint lljoint;
    LLVector3 vec3(2.3f, 30.f, 10.f);
    // SL-315
    lljoint.setPosition(vec3);
    EXPECT_EQ(lljoint.getPosition(), vec3) << "setPosition()/getPosition() failed";
}

TEST(LLJoint, SetWorldPosition)
{
    LLJoint lljoint;
    LLVector3 vec3(2.3f, 30.f, 10.f);
    // SL-315
    lljoint.setWorldPosition(vec3);
    EXPECT_EQ(lljoint.getWorldPosition(), vec3) << "setWorldPosition()/getWorldPosition() failed";
    EXPECT_EQ(lljoint.getLastWorldPosition(), vec3) << "getLastWorldPosition() failed";
}

TEST(LLJoint, SetRotation)
{
    LLJoint lljoint("LLJoint");
    LLQuaternion q(2.3f, 30.f, 10.f, 1.f);
    lljoint.setRotation(q);
    EXPECT_EQ(lljoint.getRotation(), q) << "setRotation()/getRotation() failed";
}

TEST(LLJoint, SetWorldRotation)
{
    LLJoint lljoint("LLJoint");
    LLQuaternion q(2.3f, 30.f, 10.f, 1.f);
    lljoint.setWorldRotation(q);
    EXPECT_EQ(lljoint.getWorldRotation(), q) << "setWorldRotation()/getWorldRotation() failed";
    EXPECT_EQ(lljoint.getLastWorldRotation(), q) << "getLastWorldRotation() failed";
}

TEST(LLJoint, SetScale)
{
    LLJoint lljoint;
    LLVector3 vec3(2.3f, 30.f, 10.f);
    lljoint.setScale(vec3);
    EXPECT_EQ(lljoint.getScale(), vec3) << "setScale()/getScale() failed";
}

TEST(LLJoint, SetWorldMatrix)
{
    LLJoint lljoint("LLJoint");
    LLMatrix4 mat;
    mat.setIdentity();
    lljoint.setWorldMatrix(mat); // logs that setWorldMatrix isn't correctly implemented
    EXPECT_EQ(lljoint.getWorldMatrix(), mat) << "setWorldMatrix()/getWorldMatrix() failed";
}

TEST(LLJoint, JointNum)
{
    S32 joint_num = 12;
    LLJoint lljoint(joint_num);
    lljoint.setName("parent");
    EXPECT_EQ(lljoint.getJointNum(), joint_num) << "getJointNum() failed";
}

TEST(LLJoint, SetSkinOffset)
{
    LLJoint lljoint;
    LLVector3 vec3(2.3f, 30.f, 10.f);
    lljoint.setSkinOffset(vec3);
    EXPECT_EQ(lljoint.getSkinOffset(), vec3) << "setSkinOffset()/getSkinOffset() failed";
}

TEST(LLJoint, AddAndRemoveChildren)
{
    LLJoint lljointgp("gparent");
    LLJoint lljoint("parent");
    LLJoint lljoint1("child1");
    lljoint.addChild(&lljoint1);
    LLJoint lljoint2("child2");
    lljoint.addChild(&lljoint2);
    LLJoint lljoint3("child3");
    lljoint.addChild(&lljoint3);

    EXPECT_EQ(lljoint2.getParent(), &lljoint) << "addChild() failed";
    EXPECT_EQ(lljoint.findJoint("child3"), &lljoint3) << "findJoint() failed";
    lljoint.removeChild(&lljoint3);
    EXPECT_EQ(lljoint.findJoint("child3"), nullptr) << "removeChild() failed";

    lljointgp.addChild(&lljoint);
    EXPECT_EQ(lljoint2.getParent(), &lljoint) << "getParent() failed";
    EXPECT_EQ(lljoint2.getRoot(), &lljointgp) << "getRoot() failed";
    EXPECT_EQ(lljoint.findJoint("child1"), &lljoint1) << "findJoint() failed";

    lljointgp.removeAllChildren();
    // The parent was removed from the grandparent, so the grandparent can't
    // find the child any more...
    EXPECT_EQ(lljointgp.findJoint("child1"), nullptr) << "removeAllChildren() failed";
    // ...but the parent still can.
    EXPECT_EQ(lljoint.findJoint("child1"), &lljoint1) << "removeAllChildren() failed";
}

TEST(LLJoint, AddChildRemovesPriorParent)
{
    LLJoint llparent1("parent1");
    LLJoint llparent2("parent2");

    LLJoint llchild("child1");
    LLJoint lladoptedchild("child2");
    llparent1.addChild(&llchild);
    llparent1.addChild(&lladoptedchild);

    llparent2.addChild(&lladoptedchild);
    EXPECT_EQ(lladoptedchild.getParent(), &llparent2) << "addChild() failed to remove prior parent";
    EXPECT_EQ(llparent1.findJoint("child2"), nullptr) << "addChild() failed to remove prior parent";
}

/*
    Not tested: these operate on the underlying LLXformMatrix and LLVector3,
    which are tested separately, and testing them would mean reimplementing
    their logic here.

    1) void updateWorldMatrixChildren();
    2) void updateWorldMatrixParent();
    3) void updateWorldPRSParent();
    4) void updateWorldMatrix();
    5) LLXformMatrix *getXform() { return &mXform; }
    6) void setConstraintSilhouette(LLDynamicArray<LLVector3>& silhouette);
    7) void clampRotation(LLQuaternion old_rot, LLQuaternion new_rot);
*/
