/**
 * @file inventorymisc_test.cpp
 * @author Phoenix
 * @date 2005-11-15
 * @brief Functions for inventory test framework
 *
 * $LicenseInfo:firstyear=2005&license=viewerlgpl$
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

#include "llsd.h"
#include "llsdserialize.h"

#include "llinventory.h"

#if LL_WINDOWS
// disable unreachable code warnings
#pragma warning(disable: 4702)
#endif

namespace
{

void set_random_inventory_metadata(LLInventoryObject* obj)
{
    S32 extra = rand() % 4;
    switch (extra)
    {
    case 0:
    {
        LLUUID thumbnail_id;
        thumbnail_id.generate();
        obj->setThumbnailUUID(thumbnail_id);
        break;
    }
    case 1:
        obj->setFavorite(true);
        break;
    case 2:
    {
        LLUUID thumbnail_id;
        thumbnail_id.generate();
        obj->setThumbnailUUID(thumbnail_id);
        obj->setFavorite(true);
        break;
    }
    default:
        break;
    }
}

LLPointer<LLInventoryItem> create_random_inventory_item()
{
    LLUUID item_id;
    item_id.generate();
    LLUUID parent_id;
    parent_id.generate();
    LLPermissions perm;
    LLUUID creator_id;
    creator_id.generate();
    LLUUID owner_id;
    owner_id.generate();
    LLUUID last_owner_id;
    last_owner_id.generate();
    LLUUID group_id;
    group_id.generate();
    perm.init(creator_id, owner_id, last_owner_id, group_id);
    perm.initMasks(PERM_ALL, PERM_ALL, PERM_COPY, PERM_COPY, PERM_MODIFY | PERM_COPY);
    LLUUID asset_id;
    asset_id.generate();
    S32 price = rand();
    LLSaleInfo sale_info(LLSaleInfo::FS_COPY, price);
    U32 flags = rand();
    S32 creation = (S32)time(NULL);

    LLPointer<LLInventoryItem> item = new LLInventoryItem(
        item_id,
        parent_id,
        perm,
        asset_id,
        LLAssetType::AT_OBJECT,
        LLInventoryType::IT_ATTACHMENT,
        std::string("Sample Object"),
        std::string("Used for Testing"),
        sale_info,
        flags,
        creation);
    set_random_inventory_metadata(item);
    return item;
}

LLPointer<LLInventoryCategory> create_random_inventory_cat()
{
    LLUUID item_id;
    item_id.generate();
    LLUUID parent_id;
    parent_id.generate();

    LLPointer<LLInventoryCategory> cat = new LLInventoryCategory(
        item_id,
        parent_id,
        LLFolderType::FT_NONE,
        std::string("Sample category"));
    set_random_inventory_metadata(cat);
    return cat;
}

} // namespace

//***class LLInventoryType***//


TEST(LLInventory, LookupTypeByName)
{
    LLInventoryType::EType retType =  LLInventoryType::lookup(std::string("sound"));
    EXPECT_TRUE(retType == LLInventoryType::IT_SOUND) << "1.LLInventoryType::lookup(char*) failed";

    retType = LLInventoryType::lookup(std::string("snapshot"));
    EXPECT_TRUE(retType == LLInventoryType::IT_SNAPSHOT) << "2.LLInventoryType::lookup(char*) failed";
}

TEST(LLInventory, LookupNameByType)
{
    static std::string retType =  LLInventoryType::lookup(LLInventoryType::IT_CALLINGCARD);
    EXPECT_TRUE((retType == "callcard")) << "1.LLInventoryType::lookup(EType) failed";

    retType = LLInventoryType::lookup(LLInventoryType::IT_LANDMARK);
    EXPECT_TRUE((retType == "landmark")) << "2.LLInventoryType::lookup(EType) failed";

}

TEST(LLInventory, LookupHumanReadable)
{
    static std::string retType =  LLInventoryType::lookupHumanReadable(LLInventoryType::IT_CALLINGCARD);
    EXPECT_TRUE((retType == "calling card")) << "1.LLInventoryType::lookupHumanReadable(EType) failed";

    retType =  LLInventoryType::lookupHumanReadable(LLInventoryType::IT_LANDMARK);
    EXPECT_TRUE((retType == "landmark")) << "2.LLInventoryType::lookupHumanReadable(EType) failed";
}

