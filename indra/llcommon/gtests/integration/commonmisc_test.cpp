/**
 * @file commonmisc_test.cpp
 * @author Phoenix
 * @date 2005-10-12
 * @brief Common templates for test framework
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

/**
 *
 * THOROUGH_DESCRIPTION of common.cpp
 *
 */

#include "linden_common.h"

#include <algorithm>
#include <iomanip>
#include <iterator>

#include "llmemorystream.h"
#include "llsd.h"
#include "llsdserialize.h"
#include "u64.h"
#include "llhash.h"

#include "support/llcommontest.h"

TEST(LLSD, ParseNotationMap)
{
    std::ostringstream resp;
    resp << "{'connect':true,  'position':[r128,r128,r128], 'look_at':[r0,r1,r0], 'agent_access':'M', 'region_x':i8192, 'region_y':i8192}";
    std::string str = resp.str();
    LLMemoryStream mstr((U8*)str.c_str(), static_cast<S32>(str.size()));
    LLSD response;
    S32 count = LLSDSerialize::fromNotation(response, mstr, str.size());
    ASSERT_TRUE(response.isDefined()) << "stream parsed";
    EXPECT_EQ(count, 13) << "stream parse count";
    ASSERT_EQ(response.type(), LLSD::TypeMap) << "sd type";
    EXPECT_EQ(response.size(), 6) << "map element count";
    EXPECT_EQ(response["connect"].asBoolean(), true) << "value connect";
    EXPECT_EQ(response["region_x"].asInteger(),8192) << "value region_x";
    EXPECT_EQ(response["region_y"].asInteger(),8192) << "value region_y";
}

TEST(LLSD, BinaryNotationRoundTrip)
{
    const std::string decoded("random");
    //const std::string encoded("cmFuZG9t\n");
    const std::string streamed("b(6)\"random\"");
    typedef std::vector<U8> buf_t;
    buf_t buf;
    std::copy(
        decoded.begin(),
        decoded.end(),
        std::back_insert_iterator<buf_t>(buf));
    LLSD sd;
    sd = buf;
    std::stringstream str;
    S32 count = LLSDSerialize::toNotation(sd, str);
    EXPECT_EQ(count, 1) << "output count";
    std::string actual(str.str());
    EXPECT_EQ(actual, streamed) << "formatted binary encoding";
    sd.clear();
    LLSDSerialize::fromNotation(sd, str, str.str().size());
    std::vector<U8> after;
    after = sd.asBinary();
    ASSERT_EQ(after.size(), decoded.size()) << "binary decoded size";
    EXPECT_TRUE(0 == memcmp(
                    &after[0],
                    decoded.c_str(),
                    decoded.size())) << "binary decoding";
}

TEST(LLSD, RandomBinaryRoundTrip)
{
    for(S32 i = 0; i < 100; ++i)
    {
        // gen up a starting point
        typedef std::vector<U8> buf_t;
        buf_t source;
        srand(i);       /* Flawfinder: ignore */
        S32 size = rand() % 1000 + 10;
        std::generate_n(
            std::back_insert_iterator<buf_t>(source),
            size,
            rand);
        LLSD sd(source);
        std::stringstream str;
        S32 count = LLSDSerialize::toNotation(sd, str);
        sd.clear();
        ASSERT_EQ(count, 1) << "format count";
        LLSD sd2;
        count = LLSDSerialize::fromNotation(sd2, str, str.str().size());
        ASSERT_EQ(count, 1) << "parse count";
        buf_t dest = sd2.asBinary();
        ASSERT_EQ(dest.size(), source.size()) << "binary encoding size " << i;
        ASSERT_TRUE(source == dest) << "binary encoding " << i;
    }
}

