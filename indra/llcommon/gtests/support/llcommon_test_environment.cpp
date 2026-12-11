/**
 * @file   llcommon_test_environment.cpp
 * @brief  Sets llcommon up for GoogleTest tests, as the tut harness did.
 *
 * $LicenseInfo:firstyear=2026&license=viewerlgpl$
 * Second Life Viewer Source Code
 * Copyright (C) 2026, Linden Research, Inc.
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

// This file is compiled into each test (llcommon_gtest_support is an OBJECT
// library), so the static registration below runs before main() calls
// RUN_ALL_TESTS().
//
// Environment variables, as with the tut harness:
//   LOGTEST=<level>  log at <level> and above to stderr as tests run, instead
//                    of capturing.
//   LOGFAIL=<level>  capture at <level> and above (default DEBUG).
// Captured messages are printed when a test fails, and discarded otherwise.

#include "linden_common.h"

#include "llcommontest.h"

#include "llapr.h"
#include "llerrorcontrol.h"
#include "llformat.h"
#include "lltrace.h"
#include "lltracethreadrecorder.h"

#include <cstdlib>
#include <iostream>
#include <mutex>
#include <vector>

namespace
{

void failOnLLErrs(const std::string& message)
{
    llgtest::fail("llerrs message: " + message);
}

// Keeps the current test's log messages, to print if it fails.
class CaptureForFailure : public LLError::Recorder
{
public:
    void recordMessage(LLError::ELevel, const std::string& message) override
    {
        std::lock_guard<std::mutex> lock(mMutex);
        mMessages.push_back(message);
    }

    void clear()
    {
        std::lock_guard<std::mutex> lock(mMutex);
        mMessages.clear();
    }

    void replay(std::ostream& out)
    {
        std::lock_guard<std::mutex> lock(mMutex);
        if (mMessages.empty())
        {
            return;
        }
        out << "---- log messages from this test ----\n";
        for (const auto& message : mMessages)
        {
            out << message << '\n';
        }
        out << "---- end of log messages ----" << std::endl;
    }

private:
    std::mutex               mMutex;
    std::vector<std::string> mMessages;
};

std::shared_ptr<CaptureForFailure> sCapture;

class ReplayLogOnFailure : public ::testing::EmptyTestEventListener
{
    void OnTestStart(const ::testing::TestInfo&) override
    {
        if (sCapture)
        {
            sCapture->clear();
        }
    }

    void OnTestEnd(const ::testing::TestInfo& info) override
    {
        if (sCapture && info.result() && info.result()->Failed())
        {
            sCapture->replay(std::cerr);
        }
    }
};

class LLCommonEnvironment : public ::testing::Environment
{
public:
    void SetUp() override
    {
        ll_init_apr();

        const char* logtest = getenv("LOGTEST");
        if (logtest && *logtest)
        {
            LLError::initForApplication(".", ".", true /* log to stderr */);
            LLError::setDefaultLevel(LLError::decodeLevel(logtest));
        }
        else
        {
            LLError::initForApplication(".", ".", false /* not to stderr */);
            const char* logfail = getenv("LOGFAIL");
            LLError::setDefaultLevel((logfail && *logfail) ? LLError::decodeLevel(logfail)
                                                           : LLError::LEVEL_DEBUG);
            sCapture = std::make_shared<CaptureForFailure>();
            LLError::addRecorder(sCapture);
        }
        LLError::setFatalFunction(failOnLLErrs);

        mMasterRecorder = new LLTrace::ThreadRecorder();
        LLTrace::set_master_thread_recorder(mMasterRecorder);
    }

    void TearDown() override
    {
        if (sCapture)
        {
            LLError::removeRecorder(sCapture);
            sCapture.reset();
        }
        // The master recorder is left for exit to clean up, as the tut
        // harness did: singletons destroyed at exit may still use it.
        ll_cleanup_apr();
    }

private:
    LLTrace::ThreadRecorder* mMasterRecorder{ nullptr };
};

