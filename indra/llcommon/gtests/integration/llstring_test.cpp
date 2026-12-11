/**
 * @file llstring_test.cpp
 * @author Adroit, Steve Linden, Tofu Linden
 * @date 2006-12-24
 * @brief Test cases of llstring.cpp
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

#include "llstring.h"

#include "support/llcommontest.h"
#include "support/StringVec.h"

TEST(LLString, StdStringConstructors)
{
    std::string llstr1;
    EXPECT_TRUE((llstr1.size() == 0) && llstr1.empty()) << "Empty std::string";

    std::string llstr2("Hello");
    EXPECT_TRUE((!strcmp(llstr2.c_str(), "Hello")) && (llstr2.size() == 5) && !llstr2.empty()) << "std::string = Hello";

    std::string llstr3(llstr2);
    EXPECT_TRUE((!strcmp(llstr3.c_str(), "Hello")) && (llstr3.size() == 5) && !llstr3.empty()) << "std::string = std::string(std::string)";

    std::string str("Hello World");
    std::string llstr4(str, 6);
    EXPECT_TRUE((!strcmp(llstr4.c_str(), "World")) && (llstr4.size() == 5) && !llstr4.empty()) << "std::string = std::string(s, size_type pos, size_type n = npos)";

    std::string llstr5(str, str.size());
    EXPECT_TRUE((llstr5.size() == 0) && llstr5.empty()) << "std::string = std::string(s, size_type pos, size_type n = npos)";

    std::string llstr6(5, 'A');
    EXPECT_TRUE((!strcmp(llstr6.c_str(), "AAAAA")) && (llstr6.size() == 5) && !llstr6.empty()) << "std::string = std::string(count, c)";

    std::string llstr7("Hello World", 5);
    EXPECT_TRUE((!strcmp(llstr7.c_str(), "Hello")) && (llstr7.size() == 5) && !llstr7.empty()) << "std::string(s, n)";

    std::string llstr8("Hello World", 6, 5);
    EXPECT_TRUE((!strcmp(llstr8.c_str(), "World")) && (llstr8.size() == 5) && !llstr8.empty()) << "std::string(s, n, count)";

    std::string llstr9("Hello World", sizeof("Hello World")-1, 5); // go past end
    EXPECT_TRUE((llstr9.size() == 0) && llstr9.empty()) << "std::string(s, n, count) goes past end";
}

TEST(LLString, IsValidIndex)
{
    std::string str("Len=5");
    EXPECT_TRUE(LLStringUtil::isValidIndex(str, 0) == true &&
                LLStringUtil::isValidIndex(str, 5) == true &&
                LLStringUtil::isValidIndex(str, 6) == false) << "isValidIndex failed";

    std::string str1;
    EXPECT_TRUE(LLStringUtil::isValidIndex(str1, 0) == false) << "isValidIndex failed fo rempty string";
}

TEST(LLString, TrimHead)
{
    std::string str_val("               Testing the extra whitespaces   ");
    LLStringUtil::trimHead(str_val);
    EXPECT_EQ(str_val, "Testing the extra whitespaces   ") << "1: trimHead failed";

    std::string str_val1("\n\t\r\n  Testing the extra whitespaces   ");
    LLStringUtil::trimHead(str_val1);
    EXPECT_EQ(str_val1, "Testing the extra whitespaces   ") << "2: trimHead failed";
}

TEST(LLString, TrimTail)
{
    std::string str_val("  Testing the   extra     whitespaces         ");
    LLStringUtil::trimTail(str_val);
    EXPECT_EQ(str_val, "  Testing the   extra     whitespaces") << "1: trimTail failed";

    std::string str_val1("\n  Testing the extra whitespaces  \n\t\r\n   ");
    LLStringUtil::trimTail(str_val1);
    EXPECT_EQ(str_val1, "\n  Testing the extra whitespaces") << "2: trimTail failed";
}


TEST(LLString, Trim)
{
    std::string str_val("  \t \r Testing the   extra     \r\n whitespaces     \n \t    ");
    LLStringUtil::trim(str_val);
    EXPECT_EQ(str_val, "Testing the   extra     \r\n whitespaces") << "1: trim failed";
}

TEST(LLString, Truncate)
{
    std::string str("Second LindenLabs");
    LLStringUtil::truncate(str, 6);
    EXPECT_EQ(str, "Second") << "1: truncate";

    // further truncate more than the length
    LLStringUtil::truncate(str, 0);
    EXPECT_EQ(str, "") << "2: truncate";
}

TEST(LLString, ToUpper)
{
    std::string str_val("SecondLife Source");
    LLStringUtil::toUpper(str_val);
    EXPECT_EQ(str_val, "SECONDLIFE SOURCE") << "toUpper failed";
}

TEST(LLString, ToLower)
{
    std::string str_val("SecondLife Source");
    LLStringUtil::toLower(str_val);
    EXPECT_EQ(str_val, "secondlife source") << "toLower failed";
}

TEST(LLString, IsHead)
{
    std::string str_val("Second");
    EXPECT_TRUE(LLStringUtil::isHead(str_val, "SecondLife Source") == true) << "1. isHead failed";
    EXPECT_TRUE(LLStringUtil::isHead(str_val, " SecondLife Source") == false) << "2. isHead failed";
    std::string str_val2("");
    EXPECT_TRUE(LLStringUtil::isHead(str_val2, "") == false) << "3. isHead failed";
}

TEST(LLString, AddRemoveCRLF)
{
    std::string str_val("Hello.\n\n Lindenlabs. \n This is \na simple test.\n");
    std::string orig_str_val(str_val);
    LLStringUtil::addCRLF(str_val);
    EXPECT_EQ(str_val, "Hello.\r\n\r\n Lindenlabs. \r\n This is \r\na simple test.\r\n") << "addCRLF failed";
    LLStringUtil::removeCRLF(str_val);
    EXPECT_EQ(str_val, orig_str_val) << "removeCRLF failed";
}

TEST(LLString, ReplaceTabsWithSpaces)
{
    std::string str_val("Hello.\n\n\t \t Lindenlabs. \t\t");
    std::string orig_str_val(str_val);
    LLStringUtil::replaceTabsWithSpaces(str_val, 1);
    EXPECT_EQ(str_val, "Hello.\n\n    Lindenlabs.   ") << "replaceTabsWithSpaces failed";
    LLStringUtil::replaceTabsWithSpaces(orig_str_val, 0);
    EXPECT_EQ(orig_str_val, "Hello.\n\n  Lindenlabs. ") << "replaceTabsWithSpaces failed for 0";

    str_val = "\t\t\t\t";
    LLStringUtil::replaceTabsWithSpaces(str_val, 0);
    EXPECT_EQ(str_val, "") << "replaceTabsWithSpaces failed for all tabs";
}

TEST(LLString, ReplaceNonstandardASCII)
{
    std::string str_val("Hello.\n\n\t\t\r\nLindenlabsX.");
    LLStringUtil::replaceNonstandardASCII(str_val, 'X');
    EXPECT_EQ(str_val, "Hello.\n\nXXX\nLindenlabsX.") << "replaceNonstandardASCII failed";
}

TEST(LLString, ReplaceChar)
{
    std::string str_val("Hello.\n\t\r\nABCDEFGHIABABAB");
    LLStringUtil::replaceChar(str_val, 'A', 'X');
    EXPECT_EQ(str_val, "Hello.\n\t\r\nXBCDEFGHIXBXBXB") << "1: replaceChar failed";
    std::string str_val1("Hello.\n\t\r\nABCDEFGHIABABAB");
}

TEST(LLString, ContainsNonprintable)
{
    std::string str_val("Hello.\n\r\t");
    EXPECT_TRUE(LLStringUtil::containsNonprintable(str_val) == true) << "containsNonprintable failed";

    str_val = "ABC ";
    EXPECT_TRUE(LLStringUtil::containsNonprintable(str_val) == false) << "containsNonprintable failed";
}

TEST(LLString, StripNonprintable)
{
    std::string str_val("Hello.\n\r\t Again!");
    LLStringUtil::stripNonprintable(str_val);
    EXPECT_EQ(str_val, "Hello. Again!") << "stripNonprintable failed";

    str_val = "\r\n\t\t";
    LLStringUtil::stripNonprintable(str_val);
    EXPECT_EQ(str_val, "") << "stripNonprintable resulting in empty string failed";

    str_val = "";
    LLStringUtil::stripNonprintable(str_val);
    EXPECT_EQ(str_val, "") << "stripNonprintable of empty string resulting in empty string failed";
}

TEST(LLString, ConvertToBOOL)
{
    bool value;
    std::string str_val("1");
    EXPECT_TRUE(LLStringUtil::convertToBOOL(str_val, value) && value) << "convertToBOOL 1 failed";
    str_val = "T";
    EXPECT_TRUE(LLStringUtil::convertToBOOL(str_val, value) && value) << "convertToBOOL T failed";
    str_val = "t";
    EXPECT_TRUE(LLStringUtil::convertToBOOL(str_val, value) && value) << "convertToBOOL t failed";
    str_val = "TRUE";
    EXPECT_TRUE(LLStringUtil::convertToBOOL(str_val, value) && value) << "convertToBOOL TRUE failed";
    str_val = "True";
    EXPECT_TRUE(LLStringUtil::convertToBOOL(str_val, value) && value) << "convertToBOOL True failed";
    str_val = "true";
    EXPECT_TRUE(LLStringUtil::convertToBOOL(str_val, value) && value) << "convertToBOOL true failed";

    str_val = "0";
    EXPECT_TRUE(LLStringUtil::convertToBOOL(str_val, value) && !value) << "convertToBOOL 0 failed";
    str_val = "F";
    EXPECT_TRUE(LLStringUtil::convertToBOOL(str_val, value) && !value) << "convertToBOOL F failed";
    str_val = "f";
    EXPECT_TRUE(LLStringUtil::convertToBOOL(str_val, value) && !value) << "convertToBOOL f failed";
    str_val = "FALSE";
    EXPECT_TRUE(LLStringUtil::convertToBOOL(str_val, value) && !value) << "convertToBOOL FASLE failed";
    str_val = "False";
    EXPECT_TRUE(LLStringUtil::convertToBOOL(str_val, value) && !value) << "convertToBOOL False failed";
    str_val = "false";
    EXPECT_TRUE(LLStringUtil::convertToBOOL(str_val, value) && !value) << "convertToBOOL false failed";

    str_val = "Tblah";
    EXPECT_TRUE(!LLStringUtil::convertToBOOL(str_val, value)) << "convertToBOOL false failed";
}

TEST(LLString, ConvertToU8)
{
    U8 value;
    std::string str_val("255");
    EXPECT_TRUE(LLStringUtil::convertToU8(str_val, value) && value == 255) << "1: convertToU8 failed";

    str_val = "0";
    EXPECT_TRUE(LLStringUtil::convertToU8(str_val, value) && value == 0) << "2: convertToU8 failed";

    str_val = "-1";
    EXPECT_TRUE(!LLStringUtil::convertToU8(str_val, value)) << "3: convertToU8 failed";

    str_val = "256"; // bigger than MAX_U8
    EXPECT_TRUE(!LLStringUtil::convertToU8(str_val, value)) << "4: convertToU8 failed";
}

TEST(LLString, ConvertToS8)
{
    S8 value;
    std::string str_val("127");
    EXPECT_TRUE(LLStringUtil::convertToS8(str_val, value) && value == 127) << "1: convertToS8 failed";

    str_val = "0";
    EXPECT_TRUE(LLStringUtil::convertToS8(str_val, value) && value == 0) << "2: convertToS8 failed";

    str_val = "-128";
    EXPECT_TRUE(LLStringUtil::convertToS8(str_val, value) && value == -128) << "3: convertToS8 failed";

    str_val = "128"; // bigger than MAX_S8
    EXPECT_TRUE(!LLStringUtil::convertToS8(str_val, value)) << "4: convertToS8 failed";

    str_val = "-129";
    EXPECT_TRUE(!LLStringUtil::convertToS8(str_val, value)) << "5: convertToS8 failed";
}

TEST(LLString, ConvertToS16)
{
    S16 value;
    std::string str_val("32767");
    EXPECT_TRUE(LLStringUtil::convertToS16(str_val, value) && value == 32767) << "1: convertToS16 failed";

    str_val = "0";
    EXPECT_TRUE(LLStringUtil::convertToS16(str_val, value) && value == 0) << "2: convertToS16 failed";

    str_val = "-32768";
    EXPECT_TRUE(LLStringUtil::convertToS16(str_val, value) && value == -32768) << "3: convertToS16 failed";

    str_val = "32768";
    EXPECT_TRUE(!LLStringUtil::convertToS16(str_val, value)) << "4: convertToS16 failed";

    str_val = "-32769";
    EXPECT_TRUE(!LLStringUtil::convertToS16(str_val, value)) << "5: convertToS16 failed";
}

TEST(LLString, ConvertToU16)
{
    U16 value;
    std::string str_val("65535"); //0xFFFF
    EXPECT_TRUE(LLStringUtil::convertToU16(str_val, value) && value == 65535) << "1: convertToU16 failed";

    str_val = "0";
    EXPECT_TRUE(LLStringUtil::convertToU16(str_val, value) && value == 0) << "2: convertToU16 failed";

    str_val = "-1";
    EXPECT_TRUE(!LLStringUtil::convertToU16(str_val, value)) << "3: convertToU16 failed";

    str_val = "65536";
    EXPECT_TRUE(!LLStringUtil::convertToU16(str_val, value)) << "4: convertToU16 failed";
}

TEST(LLString, ConvertToU32)
{
    U32 value;
    std::string str_val("4294967295"); //0xFFFFFFFF
    EXPECT_TRUE(LLStringUtil::convertToU32(str_val, value) && value == 4294967295UL) << "1: convertToU32 failed";

    str_val = "0";
    EXPECT_TRUE(LLStringUtil::convertToU32(str_val, value) && value == 0) << "2: convertToU32 failed";

    str_val = "4294967296";
    EXPECT_TRUE(!LLStringUtil::convertToU32(str_val, value)) << "3: convertToU32 failed";
}

TEST(LLString, ConvertToS32)
{
    S32 value;
    std::string str_val("2147483647"); //0x7FFFFFFF
    EXPECT_TRUE(LLStringUtil::convertToS32(str_val, value) && value == 2147483647) << "1: convertToS32 failed";

    str_val = "0";
    EXPECT_TRUE(LLStringUtil::convertToS32(str_val, value) && value == 0) << "2: convertToS32 failed";

    // Avoid "unary minus operator applied to unsigned type" warning on VC++. JC
    S32 min_val = -2147483647 - 1;
    str_val = "-2147483648";
    EXPECT_TRUE(LLStringUtil::convertToS32(str_val, value)  && value == min_val) << "3: convertToS32 failed";

    str_val = "2147483648";
    EXPECT_TRUE(!LLStringUtil::convertToS32(str_val, value)) << "4: convertToS32 failed";

    str_val = "-2147483649";
    EXPECT_TRUE(!LLStringUtil::convertToS32(str_val, value)) << "5: convertToS32 failed";
}

TEST(LLString, ConvertToF32)
{
    F32 value;
    std::string str_val("2147483647"); //0x7FFFFFFF
    EXPECT_TRUE(LLStringUtil::convertToF32(str_val, value) && value == 2147483647.f) << "1: convertToF32 failed";

    str_val = "0";
    EXPECT_TRUE(LLStringUtil::convertToF32(str_val, value) && value == 0) << "2: convertToF32 failed";

    /* Need to find max/min F32 values
    str_val = "-2147483648";
    EXPECT_TRUE(LLStringUtil::convertToF32(str_val, value)  && value == -2147483648) << "3: convertToF32 failed";

    str_val = "2147483648";
    EXPECT_TRUE(!LLStringUtil::convertToF32(str_val, value)) << "4: convertToF32 failed";

    str_val = "-2147483649";
    EXPECT_TRUE(!LLStringUtil::convertToF32(str_val, value)) << "5: convertToF32 failed";
    */
}