TEST(LLSD, EscapedStringStreaming)
{
    std::ostringstream ostr;
    ostr << "{'task_id':u1fd77b79-a8e7-25a5-9454-02a4d948ba1c}\n"
         << "{\n\tname\tObject|\n}\n";
    std::string expected = ostr.str();
    std::stringstream serialized;
    serialized << "'" << LLSDNotationFormatter::escapeString(expected)
           << "'";
    LLSD sd;
    S32 count = LLSDSerialize::fromNotation(
        sd,
        serialized,
        serialized.str().size());
    EXPECT_EQ(count, 1) << "parse count";
    EXPECT_EQ(sd.asString(), expected) << "String streaming";
}

TEST(LLSD, RawBinaryParse)
{
    for(S32 i = 0; i < 100; ++i)
    {
        // gen up a starting point
        typedef std::vector<U8> buf_t;
        buf_t source;
        srand(666 + i);     /* Flawfinder: ignore */
        S32 size = rand() % 1000 + 10;
        std::generate_n(
            std::back_insert_iterator<buf_t>(source),
            size,
            rand);
        std::stringstream str;
        str << "b(" << size << ")\"";
        str.write((const char*)&source[0], size);
        str << "\"";
        LLSD sd;
        S32 count = LLSDSerialize::fromNotation(sd, str, str.str().size());
        ASSERT_EQ(count, 1) << "binary parse";
        buf_t actual = sd.asBinary();
        ASSERT_EQ(actual.size(), (size_t)size) << "binary size";
        ASSERT_TRUE(0 == memcmp(&source[0], &actual[0], size)) << "binary data";
    }
}

TEST(LLSD, RawStringParse)
{
    std::string expected("'{\"task_id\":u1fd77b79-a8e7-25a5-9454-02a4d948ba1c}'\t\n\t\t");
    std::stringstream str;
    str << "s(" << expected.size() << ")'";
    str.write(expected.c_str(), expected.size());
    str << "'";
    LLSD sd;
    S32 count = LLSDSerialize::fromNotation(sd, str, str.str().size());
    EXPECT_EQ(count, 1) << "parse count";
    std::string actual = sd.asString();
    EXPECT_EQ(actual.size(), expected.size()) << "string sizes";
    EXPECT_EQ(actual, expected) << "string content";
}

TEST(LLSD, ParseMixedMap)
{
    std::string msg("come on in");
    std::stringstream stream;
    stream << "{'connect':1, 'message':'" << msg << "',"
           << " 'position':[r45.65,r100.1,r25.5],"
           << " 'look_at':[r0,r1,r0],"
           << " 'agent_access':'PG'}";
    LLSD sd;
    S32 count = LLSDSerialize::fromNotation(
        sd,
        stream,
        stream.str().size());
    EXPECT_EQ(count, 12) << "parse count";
    EXPECT_EQ(sd["connect"].asBoolean(), true) << "bool value";
    EXPECT_EQ(sd["message"].asString(), msg) << "message value";
    EXPECT_EQ(sd["position"][0].asReal(), 45.65) << "pos x";
    EXPECT_EQ(sd["position"][1].asReal(), 100.1) << "pos y";
    EXPECT_EQ(sd["position"][2].asReal(), 25.5) << "pos z";
    EXPECT_EQ(sd["look_at"][0].asReal(), 0.0) << "look x";
    EXPECT_EQ(sd["look_at"][1].asReal(), 1.0) << "look y";
    EXPECT_EQ(sd["look_at"][2].asReal(), 0.0) << "look z";
}

TEST(LLSD, ShortStrings)
{
    std::stringstream resp;
    resp << "{'label':'short string test', 'singlechar':'a', 'empty':'', 'endoftest':'end' }";
    LLSD response;
    S32 count = LLSDSerialize::fromNotation(
        response,
        resp,
        resp.str().size());
    EXPECT_EQ(count, 5) << "parse count";
    ASSERT_EQ(response.type(), LLSD::TypeMap) << "sd type";
    EXPECT_EQ(response.size(), 4) << "map element count";
    EXPECT_EQ(response["singlechar"].asString(), "a") << "singlechar";
    EXPECT_EQ(response["empty"].asString(), "") << "empty";
}

