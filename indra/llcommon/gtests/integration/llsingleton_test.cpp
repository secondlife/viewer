/**
 * @file llsingleton_test.cpp
 * @date 2011-08-11
 * @brief LLSingleton tests.
 *
 * $LicenseInfo:firstyear=2011&license=viewerlgpl$
 * Second Life Viewer Source Code
 * Copyright (C) 2011, Linden Research, Inc.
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
#include "support/wrapllerrs.h"

#include "llsd.h"
#include "llsingleton.h"

using ::testing::HasSubstr;

// Capture execution sequence by appending to log string.
std::string sLog;

#define DECLARE_CLASS(CLS)                          \
struct CLS: public LLSingleton<CLS>                 \
{                                                   \
    LLSINGLETON(CLS);                               \
    ~CLS();                                         \
public:                                             \
    static enum dep_flag {                          \
        DEP_NONE, /* no dependency */               \
        DEP_CTOR, /* dependency in ctor */          \
        DEP_INIT  /* dependency in initSingleton */ \
    } sDepFlag;                                     \
                                                    \
    void initSingleton() override;                  \
    void cleanupSingleton() override;               \
};                                                  \
                                                    \
CLS::dep_flag CLS::sDepFlag = DEP_NONE

DECLARE_CLASS(A);
DECLARE_CLASS(B);

