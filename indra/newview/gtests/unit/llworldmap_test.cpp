/**
 * @file llworldmap_test.cpp
 * @brief Unit tests of LLItemInfo, LLSimInfo and LLWorldMap (llworldmap.cpp).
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

// LLWorldMap's world mipmap (llworldmipmap.cpp) and the map messages it
// sends (llworldmapmessage.cpp) are replaced here by doubles that record
// what the map asks of them.  Textures need the renderer, so the tests
// never give a region an image: every texture function fails the test if
// it's called (see gtests/stubs/llviewertexture_stub.cpp).

#include "linden_common.h"

#include "llgtest.h"
#include "newview_stub.h"

// llworldmipmap.h, included by llworldmap.h, uses LLPointer without
// including it (the viewer gets it from its precompiled header).
#include "llpointer.h"
#include "llworldmap.h"

#include "lltrans.h"
#include "lluistring.h"
#include "llviewercontrol.h"
#include "llviewertexture.h"
#include "llworldmapmessage.h"

#include <string>
#include <vector>

/*-------------------------- LLWorldMapMessage double ----------------------*/

namespace
{

struct MapBlockRequest
{
    U16 min_x, min_y, max_x, max_y;
};

struct ItemRequest
{
    U32 type;
    U64 handle;
};

std::vector<MapBlockRequest> sMapBlockRequests;
std::vector<ItemRequest>     sItemRequests;

} // namespace

LLWorldMapMessage::LLWorldMapMessage() {}
LLWorldMapMessage::~LLWorldMapMessage() {}

void LLWorldMapMessage::sendItemRequest(U32 type, U64 handle)
{
    sItemRequests.push_back({ type, handle });
}

void LLWorldMapMessage::sendMapBlockRequest(U16 min_x, U16 min_y, U16 max_x, U16 max_y, bool)
{
    sMapBlockRequests.push_back({ min_x, min_y, max_x, max_y });
}

/*---------------------------- LLWorldMipmap double ------------------------*/

namespace
{

struct MipmapCalls
{
    int reset{ 0 };
    int drop_boost_levels{ 0 };
    int equalize_boost_levels{ 0 };
    int get_objects_tile{ 0 };
    U32 tile_x{ 0 }, tile_y{ 0 };
    S32 tile_level{ 0 };
    bool tile_load{ false };
};

MipmapCalls sMipmap;

} // namespace

LLWorldMipmap::LLWorldMipmap() {}
LLWorldMipmap::~LLWorldMipmap() {}
void LLWorldMipmap::reset() { ++sMipmap.reset; }
void LLWorldMipmap::dropBoostLevels() { ++sMipmap.drop_boost_levels; }
void LLWorldMipmap::equalizeBoostLevels() { ++sMipmap.equalize_boost_levels; }

LLPointer<LLViewerFetchedTexture> LLWorldMipmap::getObjectsTile(U32 grid_x, U32 grid_y, S32 level, bool load)
{
    ++sMipmap.get_objects_tile;
    sMipmap.tile_x     = grid_x;
    sMipmap.tile_y     = grid_y;
    sMipmap.tile_level = level;
    sMipmap.tile_load  = load;
    return nullptr;
}

/*------------------------- the rest of the viewer -------------------------*/

// Inserting land for sale formats its tooltip with these.  The strings
// aren't loaded, and LLUIString's formatting (llui) is replaced, so the
// tooltip itself isn't checked.
std::string LLTrans::getString(std::string_view, const LLStringUtil::format_map_t&, bool) { return "test_trans"; }
void LLUIString::updateResult() const {}
void LLUIString::setArg(const std::string&, const std::string&) {}
void LLUIString::assign(const std::string&) {}

// LLControlGroup is in llxml, but gSavedSettings is the viewer's
// (llviewercontrol.cpp).  Inserting an event reads "Use24HourClock".
LLControlGroup::LLControlGroup(const std::string& name) : LLInstanceTracker<LLControlGroup, std::string>(name) {}
LLControlGroup::~LLControlGroup() {}
bool LLControlGroup::getBOOL(std::string_view) { return true; }
LLControlGroup gSavedSettings("test_settings");

namespace
{

const F32         X_WORLD = 1000.0f * REGION_WIDTH_METERS;
const F32         Y_WORLD = 2000.0f * REGION_WIDTH_METERS;
const F32         Z_WORLD = 240.0f;
const F32         R       = REGION_WIDTH_METERS;
const std::string ITEM_NAME = "Item Foo";
const std::string SIM_NAME  = "Sim Foo";

const U64 SIM_HANDLE = to_region_handle_global(X_WORLD, Y_WORLD);

} // namespace