TEST(LLSD, ShortBinaryAndRawString)
{
    std::ostringstream resp;
    resp << "{'label':'short binary test', 'singlebinary':b(1)\"A\", 'singlerawstring':s(1)\"A\", 'endoftest':'end' }";
    std::string str = resp.str();
    LLSD sd;
    LLMemoryStream mstr((U8*)str.c_str(), static_cast<S32>(str.size()));
    S32 count = LLSDSerialize::fromNotation(sd, mstr, str.size());
    EXPECT_EQ(count, 5) << "parse count";
    ASSERT_TRUE(sd.isDefined()) << "sd created";
    ASSERT_EQ(sd.type(), LLSD::TypeMap) << "sd type";
    EXPECT_EQ(sd.size(), 4) << "map element count";
    EXPECT_EQ(
        sd["label"].asString(),
        "short binary test") << "label";
    std::vector<U8> bin =  sd["singlebinary"].asBinary();
    std::vector<U8> expected;
    expected.resize(1);
    expected[0] = 'A';
    EXPECT_TRUE(0 == memcmp(&bin[0], &expected[0], 1)) << "single binary";
    EXPECT_EQ(
        sd["singlerawstring"].asString(),
        std::string("A")) << "single string";
    EXPECT_EQ(sd["endoftest"].asString(), "end") << "end";
}

TEST(LLSD, EscapeSingleQuotes)
{

    std::string message("parcel '' is naughty.");
    std::stringstream str;
    str << "{'message':'" << LLSDNotationFormatter::escapeString(message)
        << "'}";
    std::string expected_str("{'message':'parcel \\'\\' is naughty.'}");
    std::string actual_str = str.str();
    EXPECT_EQ(actual_str, expected_str) << "stream contents";
    LLSD sd;
    S32 count = LLSDSerialize::fromNotation(sd, str, actual_str.size());
    EXPECT_EQ(count, 2) << "parse count";
    ASSERT_TRUE(sd.isDefined()) << "valid parse";
    std::string actual = sd["message"].asString();
    EXPECT_EQ(actual, message) << "message contents";
}

TEST(LLSD, EscapeQuotes)
{
    std::string expected("\"\"\"\"''''''\"");
    std::stringstream str;
    str << "'" << LLSDNotationFormatter::escapeString(expected) << "'";
    LLSD sd;
    S32 count = LLSDSerialize::fromNotation(sd, str, str.str().size());
    EXPECT_EQ(count, 1) << "parse count";
    EXPECT_EQ(sd.asString(), expected) << "string value";
}

TEST(LLSD, EscapeTrailingBackslash)
{
    std::string expected("mytest\\");
    std::stringstream str;
    str << "'" << LLSDNotationFormatter::escapeString(expected) << "'";
    LLSD sd;
    S32 count = LLSDSerialize::fromNotation(sd, str, str.str().size());
    EXPECT_EQ(count, 1) << "parse count";
    EXPECT_EQ(sd.asString(), expected) << "string value";
}