TEST(LLString, ConvertToF64)
{
    F64 value;
    std::string str_val("9223372036854775807"); //0x7FFFFFFFFFFFFFFF
    EXPECT_TRUE(LLStringUtil::convertToF64(str_val, value) && value == 9223372036854775807.0) << "1: convertToF64 failed";

    str_val = "0";
    EXPECT_TRUE(LLStringUtil::convertToF64(str_val, value) && value == 0.0F) << "2: convertToF64 failed";

    /* Need to find max/min F64 values
    str_val = "-2147483648";
    EXPECT_TRUE(LLStringUtil::convertToF32(str_val, value)  && value == -2147483648) << "3: convertToF32 failed";

    str_val = "2147483648";
    EXPECT_TRUE(!LLStringUtil::convertToF32(str_val, value)) << "4: convertToF32 failed";

    str_val = "-2147483649";
    EXPECT_TRUE(!LLStringUtil::convertToF32(str_val, value)) << "5: convertToF32 failed";
    */
}

TEST(LLString, CompareStrings)
{
    const char* str1 = NULL;
    const char* str2 = NULL;

    EXPECT_TRUE(LLStringUtil::compareStrings(str1, str2) == 0) << "1: compareStrings failed";
    str2 = "A";
    EXPECT_TRUE(LLStringUtil::compareStrings(str1, str2) > 0) << "2: compareStrings failed";
    EXPECT_TRUE(LLStringUtil::compareStrings(str2, str1) < 0) << "3: compareStrings failed";

    str1 = "A is smaller than B";
    str2 = "B is greater than A";
    EXPECT_TRUE(LLStringUtil::compareStrings(str1, str2) < 0) << "4: compareStrings failed";

    str2 = "A is smaller than B";
    EXPECT_TRUE(LLStringUtil::compareStrings(str1, str2) == 0) << "5: compareStrings failed";
}

