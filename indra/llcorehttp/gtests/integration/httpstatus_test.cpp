/**
 * @file httpstatus_test.cpp
 * @brief unit tests for HttpStatus struct
 *
 * $LicenseInfo:firstyear=2012&license=viewerlgpl$
 * Second Life Viewer Source Code
 * Copyright (C) 2012-2013, Linden Research, Inc.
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

#include "httpcommon.h"

#include <curl/curl.h>
#include <curl/multi.h>

using namespace LLCore;

TEST(HttpStatus, Construction)
{
    // auto allocation fine for this
    HttpStatus status;

    status = HttpStatus(HttpStatus::EXT_CURL_EASY, 0);

    EXPECT_TRUE(bool(status));
    EXPECT_TRUE(false == !(status));

    status = HttpStatus(HttpStatus::EXT_CURL_MULTI, 0);

    EXPECT_TRUE(bool(status));
    EXPECT_TRUE(false == !(status));

    status = HttpStatus(HttpStatus::LLCORE, HE_SUCCESS);

    EXPECT_TRUE(bool(status));
    EXPECT_TRUE(false == !(status));

    status = HttpStatus(HttpStatus::EXT_CURL_MULTI, -1);

    EXPECT_TRUE(false == bool(status));
    EXPECT_TRUE(!(status));

    status = HttpStatus(HttpStatus::EXT_CURL_EASY, CURLE_BAD_DOWNLOAD_RESUME);

    EXPECT_TRUE(false == bool(status));
    EXPECT_TRUE(!(status));
}


// TEST(HttpStatus, MemoryStructure)
// {
//  // Require that an HttpStatus object can be trivially
//  // returned as a function return value in registers.
//  // One should fit in an int on all platforms.
//
//  //ensure(sizeof(HttpStatus) <= sizeof(int));
// }


TEST(HttpStatus, ValidStatusStringConversion)
{
    HttpStatus status = HttpStatus(HttpStatus::EXT_CURL_EASY, 0);
    std::string msg = status.toString();
    // std::cout << "Result:  " << msg << std::endl;
    EXPECT_TRUE(msg.empty());

    status = HttpStatus(HttpStatus::EXT_CURL_EASY, CURLE_BAD_FUNCTION_ARGUMENT);
    msg = status.toString();
    // std::cout << "Result:  " << msg << std::endl;
    EXPECT_FALSE(msg.empty());

    status = HttpStatus(HttpStatus::EXT_CURL_MULTI, CURLM_OUT_OF_MEMORY);
    msg = status.toString();
    // std::cout << "Result:  " << msg << std::endl;
    EXPECT_FALSE(msg.empty());

    status = HttpStatus(HttpStatus::LLCORE, HE_SHUTTING_DOWN);
    msg = status.toString();
    // std::cout << "Result:  " << msg << std::endl;
    EXPECT_FALSE(msg.empty());
}


TEST(HttpStatus, InvalidStatusStringConversion)
{
    HttpStatus status = HttpStatus(HttpStatus::EXT_CURL_EASY, 32726);
    std::string msg = status.toString();
    // std::cout << "Result:  " << msg << std::endl;
    EXPECT_FALSE(msg.empty());

    status = HttpStatus(HttpStatus::EXT_CURL_MULTI, -470);
    msg = status.toString();
    // std::cout << "Result:  " << msg << std::endl;
    EXPECT_FALSE(msg.empty());

    status = HttpStatus(HttpStatus::LLCORE, 923);
    msg = status.toString();
    // std::cout << "Result:  " << msg << std::endl;
    EXPECT_FALSE(msg.empty());
}

TEST(HttpStatus, EqualityInequalityTesting)
{
    // Make certain equality/inequality tests do not pass
    // through the bool conversion.  Distinct successful
    // and error statuses should compare unequal.

    HttpStatus status1(HttpStatus::LLCORE, HE_SUCCESS);
    HttpStatus status2(HttpStatus::EXT_CURL_EASY, HE_SUCCESS);
    EXPECT_TRUE(status1 != status2);

    status1 = HttpStatus(HttpStatus::LLCORE, HE_REPLY_ERROR);
    status1 = HttpStatus(HttpStatus::LLCORE, HE_SHUTTING_DOWN);

    EXPECT_TRUE(status1 != status2);
}

TEST(HttpStatus, BasicHttpStatusEncoding)
{
    HttpStatus status;

    status = HttpStatus(200, HE_SUCCESS);
    std::string msg = status.toString();
    EXPECT_TRUE(msg.empty());
    EXPECT_TRUE(bool(status));

    // Normally a success but application says error
    status = HttpStatus(200, HE_REPLY_ERROR);
    msg = status.toString();
    EXPECT_FALSE(msg.empty());
    EXPECT_FALSE(bool(status));
    EXPECT_GT(status.toULong(), 1UL);           // Biggish number, not a bool-to-ulong

    // Same statuses with distinct success/fail are distinct
    status = HttpStatus(200, HE_SUCCESS);
    HttpStatus status2(200, HE_REPLY_ERROR);
    EXPECT_TRUE(status != status2);

    // Normally an error but application says okay
    status = HttpStatus(406, HE_SUCCESS);
    msg = status.toString();
    EXPECT_TRUE(msg.empty());
    EXPECT_TRUE(bool(status));

    // Different statuses but both successful are distinct
    status = HttpStatus(200, HE_SUCCESS);
    status2 = HttpStatus(201, HE_SUCCESS);
    EXPECT_TRUE(status != status2);

    // Different statuses but both failed are distinct
    status = HttpStatus(200, HE_REPLY_ERROR);
    status2 = HttpStatus(201, HE_REPLY_ERROR);
    EXPECT_TRUE(status != status2);
}

TEST(HttpStatus, HttpStatusTextStrings)
{
    HttpStatus status(100, HE_REPLY_ERROR);
    std::string msg(status.toString());
    EXPECT_FALSE(msg.empty());          // Should be something
    EXPECT_EQ(msg, "Continue");

    status = HttpStatus(200, HE_SUCCESS);
    msg = status.toString();
    EXPECT_TRUE(msg.empty());           // Success is empty

    status = HttpStatus(199, HE_REPLY_ERROR);
    msg = status.toString();
    EXPECT_EQ(msg, "Unknown error");

    status = HttpStatus(505, HE_REPLY_ERROR);
    msg = status.toString();
    EXPECT_EQ(msg, "HTTP Version not supported");

    status = HttpStatus(506, HE_REPLY_ERROR);
    msg = status.toString();
    EXPECT_EQ(msg, "Unknown error");

    status = HttpStatus(999, HE_REPLY_ERROR);
    msg = status.toString();
    EXPECT_EQ(msg, "Unknown error");
}


TEST(HttpStatus, ToHexNominalFunction)
{
    HttpStatus status(404);
    std::string msg = status.toHex();
    // std::cout << "Result:  " << msg << std::endl;
    EXPECT_EQ(msg, "01940001");
}


TEST(HttpStatus, ToTerseStringNominalFunction)
{
    HttpStatus status(404);
    std::string msg = status.toTerseString();
    // std::cout << "Result:  " << msg << std::endl;
    EXPECT_EQ(msg, "Http_404") << "Normal HTTP 404";

    status = HttpStatus(200);
    msg = status.toTerseString();
    // std::cout << "Result:  " << msg << std::endl;
    EXPECT_EQ(msg, "Http_200") << "Normal HTTP 200";

    status = HttpStatus(200, HE_REPLY_ERROR);
    msg = status.toTerseString();
    // std::cout << "Result:  " << msg << std::endl;
    EXPECT_EQ(msg, "Http_200") << "Unsuccessful HTTP 200";        // No distinction for error

    status = HttpStatus(HttpStatus::EXT_CURL_EASY, CURLE_COULDNT_CONNECT);
    msg = status.toTerseString();
    // std::cout << "Result:  " << msg << std::endl;
    EXPECT_EQ(msg, "Easy_7") << "Easy couldn't connect error";

    status = HttpStatus(HttpStatus::EXT_CURL_MULTI, CURLM_OUT_OF_MEMORY);
    msg = status.toTerseString();
    // std::cout << "Result:  " << msg << std::endl;
    EXPECT_EQ(msg, "Multi_3") << "Multi out-of-memory error";

    status = HttpStatus(HttpStatus::LLCORE, HE_OPT_NOT_SET);
    msg = status.toTerseString();
    // std::cout << "Result:  " << msg << std::endl;
    EXPECT_EQ(msg, "Core_7") << "Core option not set error";

    status = HttpStatus(22000, 1);
    msg = status.toTerseString();
    // std::cout << "Result:  " << msg << std::endl;
    EXPECT_EQ(msg, "Unknown_1") << "Undecodable error";

    status = HttpStatus(22000, -1);
    msg = status.toTerseString();
    // std::cout << "Result:  " << msg << std::endl;
    EXPECT_EQ(msg, "Unknown_65535") << "Undecodable error 65535";
}