TEST(LLSD, RandomStringEscape)
{
    for(S32 i = 0; i < 1000; ++i)
    {
        // gen up a starting point
        std::string expected;
        srand(1337 + i);        /* Flawfinder: ignore */
        S32 size = rand() % 30 + 5;
        std::generate_n(
            std::back_insert_iterator<std::string>(expected),
            size,
            rand);
        std::stringstream str;
        str << "'" << LLSDNotationFormatter::escapeString(expected) << "'";
        LLSD sd;
        S32 count = LLSDSerialize::fromNotation(sd, str, expected.size());
        ASSERT_EQ(count, 1) << "parse count";
        std::string actual = sd.asString();
/*
        if(actual != expected)
        {
            LL_WARNS() << "iteration " << i << LL_ENDL;
            std::ostringstream e_str;
            std::string::iterator iter = expected.begin();
            std::string::iterator end = expected.end();
            for(; iter != end; ++iter)
            {
                e_str << (S32)((U8)(*iter)) << " ";
            }
            e_str << std::endl;
            llsd_serialize_string(e_str, expected);
            LL_WARNS() << "expected size: " << expected.size() << LL_ENDL;
            LL_WARNS() << "expected:      " << e_str.str() << LL_ENDL;

            std::ostringstream a_str;
            iter = actual.begin();
            end = actual.end();
            for(; iter != end; ++iter)
            {
                a_str << (S32)((U8)(*iter)) << " ";
            }
            a_str << std::endl;
            llsd_serialize_string(a_str, actual);
            LL_WARNS() << "actual size:   " << actual.size() << LL_ENDL;
            LL_WARNS() << "actual:      " << a_str.str() << LL_ENDL;
        }
*/
        ASSERT_EQ(actual, expected) << "string value";
    }
}

TEST(LLSD, ParseInstantMessageParams)
{
//#if LL_WINDOWS && _MSC_VER >= 1400
//        skip_fail("Fails on VS2005 due to broken LLSDSerialize::fromNotation() parser.");
//#endif
    std::string param = "[{'version':i1},{'data':{'binary_bucket':b(0)\"\"},'from_id':u3c115e51-04f4-523c-9fa6-98aff1034730,'from_name':'Phoenix Linden','id':u004e45e5-5576-277a-fba7-859d6a4cb5c8,'message':'hey','offline':i0,'timestamp':i0,'to_id':u3c5f1bb4-5182-7546-6401-1d329b4ff2f8,'type':i0},{'agent_id':u3c115e51-04f4-523c-9fa6-98aff1034730,'god_level':i0,'limited_to_estate':i1}]";
    std::istringstream istr;
    istr.str(param);
    LLSD param_sd;
    LLSDSerialize::fromNotation(param_sd, istr, param.size());
    ASSERT_EQ(param_sd.type(), LLSD::TypeArray) << "parsed type";
    LLSD version_sd = param_sd[0];
    ASSERT_EQ(version_sd.type(), LLSD::TypeMap) << "version type";
    ASSERT_TRUE(version_sd.has("version")) << "has version";
    EXPECT_EQ(version_sd["version"].asInteger(), 1) << "version number";
    LLSD src_sd = param_sd[1];
    EXPECT_EQ(src_sd.type(), LLSD::TypeMap) << "src type";
    LLSD dst_sd = param_sd[2];
    EXPECT_EQ(dst_sd.type(), LLSD::TypeMap) << "dst type";
}

TEST(LLSD, ParseUndefAndUUID)
{
    std::string val = "[{'failures':!,'successfuls':[u3c115e51-04f4-523c-9fa6-98aff1034730]}]";
    std::istringstream istr;
    istr.str(val);
    LLSD sd;
    LLSDSerialize::fromNotation(sd, istr, val.size());
    ASSERT_EQ(sd.type(), LLSD::TypeArray) << "parsed type";
    ASSERT_EQ(sd.size(), 1) << "parsed size";
    LLSD failures = sd[0]["failures"];
    EXPECT_TRUE(failures.isUndefined()) << "no failures.";
    LLSD success = sd[0]["successfuls"];
    ASSERT_EQ(success.type(), LLSD::TypeArray) << "success type";
    ASSERT_EQ(success.size(), 1) << "success size";
    EXPECT_EQ(success[0].type(), LLSD::TypeUUID) << "success instance type";
}