/*-------------------------------- LLItemInfo -------------------------------*/

TEST(LLItemInfoTest, Accessors)
{
    const LLUUID id = LLUUID::generateNewID();
    LLItemInfo   item(X_WORLD, Y_WORLD, ITEM_NAME, id);

    EXPECT_EQ(item.getName(), ITEM_NAME);
    EXPECT_TRUE(item.isName(ITEM_NAME));
    EXPECT_FALSE(item.isName("Other"));
    EXPECT_EQ(item.getUUID(), id);
    EXPECT_EQ(item.getRegionHandle(), SIM_HANDLE);

    item.setCount(10);
    EXPECT_EQ(item.getCount(), 10);

    item.setTooltip("Tooltip Foo");
    EXPECT_EQ(item.getToolTip(), "Tooltip Foo");

    item.setElevation(Z_WORLD);
    EXPECT_EQ(item.getGlobalPosition(), LLVector3d(X_WORLD, Y_WORLD, Z_WORLD));
}

/*-------------------------------- LLSimInfo --------------------------------*/

namespace
{

class LLSimInfoTest : public ::testing::Test
{
protected:
    void SetUp() override { sItemRequests.clear(); }

    LLSimInfo  mSim{ SIM_HANDLE };
    LLItemInfo mItem{ X_WORLD, Y_WORLD, ITEM_NAME, LLUUID::null };
};

} // namespace

TEST_F(LLSimInfoTest, Accessors)
{
    std::string name = SIM_NAME;
    mSim.setName(name);
    EXPECT_EQ(mSim.getName(), SIM_NAME);
    EXPECT_TRUE(mSim.isName(SIM_NAME));

    const LLVector3d origin(X_WORLD, Y_WORLD, 0.0);
    EXPECT_EQ(mSim.getGlobalOrigin(), origin);
    EXPECT_EQ(mSim.getGlobalPos(LLVector3()), origin);
    EXPECT_EQ(mSim.getGlobalPos(LLVector3(1.f, 2.f, 3.f)), origin + LLVector3d(1.0, 2.0, 3.0));

    mSim.setAccess(SIM_ACCESS_PG);
    EXPECT_TRUE(mSim.isPG());
    EXPECT_FALSE(mSim.isDown());
    mSim.setAccess(SIM_ACCESS_DOWN);
    EXPECT_TRUE(mSim.isDown());
    EXPECT_FALSE(mSim.isPG());
    // (The access and flags strings come from LLTrans, so aren't tested.)
}

// With no image id there's nothing to fetch, and so no image.
TEST_F(LLSimInfoTest, NoLandForSaleImage)
{
    mSim.setLandForSaleImage(LLUUID::null);
    EXPECT_TRUE(mSim.getLandForSaleImage().isNull());
    // With no image, these have nothing to do.
    mSim.clearImage();
    mSim.dropImagePriority();
}

// The first agent count update asks for the region's agent locations;
// another straight after doesn't.
TEST_F(LLSimInfoTest, UpdateAgentCount)
{
    EXPECT_EQ(mSim.getAgentCount(), 0);

    mSim.updateAgentCount(0.0);
    ASSERT_EQ(sItemRequests.size(), 1u);
    EXPECT_EQ(sItemRequests[0].type, U32(MAP_ITEM_AGENT_LOCATIONS));
    EXPECT_EQ(sItemRequests[0].handle, SIM_HANDLE);

    mSim.updateAgentCount(0.0);
    EXPECT_EQ(sItemRequests.size(), 1u) << "asked again too soon";
}

// The agent count adds up the counts of the agent locations.  Locations
// are named by the reply they came in: a location from a new reply drops
// those from the reply before.
TEST_F(LLSimInfoTest, AgentCountSumsTheLatestLocations)
{
    LLItemInfo here(X_WORLD, Y_WORLD, "reply 1", LLUUID::null);
    here.setCount(3);
    LLItemInfo there(X_WORLD + 10, Y_WORLD + 10, "reply 1", LLUUID::null);
    there.setCount(4);
    mSim.insertAgentLocation(here);
    mSim.insertAgentLocation(there);
    EXPECT_EQ(mSim.getAgentCount(), 7);

    LLItemInfo later(X_WORLD + 20, Y_WORLD + 20, "reply 2", LLUUID::null);
    later.setCount(2);
    mSim.insertAgentLocation(later);
    EXPECT_EQ(mSim.getAgentLocation().size(), 1u) << "the older reply's locations weren't dropped";
    EXPECT_EQ(mSim.getAgentCount(), 2);
}

