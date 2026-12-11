/**
 * @file llpermissions_test.cpp
 * @author Adroit
 * @date March 2007
 * @brief llpermissions test cases.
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

#include "support/llcommontest.h"

#include "message.h"
#include "llpermissions.h"

TEST(LLPermissions, DefaultConstruction)
{
    LLPermissions permissions;
    LLUUID  uuid = permissions.getCreator();
    LLUUID  uuid1 = permissions.getOwner();
    LLUUID  uuid2 = permissions.getGroup();
    LLUUID  uuid3 = permissions.getLastOwner();

    EXPECT_TRUE((uuid == LLUUID::null && uuid1 == LLUUID::null &&
        uuid2 == LLUUID::null && uuid3 == LLUUID::null)) << "LLPermission Get Functions failed";
    EXPECT_TRUE((permissions.getMaskBase() == PERM_ALL && permissions.getMaskOwner() == PERM_ALL &&
        permissions.getMaskGroup() == PERM_ALL && permissions.getMaskEveryone() == PERM_ALL && permissions.getMaskNextOwner() == PERM_ALL)) << "LLPermission Get Functions failed";
    EXPECT_TRUE(((! permissions.isGroupOwned()) && (! permissions.isOwned()))) << "Ownership functions failed";
}

TEST(LLPermissions, Init)
{
    LLPermissions permissions;
    LLUUID creator("abf0d56b-82e5-47a2-a8ad-74741bb2c29e");
    LLUUID owner("68edcf47-ccd7-45b8-9f90-1649d7f12806");
    LLUUID lastOwner("5e47a0dc-97bf-44e0-8b40-de06718cee9d");
    LLUUID group("9c8eca51-53d5-42a7-bb58-cef070395db8");
    permissions.init(creator, owner, lastOwner, group);

    EXPECT_EQ(creator, permissions.getCreator()) << "init/getCreator():failed to return the creator ";
    EXPECT_EQ(owner, permissions.getOwner()) << "init/getOwner():failed to return the owner ";
    EXPECT_EQ(lastOwner, permissions.getLastOwner()) << "init/getLastOwner():failed to return the group ";
    EXPECT_EQ(group, permissions.getGroup()) << "init/getGroup():failed to return the group ";
}

TEST(LLPermissions, InitMasksAndSetMasks)
{
    LLPermissions permissions;
    U32 base = PERM_ALL;
    U32 owner = PERM_ITEM_UNRESTRICTED; //PERM_ITEM_UNRESTRICTED = PERM_MODIFY | PERM_COPY | PERM_TRANSFER;
    U32 group = PERM_TRANSFER | PERM_MOVE | PERM_COPY|PERM_MODIFY;
    U32 everyone = PERM_TRANSFER | PERM_MOVE | PERM_MODIFY;
    U32 next = PERM_NONE;

    U32 fixedbase = base;
    U32 fixedowner = PERM_ITEM_UNRESTRICTED; //owner & fixedbase
    U32 fixedgroup = PERM_ITEM_UNRESTRICTED; // no PERM_MOVE as owner does not have that perm either
    U32 fixedeveryone = PERM_TRANSFER; // no PERM_MOVE. Everyone can never modify.
    U32 fixednext = PERM_NONE;

    permissions.initMasks(base, owner, everyone, group, next); // will fix perms if not allowed.
    EXPECT_EQ(fixedbase, permissions.getMaskBase()) << "initMasks/getMaskBase():failed to return the MaskBase ";
    EXPECT_EQ(fixedowner, permissions.getMaskOwner()) << "initMasks/getMaskOwner():failed to return the MaskOwner ";
    EXPECT_EQ(fixedgroup, permissions.getMaskGroup()) << "initMasks/getMaskEveryone():failed to return the MaskGroup ";
    EXPECT_EQ(fixedeveryone, permissions.getMaskEveryone()) << "initMasks/getMaskEveryone():failed to return the MaskEveryone ";
    EXPECT_EQ(fixednext, permissions.getMaskNextOwner()) << "initMasks/getMaskNextOwner():failed to return the MaskNext ";

    // explictly set should maintain the values
    permissions.setMaskBase(base); //no fixing
    EXPECT_EQ(base, permissions.getMaskBase()) << "setMaskBase/getMaskBase():failed to return the MaskBase ";

    permissions.setMaskOwner(owner);
    EXPECT_EQ(owner, permissions.getMaskOwner()) << "setMaskOwner/getMaskOwner():failed to return the MaskOwner ";

    permissions.setMaskEveryone(everyone);
    EXPECT_EQ(everyone, permissions.getMaskEveryone()) << "setMaskEveryone/getMaskEveryone():failed to return the MaskEveryone ";

    permissions.setMaskGroup(group);
    EXPECT_EQ(group, permissions.getMaskGroup()) << "setMaskGroup/getMaskEveryone():failed to return the MaskGroup ";

    permissions.setMaskNext(next);
    EXPECT_EQ(next, permissions.getMaskNextOwner()) << "setMaskNext/getMaskNextOwner():failed to return the MaskNext ";

    // further tests can be added to ensure perms for owner/group/everyone etc. get properly fixed.
    // code however suggests that there is no explict check if the perms are correct and the user of this
    // class is expected to know how to use them correctly. skipping further test cases for now for various
    // perm combinations.
}

TEST(LLPermissions, Set)
{
    LLPermissions perm,perm1;
    LLUUID creator("abf0d56b-82e5-47a2-a8ad-74741bb2c29e");
    LLUUID owner("68edcf47-ccd7-45b8-9f90-1649d7f12806");
    LLUUID lastOwner("5e47a0dc-97bf-44e0-8b40-de06718cee9d");
    LLUUID group("9c8eca51-53d5-42a7-bb58-cef070395db8");
    perm1.init(creator,owner,lastOwner,group);
    perm.set(perm1);
    EXPECT_TRUE((creator == perm.getCreator()) && (owner == perm.getOwner())&&
                (lastOwner == perm.getLastOwner())&& (group == perm.getGroup())) << "set():failed to set ";
}

TEST(LLPermissions, Accumulate)
{
    LLPermissions perm,perm1;
    LLUUID creator("abf0d56b-82e5-47a2-a8ad-74741bb2c29e");
    LLUUID owner("68edcf47-ccd7-45b8-9f90-1649d7f12806");
    LLUUID lastOwner("5e47a0dc-97bf-44e0-8b40-de06718cee9d");
    LLUUID group("9c8eca51-53d5-42a7-bb58-cef070395db8");
    perm1.init(creator,owner,lastOwner,group);

    U32 base = PERM_TRANSFER;
    U32 ownerp = PERM_TRANSFER;
    U32 groupp = PERM_TRANSFER;
    U32 everyone = PERM_TRANSFER;
    U32 next = PERM_NONE;

    perm1.initMasks(base, ownerp, everyone, groupp, next);

    base = PERM_ALL;
    ownerp = PERM_ITEM_UNRESTRICTED; //PERM_ITEM_UNRESTRICTED = PERM_MODIFY | PERM_COPY | PERM_TRANSFER;
    groupp = PERM_TRANSFER | PERM_COPY|PERM_MODIFY;
    everyone = PERM_TRANSFER;
    next = PERM_NONE;

    perm.init(creator,owner,lastOwner,group);
    perm.initMasks(base, ownerp, everyone, groupp, next);

    // restrict permissions by accumulation
    perm.accumulate(perm1);

    U32 fixedbase = PERM_TRANSFER | PERM_MOVE;
    U32 fixedowner = PERM_TRANSFER;
    U32 fixedgroup = PERM_TRANSFER;
    U32 fixedeveryone = PERM_TRANSFER;
    U32 fixednext = PERM_NONE;

    EXPECT_EQ(fixedbase, perm.getMaskBase()) << "accumulate failed ";
    EXPECT_EQ(fixedowner, perm.getMaskOwner()) << "accumulate failed ";
    EXPECT_EQ(fixedgroup, perm.getMaskGroup()) << "accumulate failed ";
    EXPECT_EQ(fixedeveryone, perm.getMaskEveryone()) << "accumulate failed ";
    EXPECT_EQ(fixednext, perm.getMaskNextOwner()) << "accumulate failed ";
}

TEST(LLPermissions, GetSafeOwner)
{
    LLPermissions perm;
    LLUUID creator("abf0d56b-82e5-47a2-a8ad-74741bb2c29e");
    LLUUID owner("68edcf47-ccd7-45b8-9f90-1649d7f12806");
    LLUUID lastOwner("5e47a0dc-97bf-44e0-8b40-de06718cee9d");
    LLUUID group("9c8eca51-53d5-42a7-bb58-cef070395db8");
    perm.init(creator,owner,lastOwner,group);
    EXPECT_EQ(owner,perm.getSafeOwner()) << "getSafeOwner:failed ";

    ///NULL Owner
    perm.init(creator,LLUUID::null,lastOwner,group);
    EXPECT_EQ(group, perm.getSafeOwner()) << "getSafeOwner:failed ";
}

TEST(LLPermissions, GetOwnership)
{
    LLPermissions perm1;
    LLUUID uuid;
    bool is_group_owned = false;
    EXPECT_TRUE(! perm1.getOwnership(uuid,is_group_owned)) << "1:getOwnership:failed ";

    LLPermissions perm;
    LLUUID creator("abf0d56b-82e5-47a2-a8ad-74741bb2c29e");
    LLUUID owner("68edcf47-ccd7-45b8-9f90-1649d7f12806");
    LLUUID lastOwner("5e47a0dc-97bf-44e0-8b40-de06718cee9d");
    LLUUID group("9c8eca51-53d5-42a7-bb58-cef070395db8");
    perm.init(creator,owner,lastOwner,group);
    perm.getOwnership(uuid,is_group_owned);
    EXPECT_TRUE(((uuid == owner) && (! is_group_owned))) << "2:getOwnership:failed ";

    perm.init(creator,LLUUID::null,lastOwner,group);
    perm.getOwnership(uuid,is_group_owned);
    EXPECT_TRUE(((uuid == group) && is_group_owned)) << "3:getOwnership:failed ";
}

TEST(LLPermissions, GetCRC32)
{
    LLPermissions perm,perm1;
    LLUUID creator("abf0d56b-82e5-47a2-a8ad-74741bb2c29e");
    LLUUID owner("68edcf47-ccd7-45b8-9f90-1649d7f12806");
    LLUUID lastOwner("5e47a0dc-97bf-44e0-8b40-de06718cee9d");
    LLUUID group("9c8eca51-53d5-42a7-bb58-cef070395db8");
    perm.init(creator,owner,lastOwner,group);
    perm1.init(creator,owner,lastOwner,group);
    EXPECT_EQ(perm.getCRC32(),perm1.getCRC32()) << "getCRC32:failed ";
}

TEST(LLPermissions, SetOwnerAndGroup)
{
    LLPermissions perm;
    LLUUID agent("abf0d56b-82e5-47a2-a8ad-74741bb2c29e");
    LLUUID owner("68edcf47-ccd7-45b8-9f90-1649d7f12806");
    LLUUID group("9c8eca51-53d5-42a7-bb58-cef070395db8");
    bool is_atomic = true;
    EXPECT_TRUE(perm.setOwnerAndGroup(agent,owner,group,is_atomic)) << "setOwnerAndGroup():failed ";

    LLUUID owner2("68edcf47-ccd7-45b8-9f90-1649d7f12807");
    LLUUID group2("9c8eca51-53d5-42a7-bb58-cef070395db9");

    // cant change - agent need to be current owner
    EXPECT_TRUE(! perm.setOwnerAndGroup(agent,owner2,group2,is_atomic)) << "setOwnerAndGroup():failed ";

    // should be able to change - agent and owner same as current owner
    EXPECT_TRUE(perm.setOwnerAndGroup(owner,owner,group2,is_atomic)) << "setOwnerAndGroup():failed ";
}

TEST(LLPermissions, DeedToGroup)
{
    LLPermissions perm;
    LLUUID agent;
    LLUUID group("9c8eca51-53d5-42a7-bb58-cef070395db8");
    EXPECT_TRUE(perm.deedToGroup(agent,group)) << "deedToGroup():failed ";
}

TEST(LLPermissions, SetBaseAndOwnerBits)
{
    LLPermissions perm;
    LLUUID agent;
    bool set = true;
    U32 bits = PERM_TRANSFER | PERM_MODIFY;
    EXPECT_TRUE(perm.setBaseBits(agent, set, bits)) << "setBaseBits():failed ";
    EXPECT_TRUE(perm.setOwnerBits(agent, set, bits)) << "setOwnerBits():failed ";

    LLUUID agent1("9c8eca51-53d5-42a7-bb58-cef070395db8");
    EXPECT_TRUE(! perm.setBaseBits(agent1, set, bits)) << "setBaseBits():failed ";
    EXPECT_TRUE(! perm.setOwnerBits(agent1, set, bits)) << "setOwnerBits():failed ";
}

TEST(LLPermissions, SetGroupEveryoneAndNextOwnerBits)
{
    LLPermissions perm;
    LLUUID agent;
    LLUUID group("9c8eca51-53d5-42a7-bb58-cef070395db8");
    bool set = true;
    U32 bits = 10;
    EXPECT_TRUE(perm.setGroupBits(agent,group, set, bits)) << "setGroupBits():failed ";
    EXPECT_TRUE(perm.setEveryoneBits(agent,group, set, bits)) << "setEveryoneBits():failed ";
    EXPECT_TRUE(perm.setNextOwnerBits(agent,group, set, bits)) << "setNextOwnerBits():failed ";

    LLUUID agent1("abf0d56b-82e5-47a2-a8ad-74741bb2c29e");
    EXPECT_TRUE(! perm.setGroupBits(agent1,group, set, bits)) << "setGroupBits():failed ";
    EXPECT_TRUE(! perm.setEveryoneBits(agent1,group, set, bits)) << "setEveryoneBits():failed ";
    EXPECT_TRUE(! perm.setNextOwnerBits(agent1,group, set, bits)) << "setNextOwnerBits():failed ";
}

TEST(LLPermissions, AllowOperationBy)
{
    LLPermissions perm;
    LLUUID agent;
    LLUUID group("9c8eca51-53d5-42a7-bb58-cef070395db8");
    U32 bits = 10;
    EXPECT_TRUE(perm.allowOperationBy(bits,agent,group)) << "allowOperationBy():failed ";

    LLUUID agent1("abf0d56b-82e5-47a2-a8ad-74741bb2c29e");
    LLUUID creator("abf0d56b-82e5-47a2-a8ad-74741bb2c29e");
    LLUUID owner("68edcf47-ccd7-45b8-9f90-1649d7f12806");
    LLUUID lastOwner("5e47a0dc-97bf-44e0-8b40-de06718cee9d");
    perm.init(creator,owner,lastOwner,group);
    EXPECT_TRUE(perm.allowOperationBy(bits,agent1,group)) << "allowOperationBy():failed ";
}

TEST(LLPermissions, AllowModifyBy)
{
    LLPermissions perm;
    LLUUID creator("abf0d56b-82e5-47a2-a8ad-74741bb2c29e");
    LLUUID owner;
    LLUUID lastOwner("5e47a0dc-97bf-44e0-8b40-de06718cee9d");
    LLUUID group("9c8eca51-53d5-42a7-bb58-cef070395db8");
    perm.init(creator,owner,lastOwner,group);
    LLUUID agent;
    EXPECT_TRUE(perm.allowModifyBy(agent)) << "1:allowModifyBy():failed ";
    EXPECT_TRUE(perm.allowModifyBy(agent,group)) << "2:allowModifyBy():failed ";

    LLUUID agent1("9c8eca51-53d5-42a7-bb58-cef070395db8");
    EXPECT_TRUE(perm.allowModifyBy(agent1)) << "3:allowModifyBy():failed ";
    EXPECT_TRUE(perm.allowModifyBy(agent1,group)) << "4:allowModifyBy():failed ";
}

TEST(LLPermissions, AllowCopyBy)
{
    LLPermissions perm;
    LLUUID creator("abf0d56b-82e5-47a2-a8ad-74741bb2c29e");
    LLUUID owner;
    LLUUID lastOwner("5e47a0dc-97bf-44e0-8b40-de06718cee9d");
    LLUUID group("9c8eca51-53d5-42a7-bb58-cef070395db8");
    perm.init(creator,owner,lastOwner,group);
    LLUUID agent;
    // (the first two checks call allowModifyBy(), as the tut original did)
    EXPECT_TRUE(perm.allowModifyBy(agent)) << "1:allowCopyBy():failed ";
    EXPECT_TRUE(perm.allowModifyBy(agent,group)) << "2:allowCopyBy():failed ";

    LLUUID agent1("9c8eca51-53d5-42a7-bb58-cef070395db8");
    EXPECT_TRUE(perm.allowCopyBy(agent1)) << "3:allowCopyBy():failed ";
    EXPECT_TRUE(perm.allowCopyBy(agent1,group)) << "4:allowCopyBy():failed ";
}

TEST(LLPermissions, AllowMoveBy)
{
    LLPermissions perm;
    LLUUID creator("abf0d56b-82e5-47a2-a8ad-74741bb2c29e");
    LLUUID owner;
    LLUUID lastOwner("5e47a0dc-97bf-44e0-8b40-de06718cee9d");
    LLUUID group("9c8eca51-53d5-42a7-bb58-cef070395db8");
    perm.init(creator,owner,lastOwner,group);
    LLUUID agent;
    EXPECT_TRUE(perm.allowMoveBy(agent)) << "1:allowMoveBy():failed ";
    EXPECT_TRUE(perm.allowMoveBy(agent,group)) << "2:allowMoveBy():failed ";

    LLUUID agent1("9c8eca51-53d5-42a7-bb58-cef070395db8");
    EXPECT_TRUE(perm.allowMoveBy(agent1)) << "3:allowMoveBy():failed ";
    EXPECT_TRUE(perm.allowMoveBy(agent1,group)) << "4:allowMoveBy():failed ";
}

TEST(LLPermissions, AllowTransferTo)
{
    LLPermissions perm;
    LLUUID creator("abf0d56b-82e5-47a2-a8ad-74741bb2c29e");
    LLUUID owner;
    LLUUID lastOwner("5e47a0dc-97bf-44e0-8b40-de06718cee9d");
    LLUUID group("9c8eca51-53d5-42a7-bb58-cef070395db8");
    LLUUID agent;
    EXPECT_TRUE(perm.allowTransferTo(agent)) << "1:allowMoveBy():failed ";

    perm.init(creator,owner,lastOwner,group);
    EXPECT_TRUE(perm.allowTransferTo(agent)) << "2:allowMoveBy():failed ";
}

TEST(LLPermissions, EqualityOperator)
{
    LLPermissions perm,perm1;
    EXPECT_EQ(perm, perm1) << "1:Operator==:failed ";

    LLUUID creator("abf0d56b-82e5-47a2-a8ad-74741bb2c29e");
    LLUUID owner("68edcf47-ccd7-45b8-9f90-1649d7f12806");
    LLUUID lastOwner("5e47a0dc-97bf-44e0-8b40-de06718cee9d");
    LLUUID group("9c8eca51-53d5-42a7-bb58-cef070395db8");
    perm.init(creator,owner,lastOwner,group);
    perm = perm1;
    EXPECT_EQ(perm, perm1) << "2:Operator==:failed ";
}

TEST(LLPermissions, InequalityOperator)
{
    LLPermissions perm,perm1;
    LLUUID creator("abf0d56b-82e5-47a2-a8ad-74741bb2c29e");
    LLUUID owner("68edcf47-ccd7-45b8-9f90-1649d7f12806");
    LLUUID lastOwner("5e47a0dc-97bf-44e0-8b40-de06718cee9d");
    LLUUID group("9c8eca51-53d5-42a7-bb58-cef070395db8");
    perm.init(creator,owner,lastOwner,group);
    EXPECT_NE(perm, perm1) << "2:Operator==:failed ";
}

TEST(LLPermissions, LegacyStreamRoundTrip)
{
    LLPermissions perm,perm1;
    LLUUID creator("abf0d56b-82e5-47a2-a8ad-74741bb2c29e");
    LLUUID owner("68edcf47-ccd7-45b8-9f90-1649d7f12806");
    LLUUID lastOwner("5e47a0dc-97bf-44e0-8b40-de06718cee9d");
    LLUUID group("9c8eca51-53d5-42a7-bb58-cef070395db8");
    perm.init(creator,owner,lastOwner,group);

    U32 base = PERM_TRANSFER | PERM_COPY;
    U32 ownerp = PERM_TRANSFER;
    U32 groupp = PERM_TRANSFER;
    U32 everyone = PERM_TRANSFER;
    U32 next = PERM_NONE;

    perm.initMasks(base, ownerp, everyone, groupp, next);

    std::ostringstream ostream;
    perm.exportLegacyStream(ostream);
    std::istringstream istream(ostream.str());
    perm1.importLegacyStream(istream);

    EXPECT_EQ(perm1, perm) << "exportStream()/importStream():failed to export and import the data ";
}

TEST(LLPermissions, StreamOutputOperator)
{
    LLPermissions perm,perm1;
    LLUUID creator("abf0d56b-82e5-47a2-a8ad-74741bb2c29e");
    LLUUID owner("68edcf47-ccd7-45b8-9f90-1649d7f12806");
    LLUUID lastOwner("5e47a0dc-97bf-44e0-8b40-de06718cee9d");
    LLUUID group("9c8eca51-53d5-42a7-bb58-cef070395db8");
    perm.init(creator,owner,lastOwner,group);
    std::ostringstream stream1, stream2;
    stream1 << perm;
    perm1.init(creator,owner,lastOwner,group);
    stream2 << perm1;
    EXPECT_EQ(stream1.str(), stream2.str()) << "1:operator << failed";
}

TEST(LLPermissions, LLSDRoundTrip)
{
    LLPermissions perm,perm1;
    LLUUID creator("abf0d56b-82e5-47a2-a8ad-74741bb2c29e");
    LLUUID owner("68edcf47-ccd7-45b8-9f90-1649d7f12806");
    LLUUID lastOwner("5e47a0dc-97bf-44e0-8b40-de06718cee9d");
    LLUUID group("9c8eca51-53d5-42a7-bb58-cef070395db8");
    perm.init(creator,owner,lastOwner,group);

    U32 base = PERM_TRANSFER | PERM_COPY;
    U32 ownerp = PERM_TRANSFER;
    U32 groupp = PERM_TRANSFER;
    U32 everyone = PERM_TRANSFER;
    U32 next = PERM_NONE;

    perm.initMasks(base, ownerp, everyone, groupp, next);

    LLSD sd = ll_create_sd_from_permissions(perm);
    perm1 = ll_permissions_from_sd(sd);
    EXPECT_EQ(perm, perm1) << "ll_permissions_from_sd() and ll_create_sd_from_permissions()functions failed";
}

TEST(LLPermissions, AggregatePermissions)
{
    LLAggregatePermissions AggrPermission;
    LLAggregatePermissions AggrPermission1;
    EXPECT_EQ(AggrPermission.getU8(), 0) << "getU8() function failed";
    EXPECT_TRUE(AggrPermission.isEmpty()) << "isEmpty() function failed";
    AggrPermission.getValue(PERM_TRANSFER);
    EXPECT_EQ(AggrPermission.getValue(PERM_TRANSFER), 0x00) << "getValue() function failed";

    AggrPermission.aggregate(PERM_ITEM_UNRESTRICTED);
    EXPECT_TRUE(! AggrPermission.isEmpty()) << "aggregate() function failed";

    AggrPermission1.aggregate(AggrPermission);
    EXPECT_TRUE(! AggrPermission1.isEmpty()) << "aggregate() function failed";

    std::ostringstream stream1;
    stream1 << AggrPermission;
    EXPECT_EQ(stream1.str(), "{PI_COPY=All, PI_MODIFY=All, PI_TRANSFER=All}") << "operator<< failed";
}