TEST(LLSD, ParseBooleans)
{
    std::string val = "[f,t,0,1,{'foo':t,'bar':f}]";
    std::istringstream istr;
    istr.str(val);
    LLSD sd;
    LLSDSerialize::fromNotation(sd, istr, val.size());
    ASSERT_EQ(sd.type(), LLSD::TypeArray) << "parsed type";
    ASSERT_EQ(sd.size(), 5) << "parsed size";
    EXPECT_EQ(sd[0].asBoolean(), false) << "element 0 false";
    EXPECT_EQ(sd[1].asBoolean(), true) << "element 1 true";
    EXPECT_EQ(sd[2].asBoolean(), false) << "element 2 false";
    EXPECT_EQ(sd[3].asBoolean(), true) << "element 3 true";
    LLSD map = sd[4];
    ASSERT_EQ(map.type(), LLSD::TypeMap) << "element 4 type";
    EXPECT_EQ(map["foo"].type(), LLSD::TypeBoolean) << "map foo type";
    EXPECT_EQ(map["foo"].asBoolean(), true) << "map foo value";
    EXPECT_EQ(map["bar"].type(), LLSD::TypeBoolean) << "map bar type";
    EXPECT_EQ(map["bar"].asBoolean(), false) << "map bar value";
}

/*
TEST(LLSD, Test16)
{
}
*/

