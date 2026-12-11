/**
 * @file refcounted_test.cpp
 * @brief unit tests for the LLCoreInt::RefCounted class
 *
 * $LicenseInfo:firstyear=2012&license=viewerlgpl$
 * Second Life Viewer Source Code
 * Copyright (C) 2012, Linden Research, Inc.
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

#include "_refcounted.h"

using namespace LLCoreInt;

TEST(RefCounted, ConstructionWithImplicitCount)
{
    // create a new ref counted object with an implicit reference
    RefCounted * rc = new RefCounted(true);
    EXPECT_EQ(rc->getRefCount(), 1);

    // release the implicit reference, causing the object to be released
    rc->release();
}

TEST(RefCounted, ConstructionWithoutImplicitCount)
{
    // create a new ref counted object with an implicit reference
    RefCounted * rc = new RefCounted(false);
    EXPECT_EQ(rc->getRefCount(), 0);

    // add a reference
    rc->addRef();
    EXPECT_EQ(rc->getRefCount(), 1);

    // release the implicit reference, causing the object to be released
    rc->release();
}

TEST(RefCounted, AddRefAndRelease)
{
    RefCounted * rc = new RefCounted(false);

    for (int i = 0; i < 1024; ++i)
    {
        rc->addRef();
    }

    EXPECT_EQ(rc->getRefCount(), 1024);

    for (int i = 0; i < 1024; ++i)
    {
        rc->release();
    }
}

TEST(RefCounted, IsLastRefCheck)
{
    RefCounted * rc = new RefCounted(true);

    // with only one reference, isLastRef should be true
    EXPECT_TRUE(rc->isLastRef());

    // release it to clean up memory
    rc->release();
}

TEST(RefCounted, NoRefCheck)
{
    RefCounted * rc = new RefCounted(false);

    // set the noRef
    rc->noRef();

    // with only one reference, isLastRef should be true
    EXPECT_EQ(rc->getRefCount(), RefCounted::NOT_REF_COUNTED);
}