TEST(LLInventory, DefaultForAssetType)
{
    static LLInventoryType::EType retType =  LLInventoryType::defaultForAssetType(LLAssetType::AT_TEXTURE);
    EXPECT_TRUE(retType == LLInventoryType::IT_TEXTURE) << "1.LLInventoryType::defaultForAssetType(LLAssetType EType) failed";

    retType =  LLInventoryType::defaultForAssetType(LLAssetType::AT_LANDMARK);
    EXPECT_TRUE(retType == LLInventoryType::IT_LANDMARK) << "2.LLInventoryType::defaultForAssetType(LLAssetType EType) failed";
}

//*****class LLInventoryItem*****//

TEST(LLInventory, ItemLLSDRoundTrip)
{
    LLPointer<LLInventoryItem> src = create_random_inventory_item();
    LLSD sd = ll_create_sd_from_inventory_item(src);
    //LL_INFOS() << "sd: " << *sd << LL_ENDL;
    LLPointer<LLInventoryItem> dst = new LLInventoryItem;
    bool successful_parse = dst->fromLLSD(sd);
    ASSERT_EQ(successful_parse, true) << "0.LLInventoryItem::fromLLSD()";
    EXPECT_EQ(dst->getUUID(), src->getUUID()) << "1.item id::getUUID() failed";
    EXPECT_EQ(dst->getParentUUID(), src->getParentUUID()) << "2.parent::getParentUUID() failed";
    EXPECT_EQ(dst->getName(), src->getName()) << "3.name::getName() failed";
    EXPECT_EQ(dst->getType(), src->getType()) << "4.type::getType() failed";

    EXPECT_EQ(dst->getPermissions(), src->getPermissions()) << "5.permissions::getPermissions() failed";
    EXPECT_EQ(dst->getDescription(), src->getDescription()) << "6.description::getDescription() failed";
    EXPECT_EQ(dst->getSaleInfo().getSaleType(), src->getSaleInfo().getSaleType()) << "7.sale type::getSaleType() failed";
    EXPECT_EQ(dst->getSaleInfo().getSalePrice(), src->getSaleInfo().getSalePrice()) << "8.sale price::getSalePrice() failed";
    EXPECT_EQ(dst->getAssetUUID(), src->getAssetUUID()) << "9.asset id::getAssetUUID() failed";
    EXPECT_EQ(dst->getInventoryType(), src->getInventoryType()) << "10.inventory type::getInventoryType() failed";
    EXPECT_EQ(dst->getFlags(), src->getFlags()) << "11.flags::getFlags() failed";
    EXPECT_EQ(dst->getCreationDate(), src->getCreationDate()) << "12.creation::getCreationDate() failed";

    LLUUID new_item_id, new_parent_id;
    new_item_id.generate();
    src->setUUID(new_item_id);

    new_parent_id.generate();
    src->setParent(new_parent_id);

    std::string new_name = "LindenLab";
    src->rename(new_name);

    src->setType(LLAssetType::AT_SOUND);

    LLUUID new_asset_id;
    new_asset_id.generate();

    src->setAssetUUID(new_asset_id);
    std::string new_desc = "SecondLife Testing";
    src->setDescription(new_desc);

    S32 new_price = rand();
    LLSaleInfo new_sale_info(LLSaleInfo::FS_COPY, new_price);
    src->setSaleInfo(new_sale_info);

    U32 new_flags = rand();
    S32 new_creation = (S32)time(NULL);

    LLPermissions new_perm;

    LLUUID new_creator_id;
    new_creator_id.generate();

    LLUUID new_owner_id;
    new_owner_id.generate();

    LLUUID last_owner_id;
    last_owner_id.generate();

    LLUUID new_group_id;
    new_group_id.generate();
    new_perm.init(new_creator_id, new_owner_id, last_owner_id, new_group_id);
    new_perm.initMasks(PERM_ALL, PERM_ALL, PERM_COPY, PERM_COPY, PERM_MODIFY | PERM_COPY);
    src->setPermissions(new_perm);

    src->setInventoryType(LLInventoryType::IT_SOUND);
    src->setFlags(new_flags);
    src->setCreationDate(new_creation);

    sd = ll_create_sd_from_inventory_item(src);
    //LL_INFOS() << "sd: " << *sd << LL_ENDL;
    successful_parse = dst->fromLLSD(sd);
    EXPECT_EQ(dst->getUUID(), src->getUUID()) << "13.item id::getUUID() failed";
    EXPECT_EQ(dst->getParentUUID(), src->getParentUUID()) << "14.parent::getParentUUID() failed";
    EXPECT_EQ(dst->getName(), src->getName()) << "15.name::getName() failed";
    EXPECT_EQ(dst->getType(), src->getType()) << "16.type::getType() failed";

    EXPECT_EQ(dst->getPermissions(), src->getPermissions()) << "17.permissions::getPermissions() failed";
    EXPECT_EQ(dst->getDescription(), src->getDescription()) << "18.description::getDescription() failed";
    EXPECT_EQ(dst->getSaleInfo().getSaleType(), src->getSaleInfo().getSaleType()) << "19.sale type::getSaleType() failed type";
    EXPECT_EQ(dst->getSaleInfo().getSalePrice(), src->getSaleInfo().getSalePrice()) << "20.sale price::getSalePrice() failed price";
    EXPECT_EQ(dst->getAssetUUID(), src->getAssetUUID()) << "21.asset id::getAssetUUID() failed id";
    EXPECT_EQ(dst->getInventoryType(), src->getInventoryType()) << "22.inventory type::getInventoryType() failed type";
    EXPECT_EQ(dst->getFlags(), src->getFlags()) << "23.flags::getFlags() failed";
    EXPECT_EQ(dst->getCreationDate(), src->getCreationDate()) << "24.creation::getCreationDate() failed";

}