#if 0
'{\'task_id\':u1fd77b79-a8e7-25a5-9454-02a4d948ba1c}\n{\n\tname\tObject|\n\tpermissions 0\n\t{\n\t\tbase_mask\t7fffffff\n\t\towner_mask\t7fffffff\n\t\tgroup_mask\t00000000\n\t\teveryone_mask\t00000000\n\t\tnext_owner_mask\t00082000\n\t\tcreator_id\t3c115e51-04f4-523c-9fa6-98aff1034730\n\t\towner_id\t3c115e51-04f4-523c-9fa6-98aff1034730\n\t\tlast_owner_id\t00000000-0000-0000-0000-000000000000\n\t\tgroup_id\t00000000-0000-0000-0000-000000000000\n\t}\n\tlocal_id\t10284\n\ttotal_crc\t35\n\ttype\t1\n\ttask_valid\t2\n\ttravel_access\t21\n\tdisplayopts\t2\n\tdisplaytype\tv\n\tpos\t0\t0\t0\n\toldpos\t0\t0\t0\n\trotation\t4.371139183945160766597837e-08\t1\t4.371139183945160766597837e-08\t0\n\tvelocity\t0\t0\t0\n\tangvel\t0\t0\t0\n\tscale\t0.2816932\t0.2816932\t0.2816932\n\tsit_offset\t0\t0\t0\n\tcamera_eye_offset\t0\t0\t0\n\tcamera_at_offset\t0\t0\t0\n\tsit_quat\t0\t0\t0\t1\n\tsit_hint\t0\n\tstate\t80\n\tmaterial\t3\n\tsoundid\t00000000-0000-0000-0000-000000000000\n\tsoundgain\t0\n\tsoundradius\t0\n\tsoundflags\t0\n\ttextcolor\t0 0 0 1\n\tselected\t0\n\tselector\t00000000-0000-0000-0000-000000000000\n\tusephysics\t0\n\trotate_x\t1\n\trotate_y\t1\n\trotate_z\t1\n\tphantom\t0\n\tremote_script_access_pin\t0\n\tvolume_detect\t0\n\tblock_grabs\t0\n\tdie_at_edge\t0\n\treturn_at_edge\t0\n\ttemporary\t0\n\tsandbox\t0\n\tsandboxhome\t0\t0\t0\n\tshape 0\n\t{\n\t\tpath 0\n\t\t{\n\t\t\tcurve\t16\n\t\t\tbegin\t0\n\t\t\tend\t1\n\t\t\tscale_x\t1\n\t\t\tscale_y\t1\n\t\t\tshear_x\t0\n\t\t\tshear_y\t0\n\t\t\ttwist\t0\n\t\t\ttwist_begin\t0\n\t\t\tradius_offset\t0\n\t\t\ttaper_x\t0\n\t\t\ttaper_y\t0\n\t\t\trevolutions\t1\n\t\t\tskew\t0\n\t\t}\n\t\tprofile 0\n\t\t{\n\t\t\tcurve\t1\n\t\t\tbegin\t0\n\t\t\tend\t1\n\t\t\thollow\t0\n\t\t}\n\t}\n\tfaces\t6\n\t{\n\t\timageid\t89556747-24cb-43ed-920b-47caed15465f\n\t\tcolors\t1 1 1 1\n\t\tscales\t0.56\n\t\tscalet\t0.56\n\t\toffsets\t0\n\t\toffsett\t0\n\t\timagerot\t0\n\t\tbump\t0\n\t\tfullbright\t0\n\t\tmedia_flags\t0\n\t}\n\t{\n\t\timageid\t89556747-24cb-43ed-920b-47caed15465f\n\t\tcolors\t1 1 1 1\n\t\tscales\t0.56\n\t\tscalet\t0.56\n\t\toffsets\t0\n\t\toffsett\t0\n\t\timagerot\t0\n\t\tbump\t0\n\t\tfullbright\t0\n\t\tmedia_flags\t0\n\t}\n\t{\n\t\timageid\t89556747-24cb-43ed-920b-47caed15465f\n\t\tcolors\t1 1 1 1\n\t\tscales\t0.56\n\t\tscalet\t0.56\n\t\toffsets\t0\n\t\toffsett\t0\n\t\timagerot\t0\n\t\tbump\t0\n\t\tfullbright\t0\n\t\tmedia_flags\t0\n\t}\n\t{\n\t\timageid\t89556747-24cb-43ed-920b-47caed15465f\n\t\tcolors\t1 1 1 1\n\t\tscales\t0.56\n\t\tscalet\t0.56\n\t\toffsets\t0\n\t\toffsett\t0\n\t\timagerot\t0\n\t\tbump\t0\n\t\tfullbright\t0\n\t\tmedia_flags\t0\n\t}\n\t{\n\t\timageid\t89556747-24cb-43ed-920b-47caed15465f\n\t\tcolors\t1 1 1 1\n\t\tscales\t0.56\n\t\tscalet\t0.56\n\t\toffsets\t0\n\t\toffsett\t0\n\t\timagerot\t0\n\t\tbump\t0\n\t\tfullbright\t0\n\t\tmedia_flags\t0\n\t}\n\t{\n\t\timageid\t89556747-24cb-43ed-920b-47caed15465f\n\t\tcolors\t1 1 1 1\n\t\tscales\t0.56\n\t\tscalet\t0.56\n\t\toffsets\t0\n\t\toffsett\t0\n\t\timagerot\t0\n\t\tbump\t0\n\t\tfullbright\t0\n\t\tmedia_flags\t0\n\t}\n\tps_next_crc\t1\n\tgpw_bias\t1\n\tip\t0\n\tcomplete\tTRUE\n\tdelay\t50000\n\tnextstart\t1132625972249870\n\tbirthtime\t1132625953120694\n\treztime\t1132625953120694\n\tparceltime\t1132625953120694\n\ttax_rate\t1.01615\n\tnamevalue\tAttachmentOrientation VEC3 RW DS -3.141593, 0.000000, -3.141593\n\tnamevalue\tAttachmentOffset VEC3 RW DS 0.000000, 0.000000, 0.000000\n\tnamevalue\tAttachPt U32 RW S 5\n\tnamevalue\tAttachItemID STRING RW SV 1f9975c0-2951-1b93-dd83-46e2b932fcc8\n\tscratchpad\t0\n\t{\n\t\n\t}\n\tsale_info\t0\n\t{\n\t\tsale_type\tnot\n\t\tsale_price\t10\n\t}\n\torig_asset_id\t52019cdd-b464-ba19-e66d-3da751fef9da\n\torig_item_id\t1f9975c0-2951-1b93-dd83-46e2b932fcc8\n\tcorrect_family_id\t00000000-0000-0000-0000-000000000000\n\thas_rezzed\t0\n\tpre_link_base_mask\t7fffffff\n\tdefault_pay_price\t-2\t1\t5\t10\t20\n}\n'
#endif