TEST(LLString, CompareInsensitive)
{
    const char* str1 = NULL;
    const char* str2 = NULL;

    EXPECT_TRUE(LLStringUtil::compareInsensitive(str1, str2) == 0) << "1: compareInsensitive failed";
    str2 = "A";
    EXPECT_TRUE(LLStringUtil::compareInsensitive(str1, str2) > 0) << "2: compareInsensitive failed";
    EXPECT_TRUE(LLStringUtil::compareInsensitive(str2, str1) < 0) << "3: compareInsensitive failed";

    str1 = "A is equal to a";
    str2 = "a is EQUAL to A";
    EXPECT_TRUE(LLStringUtil::compareInsensitive(str1, str2) == 0) << "4: compareInsensitive failed";
}

TEST(LLString, CompareDict)
{
    std::string lhs_str("PROgraM12files");
    std::string rhs_str("PROgram12Files");
    EXPECT_TRUE(LLStringUtil::compareDict(lhs_str, rhs_str) < 0) << "compareDict 1 failed";
    EXPECT_TRUE(LLStringUtil::precedesDict(lhs_str, rhs_str) == true) << "precedesDict 1 failed";

    lhs_str = "PROgram12Files";
    rhs_str = "PROgram12Files";
    EXPECT_TRUE(LLStringUtil::compareDict(lhs_str, rhs_str) == 0) << "compareDict 2 failed";
    EXPECT_TRUE(LLStringUtil::precedesDict(lhs_str, rhs_str) == false) << "precedesDict 2 failed";

    lhs_str = "PROgram12Files";
    rhs_str = "PROgRAM12FILES";
    EXPECT_TRUE(LLStringUtil::compareDict(lhs_str, rhs_str) > 0) << "compareDict 3 failed";
    EXPECT_TRUE(LLStringUtil::precedesDict(lhs_str, rhs_str) == false) << "precedesDict 3 failed";
}

