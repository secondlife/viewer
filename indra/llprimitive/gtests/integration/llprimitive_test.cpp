/**
 * @file llprimitive_test.cpp
 * @brief Integration tests of LLPrimitive with the rest of llprimitive.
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

// Setting a primitive's volume sizes its texture list (llprimtexturelist.cpp)
// to the volume's faces, so these run against the real llprimitive.

#include "linden_common.h"

#include "llgtest.h"

#include "llprimitive.h"
#include "llvolume.h"
#include "llvolumemgr.h"

namespace
{

// Makes a new volume whenever the parameters or detail change, rather than
// sharing volumes between primitives.
class TestVolumeMgr : public LLVolumeMgr
{
public:
    LLVolume* refVolume(const LLVolumeParams& volume_params, const S32 detail) override
    {
        if (mVolume.isNull() || volume_params != mParams || detail != mDetail)
        {
            mVolume = new LLVolume(volume_params, LLVolumeLODGroup::getVolumeScaleFromDetail(detail), false, false);
            mParams = volume_params;
            mDetail = detail;
        }
        return mVolume;
    }

    void unrefVolume(LLVolume* volumep) override
    {
        if (mVolume == volumep)
        {
            mVolume = nullptr;
        }
    }

private:
    LLPointer<LLVolume> mVolume;
    LLVolumeParams      mParams;
    S32                 mDetail{ 0 };
};

// Whether setVolume() is asked for a unique volume.
class LLPrimitiveSetVolumeTest : public ::testing::TestWithParam<bool>
{
protected:
    void SetUp() override { LLPrimitive::setVolumeManager(new TestVolumeMgr); }
    void TearDown() override { LLPrimitive::cleanupVolumeManager(); }
};

} // namespace

TEST_P(LLPrimitiveSetVolumeTest, SetVolume)
{
    const bool unique = GetParam();
    LLPrimitive primitive;
    LLVolumeParams params;

    EXPECT_EQ(primitive.getVolume(), nullptr);
    EXPECT_EQ(primitive.getNumTEs(), 0) << "no texture entries without a volume";
    EXPECT_FALSE(primitive.isChanged(LLXform::GEOMETRY));

    ASSERT_TRUE(primitive.setVolume(params, 0, unique));
    LLVolume* volume = primitive.getVolume();
    ASSERT_NE(volume, nullptr);
    EXPECT_EQ(volume->getNumFaces(), 6);
    EXPECT_EQ(primitive.getNumTEs(), volume->getNumFaces()) << "a texture entry for each face";
    EXPECT_TRUE(primitive.isChanged(LLXform::GEOMETRY));

    // The same parameters don't change the volume...
    EXPECT_FALSE(primitive.setVolume(params, 0, unique));
    EXPECT_EQ(primitive.getVolume(), volume);

    // ...different ones do.
    params.setRevolutions(4);
    EXPECT_TRUE(primitive.setVolume(params, 0, unique));
    EXPECT_NE(primitive.getVolume(), volume);
}

INSTANTIATE_TEST_SUITE_P(, LLPrimitiveSetVolumeTest, ::testing::Values(true, false),
                         [](const ::testing::TestParamInfo<bool>& info) { return info.param ? "Unique" : "Shared"; });