TEST(LLMemoryStream, ExtractWords)
{
    const char HELLO_WORLD[] = "hello world";
    LLMemoryStream mem((U8*)&HELLO_WORLD[0], static_cast<S32>(strlen(HELLO_WORLD)));      /* Flawfinder: ignore */
    std::string hello;
    std::string world;
    mem >> hello >> world;
    EXPECT_EQ(hello, std::string("hello")) << "first word";
    EXPECT_EQ(world, std::string("world")) << "second word";
}

// U64_to_str
TEST(U64Conversion, U64ToStr)
{
    U64 val;
    std::string val_str;
    char result[256];
    std::string result_str;

    val = U64L(18446744073709551610); // slightly less than MAX_U64
    val_str = "18446744073709551610";

    U64_to_str(val, result, sizeof(result));
    result_str = (const char*) result;
    EXPECT_EQ(val_str, result_str) << "U64_to_str converted 1.1";

    val = 0;
    val_str = "0";
    U64_to_str(val, result, sizeof(result));
    result_str = (const char*) result;
    EXPECT_EQ(val_str, result_str) << "U64_to_str converted 1.2";

    val = U64L(18446744073709551615); // 0xFFFFFFFFFFFFFFFF
    val_str = "18446744073709551615";
    U64_to_str(val, result, sizeof(result));
    result_str = (const char*) result;
    EXPECT_EQ(val_str, result_str) << "U64_to_str converted 1.3";

    // overflow - will result in warning at compile time
    val = U64L(18446744073709551615) + 1; // overflow 0xFFFFFFFFFFFFFFFF + 1 == 0
    val_str = "0";
    U64_to_str(val, result, sizeof(result));
    result_str = (const char*) result;
    EXPECT_EQ(val_str, result_str) << "U64_to_str converted 1.4";

    val = U64(-1); // 0xFFFFFFFFFFFFFFFF == 18446744073709551615
    val_str = "18446744073709551615";
    U64_to_str(val, result, sizeof(result));
    result_str = (const char*) result;
    EXPECT_EQ(val_str, result_str) << "U64_to_str converted 1.5";

    val = U64L(10000000000000000000); // testing preserving of 0s
    val_str = "10000000000000000000";
    U64_to_str(val, result, sizeof(result));
    result_str = (const char*) result;
    EXPECT_EQ(val_str, result_str) << "U64_to_str converted 1.6";

    val = 1; // testing no leading 0s
    val_str = "1";
    U64_to_str(val, result, sizeof(result));
    result_str = (const char*) result;
    EXPECT_EQ(val_str, result_str) << "U64_to_str converted 1.7";

    val = U64L(18446744073709551615); // testing exact sized buffer for result
    val_str = "18446744073709551615";
    memset(result, 'A', sizeof(result)); // initialize buffer with all 'A'
    U64_to_str(val, result, sizeof("18446744073709551615")); //pass in the exact size
    result_str = (const char*) result;
    EXPECT_EQ(val_str, result_str) << "U64_to_str converted 1.8";

    val = U64L(18446744073709551615); // testing smaller sized buffer for result
    val_str = "1844";
    memset(result, 'A', sizeof(result)); // initialize buffer with all 'A'
    U64_to_str(val, result, 5); //pass in a size of 5. should only copy first 4 integers and add a null terminator
    result_str = (const char*) result;
    EXPECT_EQ(val_str, result_str) << "U64_to_str converted 1.9";
}