#define DEFINE_MEMBERS(CLS, OTHER)              \
CLS::CLS()                                      \
{                                               \
    sLog.append(#CLS);                          \
    if (sDepFlag == DEP_CTOR)                   \
    {                                           \
        (void)OTHER::instance();                \
    }                                           \
}                                               \
                                                \
void CLS::initSingleton()                       \
{                                               \
    sLog.append("i" #CLS);                      \
    if (sDepFlag == DEP_INIT)                   \
    {                                           \
        (void)OTHER::instance();                \
    }                                           \
}                                               \
                                                \
void CLS::cleanupSingleton()                    \
{                                               \
    sLog.append("x" #CLS);                      \
}                                               \
                                                \
CLS::~CLS()                                     \
{                                               \
    sLog.append("~" #CLS);                      \
}

DEFINE_MEMBERS(A, B)
DEFINE_MEMBERS(B, A)

namespace
{

// We need a class created with the LLSingleton template to test with.
class LLSingletonTest: public LLSingleton<LLSingletonTest>
{
    LLSINGLETON_EMPTY_CTOR(LLSingletonTest);
};

} // namespace

TEST(LLSingleton, GetInstance)
{
    LLSingletonTest* singleton_test = LLSingletonTest::getInstance();
    EXPECT_NE(singleton_test, nullptr);
}

TEST(LLSingleton, DeleteAndRecreate)
{
    //Construct the instance
    LLSingletonTest::getInstance();
    EXPECT_TRUE(LLSingletonTest::instanceExists());

    //Delete the instance
    LLSingletonTest::deleteSingleton();
    EXPECT_FALSE(LLSingletonTest::instanceExists());

    //Construct it again.
    LLSingletonTest* singleton_test = LLSingletonTest::getInstance();
    EXPECT_NE(singleton_test, nullptr);
    EXPECT_TRUE(LLSingletonTest::instanceExists());
}

#define TESTS(CLS, OTHER)                                               \
    TEST(LLSingleton, Just##CLS)                                        \
    {                                                                   \
        CLS::sDepFlag = CLS::DEP_NONE;                                  \
        OTHER::sDepFlag = OTHER::DEP_NONE;                              \
        sLog.clear();                                                   \
                                                                        \
        (void)CLS::instance();                                          \
        EXPECT_EQ(sLog, #CLS "i" #CLS);                                 \
        LLSingletonBase::deleteAll();                                   \
        EXPECT_EQ(sLog, #CLS "i" #CLS "x" #CLS "~" #CLS);               \
    }                                                                   \
                                                                        \
    TEST(LLSingleton, CLS##CtorDepends##OTHER)                          \
    {                                                                   \
        CLS::sDepFlag = CLS::DEP_CTOR;                                  \
        OTHER::sDepFlag = OTHER::DEP_NONE;                              \
        sLog.clear();                                                   \
                                                                        \
        (void)CLS::instance();                                          \
        EXPECT_EQ(sLog, #CLS #OTHER "i" #OTHER "i" #CLS);               \
        LLSingletonBase::deleteAll();                                   \
        EXPECT_EQ(sLog, #CLS #OTHER "i" #OTHER "i" #CLS "x" #CLS "~" #CLS "x" #OTHER "~" #OTHER); \
    }                                                                   \
                                                                        \
    TEST(LLSingleton, CLS##InitDepends##OTHER)                          \
    {                                                                   \
        CLS::sDepFlag = CLS::DEP_INIT;                                  \
        OTHER::sDepFlag = OTHER::DEP_NONE;                              \
        sLog.clear();                                                   \
                                                                        \
        (void)CLS::instance();                                          \
        EXPECT_EQ(sLog, #CLS "i" #CLS #OTHER "i" #OTHER);               \
        LLSingletonBase::deleteAll();                                   \
        EXPECT_EQ(sLog, #CLS "i" #CLS #OTHER "i" #OTHER "x" #CLS "~" #CLS "x" #OTHER "~" #OTHER); \
    }                                                                   \
                                                                        \
    TEST(LLSingleton, CLS##CircularInit)                                \
    {                                                                   \
        CLS::sDepFlag = CLS::DEP_INIT;                                  \
        OTHER::sDepFlag = OTHER::DEP_CTOR;                              \
        sLog.clear();                                                   \
                                                                        \
        (void)CLS::instance();                                          \
        EXPECT_EQ(sLog, #CLS "i" #CLS #OTHER "i" #OTHER);               \
        LLSingletonBase::deleteAll();                                   \
        EXPECT_EQ(sLog, #CLS "i" #CLS #OTHER "i" #OTHER "x" #CLS "~" #CLS "x" #OTHER "~" #OTHER); \
    }

TESTS(A, B)
TESTS(B, A)

#define PARAMSINGLETON(cls)                                             \
    class cls: public LLParamSingleton<cls>                             \
    {                                                                   \
        LLSINGLETON(cls, const LLSD::String& str): mDesc(str) {}        \
        cls(LLSD::Integer i): mDesc(i) {}                               \
                                                                        \
    public:                                                             \
        std::string desc() const { return mDesc.asString(); }           \
                                                                        \
    private:                                                            \
        LLSD mDesc;                                                     \
    }

// Declare two otherwise-identical LLParamSingleton classes so we can
// validly initialize each using two different constructors. If we tried
// to test that with a single LLParamSingleton class within the same test
// program, we'd get 'trying to use deleted LLParamSingleton' errors.
PARAMSINGLETON(PSing1);
PARAMSINGLETON(PSing2);

TEST(LLSingleton, LLParamSingleton)
{
    WrapLLErrs catcherr;
    // query methods
    EXPECT_FALSE(PSing1::instanceExists()) << "false positive on instanceExists()";
    EXPECT_FALSE(PSing1::wasDeleted()) << "false positive on wasDeleted()";
    // try to reference before initializing
    std::string threw = catcherr.catch_llerrs([](){
            (void)PSing1::instance();
        });
    EXPECT_THAT(threw, HasSubstr("Uninitialized")) << "too-early instance() didn't throw";
    // getInstance() behaves the same as instance()
    threw = catcherr.catch_llerrs([](){
            (void)PSing1::getInstance();
        });
    EXPECT_THAT(threw, HasSubstr("Uninitialized")) << "too-early getInstance() didn't throw";
    // initialize using LLSD::String constructor
    PSing1::initParamSingleton("string");
    EXPECT_EQ(PSing1::instance().desc(), "string");
    EXPECT_TRUE(PSing1::instanceExists()) << "false negative on instanceExists()";
    // try to initialize again
    threw = catcherr.catch_llerrs([](){
            PSing1::initParamSingleton("again");
        });
    EXPECT_THAT(threw, HasSubstr("twice")) << "second ctor(string) didn't throw";
    // try to initialize using the other constructor -- should be
    // well-formed, but illegal at runtime
    threw = catcherr.catch_llerrs([](){
            PSing1::initParamSingleton(17);
        });
    EXPECT_THAT(threw, HasSubstr("twice")) << "other ctor(int) didn't throw";
    PSing1::deleteSingleton();
    EXPECT_TRUE(PSing1::wasDeleted()) << "false negative on wasDeleted()";
    threw = catcherr.catch_llerrs([](){
            (void)PSing1::instance();
        });
    EXPECT_THAT(threw, HasSubstr("deleted")) << "accessed deleted LLParamSingleton";
}

TEST(LLSingleton, LLParamSingletonAlternateCtor)
{
    WrapLLErrs catcherr;
    // We don't have to restate all the tests for PSing1. Only test validly
    // using the other constructor.
    PSing2::initParamSingleton(17);
    EXPECT_EQ(PSing2::instance().desc(), "17");
    // can't do it twice
    std::string threw = catcherr.catch_llerrs([](){
            PSing2::initParamSingleton(34);
        });
    EXPECT_THAT(threw, HasSubstr("twice")) << "second ctor(int) didn't throw";
    // can't use the other constructor either
    threw = catcherr.catch_llerrs([](){
            PSing2::initParamSingleton("string");
        });
    EXPECT_THAT(threw, HasSubstr("twice")) << "other ctor(string) didn't throw";
}

class CircularPCtor: public LLParamSingleton<CircularPCtor>
{
    LLSINGLETON(CircularPCtor)
    {
        // never mind indirection, just go straight for the circularity
        (void)instance();
    }
};

TEST(LLSingleton, CircularLLParamSingletonConstructor)
{
    WrapLLErrs catcherr;
    std::string threw = catcherr.catch_llerrs([](){
            CircularPCtor::initParamSingleton();
        });
    EXPECT_THAT(threw, HasSubstr("constructor")) << "constructor circularity didn't throw";
}

class CircularPInit: public LLParamSingleton<CircularPInit>
{
    LLSINGLETON_EMPTY_CTOR(CircularPInit);
public:
    virtual void initSingleton() override
    {
        // never mind indirection, just go straight for the circularity
        CircularPInit *pt = getInstance();
        if (!pt)
        {
            throw;
        }
    }
};

TEST(LLSingleton, CircularLLParamSingletonInitSingleton)
{
    WrapLLErrs catcherr;
    std::string threw = catcherr.catch_llerrs([](){
            CircularPInit::initParamSingleton();
        });
    EXPECT_TRUE(threw.empty()) << "initSingleton() circularity threw: " << threw;
}