TEST(LLInventory, ItemCopyItem)
{
    LLPointer<LLInventoryItem> src = create_random_inventory_item();

    LLUUID new_item_id, new_parent_id;
    new_item_id.generate();
    src->setUUID(new_item_id);

    new_parent_id.generate();
    src->setParent(new_parent_id);

    std::string new_name = "LindenLab";
    src->rename(new_name);

    src->setType(LLAssetType::AT_SOUND);

    LLUUID new_asset_id;
    new_asset_id.generate();

    src->setAssetUUID(new_asset_id);
    std::string new_desc = "SecondLife Testing";
    src->setDescription(new_desc);

    S32 new_price = rand();
    LLSaleInfo new_sale_info(LLSaleInfo::FS_COPY, new_price);
    src->setSaleInfo(new_sale_info);

    U32 new_flags = rand();
    S32 new_creation = (S32)time(NULL);

    LLPermissions new_perm;

    LLUUID new_creator_id;
    new_creator_id.generate();

    LLUUID new_owner_id;
    new_owner_id.generate();

    LLUUID last_owner_id;
    last_owner_id.generate();

    LLUUID new_group_id;
    new_group_id.generate();
    new_perm.init(new_creator_id, new_owner_id, last_owner_id, new_group_id);
    new_perm.initMasks(PERM_ALL, PERM_ALL, PERM_COPY, PERM_COPY, PERM_MODIFY | PERM_COPY);
    src->setPermissions(new_perm);

    src->setInventoryType(LLInventoryType::IT_SOUND);
    src->setFlags(new_flags);
    src->setCreationDate(new_creation);

    // test a save/load cycle to LLSD and back again
    // Note: ll_create_sd_from_inventory_item does not support metadata
    LLSD sd = ll_create_sd_from_inventory_item(src);
    LLPointer<LLInventoryItem> dst = new LLInventoryItem;
    bool successful_parse = dst->fromLLSD(sd);
    ASSERT_EQ(successful_parse, true) << "0.LLInventoryItem::fromLLSD()";

    LLPointer<LLInventoryItem> src1 = create_random_inventory_item();
    src1->copyItem(src);

    EXPECT_EQ(dst->getUUID(), src1->getUUID()) << "1.item id::getUUID() failed";
    EXPECT_EQ(dst->getParentUUID(), src1->getParentUUID()) << "2.parent::getParentUUID() failed";
    EXPECT_EQ(dst->getName(), src1->getName()) << "3.name::getName() failed";
    EXPECT_EQ(dst->getType(), src1->getType()) << "4.type::getType() failed";

    EXPECT_EQ(dst->getPermissions(), src1->getPermissions()) << "5.permissions::getPermissions() failed";
    EXPECT_EQ(dst->getDescription(), src1->getDescription()) << "6.description::getDescription() failed";
    EXPECT_EQ(dst->getSaleInfo().getSaleType(), src1->getSaleInfo().getSaleType()) << "7.sale type::getSaleType() failed type";
    EXPECT_EQ(dst->getSaleInfo().getSalePrice(), src1->getSaleInfo().getSalePrice()) << "8.sale price::getSalePrice() failed price";
    EXPECT_EQ(dst->getAssetUUID(), src1->getAssetUUID()) << "9.asset id::getAssetUUID() failed id";
    EXPECT_EQ(dst->getInventoryType(), src1->getInventoryType()) << "10.inventory type::getInventoryType() failed type";
    EXPECT_EQ(dst->getFlags(), src1->getFlags()) << "11.flags::getFlags() failed";
    EXPECT_EQ(dst->getCreationDate(), src1->getCreationDate()) << "12.creation::getCreationDate() failed";

    // quick test to make sure generateUUID() really works
    src1->generateUUID();
    EXPECT_NE(src->getUUID(), src1->getUUID()) << "13.item id::generateUUID() failed";
}