TEST(LLString, Copy)
{
    char str1[] = "First String...";
    char str2[100];

    LLStringUtil::copy(str2, str1, 100);
    EXPECT_TRUE(strcmp(str2, str1) == 0) << "LLStringUtil::copy with enough dest length failed";
    LLStringUtil::copy(str2, str1, sizeof("First"));
    EXPECT_TRUE(strcmp(str2, "First") == 0) << "LLStringUtil::copy with less dest length failed";
}

TEST(LLString, CopyInto)
{
    std::string str1 = "This is the sentence...";
    std::string str2 = "This is the ";
    std::string str3 = "first ";
    std::string str4 = "This is the first sentence...";
    std::string str5 = "This is the sentence...first ";
    std::string dest;

    dest = str1;
    LLStringUtil::copyInto(dest, str3, str2.length());
    EXPECT_TRUE(dest == str4) << "LLStringUtil::copyInto insert failed";

    dest = str1;
    LLStringUtil::copyInto(dest, str3, dest.length());
    EXPECT_TRUE(dest == str5) << "LLStringUtil::copyInto append failed";
}

TEST(LLString, StripInvalidXML)
{
    std::string stripped;

    // Plain US ASCII text, including spaces and punctuation,
    // should not be altered.
    std::string simple_text = "Hello, world!";
    stripped = LLStringFn::strip_invalid_xml(simple_text);
    EXPECT_TRUE(stripped == simple_text) << "Simple text passed unchanged";

    // Control characters should be removed
    // except for 0x09, 0x0a, 0x0d
    std::string control_chars;
    for (char c = 0x01; c < 0x20; c++)
    {
        control_chars.push_back(c);
    }
    std::string allowed_control_chars;
    allowed_control_chars.push_back( (char)0x09 );
    allowed_control_chars.push_back( (char)0x0a );
    allowed_control_chars.push_back( (char)0x0d );

    stripped = LLStringFn::strip_invalid_xml(control_chars);
    EXPECT_TRUE(stripped == allowed_control_chars) << "Only tab, LF, CR control characters allowed";

    // UTF-8 should be passed intact, including high byte
    // characters.  Try Francais (with C squiggle cedilla)
    std::string french = "Fran";
    french.push_back( (char)0xC3 );
    french.push_back( (char)0xA7 );
    french += "ais";
    stripped = LLStringFn::strip_invalid_xml( french );
    EXPECT_TRUE(french == stripped) << "UTF-8 high byte text is allowed";
}