// clearItems() empties every list but the agent locations, which are kept
// on purpose (they're refreshed separately).
TEST_F(LLSimInfoTest, ClearItemsKeepsAgentLocations)
{
    struct List
    {
        const char*                       name;
        void (LLSimInfo::*insert)(const LLItemInfo&);
        const LLSimInfo::item_info_list_t& (LLSimInfo::*get)() const;
    };
    const List lists[] = {
        { "telehub", &LLSimInfo::insertTeleHub, &LLSimInfo::getTeleHub },
        { "infohub", &LLSimInfo::insertInfoHub, &LLSimInfo::getInfoHub },
        { "PG event", &LLSimInfo::insertPGEvent, &LLSimInfo::getPGEvent },
        { "mature event", &LLSimInfo::insertMatureEvent, &LLSimInfo::getMatureEvent },
        { "adult event", &LLSimInfo::insertAdultEvent, &LLSimInfo::getAdultEvent },
        { "land for sale", &LLSimInfo::insertLandForSale, &LLSimInfo::getLandForSale },
        { "adult land for sale", &LLSimInfo::insertLandForSaleAdult, &LLSimInfo::getLandForSaleAdult },
    };

    mSim.clearItems();
    for (const List& list : lists)
    {
        EXPECT_TRUE((mSim.*list.get)().empty()) << list.name << " at start";
        (mSim.*list.insert)(mItem);
        EXPECT_EQ((mSim.*list.get)().size(), 1u) << list.name << " after inserting";
    }
    EXPECT_TRUE(mSim.getAgentLocation().empty());
    mSim.insertAgentLocation(mItem);
    EXPECT_EQ(mSim.getAgentLocation().size(), 1u);

    mSim.clearItems();
    for (const List& list : lists)
    {
        EXPECT_TRUE((mSim.*list.get)().empty()) << list.name << " after clearing";
    }
    EXPECT_EQ(mSim.getAgentLocation().size(), 1u) << "agent locations are kept";
}

/*-------------------------------- LLWorldMap -------------------------------*/

namespace
{

// LLWorldMap is a singleton, so each test starts from a reset map with no
// tracking.
class LLWorldMapTest : public ::testing::Test
{
protected:
    void SetUp() override
    {
        mWorld.reset();
        mWorld.cancelTracking();
        sMapBlockRequests.clear();
        sItemRequests.clear();
        sMipmap = MipmapCalls();
    }

    void TearDown() override { mWorld.reset(); }

    bool insertRegion(F32 x, F32 y, std::string name = SIM_NAME)
    {
        LLUUID id;
        return mWorld.insertRegion(U32(x), U32(y), name, id, SIM_ACCESS_PG, REGION_FLAGS_SANDBOX);
    }

    bool insertItem(F32 x, F32 y, U32 type, S32 extra = 0, S32 extra2 = 0)
    {
        std::string name = ITEM_NAME;
        LLUUID      id;
        return mWorld.insertItem(U32(x), U32(y), name, id, type, extra, extra2);
    }

    LLWorldMap& mWorld{ *LLWorldMap::getInstance() };
};

} // namespace

// reset() empties the region map and the mipmap.
TEST_F(LLWorldMapTest, ResetEmptiesTheMap)
{
    ASSERT_TRUE(insertRegion(X_WORLD, Y_WORLD));
    ASSERT_EQ(mWorld.getRegionMap().size(), 1u);
    sMipmap = MipmapCalls();

    mWorld.reset();
    EXPECT_TRUE(mWorld.getRegionMap().empty());
    EXPECT_EQ(sMipmap.reset, 1);
}

// The image calls go to the mipmap.
TEST_F(LLWorldMapTest, ImageCallsGoToTheMipmap)
{
    mWorld.clearImageRefs();
    EXPECT_EQ(sMipmap.reset, 1);
    mWorld.dropImagePriorities();
    EXPECT_EQ(sMipmap.drop_boost_levels, 1);
    mWorld.equalizeBoostLevels();
    EXPECT_EQ(sMipmap.equalize_boost_levels, 1);

    U32 grid_x = U32(X_WORLD / R);
    U32 grid_y = U32(Y_WORLD / R);
    EXPECT_TRUE(mWorld.getObjectsTile(grid_x, grid_y, 1).isNull());
    EXPECT_EQ(sMipmap.get_objects_tile, 1);
    EXPECT_EQ(sMipmap.tile_x, grid_x);
    EXPECT_EQ(sMipmap.tile_y, grid_y);
    EXPECT_EQ(sMipmap.tile_level, 1);
    EXPECT_TRUE(sMipmap.tile_load) << "tiles load by default";
}

