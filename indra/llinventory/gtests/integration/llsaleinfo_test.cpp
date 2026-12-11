/**
 * @file llsaleinfo_test.cpp
 * @author Adroit
 * @date 2007-03
 * @brief Test cases of llsaleinfo.h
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

#include "llsaleinfo.h"

#include <cstring>

TEST(LLSaleInfo, GettersSettersAndLLSD)
{
    //test case for getSaleType(), getSalePrice(), getCRC32() fn.
    //test case for setSaleType(), setSalePrice() fn.

    S32 sale_price = 10000;
    LLSaleInfo llsaleinfo(LLSaleInfo::FS_COPY, sale_price);
    const char* sale= "copy";

    LLSD llsd_obj1 = ll_create_sd_from_sale_info(llsaleinfo);
    LLSaleInfo saleinfo1 = ll_sale_info_from_sd(llsd_obj1);

    EXPECT_TRUE(LLSaleInfo::FS_COPY == llsaleinfo.getSaleType()) << "1. The getSaleType() fn failed";
    EXPECT_TRUE(true == llsaleinfo.isForSale()) << "2. LLSaleInfo::isForSale() fn failed";
    EXPECT_TRUE(sale_price == llsaleinfo.getSalePrice()) << "3. The getSalePrice() fn failed";
    EXPECT_TRUE(235833404 == llsaleinfo.getCRC32()) << "4. The getCRC32() fn failed";
    EXPECT_TRUE(LLSaleInfo::FS_COPY == llsaleinfo.lookup(sale)) << "5. LLSaleInfo::lookup(const char* name) fn failed";
    EXPECT_EQ(llsaleinfo.getSalePrice(), saleinfo1.getSalePrice()) << "6. ll_create_sd_from_sale_info() fn failed";
    EXPECT_EQ(llsaleinfo.getSaleType(), saleinfo1.getSaleType()) << "7. ll_create_sd_from_sale_info() fn failed";

    llsaleinfo.setSalePrice(10000000);
    llsaleinfo.setSaleType(LLSaleInfo::FS_ORIGINAL);
    sale = "cntn";
    llsd_obj1 = ll_create_sd_from_sale_info(llsaleinfo);
    saleinfo1 = ll_sale_info_from_sd(llsd_obj1);

    EXPECT_TRUE(LLSaleInfo::FS_ORIGINAL == llsaleinfo.getSaleType()) << "8. The getSaleType() and setSaleType() fn failed";
    EXPECT_TRUE(true == llsaleinfo.isForSale()) << "9. LLSaleInfo::isForSale() fn failed";
    EXPECT_TRUE(10000000 == llsaleinfo.getSalePrice()) << "10. The getSalePrice() fn failed";
    EXPECT_TRUE(127911702 == llsaleinfo.getCRC32()) << "11. The getCRC32() fn failed";
    EXPECT_TRUE(LLSaleInfo::FS_CONTENTS == llsaleinfo.lookup(sale)) << "12. LLSaleInfo::lookup(const char* name) fn failed";
    EXPECT_EQ(llsaleinfo.getSalePrice(), saleinfo1.getSalePrice()) << "13. ll_create_sd_from_sale_info() fn failed";
    EXPECT_EQ(llsaleinfo.getSaleType(), saleinfo1.getSaleType()) << "14. ll_create_sd_from_sale_info() fn failed";

    llsaleinfo.setSalePrice(55000550);
    llsaleinfo.setSaleType(LLSaleInfo::FS_CONTENTS);
    sale = "orig";
    llsd_obj1 = ll_create_sd_from_sale_info(llsaleinfo);
    saleinfo1 = ll_sale_info_from_sd(llsd_obj1);

    EXPECT_TRUE(LLSaleInfo::FS_CONTENTS == llsaleinfo.getSaleType()) << "15. The getSaleType() and setSaleType() fn failed";
    EXPECT_TRUE(true == llsaleinfo.isForSale()) << "16. LLSaleInfo::isForSale() fn failed";
    EXPECT_TRUE(55000550 == llsaleinfo.getSalePrice()) << "17. The getSalePrice() fn failed";
    EXPECT_TRUE(408735656 == llsaleinfo.getCRC32()) << "18. The getCRC32() fn failed";
    EXPECT_TRUE(LLSaleInfo::FS_ORIGINAL == llsaleinfo.lookup(sale)) << "19. LLSaleInfo::lookup(const char* name) fn failed";
    EXPECT_EQ(llsaleinfo.getSalePrice(), saleinfo1.getSalePrice()) << "20. ll_create_sd_from_sale_info() fn failed";
    EXPECT_EQ(llsaleinfo.getSaleType(), saleinfo1.getSaleType()) << "21. ll_create_sd_from_sale_info() fn failed";

    llsaleinfo.setSalePrice(-6432);
    llsaleinfo.setSaleType(LLSaleInfo::FS_NOT);
    sale = "not";
    llsd_obj1 = ll_create_sd_from_sale_info(llsaleinfo);
    saleinfo1 = ll_sale_info_from_sd(llsd_obj1);

    EXPECT_TRUE(LLSaleInfo::FS_NOT == llsaleinfo.getSaleType()) << "22. The getSaleType() and setSaleType() fn failed";
    EXPECT_TRUE(false == llsaleinfo.isForSale()) << "23. LLSaleInfo::isForSale() fn failed";
    EXPECT_TRUE(0 == llsaleinfo.getSalePrice()) << "24. The getSalePrice() fn failed";
    EXPECT_TRUE(0 == llsaleinfo.getCRC32()) << "25. The getCRC32() fn failed";
    EXPECT_TRUE(LLSaleInfo::FS_NOT == llsaleinfo.lookup(sale)) << "26. LLSaleInfo::lookup(const char* name) fn failed";
    EXPECT_EQ(llsaleinfo.getSalePrice(), saleinfo1.getSalePrice()) << "27. ll_create_sd_from_sale_info() fn failed";
    EXPECT_EQ(llsaleinfo.getSaleType(), saleinfo1.getSaleType()) << "28. ll_create_sd_from_sale_info() fn failed";
}

TEST(LLSaleInfo, LegacyStreamRoundTrip)
{
    S32 sale_price = 525452;
    LLSaleInfo llsaleinfo(LLSaleInfo::FS_ORIGINAL, sale_price);

    std::ostringstream ostream;
    llsaleinfo.exportLegacyStream(ostream);

    std::istringstream istream(ostream.str());
    LLSaleInfo llsaleinfo1;
    U32 perm_mask = 0;
    bool has_perm_mask = false;
    llsaleinfo1.importLegacyStream(istream, has_perm_mask, perm_mask);

    EXPECT_TRUE(
        llsaleinfo.getSalePrice() == llsaleinfo1.getSalePrice() &&
                                           llsaleinfo.getSaleType() == llsaleinfo1.getSaleType()) << "importStream() fn failed ";
}

TEST(LLSaleInfo, AsLLSDFromLLSD)
{
    S32 sale_price = 99000;
    LLSaleInfo saleinfo(LLSaleInfo::FS_ORIGINAL, sale_price);

    LLSD sd_result = saleinfo.asLLSD();

    U32 perm_mask = 0 ;
    bool has_perm_mask = false;

    LLSaleInfo saleinfo1;
    saleinfo1.fromLLSD( sd_result, has_perm_mask, perm_mask);

    EXPECT_EQ(saleinfo.getSalePrice(), saleinfo1.getSalePrice()) << "asLLSD and fromLLSD failed";
    EXPECT_EQ(saleinfo.getSaleType(), saleinfo1.getSaleType()) << "asLLSD and fromLLSD failed";
}

//static EForSale lookup(const char* name) fn test
TEST(LLSaleInfo, Lookup)
{
    S32 sale_price = 233223;
    LLSaleInfo::EForSale ret_type = LLSaleInfo::lookup("orig");

    EXPECT_EQ(ret_type, LLSaleInfo::FS_ORIGINAL) << "lookup(const char* name) fn failed";

    LLSaleInfo saleinfo(LLSaleInfo::FS_COPY, sale_price);
    const char* result = LLSaleInfo::lookup(LLSaleInfo::FS_COPY);
    EXPECT_TRUE(0 == strcmp("copy", result)) << "char* lookup(EForSale type) fn failed";
}

//void LLSaleInfo::accumulate(const LLSaleInfo& sale_info) fn test
TEST(LLSaleInfo, Accumulate)
{
    S32 sale_price = 20;
    LLSaleInfo saleinfo(LLSaleInfo::FS_COPY, sale_price);
    LLSaleInfo saleinfo1(LLSaleInfo::FS_COPY, sale_price);
    saleinfo1.accumulate(saleinfo);
    EXPECT_EQ(saleinfo1.getSalePrice(), 40) << "LLSaleInfo::accumulate(const LLSaleInfo& sale_info) fn failed";

}

// test cases of bool operator==(const LLSaleInfo &rhs) fn
// test case of bool operator!=(const LLSaleInfo &rhs) fn
TEST(LLSaleInfo, EqualityOperators)
{
    S32 sale_price = 55000;
    LLSaleInfo saleinfo(LLSaleInfo::FS_ORIGINAL, sale_price);
    LLSaleInfo saleinfoequal(LLSaleInfo::FS_ORIGINAL, sale_price);
    LLSaleInfo saleinfonotequal(LLSaleInfo::FS_ORIGINAL, sale_price*2);

    EXPECT_TRUE(true == (saleinfo == saleinfoequal)) << "operator == fn. failed";
    EXPECT_TRUE(true == (saleinfo != saleinfonotequal)) << "operator != fn. failed";
}

// The tut suite's test<7> was an empty placeholder:
//TBD: void LLSaleInfo::packMessage(LLMessageSystem* msg) const
//TBD: void LLSaleInfo::unpackMessage(LLMessageSystem* msg, const char* block)
//TBD: void LLSaleInfo::unpackMultiMessage(LLMessageSystem* msg, const char* block, S32 block_num)