TEST(LLInventory, ItemNotationFileRoundTrip)
{
    std::string filename("linden_file.dat");
    llofstream fileXML(filename.c_str());
    if (!fileXML.is_open())
    {
        FAIL() << "file could not be opened";
    }

    LLPointer<LLInventoryItem> src1 = create_random_inventory_item();
    LLSD sd;
    src1->asLLSD(sd);
    fileXML << LLSDOStreamer<LLSDNotationFormatter>(sd) << std::endl;
    fileXML.close();


    LLPointer<LLInventoryItem> src2 = new LLInventoryItem();
    llifstream file(filename.c_str());
    if (!file.is_open())
    {
        FAIL() << "file could not be opened";
    }
    std::string line;
    LLPointer<LLSDParser> parser = new LLSDNotationParser();
    std::getline(file, line);
    LLSD s_item;
    std::istringstream iss(line);
    if (parser->parse(iss, s_item, line.length()) == LLSDParser::PARSE_FAILURE)
    {
        FAIL() << "Parsing cache failed";
    }
    src2->fromLLSD(s_item);

    file.close();

    EXPECT_EQ(src1->getUUID(), src2->getUUID()) << "1.item id::getUUID() failed";
    EXPECT_EQ(src1->getParentUUID(), src2->getParentUUID()) << "2.parent::getParentUUID() failed";
    EXPECT_EQ(src1->getPermissions(), src2->getPermissions()) << "3.permissions::getPermissions() failed";
    EXPECT_EQ(src1->getSaleInfo().getSalePrice(), src2->getSaleInfo().getSalePrice()) << "4.sale price::getSalePrice() failed price";
    EXPECT_EQ(src1->getAssetUUID(), src2->getAssetUUID()) << "5.asset id::getAssetUUID() failed id";
    EXPECT_EQ(src1->getType(), src2->getType()) << "6.type::getType() failed";
    EXPECT_EQ(src1->getInventoryType(), src2->getInventoryType()) << "7.inventory type::getInventoryType() failed type";
    EXPECT_EQ(src1->getName(), src2->getName()) << "8.name::getName() failed";
    EXPECT_EQ(src1->getDescription(), src2->getDescription()) << "9.description::getDescription() failed";
    EXPECT_EQ(src1->getCreationDate(), src2->getCreationDate()) << "10.creation::getCreationDate() failed";
    EXPECT_EQ(src1->getThumbnailUUID(), src2->getThumbnailUUID()) << "13.thumbnails::getThumbnailUUID() failed";
    EXPECT_EQ(src1->getIsFavorite(), src2->getIsFavorite()) << "14.favorites::getIsFavorite() failed";
}