TEST(LLString, Format)
{
    // Test LLStringUtil::format() string interpolation
    LLStringUtil::format_map_t fmt_map;
    std::string s;
    int subcount;

    fmt_map["[TRICK1]"] = "[A]";
    fmt_map["[A]"] = "a";
    fmt_map["[B]"] = "b";
    fmt_map["[AAA]"] = "aaa";
    fmt_map["[BBB]"] = "bbb";
    fmt_map["[TRICK2]"] = "[A]";
    fmt_map["[EXPLOIT]"] = "!!!!!!!!!!!![EXPLOIT]!!!!!!!!!!!!";
    fmt_map["[KEYLONGER]"] = "short";
    fmt_map["[KEYSHORTER]"] = "Am I not a long string?";
    fmt_map["?"] = "?";
    fmt_map["[DELETE]"] = "";
    fmt_map["[]"] = "[]"; // doesn't do a substitution, but shouldn't crash either

    for (LLStringUtil::format_map_t::const_iterator iter = fmt_map.begin(); iter != fmt_map.end(); ++iter)
    {
        // Test when source string is entirely one key
        std::string s1 = (std::string)iter->first;
        std::string s2 = (std::string)iter->second;
        subcount = LLStringUtil::format(s1, fmt_map);
        EXPECT_EQ(s1, s2) << "LLStringUtil::format: Raw interpolation result";
        if (s1 == "?" || s1 == "[]") // no interp expected
        {
            EXPECT_EQ(0, subcount) << "LLStringUtil::format: Raw interpolation result count";
        }
        else
        {
            EXPECT_EQ(1, subcount) << "LLStringUtil::format: Raw interpolation result count";
        }
    }

    for (LLStringUtil::format_map_t::const_iterator iter = fmt_map.begin(); iter != fmt_map.end(); ++iter)
    {
        // Test when source string is one key, duplicated
        std::string s1 = (std::string)iter->first;
        std::string s2 = (std::string)iter->second;
        s = s1 + s1 + s1 + s1;
        subcount = LLStringUtil::format(s, fmt_map);
        EXPECT_EQ(s, s2 + s2 + s2 + s2) << "LLStringUtil::format: Rawx4 interpolation result";
        if (s1 == "?" || s1 == "[]") // no interp expected
        {
            EXPECT_EQ(0, subcount) << "LLStringUtil::format: Rawx4 interpolation result count";
        }
        else
        {
            EXPECT_EQ(4, subcount) << "LLStringUtil::format: Rawx4 interpolation result count";
        }
    }

    // Test when source string has no keys
    std::string srcs = "!!!!!!!!!!!!!!!!";
    s = srcs;
    subcount = LLStringUtil::format(s, fmt_map);
    EXPECT_EQ(s, srcs) << "LLStringUtil::format: No key test result";
    EXPECT_EQ(0, subcount) << "LLStringUtil::format: No key test result count";

    // Test when source string has no keys and is empty
    std::string srcs3;
    s = srcs3;
    subcount = LLStringUtil::format(s, fmt_map);
    EXPECT_TRUE(s.empty()) << "LLStringUtil::format: No key test3 result";
    EXPECT_EQ(0, subcount) << "LLStringUtil::format: No key test3 result count";

    // Test a substitution where a key is substituted with blankness
    std::string srcs2 = "[DELETE]";
    s = srcs2;
    subcount = LLStringUtil::format(s, fmt_map);
    EXPECT_TRUE(s.empty()) << "LLStringUtil::format: Delete key test2 result";
    EXPECT_EQ(1, subcount) << "LLStringUtil::format: Delete key test2 result count";

    // Test an assorted substitution
    std::string srcs4 = "[TRICK1][A][B][AAA][BBB][TRICK2][KEYLONGER][KEYSHORTER]?[DELETE]";
    s = srcs4;
    subcount = LLStringUtil::format(s, fmt_map);
    EXPECT_EQ(s, "[A]abaaabbb[A]shortAm I not a long string??") << "LLStringUtil::format: Assorted Test1 result";
    EXPECT_EQ(9, subcount) << "LLStringUtil::format: Assorted Test1 result count";

    // Test an assorted substitution
    std::string srcs5 = "[DELETE]?[KEYSHORTER][KEYLONGER][TRICK2][BBB][AAA][B][A][TRICK1]";
    s = srcs5;
    subcount = LLStringUtil::format(s, fmt_map);
    EXPECT_EQ(s, "?Am I not a long string?short[A]bbbaaaba[A]") << "LLStringUtil::format: Assorted Test2 result";
    EXPECT_EQ(9, subcount) << "LLStringUtil::format: Assorted Test2 result count";

    // Test on nested brackets
    std::string srcs6 = "[[TRICK1]][[A]][[B]][[AAA]][[BBB]][[TRICK2]][[KEYLONGER]][[KEYSHORTER]]?[[DELETE]]";
    s = srcs6;
    subcount = LLStringUtil::format(s, fmt_map);
    EXPECT_EQ(s, "[[A]][a][b][aaa][bbb][[A]][short][Am I not a long string?]?[]") << "LLStringUtil::format: Assorted Test2 result";
    EXPECT_EQ(9, subcount) << "LLStringUtil::format: Assorted Test2 result count";


    // Test an assorted substitution
    std::string srcs8 = "foo[DELETE]bar?";
    s = srcs8;
    subcount = LLStringUtil::format(s, fmt_map);
    EXPECT_EQ(s, "foobar?") << "LLStringUtil::format: Assorted Test3 result";
    EXPECT_EQ(1, subcount) << "LLStringUtil::format: Assorted Test3 result count";
}

