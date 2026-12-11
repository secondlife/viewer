/**
 * @file llstreamtools_test.cpp
 * @author Adroit
 * @date February 2007
 * @brief llstreamtools test cases.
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
#include "llstreamtools.h"

#include "support/llcommontest.h"


//test cases for skip_whitespace()
TEST(LLStreamTools, SkipWhitespace)
{
    char arr[255];
    std::string str;
    std::string expected_result;
    std::string actual_result;
    std::istringstream is;

    is.str(str = "");
    EXPECT_TRUE(false == skip_whitespace(is)) << "skip_whitespace: empty string";

    is.clear();
    is.str(str = " SecondLife is a 3D World");
    skip_whitespace(is);
    is.get(arr, 255, '\0');
    expected_result = "SecondLife is a 3D World";
    EXPECT_EQ(arr, expected_result) << "skip_whitespace: space";

    is.clear();
    is.str(str = "\t          \tSecondLife is a 3D World");
    skip_whitespace(is);
    is.get(arr, 255, '\0');
    expected_result = "SecondLife is a 3D World";
    EXPECT_EQ(arr, expected_result) << "skip_whitespace: space and tabs";

    is.clear();
    is.str(str = "\t          \tSecondLife is a 3D World       ");
    skip_whitespace(is);
    is.get(arr, 255, '\0');
    expected_result = "SecondLife is a 3D World       ";
    EXPECT_EQ(arr, expected_result) << "skip_whitespace: space at end";

    is.clear();
    is.str(str = "\t \r\nSecondLife is a 3D World");
    skip_whitespace(is);
    is.get(arr, 255, '\0');
    expected_result = "\r\nSecondLife is a 3D World";
    EXPECT_EQ(arr, expected_result) << "skip_whitespace: space at end";
}

//testcases for skip_emptyspaces()
TEST(LLStreamTools, SkipEmptyspace)
{
    char arr[255];
    std::string str;
    std::string expected_result;
    std::string actual_result;
    std::istringstream is;
    bool ret;

    is.clear();
    is.str(str = "  \tSecondLife is a 3D World.\n");
    skip_emptyspace(is);
    is.get(arr, 255, '\0');
    expected_result = "SecondLife is a 3D World.\n";
    EXPECT_EQ(arr, expected_result) << "skip_emptyspace: space and tabs";

    is.clear();
    is.str(str = "  \t\r\n    \r    SecondLife is a 3D World.\n");
    skip_emptyspace(is);
    is.get(arr, 255, '\0');
    expected_result = "SecondLife is a 3D World.\n";
    EXPECT_EQ(arr, expected_result) << "skip_emptyspace: space, tabs, carriage return, newline";

    is.clear();
    is.str(str = "");
    ret = skip_emptyspace(is);
    is.get(arr, 255, '\0');
    EXPECT_TRUE(ret == false) << "skip_emptyspace: empty string";

    is.clear();
    is.str(str = "  \r\n  \t ");
    ret = skip_emptyspace(is);
    is.get(arr, 255, '\0');
    EXPECT_TRUE(ret == false) << "skip_emptyspace: space newline empty";
}

//testcases for skip_comments_and_emptyspace()
TEST(LLStreamTools, SkipCommentsAndEmptyspace)
{
    char arr[255];
    std::string str;
    std::string expected_result;
    std::string actual_result;
    std::istringstream is;
    bool ret;

    is.clear();
    is.str(str = "  \t\r\n    \r    SecondLife is a 3D World.\n");
    skip_comments_and_emptyspace(is);
    is.get(arr, 255, '\0');
    expected_result = "SecondLife is a 3D World.\n";
    EXPECT_EQ(arr, expected_result) << "skip_comments_and_emptyspace: space, tabs, carriage return, newline";

    is.clear();
    is.str(str = "#    \r\n    SecondLife is a 3D World.");
    skip_comments_and_emptyspace(is);
    is.get(arr, 255, '\0');
    expected_result = "SecondLife is a 3D World.";
    EXPECT_EQ(arr, expected_result) << "skip_comments_and_emptyspace: skip comment - 1";

    is.clear();
    is.str(str = "#    \r\n  #  SecondLife is a 3D World. ##");
    EXPECT_TRUE(! skip_comments_and_emptyspace(is)) << "should not be good()";
    EXPECT_TRUE(is.eof()) << "should be at eof()";
    // don't get(): given bad state, we can't rely on results

    is.clear();
    is.str(str = " \r\n  SecondLife is a 3D World. ##");
    skip_comments_and_emptyspace(is);
    is.get(arr, 255, '\0');
    expected_result = "SecondLife is a 3D World. ##";
    EXPECT_EQ(arr, expected_result) << "skip_comments_and_emptyspace: skip comment - 3";

    is.clear();
    is.str(str = "");
    ret = skip_comments_and_emptyspace(is);
    EXPECT_TRUE(! ret) << "skip_comments_and_emptyspace: empty string";

    is.clear();
    is.str(str = "  \r\n  \t # SecondLife is a 3D World");
    ret = skip_comments_and_emptyspace(is);
    EXPECT_TRUE(! ret) << "skip_comments_and_emptyspace: space newline comment empty";
}

//testcases for skip_line()
TEST(LLStreamTools, SkipLine)
{
    char arr[255];
    std::string str;
    std::string expected_result;
    std::string actual_result;
    std::istringstream is;
    bool ret;

    is.clear();
    is.str(str = "SecondLife is a 3D World.\n\n It provides an opportunity to the site \nuser to perform real life activities in virtual world.");
    skip_line(is);
    is.get(arr, 255, '\0');
    expected_result = "\n It provides an opportunity to the site \nuser to perform real life activities in virtual world.";
    EXPECT_EQ(arr, expected_result) << "skip_line: 1 newline";

    is.clear();
    is.str(expected_result);
    skip_line(is);
    is.get(arr, 255, '\0');
    expected_result = " It provides an opportunity to the site \nuser to perform real life activities in virtual world.";
    EXPECT_EQ(arr, expected_result) << "skip_line: 2 newline";

    is.clear();
    is.str(expected_result);
    skip_line(is);
    is.get(arr, 255, '\0');
    expected_result = "user to perform real life activities in virtual world.";
    EXPECT_EQ(arr, expected_result) << "skip_line: 3 newline";

    is.clear();
    is.str(str = "");
    ret = skip_line(is);
    EXPECT_TRUE(ret == false) << "skip_line: empty string";
}


// testcases for skip_to_next_word()
TEST(LLStreamTools, SkipToNextWord)
{
    char arr[255];
    std::string str;
    std::string expected_result;
    std::string actual_result;
    std::istringstream is;
    bool ret;

    is.clear();
    is.str(str = "SecondLife is a 3D_World.\n\n It-provides an opportunity to the site \nuser to perform real life activities in virtual world.");
    skip_to_next_word(is); // get past SecondLife
    is.get(arr, 255, '\0');
    expected_result = "is a 3D_World.\n\n It-provides an opportunity to the site \nuser to perform real life activities in virtual world.";
    EXPECT_EQ(arr, expected_result) << "skip_to_next_word: 1";

    is.clear();
    is.str(expected_result);
    skip_to_next_word(is); // get past is
    skip_to_next_word(is); // get past a
    skip_to_next_word(is); // get past 3D_World.\n\n
    is.get(arr, 255, '\0');
    expected_result = "It-provides an opportunity to the site \nuser to perform real life activities in virtual world.";
    EXPECT_EQ(arr, expected_result) << "skip_to_next_word: get past .\n\n 2";

    is.clear();
    is.str(expected_result);
    skip_to_next_word(is); // get past It-
    expected_result = "provides an opportunity to the site \nuser to perform real life activities in virtual world.";
    is.get(arr, 255, '\0');
    EXPECT_EQ(arr, expected_result) << "skip_to_next_word: get past -";

    is.clear();
    is.str(str = "");
    ret = skip_to_next_word(is);
    EXPECT_TRUE(ret == false) << "skip_line: empty string";

    is.clear();
    is.str(str = "                   \r\n\r\n");
    ret = skip_to_next_word(is);
    EXPECT_TRUE(ret == false) << "skip_line: space new lines";
}


//testcases for skip_to_end_of_next_keyword()
TEST(LLStreamTools, SkipToEndOfNextKeyword)
{
    char arr[255];
    std::string str;
    std::string expected_result;
    std::string actual_result;
    std::istringstream is;
    bool ret;

    is.clear();
    is.str(str = "FIRSTKEY followed by second delimiter\nSECONDKEY\t SecondValue followed by third delimiter   \nSECONDKEY\nFOURTHKEY FOURTHVALUEis a 3DWorld.");
    ret = skip_to_end_of_next_keyword("FIRSTKEY", is);
    is.get(arr, 255, '\0');
    expected_result = " followed by second delimiter\nSECONDKEY\t SecondValue followed by third delimiter   \nSECONDKEY\nFOURTHKEY FOURTHVALUEis a 3DWorld.";
    EXPECT_EQ(arr, expected_result) << "skip_to_end_of_next_keyword: 1";

    is.clear();
    is.str(expected_result);
    ret = skip_to_end_of_next_keyword("SECONDKEY", is);
    is.get(arr, 255, '\0');
    expected_result = "\t SecondValue followed by third delimiter   \nSECONDKEY\nFOURTHKEY FOURTHVALUEis a 3DWorld.";
    EXPECT_EQ(arr, expected_result) << "skip_to_end_of_next_keyword: 2";

    is.clear();
    is.str(expected_result);
    ret = skip_to_end_of_next_keyword("SECONDKEY", is);
    is.get(arr, 255, '\0');
    expected_result = "\nFOURTHKEY FOURTHVALUEis a 3DWorld.";
    EXPECT_EQ(arr, expected_result) << "skip_to_end_of_next_keyword: 3";

    is.clear();
    is.str(expected_result);
    ret = skip_to_end_of_next_keyword("FOURTHKEY", is);
    is.get(arr, 255, '\0');
    expected_result = " FOURTHVALUEis a 3DWorld.";
    EXPECT_EQ(arr, expected_result) << "skip_to_end_of_next_keyword: 4";

    is.clear();
    is.str(str = "{should be skipped as newline/space/tab does not follow but this one should be picked\n { Does it?\n");
    ret = skip_to_end_of_next_keyword("{", is);
    is.get(arr, 255, '\0');
    expected_result = " Does it?\n";
    EXPECT_EQ(arr, expected_result) << "skip_to_end_of_next_keyword: multiple delim matches on same line";

    is.clear();
    is.str(str = "Delim { could not be found at start");
    ret = skip_to_end_of_next_keyword("{", is);
    EXPECT_TRUE(ret == false) << "skip_to_end_of_next_keyword: delim should not be present";

    is.clear();
    is.str(str = "Empty Delim");
    ret = skip_to_end_of_next_keyword("", is);
    EXPECT_TRUE(ret == false) << "skip_to_end_of_next_keyword: empty delim should not be valid";

    is.clear();
    is.str(str = "");
    ret = skip_to_end_of_next_keyword("}", is);
    EXPECT_TRUE(ret == false) << "skip_to_end_of_next_keyword: empty string";
}

//testcases for get_word(std::string& output_string, std::istream& input_stream)
TEST(LLStreamTools, GetWord)
{
    std::string str;
    std::string expected_result;
    std::string actual_result;
    std::istringstream is;
    bool ret;

    is.clear();
    is.str(str = "  First Second \t \r  \n Third  Fourth-ShouldThisBePartOfFourth  Fifth\n");
    actual_result = "";
    ret = get_word(actual_result, is);
    expected_result = "First";
    EXPECT_EQ(actual_result, expected_result) << "get_word: 1";

    actual_result = "";
    ret = get_word(actual_result, is);
    expected_result = "Second";
    EXPECT_EQ(actual_result, expected_result) << "get_word: 2";

    actual_result = "";
    ret = get_word(actual_result, is);
    expected_result = "Third";
    EXPECT_EQ(actual_result, expected_result) << "get_word: 3";

    // the current implementation of get_word seems inconsistent with
    // skip_to_next_word. skip_to_next_word treats any character other
    // than alhpa-numeric and '_' as a delimter, while get_word()
    // treats only isspace() (i.e. space,  form-feed('\f'),  newline  ('\n'),
    // carriage  return ('\r'), horizontal tab ('\t'), and vertical tab ('\v')
    // as delimiters
    actual_result = "";
    ret = get_word(actual_result, is); // will copy Fourth-ShouldThisBePartOfFourth
    expected_result = "Fourth-ShouldThisBePartOfFourth"; // as per current impl.
    EXPECT_EQ(actual_result, expected_result) << "get_word: 4";

    actual_result = "";
    ret = get_word(actual_result, is); // will copy Fifth
    expected_result = "Fifth"; // as per current impl.
    EXPECT_EQ(actual_result, expected_result) << "get_word: 5";

    is.clear();
    is.str(str = "  \t \r  \n ");
    actual_result = "";
    ret = get_word(actual_result, is);
    EXPECT_TRUE(ret == false) << "get_word: empty all spaces, newline tabs";

    is.clear();
    is.str(str = "");
    actual_result = "";
    ret = get_word(actual_result, is);
    EXPECT_TRUE(ret == false) << "get_word: empty string";
}

// testcase for get_word and skip_to_next_word compatibility
TEST(LLStreamTools, GetWordSkipToNextWordCompatibility)
{
    std::string str;
    std::string expected_result;
    std::string actual_result;
    std::istringstream is;

    is.clear();
    is.str(str = "  First Second \t \r  \n Third  Fourth-ShouldThisBePartOfFourth  Fifth\n");
    actual_result = "";
    get_word(actual_result, is); // First
    actual_result = "";
    get_word(actual_result, is); // Second
    actual_result = "";
    get_word(actual_result, is); // Third

    // the current implementation of get_word seems inconsistent with
    // skip_to_next_word. skip_to_next_word treats any character other
    // than alhpa-numeric and '_' as a delimter, while get_word()
    // treats only isspace() (i.e. space,  form-feed('\f'),  newline  ('\n'),
    // carriage  return ('\r'), horizontal tab ('\t'), and vertical tab ('\v')
    // as delimiters
    actual_result = "";
    get_word(actual_result, is); // will copy Fourth-ShouldThisBePartOfFourth

    actual_result = "";
    get_word(actual_result, is); // will copy Fifth

    is.clear();
    is.str(str = "  First Second \t \r  \n Third  Fourth_ShouldThisBePartOfFourth Fifth\n");
    skip_to_next_word(is);  // should now point to First
    skip_to_next_word(is);  // should now point to Second
    skip_to_next_word(is);  // should now point to Third
    skip_to_next_word(is);  // should now point to Fourth
    skip_to_next_word(is);  // should now point to ShouldThisBePartOfFourth
    expected_result = "";
    // will copy ShouldThisBePartOfFourth, the fifth word,
    // while using get_word above five times result in getting "Fifth"
    get_word(expected_result, is);
    EXPECT_EQ(actual_result, expected_result) << "get_word: skip_to_next_word compatibility";
}

//testcases for get_word(std::string& output_string, std::istream& input_stream, int n)
TEST(LLStreamTools, GetWordWithLength)
{
    std::string str;
    std::string expected_result;
    std::string actual_result;
    std::istringstream is;
    bool ret;

    is.clear();
    is.str(str = "  First Second \t \r  \n Third  Fourth-ShouldThisBePartOfFourth  Fifth\n");
    actual_result = "";
    ret = get_word(actual_result, is, 255);
    expected_result = "First";
    EXPECT_EQ(actual_result, expected_result) << "get_word: 1";

    actual_result = "";
    ret = get_word(actual_result, is, 4);
    expected_result = "Seco"; // should be cut short
    EXPECT_EQ(actual_result, expected_result) << "get_word: 2";

    actual_result = "";
    ret = get_word(actual_result, is, 255);
    expected_result = "nd"; // get remainder of Second
    EXPECT_EQ(actual_result, expected_result) << "get_word: 3";

    actual_result = "";
    ret = get_word(actual_result, is, 0); // 0 size string
    expected_result = ""; // get remainder of Second
    EXPECT_EQ(actual_result, expected_result) << "get_word: 0 sized output";

    actual_result = "";
    ret = get_word(actual_result, is, 255);
    expected_result = "Third";
    EXPECT_EQ(actual_result, expected_result) << "get_word: 4";

    is.clear();
    is.str(str = "  \t \r  \n ");
    actual_result = "";
    ret = get_word(actual_result, is, 255);
    EXPECT_TRUE(ret == false) << "get_word: empty all spaces, newline tabs";

    is.clear();
    is.str(str = "");
    actual_result = "";
    ret = get_word(actual_result, is, 255);
    EXPECT_TRUE(ret == false) << "get_word: empty string";
}

//test cases for get_line(std::string& output_string, std::istream& input_stream)
TEST(LLStreamTools, GetLine)
{
    std::string str;
    std::string expected_result;
    std::string actual_result;
    std::istringstream is;

    is.clear();
    is.str(str = "First Second \t \r\n Third  Fourth-ShouldThisBePartOfFourth  IsThisFifth\n");
    actual_result = "";
    get_line(actual_result, is);
    expected_result = "First Second \t \r\n";
    EXPECT_EQ(actual_result, expected_result) << "get_line: 1";

    actual_result = "";
    get_line(actual_result, is);
    expected_result = " Third  Fourth-ShouldThisBePartOfFourth  IsThisFifth\n";
    EXPECT_EQ(actual_result, expected_result) << "get_line: 2";

    is.clear();
    is.str(str = "\nFirst Line.\n\nSecond Line.\n");
    actual_result = "";
    get_line(actual_result, is);
    expected_result = "\n";
    EXPECT_EQ(actual_result, expected_result) << "get_line: First char as newline";

    actual_result = "";
    get_line(actual_result, is);
    expected_result = "First Line.\n";
    EXPECT_EQ(actual_result, expected_result) << "get_line: 3";

    actual_result = "";
    get_line(actual_result, is);
    expected_result = "\n";
    EXPECT_EQ(actual_result, expected_result) << "get_line: 4";

    actual_result = "";
    get_line(actual_result, is);
    expected_result = "Second Line.\n";
    EXPECT_EQ(actual_result, expected_result) << "get_line: 5";
}

//test cases for get_line(std::string& output_string, std::istream& input_stream)
TEST(LLStreamTools, GetLineNoNewline)
{
    std::string str;
    std::string expected_result;
    std::string actual_result;
    std::istringstream is;
    bool ret;

    is.clear();
    is.str(str = "One Line only with no newline");
    actual_result = "";
    ret = get_line(actual_result, is);
    expected_result = "One Line only with no newline";
    EXPECT_EQ(actual_result, expected_result) << "get_line: No newline";
    EXPECT_EQ(ret, is.good()) << "return value is good state of stream";
}

//test cases for get_line(std::string& output_string, std::istream& input_stream)
TEST(LLStreamTools, GetLineLoneCarriageReturn)
{
    std::string str;
    std::string expected_result;
    std::string actual_result;
    std::istringstream is;

    // need to be check if this test case is wrong or the implementation is wrong.
    is.clear();
    is.str(str = "Should not skip lone \r.\r\n");
    actual_result = "";
    get_line(actual_result, is);
    expected_result = "Should not skip lone \r.\r\n";
    EXPECT_EQ(actual_result, expected_result) << "get_line: carriage return skipped even though not followed by newline";
}

//test cases for get_line(std::string& output_string, std::istream& input_stream)
TEST(LLStreamTools, GetLineJustNewline)
{
    std::string str;
    std::string expected_result;
    std::string actual_result;
    std::istringstream is;

    is.clear();
    is.str(str = "\n");
    actual_result = "";
    get_line(actual_result, is);
    expected_result = "\n";
    EXPECT_EQ(actual_result, expected_result) << "get_line: Just newline";
}


//testcases for get_line(std::string& output_string, std::istream& input_stream, int n)
TEST(LLStreamTools, GetLineWithLength)
{
    std::string str;
    std::string expected_result;
    std::string actual_result;
    std::istringstream is;

    is.clear();
    is.str(str = "First Line.\nSecond Line.\n");
    actual_result = "";
    get_line(actual_result, is, 255);
    expected_result = "First Line.\n";
    EXPECT_EQ(actual_result, expected_result) << "get_line: Basic Operation";

    actual_result = "";
    get_line(actual_result, is, sizeof("Second")-1);
    expected_result = "Second\n";
    EXPECT_EQ(actual_result, expected_result) << "get_line: Insufficient length 1";

    actual_result = "";
    get_line(actual_result, is, 255);
    expected_result = " Line.\n";
    EXPECT_EQ(actual_result, expected_result) << "get_line: Remainder after earlier insufficient length";

    is.clear();
    is.str(str = "One Line only with no newline with limited length");
    actual_result = "";
    get_line(actual_result, is, sizeof("One Line only with no newline with limited length")-1);
    expected_result = "One Line only with no newline with limited length\n";
    EXPECT_EQ(actual_result, expected_result) << "get_line: No newline with limited length";

    is.clear();
    is.str(str = "One Line only with no newline");
    actual_result = "";
    get_line(actual_result, is, 255);
    expected_result = "One Line only with no newline";
    EXPECT_EQ(actual_result, expected_result) << "get_line: No newline";
}

//testcases for get_line(std::string& output_string, std::istream& input_stream, int n)
TEST(LLStreamTools, GetLineWithLengthNoNewline)
{
    std::string str;
    std::string expected_result;
    std::string actual_result;
    std::istringstream is;
    bool ret;

    is.clear();
    is.str(str = "One Line only with no newline");
    actual_result = "";
    ret = get_line(actual_result, is, 255);
    expected_result = "One Line only with no newline";
    EXPECT_EQ(actual_result, expected_result) << "get_line: No newline";
    EXPECT_EQ(ret, is.good()) << "return value is good state of stream";
}

//testcases for remove_last_char()
TEST(LLStreamTools, RemoveLastChar)
{
    std::string str;
    std::string expected_result;
    bool ret;

    str = "SecondLife is a 3D World";

    ret = remove_last_char('d',str);
    expected_result = "SecondLife is a 3D Worl";
    EXPECT_EQ(str, expected_result) << "remove_last_char: should remove last char";

    str = "SecondLife is a 3D World";
    ret = remove_last_char('W',str);
    expected_result = "SecondLife is a 3D World";
    EXPECT_EQ(str, expected_result) << "remove_last_char: should not remove as it is not last char";
    EXPECT_TRUE(ret == false) << "remove_last_char: should return false";

    str = "SecondLife is a 3D World\n";
    ret = remove_last_char('\n',str);
    expected_result = "SecondLife is a 3D World";
    EXPECT_EQ(str, expected_result) << "remove_last_char: should remove last newline";
    EXPECT_TRUE(ret == true) << "remove_last_char: should remove newline and return true";
}


//testcases for unescaped_string()
TEST(LLStreamTools, UnescapeString)
{
    std::string str;
    std::string expected_result;

    str = "SecondLife is a 3D world \\n";
    unescape_string(str);
    expected_result = "SecondLife is a 3D world \n";
    EXPECT_EQ(str, expected_result) << "unescape_string: newline";

    str = "SecondLife is a 3D world \\\\t \\n";
    unescape_string(str);
    expected_result = "SecondLife is a 3D world \\t \n";
    EXPECT_EQ(str, expected_result) << "unescape_string: backslash and newline";

    str = "SecondLife is a 3D world \\ ";
    unescape_string(str);
    expected_result = "SecondLife is a 3D world \\ ";
    EXPECT_EQ(str, expected_result) << "unescape_string: insufficient to unescape";

    str = "SecondLife is a 3D world \\n \\n \\n \\\\\\n";
    unescape_string(str);
    expected_result = "SecondLife is a 3D world \n \n \n \\\n";
    EXPECT_EQ(str, expected_result) << "unescape_string: multipel newline and backslash";

    str = "SecondLife is a 3D world \\t";
    unescape_string(str);
    expected_result = "SecondLife is a 3D world \\t";
    EXPECT_EQ(str, expected_result) << "unescape_string: leaves tab as is";

    str = "\\n";
    unescape_string(str);
    expected_result = "\n";
    EXPECT_EQ(str, expected_result) << "unescape_string: only a newline";
}

//testcases for escape_string()
TEST(LLStreamTools, EscapeString)
{
    std::string str;
    std::string expected_result;

    str = "SecondLife is a 3D world \n";
    escape_string(str);
    expected_result = "SecondLife is a 3D world \\n";
    EXPECT_EQ(str, expected_result) << "escape_string: newline";

    str = "SecondLife is a 3D world \\t \n";
    escape_string(str);
    expected_result = "SecondLife is a 3D world \\\\t \\n";
    EXPECT_EQ(str, expected_result) << "escape_string: backslash and newline";

    str = "SecondLife is a 3D world \n \n \n \\\n";
    escape_string(str);
    expected_result = "SecondLife is a 3D world \\n \\n \\n \\\\\\n";
    EXPECT_EQ(str, expected_result) << "escape_string: multipel newline and backslash";

    str = "SecondLife is a 3D world \t";
    escape_string(str);
    expected_result = "SecondLife is a 3D world \t";
    EXPECT_EQ(str, expected_result) << "unescape_string: leaves tab as is";

    str = "\n";
    escape_string(str);
    expected_result = "\\n";
    EXPECT_EQ(str, expected_result) << "unescape_string: only a newline";

    // serialization/deserialization escape->unescape
    str = "SecondLife is a 3D world \n \n \n \\\n";
    escape_string(str);
    unescape_string(str);
    expected_result = "SecondLife is a 3D world \n \n \n \\\n";
    EXPECT_EQ(str, expected_result) << "escape_string: should preserve with escape/unescape";

    // serialization/deserialization  unescape->escape
    str = "SecondLife is a 3D world \\n \\n \\n \\\\";
    unescape_string(str);
    escape_string(str);
    expected_result = "SecondLife is a 3D world \\n \\n \\n \\\\";
    EXPECT_EQ(str, expected_result) << "escape_string: should preserve with unescape/escape";
}

// testcases for replace_newlines_with_whitespace()
TEST(LLStreamTools, ReplaceNewlinesWithWhitespace)
{
    std::string str;
    std::string expected_result;

    str = "SecondLife is a 3D \n\nworld\n";
    replace_newlines_with_whitespace(str);
    expected_result = "SecondLife is a 3D   world ";
    EXPECT_EQ(str, expected_result) << "replace_newlines_with_whitespace: replace all newline";

    str = "\nSecondLife is a 3D world\n";
    replace_newlines_with_whitespace(str);
    expected_result = " SecondLife is a 3D world ";
    EXPECT_EQ(str, expected_result) << "replace_newlines_with_whitespace: begin and newline";

    str = "SecondLife is a 3D world\r\t";
    replace_newlines_with_whitespace(str);
    expected_result = "SecondLife is a 3D world\r\t";
    EXPECT_EQ(str, expected_result) << "replace_newlines_with_whitespace: should only replace newline";

    str = "";
    replace_newlines_with_whitespace(str);
    expected_result = "";
    EXPECT_EQ(str, expected_result) << "replace_newlines_with_whitespace: empty string";
}

//testcases for remove_double_quotes()
TEST(LLStreamTools, RemoveDoubleQuotes)
{
    std::string str;
    std::string expected_result;

    str = "SecondLife is a \"\"3D world";
    remove_double_quotes(str);
    expected_result = "SecondLife is a 3D world";
    EXPECT_EQ(str, expected_result) << "remove_double_quotes: replace empty doube quotes";

    str = "SecondLife is a \"3D world";
    remove_double_quotes(str);
    expected_result = "SecondLife is a 3D world";
    EXPECT_EQ(str, expected_result) << "remove_double_quotes: keep as is it matching quote not found";
}

// testcases for get_brace_count(): the tut test was empty, so there is none.

//testcases for get_keyword_and_value()
TEST(LLStreamTools, GetKeywordAndValue)
{
    std::string s = "SecondLife is a 3D World";
    std::string keyword;
    std::string value;
    get_keyword_and_value(keyword, value, s);
    EXPECT_TRUE((keyword == "SecondLife") && (value == "is a 3D World")) << "get_keyword_and_value: Unable to get Keyword and Value";

    s = "SecondLife";
    get_keyword_and_value(keyword, value, s);
    EXPECT_TRUE((keyword == "SecondLife") && (value == "")) << "get_keyword_and_value: value should be empty";

    s = "SecondLife \t  is cool!     \n";
    get_keyword_and_value(keyword, value, s);
    EXPECT_TRUE((keyword == "SecondLife") && (value == "is cool!     ")) << "get_keyword_and_value: remove space before value but not after";
}

//testcases for get_keyword_and_value()
TEST(LLStreamTools, GetKeywordAndValueNewlineTerminated)
{
    std::string s;
    std::string keyword = "SOME PRIOR KEYWORD";
    std::string value = "SOME PRIOR VALUE";

    s = "SecondLife\n";
    get_keyword_and_value(keyword, value, s);
    EXPECT_TRUE((keyword == "SecondLife") && (value == "")) << "get_keyword_and_value: terminated with newline. value should be empty";
}

//testcases for get_keyword_and_value()
TEST(LLStreamTools, GetKeywordAndValueEmptyString)
{
    std::string s;
    std::string keyword = "SOME PRIOR KEYWORD";
    std::string value = "SOME PRIOR VALUE";

    s = "";
    get_keyword_and_value(keyword, value, s);
    EXPECT_TRUE((keyword == "") && (value == "")) << "get_keyword_and_value: empty string. keyword value should empty";
}

//testcase for fullread()
TEST(LLStreamTools, Fullread)
{
    std::string str = "First Line.\nSecond Line\n";
    std::istringstream is(str);
    char buf[255] = {0};

    fullread(is, buf, 255);
    EXPECT_TRUE(llgtest::MemoryMatches((void*) buf, static_cast<U32>(str.size())-1, (void*) str.c_str(), static_cast<U32>(str.size())-1)) << "fullread: read with newlines";

    is.clear();
    is.str(str = "First Line.\nSecond Line\n");
    memset(buf, 0, 255);

    char expected_string[] = "First Line.\nSecond";
    int len = sizeof(expected_string)-1;
    fullread(is, buf, len);
    EXPECT_TRUE(llgtest::MemoryMatches((void*) buf, len, (void*) &expected_string, len)) << "fullread: read with newlines";
}


//   testcases for operator >>

TEST(LLStreamTools, IstreamOperator)
{
    char arr[255];
    std::string str;
    std::string toCheck = "SecondLife" ;
    std::string expected_result;
    std::istringstream stream("SecondLife is a 3D World");
    stream >> toCheck.c_str();
    stream.get(arr, 255, '\0');
    expected_result = " is a 3D World";
    EXPECT_EQ(arr, expected_result) << "istream << operator";

    stream.clear();
    stream.str(str = "SecondLife is a 3D World");
    toCheck = "is";
    stream >> toCheck.c_str();
    EXPECT_TRUE(stream.good() == false) << "istream << operator should have failed";
}