TEST(LLInventory, ItemLegacyStreamRoundTrip)
{
    LLPointer<LLInventoryItem> src1 = create_random_inventory_item();

    std::ostringstream ostream;
    src1->exportLegacyStream(ostream, true);

    std::istringstream istream(ostream.str());
    LLPointer<LLInventoryItem> src2 = new LLInventoryItem();
    src2->importLegacyStream(istream);

    EXPECT_EQ(src1->getUUID(), src2->getUUID()) << "1.item id::getUUID() failed";
    EXPECT_EQ(src1->getParentUUID(), src2->getParentUUID()) << "2.parent::getParentUUID() failed";
    EXPECT_EQ(src1->getPermissions(), src2->getPermissions()) << "3.permissions::getPermissions() failed";
    EXPECT_EQ(src1->getSaleInfo().getSalePrice(), src2->getSaleInfo().getSalePrice()) << "4.sale price::getSalePrice() failed price";
    EXPECT_EQ(src1->getAssetUUID(), src2->getAssetUUID()) << "5.asset id::getAssetUUID() failed id";
    EXPECT_EQ(src1->getType(), src2->getType()) << "6.type::getType() failed";
    EXPECT_EQ(src1->getInventoryType(), src2->getInventoryType()) << "7.inventory type::getInventoryType() failed type";
    EXPECT_EQ(src1->getName(), src2->getName()) << "8.name::getName() failed";
    EXPECT_EQ(src1->getDescription(), src2->getDescription()) << "9.description::getDescription() failed";
    EXPECT_EQ(src1->getCreationDate(), src2->getCreationDate()) << "10.creation::getCreationDate() failed";
    EXPECT_EQ(src1->getThumbnailUUID(), src2->getThumbnailUUID()) << "11.thumbnails::getThumbnailUUID() failed";
    EXPECT_EQ(false, src2->getIsFavorite()) << "12.favorites::getIsFavorite() failed"; // not supposed to carry over
}

// (tut test<9> was empty:)
// Deleted LLInventoryItem::exportFileXML() and LLInventoryItem::importXML()
// because I can't find any non-test code references to it. 2009-05-04 JC

TEST(LLInventory, ItemAsLLSDFromLLSD)
{
    LLPointer<LLInventoryItem> src1 = create_random_inventory_item();
    LLSD retSd = src1->asLLSD();
    LLPointer<LLInventoryItem> src2 = new LLInventoryItem();
    src2->fromLLSD(retSd);

    EXPECT_EQ(src1->getUUID(), src2->getUUID()) << "1.item id::getUUID() failed";
    EXPECT_EQ(src1->getParentUUID(), src2->getParentUUID()) << "2.parent::getParentUUID() failed";
    EXPECT_EQ(src1->getPermissions(), src2->getPermissions()) << "3.permissions::getPermissions() failed";
    EXPECT_EQ(src1->getAssetUUID(), src2->getAssetUUID()) << "4.asset id::getAssetUUID() failed id";
    EXPECT_EQ(src1->getType(), src2->getType()) << "5.type::getType() failed";
    EXPECT_EQ(src1->getInventoryType(), src2->getInventoryType()) << "6.inventory type::getInventoryType() failed type";
    EXPECT_EQ(src1->getFlags(), src2->getFlags()) << "7.flags::getFlags() failed";
    EXPECT_EQ(src1->getSaleInfo().getSaleType(), src2->getSaleInfo().getSaleType()) << "8.sale type::getSaleType() failed type";
    EXPECT_EQ(src1->getSaleInfo().getSalePrice(), src2->getSaleInfo().getSalePrice()) << "9.sale price::getSalePrice() failed price";
    EXPECT_EQ(src1->getName(), src2->getName()) << "10.name::getName() failed";
    EXPECT_EQ(src1->getDescription(), src2->getDescription()) << "11.description::getDescription() failed";
    EXPECT_EQ(src1->getCreationDate(), src2->getCreationDate()) << "12.creation::getCreationDate() failed";
    EXPECT_EQ(src1->getThumbnailUUID(), src2->getThumbnailUUID()) << "13.thumbnails::getThumbnailUUID() failed";
    EXPECT_EQ(src1->getIsFavorite(), src2->getIsFavorite()) << "14.favorites::getIsFavorite() failed";
}

//******class LLInventoryCategory*******//

