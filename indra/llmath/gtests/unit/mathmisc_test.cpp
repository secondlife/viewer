/**
 * @file mathmisc_test.cpp
 * @author Phoenix
 * @date 2005-09-26
 * @brief Tests for basic llmath functions and LLLine.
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

#include "llgtest.h"

#include "llline.h"
#include "llmath.h"
#include "llrand.h"
#include "v3math.h"

#include <bit>
#include <cmath>
#include <limits>

namespace
{

const F32 SMALL_RADIUS = 1.0f;
const F32 MEDIUM_RADIUS = 5.0f;
const F32 LARGE_RADIUS = 10.0f;

const F32 ALMOST_PARALLEL = 0.99f;

} // namespace

//
// BasicLindenMath
//

TEST(BasicLindenMath, LlabsInteger)
{
    S32 val = 89543;
    val = llabs(val);
    EXPECT_TRUE(89543 == val) << "integer absolute value 1";
    val = -500;
    val = llabs(val);
    EXPECT_TRUE(500 == val) << "integer absolute value 2";
}

TEST(BasicLindenMath, LlabsFloat)
{
    F32 val = -2583.4f;
    val = llabs(val);
    EXPECT_TRUE(2583.4f == val) << "float absolute value 1";
    val = 430903.f;
    val = llabs(val);
    EXPECT_TRUE(430903.f == val) << "float absolute value 2";
}

TEST(BasicLindenMath, LlabsDouble)
{
    F64 val = 387439393.987329839;
    val = llabs(val);
    EXPECT_TRUE(387439393.987329839 == val) << "double absolute value 1";
    val = -8937843.9394878;
    val = llabs(val);
    EXPECT_TRUE(8937843.9394878 == val) << "double absolute value 2";
}

TEST(BasicLindenMath, LltruncFloat)
{
    F32 val = 430903.9f;
    S32 val1 = lltrunc(val);
    EXPECT_TRUE(430903 == val1) << "float truncate value 1";
    val = -2303.9f;
    val1 = lltrunc(val);
    EXPECT_TRUE(-2303 == val1) << "float truncate value 2";
}

TEST(BasicLindenMath, LltruncDouble)
{
    F64 val = 387439393.987329839;
    S32 val1 = lltrunc(val);
    EXPECT_TRUE(387439393 == val1) << "float truncate value 1";
    val = -387439393.987329839;
    val1 = lltrunc(val);
    EXPECT_TRUE(-387439393 == val1) << "float truncate value 2";
}

TEST(BasicLindenMath, LlfloorFloat)
{
    F32 val = 430903.2f;
    S32 val1 = llfloor(val);
    EXPECT_TRUE(430903 == val1) << "float llfloor value 1";
    val = -430903.9f;
    val1 = llfloor(val);
    EXPECT_TRUE(-430904 == val1) << "float llfloor value 2";
}

TEST(BasicLindenMath, LlceilFloat)
{
    F32 val = 430903.2f;
    S32 val1 = llceil(val);
    EXPECT_TRUE(430904 == val1) << "float llceil value 1";
    val = -430903.9f;
    val1 = llceil(val);
    EXPECT_TRUE(-430903 == val1) << "float llceil value 2";
}

TEST(BasicLindenMath, LlRoundFloatToInteger)
{
    F32 val = 430903.2f;
    S32 val1 = ll_round(val);
    EXPECT_TRUE(430903 == val1) << "float ll_round value 1";
    val = -430903.9f;
    val1 = ll_round(val);
    EXPECT_TRUE(-430904 == val1) << "float ll_round value 2";
}

TEST(BasicLindenMath, LlRoundFloatToNearest)
{
    F32 val = 430905.2654f, nearest = 100.f;
    val = ll_round(val, nearest);
    EXPECT_TRUE(430900 == val) << "float ll_round value 1";
    val = -430905.2654f, nearest = 10.f;
    val = ll_round(val, nearest);
    EXPECT_TRUE(-430910 == val) << "float ll_round value 1";
}

TEST(BasicLindenMath, LlRoundDoubleToNearest)
{
    F64 val = 430905.2654, nearest = 100.0;
    val = ll_round(val, nearest);
    EXPECT_TRUE(430900 == val) << "double ll_round value 1";
    val = -430905.2654, nearest = 10.0;
    val = ll_round(val, nearest);
    EXPECT_TRUE(-430910.00000 == val) << "double ll_round value 1";
}

TEST(BasicLindenMath, LlsimpleAngleWrapsToPlusMinusPi)
{
    F32 angle = 3506.f;
    angle =  llsimple_angle(angle);
    EXPECT_TRUE(angle <= F_PI && angle >= -F_PI) << "llsimple_angle  value 1";
    angle = -431.f;
    angle =  llsimple_angle(angle);
    EXPECT_TRUE(angle <= F_PI && angle >= -F_PI) << "llsimple_angle  value 1";
}

TEST(BasicLindenMath, IsZero)
{
    EXPECT_TRUE(is_zero(0.f)) << "is_zero +0";
    EXPECT_TRUE(is_zero(-0.f)) << "is_zero -0";
    EXPECT_TRUE(!is_zero(std::numeric_limits<F32>::denorm_min())) << "is_zero smallest denormal";
    EXPECT_TRUE(!is_zero(1.f)) << "is_zero 1";
    EXPECT_TRUE(!is_zero(-1.f)) << "is_zero -1";
    EXPECT_TRUE(!is_zero(std::numeric_limits<F32>::infinity())) << "is_zero infinity";
    EXPECT_TRUE(!is_zero(std::numeric_limits<F32>::quiet_NaN())) << "is_zero NaN";

    static_assert(is_zero(-0.f));
    static_assert(is_approx_equal(1.f, 1.f));
    static_assert(is_approx_equal(1.0, 1.0));
}

TEST(BasicLindenMath, IsApproxEqualF32)
{
    auto f32_add_ulps = [](F32 v, U32 n)
    {
        return std::bit_cast<F32>(std::bit_cast<U32>(v) + n);
    };

    constexpr F32 inf   = std::numeric_limits<F32>::infinity();
    constexpr F32 nan   = std::numeric_limits<F32>::quiet_NaN();
    constexpr F32 d_min = std::numeric_limits<F32>::denorm_min();
    constexpr F32 f_max = std::numeric_limits<F32>::max();
    constexpr F32 f_low = std::numeric_limits<F32>::lowest();

    EXPECT_TRUE(is_approx_equal(1.f, 1.f)) << "f32 identical";
    EXPECT_TRUE(is_approx_equal(1.f, f32_add_ulps(1.f, 1))) << "f32 +1 ulp";
    EXPECT_TRUE(is_approx_equal(f32_add_ulps(1.f, 1), 1.f)) << "f32 -1 ulp";
    EXPECT_TRUE(!is_approx_equal(1.f, f32_add_ulps(1.f, 2))) << "f32 +2 ulp";
    EXPECT_TRUE(is_approx_equal(-1.f, f32_add_ulps(-1.f, 1))) << "f32 negative +1 ulp";
    EXPECT_TRUE(!is_approx_equal(-1.f, f32_add_ulps(-1.f, 2))) << "f32 negative +2 ulp";
    EXPECT_TRUE(is_approx_equal(1.f, std::nextafter(1.f, 0.f))) << "f32 exponent boundary";
    EXPECT_TRUE(!is_approx_equal(1.f, -1.f)) << "f32 opposite sign";
    EXPECT_TRUE(!is_approx_equal(1.f, 2.f)) << "f32 unrelated";

    EXPECT_TRUE(is_approx_equal(0.f, -0.f)) << "f32 +0 vs -0";
    EXPECT_TRUE(is_approx_equal(d_min, 0.f)) << "f32 +denorm vs +0";
    EXPECT_TRUE(is_approx_equal(-d_min, 0.f)) << "f32 -denorm vs +0";
    EXPECT_TRUE(is_approx_equal(-d_min, -0.f)) << "f32 -denorm vs -0";
    EXPECT_TRUE(!is_approx_equal(d_min, -d_min)) << "f32 +denorm vs -denorm is 2 ulp";

    EXPECT_TRUE(!is_approx_equal(nan, nan)) << "f32 NaN vs NaN";
    EXPECT_TRUE(!is_approx_equal(nan, 1.f)) << "f32 NaN vs 1";
    EXPECT_TRUE(!is_approx_equal(1.f, nan)) << "f32 1 vs NaN";
    EXPECT_TRUE(!is_approx_equal(nan, inf)) << "f32 NaN vs inf";

    EXPECT_TRUE(is_approx_equal(inf, inf)) << "f32 +inf vs +inf";
    EXPECT_TRUE(is_approx_equal(-inf, -inf)) << "f32 -inf vs -inf";
    EXPECT_TRUE(!is_approx_equal(inf, -inf)) << "f32 +inf vs -inf";
    EXPECT_TRUE(!is_approx_equal(inf, f_max)) << "f32 +inf vs max";
    EXPECT_TRUE(!is_approx_equal(-inf, f_low)) << "f32 -inf vs lowest";
}

TEST(BasicLindenMath, IsApproxEqualF64)
{
    auto f64_add_ulps = [](F64 v, U64 n)
    {
        return std::bit_cast<F64>(std::bit_cast<U64>(v) + n);
    };

    constexpr F64 inf   = std::numeric_limits<F64>::infinity();
    constexpr F64 nan   = std::numeric_limits<F64>::quiet_NaN();
    constexpr F64 d_min = std::numeric_limits<F64>::denorm_min();
    constexpr F64 f_max = std::numeric_limits<F64>::max();
    constexpr F64 f_low = std::numeric_limits<F64>::lowest();

    EXPECT_TRUE(is_approx_equal(1.0, 1.0)) << "f64 identical";
    EXPECT_TRUE(is_approx_equal(1.0, f64_add_ulps(1.0, 1))) << "f64 +1 ulp";
    EXPECT_TRUE(is_approx_equal(f64_add_ulps(1.0, 1), 1.0)) << "f64 -1 ulp";
    EXPECT_TRUE(!is_approx_equal(1.0, f64_add_ulps(1.0, 2))) << "f64 +2 ulp";
    EXPECT_TRUE(is_approx_equal(-1.0, f64_add_ulps(-1.0, 1))) << "f64 negative +1 ulp";
    EXPECT_TRUE(!is_approx_equal(-1.0, f64_add_ulps(-1.0, 2))) << "f64 negative +2 ulp";
    EXPECT_TRUE(!is_approx_equal(1.0, -1.0)) << "f64 opposite sign";

    EXPECT_TRUE(!is_approx_equal(1.0, f64_add_ulps(1.0, U64(1) << 32))) << "f64 2^32 ulp apart";
    EXPECT_TRUE(!is_approx_equal(1.0, f64_add_ulps(1.0, (U64(1) << 32) + 1))) << "f64 2^32+1 ulp apart";

    EXPECT_TRUE(is_approx_equal(0.0, -0.0)) << "f64 +0 vs -0";
    EXPECT_TRUE(is_approx_equal(d_min, 0.0)) << "f64 +denorm vs +0";
    EXPECT_TRUE(is_approx_equal(-d_min, 0.0)) << "f64 -denorm vs +0";
    EXPECT_TRUE(is_approx_equal(-d_min, -0.0)) << "f64 -denorm vs -0";
    EXPECT_TRUE(!is_approx_equal(d_min, -d_min)) << "f64 +denorm vs -denorm is 2 ulp";

    EXPECT_TRUE(!is_approx_equal(nan, nan)) << "f64 NaN vs NaN";
    EXPECT_TRUE(!is_approx_equal(nan, 1.0)) << "f64 NaN vs 1";
    EXPECT_TRUE(!is_approx_equal(1.0, nan)) << "f64 1 vs NaN";
    EXPECT_TRUE(!is_approx_equal(nan, inf)) << "f64 NaN vs inf";

    EXPECT_TRUE(is_approx_equal(inf, inf)) << "f64 +inf vs +inf";
    EXPECT_TRUE(is_approx_equal(-inf, -inf)) << "f64 -inf vs -inf";
    EXPECT_TRUE(!is_approx_equal(inf, -inf)) << "f64 +inf vs -inf";
    EXPECT_TRUE(!is_approx_equal(inf, f_max)) << "f64 +inf vs max";
    EXPECT_TRUE(!is_approx_equal(-inf, f_low)) << "f64 -inf vs lowest";
}

//
// LLLine
//

// Test for LLLine::intersects(point), which returns true if the line
// passes within some tolerance of point.
TEST(LLLine, IntersectsNearbyPoint)
{
    // these tests will have some floating point error,
    // so we need to specify how much error is ok
    F32 allowable_relative_error = 0.00001f;
    S32 number_of_tests = 100;
    for (S32 test = 0; test < number_of_tests; ++test)
    {
        // generate some random point to be on the line
        LLVector3 point_on_line( ll_frand(2.f) - 1.f,
                                 ll_frand(2.f) - 1.f,
                                 ll_frand(2.f) - 1.f);
        point_on_line.normalize();
        point_on_line *= ll_frand(LARGE_RADIUS);

        // generate some random point to "intersect"
        LLVector3 random_direction ( ll_frand(2.f) - 1.f,
                                     ll_frand(2.f) - 1.f,
                                     ll_frand(2.f) - 1.f);
        random_direction.normalize();

        LLVector3 random_offset( ll_frand(2.f) - 1.f,
                                 ll_frand(2.f) - 1.f,
                                 ll_frand(2.f) - 1.f);
        random_offset.normalize();
        random_offset *= ll_frand(SMALL_RADIUS);

        LLVector3 point = point_on_line + MEDIUM_RADIUS * random_direction
            + random_offset;

        // compute the axis of approach (a unit vector between the points)
        LLVector3 axis_of_approach = point - point_on_line;
        axis_of_approach.normalize();

        // compute the direction of the the first line (perp to axis_of_approach)
        LLVector3 first_dir( ll_frand(2.f) - 1.f,
                             ll_frand(2.f) - 1.f,
                             ll_frand(2.f) - 1.f);
        first_dir.normalize();
        F32 dot = first_dir * axis_of_approach;
        first_dir -= dot * axis_of_approach;    // subtract component parallel to axis
        first_dir.normalize();

        // construct the line
        LLVector3 another_point_on_line = point_on_line + ll_frand(LARGE_RADIUS) * first_dir;
        LLLine line(another_point_on_line, point_on_line);

        // test that the intersection point is within MEDIUM_RADIUS + SMALL_RADIUS
        F32 test_radius = MEDIUM_RADIUS + SMALL_RADIUS;
        test_radius += (LARGE_RADIUS * allowable_relative_error);
        EXPECT_TRUE(line.intersects(point, test_radius)) << "line should pass near intersection point";

        test_radius = allowable_relative_error * (point - point_on_line).length();
        EXPECT_TRUE(line.intersects(point_on_line, test_radius)) << "line should intersect point used to define it";
    }
}

// Test for LLLine::nearestApproach(LLLine), which computes the point on a
// line nearest another line.
TEST(LLLine, NearestApproachBetweenLines)
{
    // The body of this test was removed because it failed intermittently
    // on all platforms; reported as skipped until someone investigates.
    GTEST_SKIP() << "Fails intermittently on all platforms - see DEV-16600";
}

// Test for LLLine::getIntersectionBetweenTwoPlanes().
TEST(LLLine, IntersectionBetweenTwoPlanes)
{
    // first some known tests
    LLLine xy_plane(LLVector3(0.f, 0.f, 2.f), LLVector3(0.f, 0.f, 3.f));
    LLLine yz_plane(LLVector3(2.f, 0.f, 0.f), LLVector3(3.f, 0.f, 0.f));
    LLLine zx_plane(LLVector3(0.f, 2.f, 0.f), LLVector3(0.f, 3.f, 0.f));

    LLLine x_line;
    LLLine y_line;
    LLLine z_line;

    bool x_success = LLLine::getIntersectionBetweenTwoPlanes(x_line, xy_plane, zx_plane);
    bool y_success = LLLine::getIntersectionBetweenTwoPlanes(y_line, yz_plane, xy_plane);
    bool z_success = LLLine::getIntersectionBetweenTwoPlanes(z_line, zx_plane, yz_plane);

    EXPECT_TRUE(x_success) << "xy and zx planes should intersect";
    EXPECT_TRUE(y_success) << "yz and xy planes should intersect";
    EXPECT_TRUE(z_success) << "zx and yz planes should intersect";

    LLVector3 direction = x_line.getDirection();
    EXPECT_TRUE(fabs(direction.mV[VX]) == 1.f
                && 0.f == direction.mV[VY]
                && 0.f == direction.mV[VZ]) << "x_line should be parallel to x_axis";
    direction = y_line.getDirection();
    EXPECT_TRUE(0.f == direction.mV[VX]
                && fabs(direction.mV[VY]) == 1.f
                && 0.f == direction.mV[VZ]) << "y_line should be parallel to y_axis";
    direction = z_line.getDirection();
    EXPECT_TRUE(0.f == direction.mV[VX]
                && 0.f == direction.mV[VY]
                && fabs(direction.mV[VZ]) == 1.f) << "z_line should be parallel to z_axis";

    // next some random tests
    F32 allowable_relative_error = 0.0001f;
    S32 number_of_tests = 20;
    for (S32 test = 0; test < number_of_tests; ++test)
    {
        // generate the known line
        LLVector3 some_point( ll_frand(2.f) - 1.f,
                              ll_frand(2.f) - 1.f,
                              ll_frand(2.f) - 1.f);
        some_point.normalize();
        some_point *= ll_frand(LARGE_RADIUS);
        LLVector3 another_point( ll_frand(2.f) - 1.f,
                                 ll_frand(2.f) - 1.f,
                                 ll_frand(2.f) - 1.f);
        another_point.normalize();
        another_point *= ll_frand(LARGE_RADIUS);
        LLLine known_intersection(some_point, another_point);

        // compute a plane that intersect the line
        LLVector3 point_on_plane( ll_frand(2.f) - 1.f,
                                  ll_frand(2.f) - 1.f,
                                  ll_frand(2.f) - 1.f);
        point_on_plane.normalize();
        point_on_plane *= ll_frand(LARGE_RADIUS);
        LLVector3 plane_normal = (point_on_plane - some_point) % known_intersection.getDirection();
        plane_normal.normalize();
        LLLine first_plane(point_on_plane, point_on_plane + plane_normal);

        // compute a different plane that intersect the line
        LLVector3 point_on_different_plane( ll_frand(2.f) - 1.f,
                                            ll_frand(2.f) - 1.f,
                                            ll_frand(2.f) - 1.f);
        point_on_different_plane.normalize();
        point_on_different_plane *= ll_frand(LARGE_RADIUS);
        LLVector3 different_plane_normal = (point_on_different_plane - another_point) % known_intersection.getDirection();
        different_plane_normal.normalize();
        LLLine second_plane(point_on_different_plane, point_on_different_plane + different_plane_normal);

        if (fabs(plane_normal * different_plane_normal) > ALMOST_PARALLEL)
        {
            // the two planes are approximately parallel, so we won't test this case
            continue;
        }

        LLLine measured_intersection;
        bool success = LLLine::getIntersectionBetweenTwoPlanes(
                measured_intersection,
                first_plane,
                second_plane);

        EXPECT_TRUE(success) << "plane intersection should succeed";

        F32 dot = fabs(known_intersection.getDirection() * measured_intersection.getDirection());
        EXPECT_TRUE(dot > ALMOST_PARALLEL) << "measured intersection should be parallel to known intersection";

        EXPECT_TRUE(measured_intersection.intersects(some_point, LARGE_RADIUS * allowable_relative_error))
            << "measured intersection should pass near known point";
    }
}
