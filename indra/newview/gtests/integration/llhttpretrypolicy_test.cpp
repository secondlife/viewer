/**
 * @file llhttpretrypolicy_test.cpp
 * @brief Header tests to exercise the LLHTTPRetryPolicy classes.
 *
 * $LicenseInfo:firstyear=2013&license=viewerlgpl$
 * Second Life Viewer Source Code
 * Copyright (C) 2013, Linden Research, Inc.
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

#include "../llviewerprecompiledheaders.h"
#include "../llhttpretrypolicy.h"

#include "support/llcommontest.h"

TEST(LLAdaptiveRetryPolicy, NeverRetry)
{
    LLAdaptiveRetryPolicy never_retry(1.0,1.0,1.0,0);
    LLSD headers;
    F32 wait_seconds;

    // No retry until we've failed a try.
    EXPECT_FALSE(never_retry.shouldRetry(wait_seconds)) << "never retry 0";

    // 0 retries max.
    never_retry.onFailure(500,headers);
    EXPECT_FALSE(never_retry.shouldRetry(wait_seconds)) << "never retry 1";
}

TEST(LLAdaptiveRetryPolicy, RetryOn4xxOnlyIfEnabled)
{
    LLSD headers;
    F32 wait_seconds;

    // Normally only retry on server error (5xx)
    LLAdaptiveRetryPolicy noRetry404(1.0,2.0,3.0,10);
    noRetry404.onFailure(404,headers);
    EXPECT_FALSE(noRetry404.shouldRetry(wait_seconds)) << "no retry on 404";

    // Can retry on 4xx errors if enabled by flag.
    bool do_retry_4xx = true;
    LLAdaptiveRetryPolicy doRetry404(1.0,2.0,3.0,10,do_retry_4xx);
    doRetry404.onFailure(404,headers);
    EXPECT_TRUE(doRetry404.shouldRetry(wait_seconds)) << "do retry on 404";
}

TEST(LLAdaptiveRetryPolicy, BasicRetryProgression)
{
    // Should retry after 1.0, 2.0, 3.0, 3.0 seconds.
    LLAdaptiveRetryPolicy basic_retry(1.0,3.0,2.0,4);
    LLSD headers;
    F32 wait_seconds;
    bool should_retry;
    U32 frac_bits = 6;

    // No retry until we've failed a try.
    EXPECT_FALSE(basic_retry.shouldRetry(wait_seconds)) << "basic_retry 0";

    // Starting wait 1.0
    basic_retry.onFailure(500,headers);
    should_retry = basic_retry.shouldRetry(wait_seconds);
    ASSERT_TRUE(should_retry) << "basic_retry 1";
    EXPECT_APPROX_FRACTION(wait_seconds, 1.0F, frac_bits) << "basic_retry 1";

    // Double wait to 2.0
    basic_retry.onFailure(500,headers);
    should_retry = basic_retry.shouldRetry(wait_seconds);
    ASSERT_TRUE(should_retry) << "basic_retry 2";
    EXPECT_APPROX_FRACTION(wait_seconds, 2.0F, frac_bits) << "basic_retry 2";

    // Hit max wait of 3.0 (4.0 clamped to max 3)
    basic_retry.onFailure(500,headers);
    should_retry = basic_retry.shouldRetry(wait_seconds);
    ASSERT_TRUE(should_retry) << "basic_retry 3";
    EXPECT_APPROX_FRACTION(wait_seconds, 3.0F, frac_bits) << "basic_retry 3";

    // At max wait, should stay at 3.0
    basic_retry.onFailure(500,headers);
    should_retry = basic_retry.shouldRetry(wait_seconds);
    ASSERT_TRUE(should_retry) << "basic_retry 4";
    EXPECT_APPROX_FRACTION(wait_seconds, 3.0F, frac_bits) << "basic_retry 4";

    // Max retries, should fail now.
    basic_retry.onFailure(500,headers);
    should_retry = basic_retry.shouldRetry(wait_seconds);
    EXPECT_FALSE(should_retry) << "basic_retry 5";

    // Max retries, should fail now.
    basic_retry.onFailure(500,headers);
    should_retry = basic_retry.shouldRetry(wait_seconds);
    EXPECT_FALSE(should_retry) << "basic_retry 5";

    // After a success, should reset to the starting state.
    basic_retry.onSuccess();

    // No retry until we've failed a try.
    EXPECT_FALSE(basic_retry.shouldRetry(wait_seconds)) << "basic_retry 6";

    // Starting wait 1.0
    basic_retry.onFailure(500,headers);
    should_retry = basic_retry.shouldRetry(wait_seconds);
    ASSERT_TRUE(should_retry) << "basic_retry 7";
    EXPECT_APPROX_FRACTION(wait_seconds, 1.0F, frac_bits) << "basic_retry 7";

    // Double wait to 2.0
    basic_retry.onFailure(500,headers);
    should_retry = basic_retry.shouldRetry(wait_seconds);
    ASSERT_TRUE(should_retry) << "basic_retry 8";
    EXPECT_APPROX_FRACTION(wait_seconds, 2.0F, frac_bits) << "basic_retry 8";
}

// Retries should stop as soon as a non-5xx error is received.
TEST(LLAdaptiveRetryPolicy, StopOnNon5xxError)
{
    // Should retry after 1.0, 2.0, 3.0, 3.0 seconds.
    LLAdaptiveRetryPolicy killer404(1.0,3.0,2.0,4);
    LLSD headers;
    F32 wait_seconds;
    bool should_retry;
    U32 frac_bits = 6;

    // Starting wait 1.0
    killer404.onFailure(500,headers);
    should_retry = killer404.shouldRetry(wait_seconds);
    ASSERT_TRUE(should_retry) << "killer404 1";
    EXPECT_APPROX_FRACTION(wait_seconds, 1.0F, frac_bits) << "killer404 1";

    // Double wait to 2.0
    killer404.onFailure(500,headers);
    should_retry = killer404.shouldRetry(wait_seconds);
    ASSERT_TRUE(should_retry) << "killer404 2";
    EXPECT_APPROX_FRACTION(wait_seconds, 2.0F, frac_bits) << "killer404 2";

    // Should fail on non-5xx
    killer404.onFailure(404,headers);
    should_retry = killer404.shouldRetry(wait_seconds);
    EXPECT_FALSE(should_retry) << "killer404 3";

    // After a non-5xx, should keep failing.
    killer404.onFailure(500,headers);
    should_retry = killer404.shouldRetry(wait_seconds);
    EXPECT_FALSE(should_retry) << "killer404 4";
}

// Test handling of "retry-after" header. If present, this header
// value overrides the computed delay, but does not affect the
// progression of delay values.  For example, if the normal
// progression of delays would be 1,2,4,8..., but the 2nd and 3rd calls
// get a retry header of 33, the pattern would become 1,33,33,8...
TEST(LLAdaptiveRetryPolicy, RetryAfterHeader)
{
    LLAdaptiveRetryPolicy policy(1.0,25.0,2.0,6);
    LLSD headers_with_retry;
    headers_with_retry[HTTP_IN_HEADER_RETRY_AFTER] = "666";
    LLSD headers_without_retry;
    F32 wait_seconds;
    bool should_retry;
    U32 frac_bits = 6;

    policy.onFailure(500,headers_without_retry);
    should_retry = policy.shouldRetry(wait_seconds);
    ASSERT_TRUE(should_retry) << "retry header 1";
    EXPECT_APPROX_FRACTION(wait_seconds, 1.0F, frac_bits) << "retry header 1";

    policy.onFailure(500,headers_without_retry);
    should_retry = policy.shouldRetry(wait_seconds);
    ASSERT_TRUE(should_retry) << "retry header 2";
    EXPECT_APPROX_FRACTION(wait_seconds, 2.0F, frac_bits) << "retry header 2";

    policy.onFailure(500,headers_with_retry);
    should_retry = policy.shouldRetry(wait_seconds);
    ASSERT_TRUE(should_retry) << "retry header 3";
    // 4.0 overrides by header -> 666.0
    EXPECT_APPROX_FRACTION(wait_seconds, 666.0F, frac_bits) << "retry header 3";

    policy.onFailure(500,headers_with_retry);
    should_retry = policy.shouldRetry(wait_seconds);
    ASSERT_TRUE(should_retry) << "retry header 4";
    // 8.0 overrides by header -> 666.0
    EXPECT_APPROX_FRACTION(wait_seconds, 666.0F, frac_bits) << "retry header 4";

    policy.onFailure(500,headers_without_retry);
    should_retry = policy.shouldRetry(wait_seconds);
    ASSERT_TRUE(should_retry) << "retry header 5";
    EXPECT_APPROX_FRACTION(wait_seconds, 16.0F, frac_bits) << "retry header 5";

    policy.onFailure(500,headers_without_retry);
    should_retry = policy.shouldRetry(wait_seconds);
    ASSERT_TRUE(should_retry) << "retry header 6";
    EXPECT_APPROX_FRACTION(wait_seconds, 25.0F, frac_bits) << "retry header 6";

    policy.onFailure(500,headers_with_retry);
    should_retry = policy.shouldRetry(wait_seconds);
    EXPECT_FALSE(should_retry) << "retry header 7";
}

// Test getSecondsUntilRetryAfter(const std::string& retry_after, F32& seconds_to_wait),
// used by header parsing of the retry policy.
TEST(LLAdaptiveRetryPolicy, GetSecondsUntilRetryAfter)
{
    F32 seconds_to_wait;
    bool success;

    std::string str1("0");
    seconds_to_wait = F32_MAX;
    success = LLAdaptiveRetryPolicy::getSecondsUntilRetryAfter(str1, seconds_to_wait);
    ASSERT_TRUE(success) << "parse 1";
    EXPECT_EQ(seconds_to_wait, 0.0) << "parse 1";

    std::string str2("999.9");
    seconds_to_wait = F32_MAX;
    success = LLAdaptiveRetryPolicy::getSecondsUntilRetryAfter(str2, seconds_to_wait);
    ASSERT_TRUE(success) << "parse 2";
    EXPECT_APPROX_FRACTION(seconds_to_wait, 999.9F, 8) << "parse 2";

    time_t nowseconds;
    time(&nowseconds);
    std::string str3 = LLDate((F64)(nowseconds+44)).asRFC1123();
    seconds_to_wait = F32_MAX;
    success = LLAdaptiveRetryPolicy::getSecondsUntilRetryAfter(str3, seconds_to_wait);
    std::cerr << " str3 [" << str3 << "]" << std::endl;
    ASSERT_TRUE(success) << "parse 3";
    EXPECT_NEAR(seconds_to_wait, 44.0F, 2.0F) << "parse 3";
}

// Test retry-after field in both llmessage and CoreHttp headers.
TEST(LLAdaptiveRetryPolicy, RetryAfterInLLSDAndCoreHttpHeaders)
{
    std::cerr << "7 starts" << std::endl;

    LLSD sd_headers;
    time_t nowseconds;
    time(&nowseconds);
    LLAdaptiveRetryPolicy policy(17.0,644.0,3.0,5);
    F32 seconds_to_wait;
    bool should_retry;

    // No retry until we've failed a try.
    EXPECT_FALSE(policy.shouldRetry(seconds_to_wait)) << "header 0";

    // no retry header, use default.
    policy.onFailure(500,LLSD());
    should_retry = policy.shouldRetry(seconds_to_wait);
    ASSERT_TRUE(should_retry) << "header 1";
    EXPECT_APPROX_FRACTION(seconds_to_wait, 17.0F, 6) << "header 1";

    // retry header should override, give delay of 0
    std::string date_string = LLDate((F64)(nowseconds+7)).asRFC1123();
    sd_headers[HTTP_IN_HEADER_RETRY_AFTER] = date_string;
    policy.onFailure(503,sd_headers);
    should_retry = policy.shouldRetry(seconds_to_wait);
    ASSERT_TRUE(should_retry) << "header 2";
    EXPECT_NEAR(seconds_to_wait, 7.0F, 2.0F) << "header 2";

    LLCore::HttpResponse *response;
    LLCore::HttpHeaders::ptr_t headers;

    response = new LLCore::HttpResponse();
    headers = LLCore::HttpHeaders::ptr_t(new LLCore::HttpHeaders());
    response->setStatus(503);
    response->setHeaders(headers);
    headers->append(HTTP_IN_HEADER_RETRY_AFTER, std::string("600"));
    policy.onFailure(response);
    should_retry = policy.shouldRetry(seconds_to_wait);
    ASSERT_TRUE(should_retry) << "header 3";
    EXPECT_APPROX_FRACTION(seconds_to_wait, 600.0F, 6) << "header 3";
    response->release();

    response = new LLCore::HttpResponse();
    headers = LLCore::HttpHeaders::ptr_t(new LLCore::HttpHeaders());
    response->setStatus(503);
    response->setHeaders(headers);
    time(&nowseconds);
    date_string = LLDate((F64)(nowseconds+77)).asRFC1123();
    std::cerr << "date_string [" << date_string << "]" << std::endl;
    headers->append(HTTP_IN_HEADER_RETRY_AFTER,date_string);
    policy.onFailure(response);
    should_retry = policy.shouldRetry(seconds_to_wait);
    ASSERT_TRUE(should_retry) << "header 4";
    EXPECT_NEAR(seconds_to_wait, 77.0F, 2.0F) << "header 4";
    response->release();

    // Timeout should be clamped at max.
    policy.onFailure(500,LLSD());
    should_retry = policy.shouldRetry(seconds_to_wait);
    ASSERT_TRUE(should_retry) << "header 5";
    EXPECT_APPROX_FRACTION(seconds_to_wait, 644.0F, 6) << "header 5";

    // No more retries.
    policy.onFailure(500,LLSD());
    should_retry = policy.shouldRetry(seconds_to_wait);
    EXPECT_FALSE(should_retry) << "header 6";
}