TEST(LLString, FormatBlankMap)
{
    // Test LLStringUtil::format() string interpolation
    LLStringUtil::format_map_t blank_fmt_map;
    std::string s;
    int subcount;

    // Test substituting out of a blank format_map
    std::string srcs6 = "12345";
    s = srcs6;
    subcount = LLStringUtil::format(s, blank_fmt_map);
    EXPECT_EQ(s, "12345") << "LLStringUtil::format: Blankfmt Test1 result";
    EXPECT_EQ(0, subcount) << "LLStringUtil::format: Blankfmt Test1 result count";

    // Test substituting a blank string out of a blank format_map
    std::string srcs7;
    s = srcs7;
    subcount = LLStringUtil::format(s, blank_fmt_map);
    EXPECT_TRUE(s.empty()) << "LLStringUtil::format: Blankfmt Test2 result";
    EXPECT_EQ(0, subcount) << "LLStringUtil::format: Blankfmt Test2 result count";
}

TEST(LLString, FormatNastyMap)
{
    // Test that incorrect LLStringUtil::format() use does not explode.
    LLStringUtil::format_map_t nasty_fmt_map;
    std::string s;
    int subcount;

    nasty_fmt_map[""] = "never used"; // see, this is nasty.

    // Test substituting out of a nasty format_map
    std::string srcs6 = "12345";
    s = srcs6;
    subcount = LLStringUtil::format(s, nasty_fmt_map);
    EXPECT_EQ(s, "12345") << "LLStringUtil::format: Nastyfmt Test1 result";
    EXPECT_EQ(0, subcount) << "LLStringUtil::format: Nastyfmt Test1 result count";

    // Test substituting a blank string out of a nasty format_map
    std::string srcs7;
    s = srcs7;
    subcount = LLStringUtil::format(s, nasty_fmt_map);
    EXPECT_TRUE(s.empty()) << "LLStringUtil::format: Nastyfmt Test2 result";
    EXPECT_EQ(0, subcount) << "LLStringUtil::format: Nastyfmt Test2 result count";
}

