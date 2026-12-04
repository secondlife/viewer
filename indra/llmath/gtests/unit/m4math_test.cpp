/**
 * @file m4math_test.cpp
 * @brief Unit tests for LLMatrix4 (m4math.cpp).
 *
 * $LicenseInfo:firstyear=2026&license=viewerlgpl$
 * Second Life Viewer Source Code
 * Copyright (C) 2026, Linden Research, Inc.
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

#include "m4math.h"
#include "v4math.h"

// test case for LLMatrix4::initRows() fn.
TEST(LLMatrix4, InitRows)
{
    LLMatrix4 llmat;
    LLVector4 vector1(2.0f, 1.0f, 3.0f, 6.0f);
    LLVector4 vector2(5.0f, 6.0f, 0.0f, 1.0f);
    LLVector4 vector3(2.0f, 1.0f, 2.0f, 9.0f);
    LLVector4 vector4(3.0f, 8.0f, 1.0f, 5.0f);

    llmat.initRows(vector1, vector2, vector3, vector4);
    EXPECT_TRUE(2.0f == llmat.mMatrix[0][0] &&
                1.0f == llmat.mMatrix[0][1] &&
                3.0f == llmat.mMatrix[0][2] &&
                6.0f == llmat.mMatrix[0][3] &&
                5.0f == llmat.mMatrix[1][0] &&
                6.0f == llmat.mMatrix[1][1] &&
                0.0f == llmat.mMatrix[1][2] &&
                1.0f == llmat.mMatrix[1][3] &&
                2.0f == llmat.mMatrix[2][0] &&
                1.0f == llmat.mMatrix[2][1] &&
                2.0f == llmat.mMatrix[2][2] &&
                9.0f == llmat.mMatrix[2][3] &&
                3.0f == llmat.mMatrix[3][0] &&
                8.0f == llmat.mMatrix[3][1] &&
                1.0f == llmat.mMatrix[3][2] &&
                5.0f == llmat.mMatrix[3][3]) << "LLMatrix4::initRows fn failed.";
}
