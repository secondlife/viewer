/**
 * @file llprimitive_test.cpp
 * @brief Unit tests of LLPrimitive (llprimitive.cpp).
 *
 * $LicenseInfo:firstyear=2001&license=viewerlgpl$
 * Second Life Viewer Source Code
 * Copyright (C) 2010-2026, Linden Research, Inc.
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

#include "llprimitive.h"

#include <memory>

TEST(LLPrimitiveTest, PCodeStartsAtZero)
{
    LLPrimitive primitive;
    EXPECT_EQ(primitive.getPCode(), 0);
}

TEST(LLPrimitiveTest, SetPCode)
{
    LLPrimitive primitive;
    primitive.setPCode(1);
    EXPECT_EQ(primitive.getPCode(), 1);
}

TEST(LLPrimitiveTest, InitPrimitiveSetsPCode)
{
    LLPrimitive primitive;
    primitive.init_primitive(1);
    EXPECT_EQ(primitive.getPCode(), 1);
}

TEST(LLPrimitiveTest, CreatePrimitive)
{
    std::unique_ptr<LLPrimitive> primitive(LLPrimitive::createPrimitive(1));
    ASSERT_NE(primitive, nullptr);
    EXPECT_EQ(primitive->getPCode(), 1);
}

// A primitive has no volume until one is set.
TEST(LLPrimitiveTest, NoVolumeToStart)
{
    LLPrimitive primitive;
    EXPECT_EQ(primitive.getVolume(), nullptr);
    EXPECT_FALSE(primitive.isChanged(LLXform::GEOMETRY));
}