// Reloading the items asks for every kind of item the map shows.
TEST_F(LLWorldMapTest, ReloadItemsRequestsEveryKind)
{
    mWorld.reloadItems(true);
    std::vector<U32> types;
    for (const ItemRequest& request : sItemRequests)
    {
        types.push_back(request.type);
    }
    EXPECT_THAT(types, ::testing::UnorderedElementsAre(MAP_ITEM_TELEHUB, MAP_ITEM_PG_EVENT, MAP_ITEM_MATURE_EVENT,
                                                       MAP_ITEM_ADULT_EVENT, MAP_ITEM_LAND_FOR_SALE,
                                                       MAP_ITEM_LAND_FOR_SALE_ADULT));
}

TEST_F(LLWorldMapTest, RegionsAndItems)
{
    EXPECT_TRUE(mWorld.getRegionMap().empty());

    ASSERT_TRUE(insertRegion(X_WORLD, Y_WORLD));
    EXPECT_EQ(mWorld.getRegionMap().size(), 1u);

    // An item in that region doesn't add a region...
    EXPECT_TRUE(insertItem(X_WORLD + R / 2, Y_WORLD + R / 2, MAP_ITEM_LAND_FOR_SALE));
    EXPECT_EQ(mWorld.getRegionMap().size(), 1u);
    // ...and goes in its list.
    LLSimInfo* sim = mWorld.simInfoFromHandle(SIM_HANDLE);
    ASSERT_NE(sim, nullptr);
    EXPECT_EQ(sim->getLandForSale().size(), 1u);

    // An item elsewhere adds that region.
    EXPECT_TRUE(insertItem(X_WORLD + R * 2, Y_WORLD + R * 2, MAP_ITEM_LAND_FOR_SALE));
    EXPECT_EQ(mWorld.getRegionMap().size(), 2u);

    // Finding regions.
    EXPECT_NE(mWorld.simInfoFromPosGlobal(LLVector3d(X_WORLD + R * 2.5, Y_WORLD + R * 2.5, 0.0)), nullptr);
    EXPECT_EQ(mWorld.simInfoFromPosGlobal(LLVector3d(X_WORLD + R * 4.5, Y_WORLD + R * 4.5, 0.0)), nullptr);
    EXPECT_EQ(mWorld.simInfoFromName(SIM_NAME), sim);
    EXPECT_EQ(mWorld.simInfoFromName("No Such Sim"), nullptr);

    std::string name;
    EXPECT_TRUE(mWorld.simNameFromPosGlobal(LLVector3d(X_WORLD + R / 2, Y_WORLD + R / 2, 0.0), name));
    EXPECT_EQ(name, SIM_NAME);

    mWorld.reset();
    EXPECT_TRUE(mWorld.getRegionMap().empty());
}

// A region that doesn't exist (access 255) isn't inserted.
TEST_F(LLWorldMapTest, NonexistentRegionIsntInserted)
{
    std::string name = SIM_NAME;
    LLUUID      id;
    mWorld.insertRegion(U32(X_WORLD), U32(Y_WORLD), name, id, 255, 0);
    EXPECT_EQ(mWorld.simInfoFromName(SIM_NAME), nullptr);
}

// Agent locations are only kept when there are agents there.
TEST_F(LLWorldMapTest, AgentLocations)
{
    ASSERT_TRUE(insertRegion(X_WORLD, Y_WORLD));
    insertItem(X_WORLD + 10, Y_WORLD + 10, MAP_ITEM_AGENT_LOCATIONS, 0);
    LLSimInfo* sim = mWorld.simInfoFromHandle(SIM_HANDLE);
    ASSERT_NE(sim, nullptr);
    EXPECT_TRUE(sim->getAgentLocation().empty());

    insertItem(X_WORLD + 20, Y_WORLD + 20, MAP_ITEM_AGENT_LOCATIONS, 5);
    EXPECT_EQ(sim->getAgentCount(), 5);
}

