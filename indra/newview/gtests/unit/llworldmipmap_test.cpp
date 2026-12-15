/**
 * @file llworldmipmap_test.cpp
 * @brief Unit tests of LLWorldMipmap (llworldmipmap.cpp).
 *
 * $LicenseInfo:firstyear=2006&license=viewerlgpl$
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

// Loading a tile needs a real texture, which needs the renderer, so these
// tests cover the mipmap's coordinate maths and its behaviour while empty:
// every texture function fails the test if it's called (see
// gtests/stubs/llviewertexture_stub.cpp).

#include "linden_common.h"

#include "llgtest.h"
#include "newview_stub.h"

// llworldmipmap.h uses LLPointer without including it (the viewer gets it
// from its precompiled header).
#include "llpointer.h"
#include "llworldmipmap.h"

#include "llviewercontrol.h"
#include "llviewertexture.h"

// LLControlGroup is in llxml, but gSavedSettings is the viewer's
// (llviewercontrol.cpp).  The mipmap only reads it to load a tile.
LLControlGroup::LLControlGroup(const std::string& name) : LLInstanceTracker<LLControlGroup, std::string>(name) {}
LLControlGroup::~LLControlGroup() {}
std::string LLControlGroup::getString(std::string_view)
{
    LL_UNIT_STUB("llcontrol", "LLControlGroup::getString()");
    return {};
}
LLControlGroup gSavedSettings("test_settings");

namespace
{

class LLWorldMipmapTest : public ::testing::Test
{
protected:
    LLWorldMipmap mMipmap;
};

} // namespace

// scaleToLevel() maps a region's size on screen (pixels) to a mipmap level:
// a region drawn at the size of a tile, or bigger, is level 1; a vanishingly
// small one is the coarsest level.
TEST_F(LLWorldMipmapTest, ScaleToLevel)
{
    EXPECT_EQ(LLWorldMipmap::scaleToLevel(0.f), LLWorldMipmap::MAP_LEVELS);
    EXPECT_EQ(LLWorldMipmap::scaleToLevel(F32(LLWorldMipmap::MAP_TILE_SIZE)), 1);
    EXPECT_EQ(LLWorldMipmap::scaleToLevel(10.f * LLWorldMipmap::MAP_TILE_SIZE), 1);
    // Each halving of the scale is one level coarser.
    EXPECT_EQ(LLWorldMipmap::scaleToLevel(REGION_WIDTH_METERS / 2.f), 2);
    EXPECT_EQ(LLWorldMipmap::scaleToLevel(REGION_WIDTH_METERS / 4.f), 3);
    // Never coarser than the coarsest level.
    EXPECT_EQ(LLWorldMipmap::scaleToLevel(0.001f), LLWorldMipmap::MAP_LEVELS);
}

// globalToMipmap() gives the grid coordinates of the tile holding a global
// position: at level n, tiles are 2^(n-1) regions wide.
TEST_F(LLWorldMipmapTest, GlobalToMipmap)
{
    struct Case
    {
        F64 x, y;
        S32 level;
        U32 grid_x, grid_y;
    };
    const F64 R = REGION_WIDTH_METERS;
    for (const Case& c : { Case{ 1000 * R, 1000 * R, 1, 1000, 1000 },
                           Case{ 0, 0, LLWorldMipmap::MAP_LEVELS, 0, 0 },
                           // Anywhere within the region gives that region.
                           Case{ 1000 * R + R / 2, 1001 * R + R - 1, 1, 1000, 1001 },
                           // Coarser levels round down to their tile size.
                           Case{ 1001 * R, 1003 * R, 2, 1000, 1002 },
                           Case{ 1007 * R, 1009 * R, 4, 1000, 1008 } })
    {
        U32 grid_x = 0, grid_y = 0;
        LLWorldMipmap::globalToMipmap(c.x, c.y, c.level, &grid_x, &grid_y);
        EXPECT_EQ(grid_x, c.grid_x) << "(" << c.x << ", " << c.y << ") at level " << c.level;
        EXPECT_EQ(grid_y, c.grid_y) << "(" << c.x << ", " << c.y << ") at level " << c.level;
    }
}

// Without loading, a tile that isn't there is null (and nothing is fetched).
TEST_F(LLWorldMipmapTest, MissingTileWithoutLoading)
{
    for (S32 level = 1; level <= LLWorldMipmap::MAP_LEVELS; ++level)
    {
        EXPECT_TRUE(mMipmap.getObjectsTile(1000, 1000, level, false).isNull()) << "level " << level;
    }
}

// With no tiles, these have nothing to do.
TEST_F(LLWorldMipmapTest, EmptyMipmapHasNothingToBoostOrReset)
{
    mMipmap.equalizeBoostLevels();
    mMipmap.dropBoostLevels();
    mMipmap.reset();
}