TEST(LLString, StartsWith)
{
    // Make sure startsWith works
    std::string string("anybody in there?");
    std::string substr("anybody");
    EXPECT_TRUE(LLStringUtil::startsWith(string, substr)) << "startsWith works.";
}

TEST(LLString, StartsWithFails)
{
    // Make sure startsWith correctly fails
    std::string string("anybody in there?");
    std::string substr("there");
    EXPECT_TRUE(!LLStringUtil::startsWith(string, substr)) << "startsWith fails.";
}

TEST(LLString, StartsWithEmpty)
{
    // startsWith fails on empty strings
    std::string value("anybody in there?");
    std::string empty;
    EXPECT_TRUE(!LLStringUtil::startsWith(value, empty)) << "empty string.";
    EXPECT_TRUE(!LLStringUtil::startsWith(empty, value)) << "empty substr.";
    EXPECT_TRUE(!LLStringUtil::startsWith(empty, empty)) << "empty everything.";
}

TEST(LLString, EndsWith)
{
    // Make sure endsWith works correctly
    std::string string("anybody in there?");
    std::string substr("there?");
    EXPECT_TRUE(LLStringUtil::endsWith(string, substr)) << "endsWith works.";
}

TEST(LLString, EndsWithFails)
{
    // Make sure endsWith correctly fails
    std::string string("anybody in there?");
    std::string substr("anybody");
    EXPECT_TRUE(!LLStringUtil::endsWith(string, substr)) << "endsWith fails.";
    substr = "there";
    EXPECT_TRUE(!LLStringUtil::endsWith(string, substr)) << "endsWith fails.";
    substr = "ther?";
    EXPECT_TRUE(!LLStringUtil::endsWith(string, substr)) << "endsWith fails.";
}

TEST(LLString, EndsWithEmpty)
{
    // endsWith fails on empty strings
    std::string value("anybody in there?");
    std::string empty;
    EXPECT_TRUE(!LLStringUtil::endsWith(value, empty)) << "empty string.";
    EXPECT_TRUE(!LLStringUtil::endsWith(empty, value)) << "empty substr.";
    EXPECT_TRUE(!LLStringUtil::endsWith(empty, empty)) << "empty everything.";
}

// getTokens("delims")
TEST(LLString, GetTokensDelims)
{
    EXPECT_EQ(LLStringUtil::getTokens("", " "), StringVec()) << "empty string";
    EXPECT_EQ(LLStringUtil::getTokens("   \r\n   ", " \r\n"), StringVec()) << "only delims";
    EXPECT_EQ(LLStringUtil::getTokens(",,, one ,,,", ","), StringVec{"one"}) << "sequence of delims";
    // nat considers this a dubious implementation side effect, but I'd
    // hate to change it now...
    EXPECT_EQ(LLStringUtil::getTokens(", ,, , one ,,,", ","), (StringVec{ "", "", "one" })) << "noncontiguous tokens";
    EXPECT_EQ(LLStringUtil::getTokens(",    one  ,  two  ,", ","), (StringVec{"one", "two"})) << "space-padded tokens";
    EXPECT_EQ(LLStringUtil::getTokens("one", ","), StringVec{ "one" }) << "no delims";
}

