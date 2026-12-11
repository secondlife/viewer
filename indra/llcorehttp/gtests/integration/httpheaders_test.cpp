/**
 * @file httpheaders_test.cpp
 * @brief unit tests for the LLCore::HttpHeaders class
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

#include "httpheaders.h"

#include <iostream>
#include <sstream>


using namespace LLCore;
using namespace LLCoreInt;


TEST(HttpHeaders, Construction)
{
    // create a new ref counted object with an implicit reference
    HttpHeaders::ptr_t headers = HttpHeaders::ptr_t(new HttpHeaders());
    EXPECT_EQ(0, headers->size()) << "Nothing in headers";

    // release the implicit reference, causing the object to be released
    headers.reset();
}

TEST(HttpHeaders, ConstructionWithAppend)
{
    // create a new ref counted object with an implicit reference
    HttpHeaders::ptr_t headers = HttpHeaders::ptr_t(new HttpHeaders());

    {
        // Append a few strings
        std::string str1n("Pragma");
        std::string str1v("");
        headers->append(str1n, str1v);
        std::string str2n("Accept");
        std::string str2v("application/json");
        headers->append(str2n, str2v);

        ASSERT_EQ(2, headers->size()) << "Headers retained";
        HttpHeaders::container_t & c(headers->getContainerTESTONLY());

        EXPECT_EQ(c[0].first, str1n) << "First name is first name";
        EXPECT_EQ(c[0].second, str1v) << "First value is first value";
        EXPECT_EQ(c[1].first, str2n) << "Second name is second name";
        EXPECT_EQ(c[1].second, str2v) << "Second value is second value";
    }

    // release the implicit reference, causing the object to be released
    headers.reset();
}

TEST(HttpHeaders, BasicFind)
{
    // create a new ref counted object with an implicit reference
    HttpHeaders::ptr_t headers = HttpHeaders::ptr_t(new HttpHeaders());

    {
        // Append a few strings
        std::string str1n("Uno");
        std::string str1v("1");
        headers->append(str1n, str1v);
        std::string str2n("doS");
        std::string str2v("2-2-2-2");
        headers->append(str2n, str2v);
        std::string str3n("TRES");
        std::string str3v("trois gymnopedie");
        headers->append(str3n, str3v);

        EXPECT_EQ(3, headers->size()) << "Headers retained";

        const std::string * result(NULL);

        // Find a header
        result = headers->find("TRES");
        EXPECT_NE(result, nullptr) << "Found the last item";
        EXPECT_TRUE(result != NULL && str3v == *result) << "Last item is a nice";

        // appends above are raw and find is case sensitive
        result = headers->find("TReS");
        EXPECT_EQ(result, nullptr) << "Last item not found due to case";

        result = headers->find("TRE");
        EXPECT_EQ(result, nullptr) << "Last item not found due to prefixing (1)";

        result = headers->find("TRESS");
        EXPECT_EQ(result, nullptr) << "Last item not found due to prefixing (2)";
    }

    // release the implicit reference, causing the object to be released
    headers.reset();
}

TEST(HttpHeaders, NormalizedHeaderEntry)
{
    // create a new ref counted object with an implicit reference
    HttpHeaders::ptr_t headers = HttpHeaders::ptr_t(new HttpHeaders());

    {
        static char line1[] = " AcCePT : image/yourfacehere";
        static char line1v[] = "image/yourfacehere";
        headers->appendNormal(line1, sizeof(line1) - 1);

        EXPECT_EQ(1, headers->size()) << "First append worked in some fashion";

        const std::string * result(NULL);

        // Find a header
        result = headers->find("accept");
        EXPECT_NE(result, nullptr) << "Found 'accept'";
        EXPECT_TRUE(result != NULL && *result == line1v) << "accept value has face";

        // Left-clean on value
        static char line2[] = " next : \t\tlinejunk \t";
        headers->appendNormal(line2, sizeof(line2) - 1);
        EXPECT_EQ(2, headers->size()) << "Second append worked";
        result = headers->find("next");
        EXPECT_NE(result, nullptr) << "Found 'next'";
        EXPECT_TRUE(result != NULL &&
                    *result == "linejunk \t") << "next value is left-clean";

        // First value unmolested
        result = headers->find("accept");
        EXPECT_NE(result, nullptr) << "Found 'accept' again";
        EXPECT_TRUE(result != NULL && *result == line1v) << "accept value has face";

        // Colons in value are okay
        static char line3[] = "FancY-PANTs::plop:-neuf-=vleem=";
        static char line3v[] = ":plop:-neuf-=vleem=";
        headers->appendNormal(line3, sizeof(line3) - 1);
        EXPECT_EQ(3, headers->size()) << "Third append worked";
        result = headers->find("fancy-pants");
        EXPECT_NE(result, nullptr) << "Found 'fancy-pants'";
        EXPECT_TRUE(result != NULL && *result == line3v) << "fancy-pants value has colons";

        // Zero-length value
        static char line4[] = "all-talk-no-walk:";
        headers->appendNormal(line4, sizeof(line4) - 1);
        EXPECT_EQ(4, headers->size()) << "Fourth append worked";
        result = headers->find("all-talk-no-walk");
        EXPECT_NE(result, nullptr) << "Found 'all-talk'";
        EXPECT_TRUE(result != NULL && result->size() == 0) << "al-talk value is zero-length";

        // Zero-length name
        static char line5[] = ":all-talk-no-walk";
        static char line5v[] = "all-talk-no-walk";
        headers->appendNormal(line5, sizeof(line5) - 1);
        EXPECT_EQ(5, headers->size()) << "Fifth append worked";
        result = headers->find("");
        EXPECT_NE(result, nullptr) << "Found no-name";
        EXPECT_TRUE(result != NULL && *result == line5v) << "no-name value is something";

        // Lone colon is still something
        headers->clear();
        static char line6[] = "  :";
        headers->appendNormal(line6, sizeof(line6) - 1);
        EXPECT_EQ(1, headers->size()) << "Sixth append worked";
        result = headers->find("");
        EXPECT_NE(result, nullptr) << "Found 2nd no-name";
        EXPECT_TRUE(result != NULL && result->size() == 0) << "2nd no-name value is nothing";

        // Line without colons is taken as-is and unstripped in name
        static char line7[] = " \toskdgioasdghaosdghoowg28342908tg8902hg0hwedfhqew890v7qh0wdebv78q0wdevbhq>?M>BNM<ZV>?NZ? \t";
        headers->appendNormal(line7, sizeof(line7) - 1);
        EXPECT_EQ(2, headers->size()) << "Seventh append worked";
        result = headers->find(line7);
        EXPECT_NE(result, nullptr) << "Found whatsit line";
        EXPECT_TRUE(result != NULL && result->size() == 0) << "Whatsit line has no value";

        // Normaling interface heeds the byte count, doesn't look for NUL-terminator
        static char line8[] = "binary:ignorestuffontheendofthis";
        headers->appendNormal(line8, 13);
        EXPECT_EQ(3, headers->size()) << "Eighth append worked";
        result = headers->find("binary");
        EXPECT_NE(result, nullptr) << "Found 'binary'";
        EXPECT_TRUE(result != NULL &&
                    *result == "ignore") << "binary value was limited to 'ignore'";

    }

    // release the implicit reference, causing the object to be released
    headers.reset();
}

// Verify forward iterator finds everything as expected
TEST(HttpHeaders, IteratorTests)
{
    // create a new ref counted object with an implicit reference
    HttpHeaders::ptr_t headers = HttpHeaders::ptr_t(new HttpHeaders());

    HttpHeaders::iterator end(headers->end()), begin(headers->begin());
    EXPECT_TRUE(end == begin) << "Empty container has equal begin/end const iterators";
    HttpHeaders::const_iterator cend(headers->end()), cbegin(headers->begin());
    EXPECT_TRUE(cend == cbegin) << "Empty container has equal rbegin/rend const iterators";

    EXPECT_TRUE(headers->end() == headers->begin()) << "Empty container has equal begin/end iterators";

    {
        static char line1[] = " AcCePT : image/yourfacehere";
        static char line1v[] = "image/yourfacehere";
        headers->appendNormal(line1, sizeof(line1) - 1);

        static char line2[] = " next : \t\tlinejunk \t";
        static char line2v[] = "linejunk \t";
        headers->appendNormal(line2, sizeof(line2) - 1);

        static char line3[] = "FancY-PANTs::plop:-neuf-=vleem=";
        static char line3v[] = ":plop:-neuf-=vleem=";
        headers->appendNormal(line3, sizeof(line3) - 1);

        static char line4[] = "all-talk-no-walk:";
        static char line4v[] = "";
        headers->appendNormal(line4, sizeof(line4) - 1);

        static char line5[] = ":all-talk-no-walk";
        static char line5v[] = "all-talk-no-walk";
        headers->appendNormal(line5, sizeof(line5) - 1);

        static char line6[] = "  :";
        static char line6v[] = "";
        headers->appendNormal(line6, sizeof(line6) - 1);

        ASSERT_EQ(6, headers->size()) << "All entries accounted for";

        static char * values[] = {
            line1v,
            line2v,
            line3v,
            line4v,
            line5v,
            line6v
        };

        int i(0);
        HttpHeaders::const_iterator cend(headers->end());
        for (HttpHeaders::const_iterator it(headers->begin());
             cend != it;
             ++it, ++i)
        {
            std::ostringstream str;
            str << "Const Iterator value # " << i << " was " << values[i];
            EXPECT_EQ((*it).second, values[i]) << str.str();
        }

        // Rewind, do non-consts
        i = 0;
        HttpHeaders::iterator end(headers->end());
        for (HttpHeaders::iterator it(headers->begin());
             end != it;
             ++it, ++i)
        {
            std::ostringstream str;
            str << "Const Iterator value # " << i << " was " << values[i];
            EXPECT_EQ((*it).second, values[i]) << str.str();
        }
    }

    // release the implicit reference, causing the object to be released
    headers.reset();
}

// Reverse iterators find everything as expected
TEST(HttpHeaders, ReverseIteratorTests)
{
    // create a new ref counted object with an implicit reference
    HttpHeaders::ptr_t headers = HttpHeaders::ptr_t(new HttpHeaders());

    HttpHeaders::reverse_iterator rend(headers->rend()), rbegin(headers->rbegin());
    EXPECT_TRUE(rend == rbegin) << "Empty container has equal rbegin/rend const iterators";
    HttpHeaders::const_reverse_iterator crend(headers->rend()), crbegin(headers->rbegin());
    EXPECT_TRUE(crend == crbegin) << "Empty container has equal rbegin/rend const iterators";

    {
        static char line1[] = " AcCePT : image/yourfacehere";
        static char line1v[] = "image/yourfacehere";
        headers->appendNormal(line1, sizeof(line1) - 1);

        static char line2[] = " next : \t\tlinejunk \t";
        static char line2v[] = "linejunk \t";
        headers->appendNormal(line2, sizeof(line2) - 1);

        static char line3[] = "FancY-PANTs::plop:-neuf-=vleem=";
        static char line3v[] = ":plop:-neuf-=vleem=";
        headers->appendNormal(line3, sizeof(line3) - 1);

        static char line4[] = "all-talk-no-walk:";
        static char line4v[] = "";
        headers->appendNormal(line4, sizeof(line4) - 1);

        static char line5[] = ":all-talk-no-walk";
        static char line5v[] = "all-talk-no-walk";
        headers->appendNormal(line5, sizeof(line5) - 1);

        static char line6[] = "  :";
        static char line6v[] = "";
        headers->appendNormal(line6, sizeof(line6) - 1);

        ASSERT_EQ(6, headers->size()) << "All entries accounted for";

        static char * values[] = {
            line6v,
            line5v,
            line4v,
            line3v,
            line2v,
            line1v
        };

        int i(0);
        HttpHeaders::const_reverse_iterator cend(headers->rend());
        for (HttpHeaders::const_reverse_iterator it(headers->rbegin());
             cend != it;
             ++it, ++i)
        {
            std::ostringstream str;
            str << "Const Iterator value # " << i << " was " << values[i];
            EXPECT_EQ((*it).second, values[i]) << str.str();
        }

        // Rewind, do non-consts
        i = 0;
        HttpHeaders::reverse_iterator end(headers->rend());
        for (HttpHeaders::reverse_iterator it(headers->rbegin());
             end != it;
             ++it, ++i)
        {
            std::ostringstream str;
            str << "Iterator value # " << i << " was " << values[i];
            EXPECT_EQ((*it).second, values[i]) << str.str();
        }
    }

    // release the implicit reference, causing the object to be released
    headers.reset();
}