TEST_F(LLWorldMapTest, Tracking)
{
    const LLVector3d pos(X_WORLD + R / 2, Y_WORLD + R / 2, Z_WORLD);

    EXPECT_FALSE(mWorld.isTracking());
    EXPECT_FALSE(mWorld.isTrackingInRectangle(X_WORLD, Y_WORLD, X_WORLD + R, Y_WORLD + R)) << "not tracking";

    mWorld.setTracking(pos);
    EXPECT_TRUE(mWorld.isTracking());
    EXPECT_FALSE(mWorld.isTrackingValidLocation()) << "not known to be valid yet";
    EXPECT_EQ(mWorld.getTrackedPositionGlobal(), pos);

    mWorld.setTrackingDoubleClick();
    EXPECT_TRUE(mWorld.isTrackingDoubleClick());
    mWorld.setTrackingCommit();
    EXPECT_TRUE(mWorld.isTrackingCommit());

    EXPECT_TRUE(mWorld.isTrackingInRectangle(X_WORLD, Y_WORLD, X_WORLD + R, Y_WORLD + R));
    EXPECT_FALSE(mWorld.isTrackingInRectangle(X_WORLD + R, Y_WORLD + R, X_WORLD + 2 * R, Y_WORLD + 2 * R));

    mWorld.setTrackingValid();
    EXPECT_TRUE(mWorld.isTrackingValidLocation());
    EXPECT_FALSE(mWorld.isTrackingInvalidLocation());
    mWorld.setTrackingInvalid();
    EXPECT_FALSE(mWorld.isTrackingValidLocation());
    EXPECT_TRUE(mWorld.isTrackingInvalidLocation());

    mWorld.cancelTracking();
    EXPECT_FALSE(mWorld.isTracking());
}

/*------------------------------ updateRegions() ----------------------------*/

// The server answers map block requests of at most 64 regions, and the map
// loads regions in 4x4 blocks: updateRegions() groups unloaded blocks into
// requests no bigger than that.

namespace
{

S32 regions(const MapBlockRequest& request)
{
    return (request.max_x - request.min_x + 1) * (request.max_y - request.min_y + 1);
}

} // namespace

// One block (4x4 regions) is one request.
TEST_F(LLWorldMapTest, UpdateRegionsOneBlock)
{
    mWorld.updateRegions(0, 0, 3, 3);
    ASSERT_EQ(sMapBlockRequests.size(), 1u);
    const MapBlockRequest& request = sMapBlockRequests[0];
    EXPECT_EQ(request.min_x, 0);
    EXPECT_EQ(request.min_y, 0);
    EXPECT_EQ(request.max_x, 3);
    EXPECT_EQ(request.max_y, 3);
}

// 2x2 blocks (64 regions) is one request, at the limit.
TEST_F(LLWorldMapTest, UpdateRegionsAtTheLimit)
{
    mWorld.updateRegions(0, 0, 7, 7);
    ASSERT_EQ(sMapBlockRequests.size(), 1u);
    const MapBlockRequest& request = sMapBlockRequests[0];
    EXPECT_EQ(request.min_x, 0);
    EXPECT_EQ(request.min_y, 0);
    EXPECT_EQ(request.max_x, 7);
    EXPECT_EQ(request.max_y, 7);
    EXPECT_EQ(regions(request), 64);
}

// 4x4 blocks (256 regions) are split into a request per row of 4 blocks.
TEST_F(LLWorldMapTest, UpdateRegionsSplitsBigAreas)
{
    mWorld.updateRegions(0, 0, 15, 15);
    ASSERT_EQ(sMapBlockRequests.size(), 4u);
    for (size_t i = 0; i < sMapBlockRequests.size(); ++i)
    {
        const MapBlockRequest& request = sMapBlockRequests[i];
        EXPECT_LE(regions(request), 64) << "request " << i;
        EXPECT_EQ(request.min_x, 0) << "request " << i;
        EXPECT_EQ(request.max_x, 15) << "request " << i;
        EXPECT_EQ(request.min_y, 4 * i) << "request " << i;
        EXPECT_EQ(request.max_y, 4 * i + 3) << "request " << i;
    }
}

// Blocks already requested aren't requested again, until the map is reset.
TEST_F(LLWorldMapTest, UpdateRegionsSkipsLoadedBlocks)
{
    mWorld.updateRegions(0, 0, 3, 3);
    ASSERT_EQ(sMapBlockRequests.size(), 1u);

    mWorld.updateRegions(0, 0, 3, 3);
    EXPECT_EQ(sMapBlockRequests.size(), 1u) << "the block was requested again";

    // Only the new block of a bigger area is requested.
    mWorld.updateRegions(0, 0, 7, 3);
    ASSERT_EQ(sMapBlockRequests.size(), 2u);
    EXPECT_EQ(sMapBlockRequests[1].min_x, 4);
    EXPECT_EQ(sMapBlockRequests[1].max_x, 7);

    mWorld.reset();
    mWorld.updateRegions(0, 0, 3, 3);
    EXPECT_EQ(sMapBlockRequests.size(), 3u) << "reset() forgets what was loaded";
}