const bool sRegistered = []
{
    ::testing::AddGlobalTestEnvironment(new LLCommonEnvironment);
    ::testing::UnitTest::GetInstance()->listeners().Append(new ReplayLogOnFailure);
    return true;
}();

// Appends the first difference between actual and expected, below 'path',
// to 'out'.  Returns false if there is one.
bool compareLLSD(const std::string& path, const LLSD& actual, const LLSD& expected, std::ostream& out)
{
    auto differ = [&](const char* what, const auto& a, const auto& e)
    {
        out << (path.empty() ? "" : path + " ") << what << ": actual " << a << ", expected " << e;
        return false;
    };

    if (actual.type() != expected.type())
    {
        return differ("type", actual.type(), expected.type());
    }
    switch (actual.type())
    {
    case LLSD::TypeUndefined:
        return true;
    case LLSD::TypeBoolean:
        return actual.asBoolean() == expected.asBoolean() || differ("boolean", actual.asBoolean(), expected.asBoolean());
    case LLSD::TypeInteger:
        return actual.asInteger() == expected.asInteger() || differ("integer", actual.asInteger(), expected.asInteger());
    case LLSD::TypeReal:
        return actual.asReal() == expected.asReal() || differ("real", actual.asReal(), expected.asReal());
    case LLSD::TypeString:
        return actual.asString() == expected.asString() || differ("string", actual.asString(), expected.asString());
    case LLSD::TypeUUID:
        return actual.asUUID() == expected.asUUID() || differ("uuid", actual.asUUID(), expected.asUUID());
    case LLSD::TypeDate:
        return actual.asDate().secondsSinceEpoch() == expected.asDate().secondsSinceEpoch() ||
               differ("date", actual.asDate(), expected.asDate());
    case LLSD::TypeURI:
        return actual.asString() == expected.asString() || differ("uri", actual.asString(), expected.asString());
    case LLSD::TypeBinary:
    {
        const LLSD::Binary& a = actual.asBinary();
        const LLSD::Binary& e = expected.asBinary();
        if (a.size() != e.size())
        {
            return differ("binary size", a.size(), e.size());
        }
        for (size_t i = 0; i < a.size(); ++i)
        {
            if (a[i] != e[i])
            {
                return differ(llformat("binary[%zu]", i).c_str(), int(a[i]), int(e[i]));
            }
        }
        return true;
    }
    case LLSD::TypeMap:
    {
        if (actual.size() != expected.size())
        {
            return differ("map size", actual.size(), expected.size());
        }
        for (auto a = actual.beginMap(), e = expected.beginMap(); a != actual.endMap(); ++a, ++e)
        {
            if (a->first != e->first)
            {
                return differ("map key", a->first, e->first);
            }
            if (!compareLLSD(path + "[\"" + a->first + "\"]", a->second, e->second, out))
            {
                return false;
            }
        }
        return true;
    }
    case LLSD::TypeArray:
    {
        if (actual.size() != expected.size())
        {
            return differ("array size", actual.size(), expected.size());
        }
        for (int i = 0; i < actual.size(); ++i)
        {
            if (!compareLLSD(path + llformat("[%d]", i), actual[i], expected[i], out))
            {
                return false;
            }
        }
        return true;
    }
    default:
        return differ("unknown type", actual.type(), expected.type());
    }
}

} // namespace

namespace llgtest
{

::testing::AssertionResult LLSDEqual(const char* actual_expr, const char* expected_expr,
                                     const LLSD& actual, const LLSD& expected)
{
    std::ostringstream difference;
    if (compareLLSD("", actual, expected, difference))
    {
        return ::testing::AssertionSuccess();
    }
    return ::testing::AssertionFailure()
        << actual_expr << " != " << expected_expr << "\n  first difference: " << difference.str()
        << "\n  actual:   " << actual << "\n  expected: " << expected;
}

} // namespace llgtest