namespace
{

// Shorthand for verifying that getTokens() behaves the same when you
// don't pass a string of escape characters, when you pass an empty string
// (different overloads), and when you pass a string of characters that
// aren't actually present.
::testing::AssertionResult ensure_getTokens(const std::string& desc,
                                            const std::string& string,
                                            const std::string& drop_delims,
                                            const std::string& keep_delims,
                                            const std::string& quotes,
                                            const std::vector<std::string>& expect)
{
    struct Variant
    {
        const char* suffix;
        StringVec actual;
    } variants[] = {
        { " - no esc",     LLStringUtil::getTokens(string, drop_delims, keep_delims, quotes) },
        { " - empty esc",  LLStringUtil::getTokens(string, drop_delims, keep_delims, quotes, "") },
        { " - unused esc", LLStringUtil::getTokens(string, drop_delims, keep_delims, quotes, "!") },
    };
    for (const auto& variant : variants)
    {
        if (variant.actual != expect)
        {
            // StringVec's operator<<() is global, which AssertionResult's
            // operator<<() can't find by ADL: format it here.
            std::ostringstream msg;
            msg << desc << variant.suffix << ": actual " << variant.actual
                << ", expected " << expect;
            return ::testing::AssertionFailure() << msg.str();
        }
    }
    return ::testing::AssertionSuccess();
}

::testing::AssertionResult ensure_getTokens(const std::string& desc,
                                            const std::string& string,
                                            const std::string& drop_delims,
                                            const std::string& keep_delims,
                                            const std::vector<std::string>& expect)
{
    return ensure_getTokens(desc, string, drop_delims, keep_delims, "", expect);
}

} // anonymous namespace

// getTokens("delims", etc.)
TEST(LLString, GetTokensDelimsEtc)
{
    // Signatures to test in this method:
    // getTokens(string, drop_delims, keep_delims [, quotes [, escapes]])
    // If you omit keep_delims, you get the older function (test above).

    // cases like the getTokens(string, delims) tests above
    EXPECT_TRUE(ensure_getTokens("empty string", "", " ", "", StringVec()));
    EXPECT_TRUE(ensure_getTokens("only delims",
                                 "   \r\n   ", " \r\n", "", StringVec()));
    EXPECT_TRUE(ensure_getTokens("sequence of delims",
                                 ",,, one ,,,", ", ", "", StringVec{"one"}));
    // Note contrast with the case in the previous method
    EXPECT_TRUE(ensure_getTokens("noncontiguous tokens",
                                 ", ,, , one ,,,", ", ", "", StringVec{"one"}));
    EXPECT_TRUE(ensure_getTokens("space-padded tokens",
                                 ",    one  ,  two  ,", ", ", "",
                                 StringVec{"one", "two"}));
    EXPECT_TRUE(ensure_getTokens("no delims", "one", ",", "", StringVec{ "one" }));

    // drop_delims vs. keep_delims
    EXPECT_TRUE(ensure_getTokens("arithmetic",
                                 " ab+def  / xx*  yy ", " ", "+-*/", { "ab", "+", "def", "/", "xx", "*", "yy" }));

    // quotes
    EXPECT_TRUE(ensure_getTokens("no quotes",
                                 "She said, \"Don't go.\"", " ", ",", "", { "She", "said", ",", "\"Don't", "go.\"" }));
    EXPECT_TRUE(ensure_getTokens("quotes",
                                 "She said, \"Don't go.\"", " ", ",", "\"", { "She", "said", ",", "Don't go." }));
    EXPECT_TRUE(ensure_getTokens("quotes and delims",
                                 "run c:/'Documents and Settings'/someone", " ", "", "'",
                                 { "run", "c:/Documents and Settings/someone" }));
    EXPECT_TRUE(ensure_getTokens("unmatched quote",
                                 "baby don't leave", " ", "", "'", { "baby", "don't", "leave" }));
    EXPECT_TRUE(ensure_getTokens("adjacent quoted",
                                 "abc'def \"ghi'\"jkl' mno\"pqr", " ", "", "\"'", { "abcdef \"ghijkl' mnopqr" }));
    EXPECT_TRUE(ensure_getTokens("quoted empty string",
                                 "--set SomeVar ''", " ", "", "'", { "--set", "SomeVar", "" }));

    // escapes
    // Don't use backslash as an escape for these tests -- you'll go nuts
    // between the C++ string scanner and getTokens() escapes. Test with
    // something else!
    EXPECT_EQ(LLStringUtil::getTokens("^ a - dog^-gone^ phrase", " ", "-", "", "^"),
              (StringVec{ " a", "-", "dog-gone phrase" })) << "escaped delims";
    EXPECT_EQ(LLStringUtil::getTokens("say: 'this isn^'t w^orking'.", " ", "", "'", "^"),
              (StringVec{ "say:", "this isn't working." })) << "escaped quotes";
    EXPECT_EQ(LLStringUtil::getTokens("want x^^2", " ", "", "", "^"), (StringVec{ "want", "x^2" })) << "escaped escape";
    EXPECT_EQ(LLStringUtil::getTokens("it's^ up there^", " ", "", "'", "^"), (StringVec{ "it's up", "there^" })) << "escape at end";
}
