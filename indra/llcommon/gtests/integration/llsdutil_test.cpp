/**
 * @file llsdutil_test.cpp
 * @author Adroit
 * @date 2007-02
 * @brief LLSD conversion routines test cases.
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

#include "m4math.h"
#include "v2math.h"
#include "v3color.h"
#include "v3math.h"
#include "v3dmath.h"
#include "v4coloru.h"
#include "v4math.h"
#include "llquaternion.h"
#include "llsdutil.h"
#include "llsdutil_math.h"
#include "stringize.h"
#include <set>
#include <boost/range.hpp>

using ::testing::HasSubstr;
using ::testing::Not;

namespace
{

void test_matches(const std::string& proto_key, const LLSD& possibles,
                  const char** begin, const char** end)
{
    std::set<std::string> succeed(begin, end);
    LLSD prototype(possibles[proto_key]);
    for (LLSD::map_const_iterator pi(possibles.beginMap()), pend(possibles.endMap());
         pi != pend; ++pi)
    {
        std::string match(llsd_matches(prototype, pi->second));
        std::set<std::string>::const_iterator found = succeed.find(pi->first);
        if (found != succeed.end())
        {
            // This test is supposed to succeed. Comparing to the
            // empty string ensures that if the test fails, it will
            // display the string received so we can tell what failed.
            EXPECT_EQ(match, "") << "match: " << proto_key << " should match " << pi->first;
        }
        else
        {
            // This test is supposed to fail. If we get a false match,
            // the string 'match' will be empty, which doesn't tell us
            // much about which case went awry. So construct a more
            // detailed description string.
            EXPECT_FALSE(match.empty()) << proto_key + " shouldn't match " + pi->first;
        }
    }
}

} // namespace

TEST(LLSDUtil, U64RoundTrip)
{
    LLSD sd;
    U64 valueIn , valueOut;
    valueIn = U64L(0xFEDCBA9876543210);
    sd = ll_sd_from_U64(valueIn);
    valueOut = ll_U64_from_sd(sd);
    EXPECT_EQ(valueIn, valueOut) << "U64 valueIn->sd->valueOut";
}

TEST(LLSDUtil, U32RoundTrip)
{
    LLSD sd;
    U32 valueIn, valueOut;
    valueIn = 0x87654321;
    sd = ll_sd_from_U32(valueIn);
    valueOut = ll_U32_from_sd(sd);
    EXPECT_EQ(valueIn, valueOut) << "U32 valueIn->sd->valueOut";
}

TEST(LLSDUtil, IPAddrRoundTrip)
{
    U32 valueIn, valueOut;
    valueIn = 0x87654321;
    LLSD sd;
    sd = ll_sd_from_ipaddr(valueIn);
    valueOut = ll_ipaddr_from_sd(sd);
    EXPECT_EQ(valueIn, valueOut) << "valueIn->sd->valueOut";
}

TEST(LLSDUtil, Vector3RoundTrip)
{
    LLSD sd;
    LLVector3 vec1(-1.0, 2.0, -3.0);
    sd = ll_sd_from_vector3(vec1);
    LLVector3 vec2 = ll_vector3_from_sd(sd);
    EXPECT_EQ(vec1, vec2) << "vector3 -> sd -> vector3: 1";

    LLVector3 vec3(sd);
    EXPECT_EQ(vec1, vec3) << "vector3 -> sd -> vector3: 2";

    sd.clear();
    vec1.setVec(0., 0., 0.);
    sd = ll_sd_from_vector3(vec1);
    vec2 = ll_vector3_from_sd(sd);
    EXPECT_EQ(vec1, vec2) << "vector3 -> sd -> vector3: 3";
    sd.clear();
}

TEST(LLSDUtil, Vector3dRoundTrip)
{
    LLSD sd;
    LLVector3d vec1((F64)(U64L(0xFEDCBA9876543210) << 2), -1., 0);
    sd = ll_sd_from_vector3d(vec1);
    LLVector3d vec2 = ll_vector3d_from_sd(sd);
    EXPECT_EQ(vec1, vec2) << "vector3d -> sd -> vector3d: 1";

    LLVector3d vec3(sd);
    EXPECT_EQ(vec1, vec3) << "vector3d -> sd -> vector3d : 2";
}

TEST(LLSDUtil, Vector2RoundTrip)
{
    LLSD sd;
    LLVector2 vec((F32) -3., (F32) 4.2);
    sd = ll_sd_from_vector2(vec);
    LLVector2 vec1 = ll_vector2_from_sd(sd);
    EXPECT_EQ(vec, vec1) << "vector2 -> sd -> vector2";

    LLSD sd2 = ll_sd_from_vector2(vec1);
    EXPECT_LLSD_EQ(sd, sd2) << "sd -> vector2 -> sd: 2";
}

TEST(LLSDUtil, QuaternionRoundTrip)
{
    LLSD sd;
    LLQuaternion quat((F32) 1., (F32) -0.98, (F32) 2.3, (F32) 0xffff);
    sd = ll_sd_from_quaternion(quat);
    LLQuaternion quat1 = ll_quaternion_from_sd(sd);
    EXPECT_EQ(quat, quat1) << "LLQuaternion -> sd -> LLQuaternion";

    LLSD sd2 = ll_sd_from_quaternion(quat1);
    EXPECT_LLSD_EQ(sd, sd2) << "sd -> LLQuaternion -> sd ";
}

TEST(LLSDUtil, Color4RoundTrip)
{
    LLSD sd;
    LLColor4 c(1.0f, 2.2f, 4.0f, 7.f);
    sd = ll_sd_from_color4(c);
    LLColor4 c1 =ll_color4_from_sd(sd);
    EXPECT_EQ(c, c1) << "LLColor4 -> sd -> LLColor4";

    LLSD sd1 = ll_sd_from_color4(c1);
    EXPECT_LLSD_EQ(sd, sd1) << "sd -> LLColor4 -> sd";
}

TEST(LLSDUtil, LLSDMatches)
{
    // for this test, construct a map of all possible LLSD types
    LLSD map;
    map.insert("empty",     LLSD());
    map.insert("Boolean",   LLSD::Boolean());
    map.insert("Integer",   LLSD::Integer(0));
    map.insert("Real",      LLSD::Real(0.0));
    map.insert("String",    LLSD::String("bah"));
    map.insert("NumString", LLSD::String("1"));
    map.insert("UUID",      LLSD::UUID());
    map.insert("Date",      LLSD::Date());
    map.insert("URI",       LLSD::URI());
    map.insert("Binary",    LLSD::Binary());
    map.insert("Map",       LLSD().with("foo", LLSD()));
    // Only an empty array can be constructed on the fly
    LLSD array;
    array.append(LLSD());
    map.insert("Array",     array);

    // These iterators are declared outside our various for loops to avoid
    // fatal MSVC warning: "I used to be broken, but I'm all better now!"
    LLSD::map_const_iterator mi, mend(map.endMap());

    /*-------------------------- llsd_matches --------------------------*/

    // empty prototype matches anything
    for (mi = map.beginMap(); mi != mend; ++mi)
    {
        EXPECT_EQ(llsd_matches(LLSD(), mi->second), "") << std::string("empty matches ") + mi->first;
    }

    LLSD proto_array, data_array;
    for (int i = 0; i < 3; ++i)
    {
        proto_array.append(LLSD());
        data_array.append(LLSD());
    }

    // prototype array matches only array
    for (mi = map.beginMap(); mi != mend; ++mi)
    {
        EXPECT_FALSE(llsd_matches(proto_array, mi->second).empty())
            << std::string("array doesn't match ") + mi->first;
    }

    // data array must be at least as long as prototype array
    proto_array.append(LLSD());
    EXPECT_EQ(llsd_matches(proto_array, data_array),
              "Array size 4 required instead of Array size 3") << "data array too short";
    data_array.append(LLSD());
    EXPECT_EQ(llsd_matches(proto_array, data_array), "") << "data array just right";
    data_array.append(LLSD());
    EXPECT_EQ(llsd_matches(proto_array, data_array), "") << "data array longer";

    // array element matching
    data_array[0] = LLSD::String();
    EXPECT_EQ(llsd_matches(proto_array, data_array), "") << "undefined prototype array entry";
    proto_array[0] = LLSD::Binary();
    EXPECT_EQ(llsd_matches(proto_array, data_array),
              "[0]: Binary required instead of String") << "scalar prototype array entry";
    data_array[0] = LLSD::Binary();
    EXPECT_EQ(llsd_matches(proto_array, data_array), "") << "matching prototype array entry";

    // build a coupla maps
    LLSD proto_map, data_map;
    data_map["got"] = LLSD();
    data_map["found"] = LLSD();
    for (LLSD::map_const_iterator dmi(data_map.beginMap()), dmend(data_map.endMap());
         dmi != dmend; ++dmi)
    {
        proto_map[dmi->first] = dmi->second;
    }
    proto_map["foo"] = LLSD();
    proto_map["bar"] = LLSD();

    // prototype map matches only map
    for (mi = map.beginMap(); mi != mend; ++mi)
    {
        EXPECT_FALSE(llsd_matches(proto_map, mi->second).empty())
            << std::string("map doesn't match ") + mi->first;
    }

    // data map must contain all keys in prototype map
    std::string error(llsd_matches(proto_map, data_map));
    EXPECT_THAT(error, HasSubstr("missing keys")) << "missing keys";
    EXPECT_THAT(error, HasSubstr("foo")) << "missing foo";
    EXPECT_THAT(error, HasSubstr("bar")) << "missing bar";
    EXPECT_THAT(error, Not(HasSubstr("found"))) << "found found";
    EXPECT_THAT(error, Not(HasSubstr("got"))) << "got got";
    data_map["bar"] = LLSD();
    error = llsd_matches(proto_map, data_map);
    EXPECT_THAT(error, HasSubstr("foo")) << "missing foo";
    EXPECT_THAT(error, Not(HasSubstr("bar"))) << "got bar";
    data_map["foo"] = LLSD();
    EXPECT_EQ(llsd_matches(proto_map, data_map), "") << "data map just right";
    data_map["extra"] = LLSD();
    EXPECT_EQ(llsd_matches(proto_map, data_map), "") << "data map with extra";

    // map element matching
    data_map["foo"] = LLSD::String();
    EXPECT_EQ(llsd_matches(proto_map, data_map), "") << "undefined prototype map entry";
    proto_map["foo"] = LLSD::Binary();
    EXPECT_EQ(llsd_matches(proto_map, data_map),
              "['foo']: Binary required instead of String") << "scalar prototype map entry";
    data_map["foo"] = LLSD::Binary();
    EXPECT_EQ(llsd_matches(proto_map, data_map), "") << "matching prototype map entry";

    // String
    {
        static const char* matches[] = { "String", "NumString", "Boolean", "Integer",
                                         "Real", "UUID", "Date", "URI" };
        SCOPED_TRACE("String");
        test_matches("String", map, boost::begin(matches), boost::end(matches));
    }

    // Boolean, Integer, Real
    static const char* numerics[] = { "Boolean", "Integer", "Real" };
    for (const char **ni = boost::begin(numerics), **nend = boost::end(numerics);
         ni != nend; ++ni)
    {
        static const char* matches[] = { "Boolean", "Integer", "Real", "String", "NumString" };
        SCOPED_TRACE(*ni);
        test_matches(*ni, map, boost::begin(matches), boost::end(matches));
    }

    // UUID
    {
        static const char* matches[] = { "UUID", "String", "NumString" };
        SCOPED_TRACE("UUID");
        test_matches("UUID", map, boost::begin(matches), boost::end(matches));
    }

    // Date
    {
        static const char* matches[] = { "Date", "String", "NumString" };
        SCOPED_TRACE("Date");
        test_matches("Date", map, boost::begin(matches), boost::end(matches));
    }

    // URI
    {
        static const char* matches[] = { "URI", "String", "NumString" };
        SCOPED_TRACE("URI");
        test_matches("URI", map, boost::begin(matches), boost::end(matches));
    }

    // Binary
    {
        static const char* matches[] = { "Binary" };
        SCOPED_TRACE("Binary");
        test_matches("Binary", map, boost::begin(matches), boost::end(matches));
    }

    /*-------------------------- llsd_equals ---------------------------*/

    // Cross-product of each LLSD type with every other
    for (LLSD::map_const_iterator lmi(map.beginMap()), lmend(map.endMap());
         lmi != lmend; ++lmi)
    {
        for (LLSD::map_const_iterator rmi(map.beginMap()), rmend(map.endMap());
             rmi != rmend; ++rmi)
        {
            // Name this test based on the map keys naming the types of
            // interest, e.g "String::Integer".
            // We expect the values (xmi->second) to be equal if and only
            // if the type names (xmi->first) are equal.
            EXPECT_EQ(bool(lmi->first == rmi->first),
                      bool(llsd_equals(lmi->second, rmi->second)))
                << STRINGIZE(lmi->first << "::" << rmi->first);
        }
    }

    // Array cases
    LLSD rarray;
    rarray.append(1.0);
    rarray.append(2);
    rarray.append("3");
    LLSD larray(rarray);
    EXPECT_TRUE(llsd_equals(larray, rarray)) << "llsd_equals(equal arrays)";
    rarray[2] = "4";
    EXPECT_FALSE(llsd_equals(larray, rarray)) << "llsd_equals(different [2])";
    rarray = larray;
    rarray.append(LLSD::Date());
    EXPECT_FALSE(llsd_equals(larray, rarray)) << "llsd_equals(longer right array)";
    rarray = larray;
    rarray.erase(2);
    EXPECT_FALSE(llsd_equals(larray, rarray)) << "llsd_equals(shorter right array)";

    // Map cases
    LLSD rmap;
    rmap["San Francisco"] = 65;
    rmap["Phoenix"] = 92;
    rmap["Boston"] = 77;
    LLSD lmap(rmap);
    EXPECT_TRUE(llsd_equals(lmap, rmap)) << "llsd_equals(equal maps)";
    rmap["Boston"] = 80;
    EXPECT_FALSE(llsd_equals(lmap, rmap)) << "llsd_equals(different [\"Boston\"])";
    rmap = lmap;
    rmap["Atlanta"] = 95;
    EXPECT_FALSE(llsd_equals(lmap, rmap)) << "llsd_equals(superset right map)";
    rmap = lmap;
    lmap["Seattle"] = 72;
    EXPECT_FALSE(llsd_equals(lmap, rmap)) << "llsd_equals(superset left map)";
}