TEST(LLInventory, CategoryLLSDRoundTrip)
{
    LLPointer<LLInventoryCategory> src = create_random_inventory_cat();
    LLSD sd = ll_create_sd_from_inventory_category(src);
    LLPointer<LLInventoryCategory> dst = ll_create_category_from_sd(sd);
    ASSERT_TRUE(dst.notNull()) << "ll_create_category_from_sd() failed";

    EXPECT_EQ(dst->getUUID(), src->getUUID()) << "1.item id::getUUID() failed";
    EXPECT_EQ(dst->getParentUUID(), src->getParentUUID()) << "2.parent::getParentUUID() failed";
    EXPECT_EQ(dst->getName(), src->getName()) << "3.name::getName() failed";
    EXPECT_EQ(dst->getType(), src->getType()) << "4.type::getType() failed";
    EXPECT_EQ(dst->getPreferredType(), src->getPreferredType()) << "5.preferred type::getPreferredType() failed";

    src->setPreferredType( LLFolderType::FT_TEXTURE);
    sd = ll_create_sd_from_inventory_category(src);
    dst = ll_create_category_from_sd(sd);
    ASSERT_TRUE(dst.notNull()) << "ll_create_category_from_sd() failed";
    EXPECT_EQ(dst->getPreferredType(), src->getPreferredType()) << "6.preferred type::getPreferredType() failed";


}

TEST(LLInventory, CategoryNotationFileRoundTrip)
{
    std::string filename("linden_file.dat");
    llofstream fileXML(filename.c_str());
    if (!fileXML.is_open())
    {
        FAIL() << "file could not be opened";
    }

    LLPointer<LLInventoryCategory> src1 = create_random_inventory_cat();
    LLSD sd;
    src1->exportLLSD(sd);
    fileXML << LLSDOStreamer<LLSDNotationFormatter>(sd) << std::endl;
    fileXML.close();

    llifstream file(filename.c_str());
    if (!file.is_open())
    {
        FAIL() << "file could not be opened";
    }
    std::string line;
    LLPointer<LLSDParser> parser = new LLSDNotationParser();
    std::getline(file, line);
    LLSD s_item;
    std::istringstream iss(line);
    if (parser->parse(iss, s_item, line.length()) == LLSDParser::PARSE_FAILURE)
    {
        FAIL() << "Parsing cache failed";
    }

    file.close();

    LLPointer<LLInventoryCategory> src2 = new LLInventoryCategory();
    src2->importLLSDMap(s_item);

    EXPECT_EQ(src1->getUUID(), src2->getUUID()) << "1.item id::getUUID() failed";
    EXPECT_EQ(src1->getParentUUID(), src2->getParentUUID()) << "2.parent::getParentUUID() failed";
    EXPECT_EQ(src1->getType(), src2->getType()) << "3.type::getType() failed";
    EXPECT_EQ(src1->getPreferredType(), src2->getPreferredType()) << "4.preferred type::getPreferredType() failed";
    EXPECT_EQ(src1->getName(), src2->getName()) << "5.name::getName() failed";
    EXPECT_EQ(src1->getThumbnailUUID(), src2->getThumbnailUUID()) << "6.thumbnails::getThumbnailUUID() failed";
    EXPECT_EQ(src1->getIsFavorite(), src2->getIsFavorite()) << "7.favorites::getIsFavorite() failed";
}

TEST(LLInventory, CategoryLegacyStreamRoundTrip)
{
    LLPointer<LLInventoryCategory> src1 = create_random_inventory_cat();

    std::ostringstream ostream;
    src1->exportLegacyStream(ostream, true);

    std::istringstream istream(ostream.str());
    LLPointer<LLInventoryCategory> src2 = new LLInventoryCategory();
    src2->importLegacyStream(istream);

    EXPECT_EQ(src1->getUUID(), src2->getUUID()) << "1.item id::getUUID() failed";
    EXPECT_EQ(src1->getParentUUID(), src2->getParentUUID()) << "2.parent::getParentUUID() failed";
    EXPECT_EQ(src1->getType(), src2->getType()) << "3.type::getType() failed";
    EXPECT_EQ(src1->getPreferredType(), src2->getPreferredType()) << "4.preferred type::getPreferredType() failed";
    EXPECT_EQ(src1->getName(), src2->getName()) << "5.name::getName() failed";
    EXPECT_EQ(src1->getThumbnailUUID(), src2->getThumbnailUUID()) << "13.thumbnails::getThumbnailUUID() failed";
    EXPECT_EQ(false, src2->getIsFavorite()) << "14.favorites::getIsFavorite() failed"; // currently not supposed to carry over
}