// str_to_U64
TEST(U64Conversion, StrToU64)
{
    U64 val;
    U64 result;

    val = U64L(18446744073709551610); // slightly less than MAX_U64
    result = str_to_U64("18446744073709551610");
    EXPECT_EQ(val, result) << "str_to_U64 converted 2.1";

    val = U64L(0); // empty string
    result = str_to_U64(LLStringUtil::null);
    EXPECT_EQ(val, result) << "str_to_U64 converted 2.2";

    val = U64L(0); // 0
    result = str_to_U64("0");
    EXPECT_EQ(val, result) << "str_to_U64 converted 2.3";

    val = U64L(18446744073709551615); // 0xFFFFFFFFFFFFFFFF
    result = str_to_U64("18446744073709551615");
    EXPECT_EQ(val, result) << "str_to_U64 converted 2.4";

    // overflow - will result in warning at compile time
    val = U64L(18446744073709551615) + 1; // overflow 0xFFFFFFFFFFFFFFFF + 1 == 0
    result = str_to_U64("18446744073709551616");
    EXPECT_EQ(val, result) << "str_to_U64 converted 2.5";

    val = U64L(1234); // process till first non-integral character
    result = str_to_U64("1234A5678");
    EXPECT_EQ(val, result) << "str_to_U64 converted 2.6";

    val = U64L(5678); // skip all non-integral characters
    result = str_to_U64("ABCD5678");
    EXPECT_EQ(val, result) << "str_to_U64 converted 2.7";

    // should it skip negative sign and process
    // rest of string or return 0
    val = U64L(1234); // skip initial negative sign
    result = str_to_U64("-1234");
    EXPECT_EQ(val, result) << "str_to_U64 converted 2.8";

    val = U64L(5678); // stop at negative sign in the middle
    result = str_to_U64("5678-1234");
    EXPECT_EQ(val, result) << "str_to_U64 converted 2.9";

    val = U64L(0); // no integers
    result = str_to_U64("AaCD");
    EXPECT_EQ(val, result) << "str_to_U64 converted 2.10";
}

// U64_to_F64
TEST(U64Conversion, U64ToF64)
{
    F64 val;
    F64 result;

    result = 18446744073709551610.0;
    val = U64_to_F64(U64L(18446744073709551610));
    EXPECT_EQ(val, result) << "U64_to_F64 converted 3.1";

    result = 18446744073709551615.0; // 0xFFFFFFFFFFFFFFFF
    val = U64_to_F64(U64L(18446744073709551615));
    EXPECT_EQ(val, result) << "U64_to_F64 converted 3.2";

    result = 0.0; // overflow 0xFFFFFFFFFFFFFFFF + 1 == 0
    // overflow - will result in warning at compile time
    val = U64_to_F64(U64L(18446744073709551615)+1);
    EXPECT_EQ(val, result) << "U64_to_F64 converted 3.3";

    result = 0.0; // 0
    val = U64_to_F64(U64L(0));
    EXPECT_EQ(val, result) << "U64_to_F64 converted 3.4";

    result = 1.0; // odd
    val = U64_to_F64(U64L(1));
    EXPECT_EQ(val, result) << "U64_to_F64 converted 3.5";

    result = 2.0; // even
    val = U64_to_F64(U64L(2));
    EXPECT_EQ(val, result) << "U64_to_F64 converted 3.6";

    result = F64(0x7FFFFFFFFFFFFFFF) * 1.0; // 0x7FFFFFFFFFFFFFFF
    val = U64_to_F64(U64L(0x7FFFFFFFFFFFFFFF));
    EXPECT_EQ(val, result) << "U64_to_F64 converted 3.7";
}

// llstrtou64
// seems to be deprecated - could not find it being used
// anywhere in the tarball - skipping unit tests for now

TEST(LLHash, StringHashes)
{
    const char * str1 = "test string one";
    const char * same_as_str1 = "test string one";

    size_t hash1 = llhash(str1);
    size_t same_as_hash1 = llhash(same_as_str1);


    EXPECT_TRUE(hash1 == same_as_hash1) << "Hashes from identical strings should be equal";

    char str[100];
    strcpy( str, "Another test" );

    size_t hash2 = llhash(str);

    strcpy( str, "Different string, same pointer" );

    size_t hash3 = llhash(str);

    EXPECT_TRUE(hash2 != hash3) << "Hashes from same pointer but different string should not be equal";
}