TEST(LLSDUtil, LLSDHashing)
{
    {
        LLSD data_s1 = LLSD::String("The quick brown aardvark jumped over the lazy lemming.");
        LLSD data_s2 = LLSD::String("The quick brown aardvark jumped over the lazy lemming.");

        EXPECT_TRUE(boost::hash<LLSD>{}(data_s1) == boost::hash<LLSD>{}(data_s2)) << "hash: Identical string hashes match.";
    }
    {
        LLSD data_r1 = LLSD::Real(3.0f);
        LLSD data_i1 = LLSD::Integer(3);
        EXPECT_TRUE(boost::hash<LLSD>{}(data_r1) != boost::hash<LLSD>{}(data_i1)) << "hash: equivalent values but different types do not match.";
    }
    {
        LLSD data_a1 = llsd::array("A", "B", "C");
        LLSD data_a2 = llsd::array("A", "B", "C");

        EXPECT_TRUE(boost::hash<LLSD>{}(data_a1) == boost::hash<LLSD>{}(data_a2)) << "hash: identical arrays produce identical results";

        data_a2.append(llsd::array(1, 2));

        EXPECT_TRUE(boost::hash<LLSD>{}(data_a1) != boost::hash<LLSD>{}(data_a2)) << "hash: changing the array changes the hash.";

        data_a1.append(llsd::array(1, 2));
        EXPECT_TRUE(boost::hash<LLSD>{}(data_a1) == boost::hash<LLSD>{}(data_a2)) << "hash: identical arrays produce identical results with nested arrays";
    }
    {
        LLSD data_m1 = LLSDMap("key1", LLSD::Real(3.0))("key2", "value2")("key3", llsd::array(1, 2, 3));
        LLSD data_m2 = LLSDMap("key1", LLSD::Real(3.0))("key2", "value2")("key3", llsd::array(1, 2, 3));

        EXPECT_TRUE(boost::hash<LLSD>{}(data_m1) == boost::hash<LLSD>{}(data_m2)) << "hash: identical maps produce identical results";

        LLSD data_m3 = LLSDMap("key1", LLSD::Real(5.0))("key2", "value2")("key3", llsd::array(1, 2, 3));
        EXPECT_TRUE(boost::hash<LLSD>{}(data_m1) != boost::hash<LLSD>{}(data_m3)) << "hash: Different values in the map produce different hashes.";

        LLSD data_m4 = LLSDMap("keyA", LLSD::Real(3.0))("key2", "value2")("key3", llsd::array(1, 2, 3));
        EXPECT_TRUE(boost::hash<LLSD>{}(data_m1) != boost::hash<LLSD>{}(data_m4)) << "hash: Different keys in the map produce different hashes.";

    }
}
