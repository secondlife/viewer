/**
 * @file lluserrelations_test.cpp
 * @author Phoenix
 * @date 2006-10-12
 * @brief Unit tests for the LLRelationship class.
 *
 * $LicenseInfo:firstyear=2006&license=viewerlgpl$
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

#include "lluserrelations.h"

class LLRelationshipTest : public ::testing::Test
{
protected:
    LLRelationship mRelationship;
};

TEST_F(LLRelationshipTest, DefaultConstruction)
{
    // Test the default construction
    EXPECT_TRUE(
        !mRelationship.isRightGrantedTo(
            LLRelationship::GRANT_ONLINE_STATUS)) << "No granted rights to";
    EXPECT_TRUE(
        !mRelationship.isRightGrantedFrom(
            LLRelationship::GRANT_ONLINE_STATUS)) << "No granted rights from";
    EXPECT_TRUE(!mRelationship.isOnline()) << "No online status";
}

TEST_F(LLRelationshipTest, GrantRights)
{
    // Test some granting
    mRelationship.grantRights(
        LLRelationship::GRANT_ONLINE_STATUS,
        LLRelationship::GRANT_MODIFY_OBJECTS);
    EXPECT_TRUE(
        mRelationship.isRightGrantedTo(
            LLRelationship::GRANT_ONLINE_STATUS)) << "Granted rights to has online";
    EXPECT_TRUE(
        !mRelationship.isRightGrantedFrom(
            LLRelationship::GRANT_ONLINE_STATUS)) << "Granted rights from does not have online";
    EXPECT_TRUE(
        !mRelationship.isRightGrantedTo(
            LLRelationship::GRANT_MODIFY_OBJECTS)) << "Granted rights to does not have modify";
    EXPECT_TRUE(
        mRelationship.isRightGrantedFrom(
            LLRelationship::GRANT_MODIFY_OBJECTS)) << "Granted rights from has modify";
}

TEST_F(LLRelationshipTest, RevokeRights)
{
    // Test revoking
    mRelationship.grantRights(
        LLRelationship::GRANT_ONLINE_STATUS
        | LLRelationship::GRANT_MAP_LOCATION,
        LLRelationship::GRANT_ONLINE_STATUS);
    EXPECT_TRUE(
        mRelationship.isRightGrantedTo(
            LLRelationship::GRANT_ONLINE_STATUS
            | LLRelationship::GRANT_MAP_LOCATION)) << "Granted rights to has online and map";
    EXPECT_TRUE(
        mRelationship.isRightGrantedFrom(
            LLRelationship::GRANT_ONLINE_STATUS)) << "Granted rights from has online";

    mRelationship.revokeRights(
        LLRelationship::GRANT_MAP_LOCATION,
        LLRelationship::GRANT_NONE);
    EXPECT_TRUE(
        !mRelationship.isRightGrantedTo(
            LLRelationship::GRANT_ONLINE_STATUS
            | LLRelationship::GRANT_MAP_LOCATION)) << "Granted rights revoked map";
    EXPECT_TRUE(
        mRelationship.isRightGrantedTo(
            LLRelationship::GRANT_ONLINE_STATUS)) << "Granted rights revoked still has online";

    mRelationship.grantRights(
        LLRelationship::GRANT_NONE,
        LLRelationship::GRANT_MODIFY_OBJECTS);
    EXPECT_TRUE(
        mRelationship.isRightGrantedFrom(
            LLRelationship::GRANT_ONLINE_STATUS)) << "Granted rights from still has online";
    EXPECT_TRUE(
        mRelationship.isRightGrantedFrom(
            LLRelationship::GRANT_ONLINE_STATUS
            | LLRelationship::GRANT_MODIFY_OBJECTS)) << "Granted rights from has full grant";
    mRelationship.revokeRights(
        LLRelationship::GRANT_NONE,
        LLRelationship::GRANT_MODIFY_OBJECTS);
    EXPECT_TRUE(
        mRelationship.isRightGrantedFrom(
            LLRelationship::GRANT_ONLINE_STATUS)) << "Granted rights from still has online";
    EXPECT_TRUE(
        !mRelationship.isRightGrantedFrom(
            LLRelationship::GRANT_MODIFY_OBJECTS)) << "Granted rights from no longer modify";
}

TEST_F(LLRelationshipTest, OnlineStatus)
{
    EXPECT_TRUE(!mRelationship.isOnline()) << "No online status";
    mRelationship.online(true);
    EXPECT_TRUE(mRelationship.isOnline()) << "Online status";
    mRelationship.online(false);
    EXPECT_TRUE(!mRelationship.isOnline()) << "No online status";
}
