/**
 * @file llerror_test.cpp
 * @date   December 2006
 * @brief error unit tests
 *
 * $LicenseInfo:firstyear=2006&license=viewerlgpl$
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

#include <sstream>
#include <stdexcept>
#include <vector>

#include "../llerror.h"

#include "../llerrorcontrol.h"
#include "../llsd.h"

#include "support/llcommontest.h"

using ::testing::EndsWith;
using ::testing::HasSubstr;
using ::testing::Not;

enum LogFieldIndex
{
    TIME_FIELD,
    LEVEL_FIELD,
    TAGS_FIELD,
    LOCATION_FIELD,
    FUNCTION_FIELD,
    MSG_FIELD
};

static const char* FieldName[] =
{
    "TIME",
    "LEVEL",
    "TAGS",
    "LOCATION",
    "FUNCTION",
    "MSG"
};

namespace
{
#if defined(LL_CLANG)
#   pragma clang diagnostic ignored "-Wunused-function"
#elif defined(LL_GNUC)
#   pragma GCC diagnostic ignored "-Wunused-function"
#endif
    void test_that_error_h_includes_enough_things_to_compile_a_message()
    {
        LL_INFOS() << "!" << LL_ENDL;
    }
}

namespace
{
    static bool fatalWasCalled = false;
    struct FatalWasCalled: public std::runtime_error
    {
        FatalWasCalled(const std::string& what): std::runtime_error(what) {}
    };
    void fatalCall(const std::string& msg) { throw FatalWasCalled(msg); }
}

// Because we use LLError::setFatalFunction(fatalCall), any LL_ERRS call we
// issue will throw FatalWasCalled. But we want the test program to continue.
// So instead of writing:
// LL_ERRS("tag") << "some message" << LL_ENDL;
// write:
// CATCH(LL_ERRS("tag"), "some message");
#define CATCH(logcall, expr)                    \
    try                                         \
    {                                           \
        logcall << expr << LL_ENDL;             \
    }                                           \
    catch (const FatalWasCalled&)               \
    {                                           \
        fatalWasCalled = true;                  \
    }

class TestRecorder : public LLError::Recorder
{
public:
    TestRecorder()
        {
            showTime(false);
        }
    virtual ~TestRecorder()
        {}

    virtual void recordMessage(LLError::ELevel level,
                       const std::string& message)
    {
        mMessages.push_back(message);
    }

    int countMessages()         { return (int) mMessages.size(); }
    void clearMessages()        { mMessages.clear(); }

    std::string message(int n)
    {
        std::ostringstream test_name;
        test_name << "testing message " << n << ", not enough messages";

        // throws, like tut::ensure(): callers can't go on without the message
        if (! (n < countMessages()))
        {
            llgtest::fail(test_name.str());
        }
        return mMessages[n];
    }

private:
    typedef std::vector<std::string> MessageVector;
    MessageVector mMessages;
};

// The fixture replaces the LLError settings (including the test
// environment's capturing Recorder and fatal function) for the duration of
// each test, and restores them afterwards.
class LLErrorTest : public ::testing::Test
{
protected:
    LLError::RecorderPtr mRecorder;
    LLError::SettingsStoragePtr mPriorErrorSettings;

    LLErrorTest():
        mRecorder(new TestRecorder())
    {
        fatalWasCalled = false;

        mPriorErrorSettings = LLError::saveAndResetSettings();
        LLError::setDefaultLevel(LLError::LEVEL_DEBUG);
        LLError::setFatalFunction(fatalCall);
        LLError::addRecorder(mRecorder);
    }

    ~LLErrorTest()
    {
        LLError::removeRecorder(mRecorder);
        LLError::restoreSettings(mPriorErrorSettings);
    }

    int countMessages()
    {
        return std::dynamic_pointer_cast<TestRecorder>(mRecorder)->countMessages();
    }

    void clearMessages()
    {
        std::dynamic_pointer_cast<TestRecorder>(mRecorder)->clearMessages();
    }

    void setWantsTime(bool t)
        {
            std::dynamic_pointer_cast<TestRecorder>(mRecorder)->showTime(t);
        }

    void setWantsMultiline(bool t)
        {
            std::dynamic_pointer_cast<TestRecorder>(mRecorder)->showMultiline(t);
        }

    std::string message(int n)
    {
        return std::dynamic_pointer_cast<TestRecorder>(mRecorder)->message(n);
    }

    // use as EXPECT_TRUE(messageCountIs(n))
    ::testing::AssertionResult messageCountIs(int expectedCount)
    {
        int count = countMessages();
        if (count == expectedCount)
        {
            return ::testing::AssertionSuccess();
        }
        return ::testing::AssertionFailure()
            << "message count: actual " << count << ", expected " << expectedCount;
    }

    std::string message_field(int msgnum, LogFieldIndex fieldnum)
    {
        std::ostringstream test_name;
        test_name << "testing message " << msgnum << ", not enough messages";
        if (! (msgnum < countMessages()))
        {
            llgtest::fail(test_name.str());
        }

        std::string msg(message(msgnum));

        std::string field_value;

        // find the start of the field; fields are separated by a single space
        size_t scan = 0;
        int on_field = 0;
        while ( scan < msg.length() && on_field < fieldnum )
        {
            // fields are delimited by one space
            if ( ' ' == msg[scan] )
            {
                if ( on_field < FUNCTION_FIELD )
                {
                    on_field++;
                }
                // except function, which may have embedded spaces so ends with " : "
                else if (   ( on_field == FUNCTION_FIELD )
                         && ( ':' == msg[scan+1] && ' ' == msg[scan+2] )
                         )
                {
                    on_field++;
                    scan +=2;
                }
            }
            scan++;
        }
        size_t start_field = scan;
        size_t fieldlen = 0;
        if ( fieldnum < FUNCTION_FIELD )
        {
            fieldlen = msg.find(' ', start_field) - start_field;
        }
        else if ( fieldnum == FUNCTION_FIELD )
        {
            fieldlen = msg.find(" : ", start_field) - start_field;
        }
        else if ( MSG_FIELD == fieldnum ) // no delimiter, just everything to the end
        {
            fieldlen = msg.length() - start_field;
        }

        return msg.substr(start_field, fieldlen);
    }

    // use as EXPECT_TRUE(messageFieldEquals(...))
    ::testing::AssertionResult messageFieldEquals(int msgnum, LogFieldIndex fieldnum, const std::string& expectedText)
     {
         std::ostringstream test_name;
         test_name << "testing message " << msgnum << " field " << FieldName[fieldnum] << "\n  message: \"" << message(msgnum) << "\"\n  ";

         std::string actual(message_field(msgnum, fieldnum));
         if (actual == expectedText)
         {
             return ::testing::AssertionSuccess();
         }
         return ::testing::AssertionFailure()
             << test_name.str() << "actual: \"" << actual << "\"\n  expected: \"" << expectedText << "\"";
     }

    // use as EXPECT_TRUE(messageDoesNotContain(...))
    ::testing::AssertionResult messageDoesNotContain(int n, const std::string& expectedText)
    {
        std::string msg(message(n));
        if (msg.find(expectedText) == std::string::npos)
        {
            return ::testing::AssertionSuccess();
        }
        return ::testing::AssertionFailure()
            << "testing message " << n << ": \"" << msg << "\" contains \"" << expectedText << "\"";
    }
};

TEST_F(LLErrorTest, BasicOutput)
    // basic test of output
{
    LL_INFOS() << "test" << LL_ENDL;
    LL_INFOS() << "bob" << LL_ENDL;

    EXPECT_TRUE(messageFieldEquals(0, MSG_FIELD, "test"));
    EXPECT_TRUE(messageFieldEquals(1, MSG_FIELD, "bob"));
}

namespace
{
    void writeSome()
    {
        LL_DEBUGS("WriteTag","AnotherTag") << "one" << LL_ENDL;
        LL_INFOS("WriteTag") << "two" << LL_ENDL;
        LL_WARNS("WriteTag") << "three" << LL_ENDL;
        CATCH(LL_ERRS("WriteTag"), "four");
    }
};

TEST_F(LLErrorTest, FilterByDefaultLevel)
    // messages are filtered based on default level
{
    LLError::setDefaultLevel(LLError::LEVEL_DEBUG);
    writeSome();
    EXPECT_TRUE(messageFieldEquals(0, MSG_FIELD, "one"));
    EXPECT_TRUE(messageFieldEquals(0, LEVEL_FIELD, "DEBUG"));
    EXPECT_TRUE(messageFieldEquals(0, TAGS_FIELD, "#WriteTag#AnotherTag#"));
    EXPECT_TRUE(messageFieldEquals(1, MSG_FIELD, "two"));
    EXPECT_TRUE(messageFieldEquals(1, LEVEL_FIELD, "INFO"));
    EXPECT_TRUE(messageFieldEquals(1, TAGS_FIELD, "#WriteTag#"));
    EXPECT_TRUE(messageFieldEquals(2, MSG_FIELD, "three"));
    EXPECT_TRUE(messageFieldEquals(2, LEVEL_FIELD, "WARNING"));
    EXPECT_TRUE(messageFieldEquals(2, TAGS_FIELD, "#WriteTag#"));
    EXPECT_TRUE(messageFieldEquals(3, MSG_FIELD, "four"));
    EXPECT_TRUE(messageFieldEquals(3, LEVEL_FIELD, "ERROR"));
    EXPECT_TRUE(messageFieldEquals(3, TAGS_FIELD, "#WriteTag#"));
    EXPECT_TRUE(messageCountIs(4));

    LLError::setDefaultLevel(LLError::LEVEL_INFO);
    writeSome();
    EXPECT_TRUE(messageFieldEquals(4, MSG_FIELD, "two"));
    EXPECT_TRUE(messageFieldEquals(5, MSG_FIELD, "three"));
    EXPECT_TRUE(messageFieldEquals(6, MSG_FIELD, "four"));
    EXPECT_TRUE(messageCountIs(7));

    LLError::setDefaultLevel(LLError::LEVEL_WARN);
    writeSome();
    EXPECT_TRUE(messageFieldEquals(7, MSG_FIELD, "three"));
    EXPECT_TRUE(messageFieldEquals(8, MSG_FIELD, "four"));
    EXPECT_TRUE(messageCountIs(9));

    LLError::setDefaultLevel(LLError::LEVEL_ERROR);
    writeSome();
    EXPECT_TRUE(messageFieldEquals(9, MSG_FIELD, "four"));
    EXPECT_TRUE(messageCountIs(10));

    LLError::setDefaultLevel(LLError::LEVEL_NONE);
    writeSome();
    EXPECT_TRUE(messageCountIs(10));
}

TEST_F(LLErrorTest, LevelStringInOutput)
    // error type string in output
{
    writeSome();
    EXPECT_TRUE(messageFieldEquals(0, LEVEL_FIELD, "DEBUG"));
    EXPECT_TRUE(messageFieldEquals(1, LEVEL_FIELD, "INFO"));
    EXPECT_TRUE(messageFieldEquals(2, LEVEL_FIELD, "WARNING"));
    EXPECT_TRUE(messageFieldEquals(3, LEVEL_FIELD, "ERROR"));
    EXPECT_TRUE(messageCountIs(4));
}

TEST_F(LLErrorTest, FileAbbreviation)
    // file abbreviation
{
    std::string prev, abbreviateFile = __FILE__;
    do
    {
        prev = abbreviateFile;
        abbreviateFile = LLError::abbreviateFile(abbreviateFile);
        // __FILE__ is assumed to end with
        // indra/llcommon/gtests/integration/llerror_test.cpp. This test used to call
        // abbreviateFile() exactly once, then check below whether it
        // still contained the string 'indra'. That fails if the FIRST
        // part of the pathname also contains indra! Certain developer
        // machine images put local directory trees under
        // /ngi-persist/indra, which is where we observe the problem. So
        // now, keep calling abbreviateFile() until it returns its
        // argument unchanged, THEN check.
    } while (abbreviateFile != prev);

    EXPECT_THAT(abbreviateFile,
        EndsWith("llcommon/gtests/integration/llerror_test.cpp")
        ) << "file name abbreviation";
    EXPECT_THAT(abbreviateFile, Not(HasSubstr("indra"))) << "file name abbreviation";

    std::string someFile =
#if LL_WINDOWS
        "C:/amy/bob/cam.cpp"
#else
        "/amy/bob/cam.cpp"
#endif
        ;
    std::string someAbbreviation = LLError::abbreviateFile(someFile);

    EXPECT_EQ(someAbbreviation, someFile) << "non-indra file abbreviation";
}

namespace
{
    std::string locationString(int line)
    {
        std::ostringstream location;
        location << LLError::abbreviateFile(__FILE__)
                 << "(" << line << ")";

        return location.str();
    }

    std::string writeReturningLocation()
    {
        LL_INFOS() << "apple" << LL_ENDL;   int this_line = __LINE__;
        return locationString(this_line);
    }

    void writeReturningLocationAndFunction(std::string& location, std::string& function)
    {
        LL_INFOS() << "apple" << LL_ENDL;   int this_line = __LINE__;
        location = locationString(this_line);
        function = __FUNCTION__;
    }

    std::string errorReturningLocation()
    {
        int this_line = __LINE__;   CATCH(LL_ERRS(), "die");
        return locationString(this_line);
    }
}

/* The following helper functions and class members all log a simple message
    from some particular function scope.  Each function takes a bool argument
    that indicates if it should log its own name or not (in the manner that
    existing log messages often do.)  The functions all return their C++
    name so that test can be substantial mechanized.
 */

std::string logFromGlobal(bool id)
{
    LL_INFOS() << (id ? "logFromGlobal: " : "") << "hi" << LL_ENDL;
    return "logFromGlobal";
}

static std::string logFromStatic(bool id)
{
    LL_INFOS() << (id ? "logFromStatic: " : "") << "hi" << LL_ENDL;
    return "logFromStatic";
}

namespace
{
    std::string logFromAnon(bool id)
    {
        LL_INFOS() << (id ? "logFromAnon: " : "") << "hi" << LL_ENDL;
        return "logFromAnon";
    }
}

namespace Foo {
    std::string logFromNamespace(bool id)
    {
        LL_INFOS() << (id ? "Foo::logFromNamespace: " : "") << "hi" << LL_ENDL;
        //return "Foo::logFromNamespace";
            // there is no standard way to get the namespace name, hence
            // we won't be testing for it
        return "logFromNamespace";
    }
}

namespace
{
    class ClassWithNoLogType {
    public:
        std::string logFromMember(bool id)
        {
            LL_INFOS() << (id ? "ClassWithNoLogType::logFromMember: " : "") << "hi" << LL_ENDL;
            return "ClassWithNoLogType::logFromMember";
        }
        static std::string logFromStatic(bool id)
        {
            LL_INFOS() << (id ? "ClassWithNoLogType::logFromStatic: " : "") << "hi" << LL_ENDL;
            return "ClassWithNoLogType::logFromStatic";
        }
    };

    class ClassWithLogType {
        LOG_CLASS(ClassWithLogType);
    public:
        std::string logFromMember(bool id)
        {
            LL_INFOS() << (id ? "ClassWithLogType::logFromMember: " : "") << "hi" << LL_ENDL;
            return "ClassWithLogType::logFromMember";
        }
        static std::string logFromStatic(bool id)
        {
            LL_INFOS() << (id ? "ClassWithLogType::logFromStatic: " : "") << "hi" << LL_ENDL;
            return "ClassWithLogType::logFromStatic";
        }
    };

    std::string logFromNamespace(bool id) { return Foo::logFromNamespace(id); }
    std::string logFromClassWithLogTypeMember(bool id) { ClassWithLogType c; return c.logFromMember(id); }
    std::string logFromClassWithLogTypeStatic(bool id) { return ClassWithLogType::logFromStatic(id); }

    ::testing::AssertionResult has(const std::string& message,
        const std::string& actual, const std::string& expected)
    {
        std::string::size_type n1 = actual.find(expected);
        if (n1 == std::string::npos)
        {
            return ::testing::AssertionFailure()
                << message << ": " << "expected to find a copy of '" << expected
                << "' in actual '" << actual << "'";
        }
        return ::testing::AssertionSuccess();
    }

    typedef std::string (*LogFromFunction)(bool);
    void testLogName(LLError::RecorderPtr recorder, LogFromFunction f,
        const std::string& class_name = "")
    {
        std::dynamic_pointer_cast<TestRecorder>(recorder)->clearMessages();
        std::string name = f(false);
        f(true);

        std::string messageWithoutName = std::dynamic_pointer_cast<TestRecorder>(recorder)->message(0);
        std::string messageWithName = std::dynamic_pointer_cast<TestRecorder>(recorder)->message(1);

        EXPECT_TRUE(has(name + " logged without name",
            messageWithoutName, name));
        EXPECT_TRUE(has(name + " logged with name",
            messageWithName, name));

        if (!class_name.empty())
        {
            EXPECT_TRUE(has(name + "logged without name",
                messageWithoutName, class_name));
            EXPECT_TRUE(has(name + "logged with name",
                messageWithName, class_name));
        }
    }
}

namespace
{
    void writeMsgNeedsEscaping()
    {
        LL_DEBUGS("WriteTag") << "backslash\\" << LL_ENDL;
        LL_INFOS("WriteTag") << "newline\nafternewline" << LL_ENDL;
        LL_WARNS("WriteTag") << "return\rafterreturn" << LL_ENDL;

        LL_DEBUGS("WriteTag") << "backslash\\backslash\\" << LL_ENDL;
        LL_INFOS("WriteTag") << "backslash\\newline\nanothernewline\nafternewline" << LL_ENDL;
        LL_WARNS("WriteTag") << "backslash\\returnnewline\r\n\\afterbackslash" << LL_ENDL;
    }
};

TEST_F(LLErrorTest, NotEscapedInMultilineMode)
    // backslash, return, and newline are not escaped with backslashes
{
    LLError::setDefaultLevel(LLError::LEVEL_DEBUG);
    setWantsMultiline(true);
    writeMsgNeedsEscaping(); // but should not be now
    EXPECT_TRUE(messageFieldEquals(0, MSG_FIELD, "backslash\\"));
    EXPECT_TRUE(messageFieldEquals(1, MSG_FIELD, "newline\nafternewline"));
    EXPECT_TRUE(messageFieldEquals(2, MSG_FIELD, "return\rafterreturn"));
    EXPECT_TRUE(messageFieldEquals(3, MSG_FIELD, "backslash\\backslash\\"));
    EXPECT_TRUE(messageFieldEquals(4, MSG_FIELD, "backslash\\newline\nanothernewline\nafternewline"));
    EXPECT_TRUE(messageFieldEquals(5, MSG_FIELD, "backslash\\returnnewline\r\n\\afterbackslash"));
    EXPECT_TRUE(messageCountIs(6));
}

TEST_F(LLErrorTest, ClassAndFunctionInOutput)
    //  class/function information in output
{
    testLogName(mRecorder, logFromGlobal);
    testLogName(mRecorder, logFromStatic);
    testLogName(mRecorder, logFromAnon);
    testLogName(mRecorder, logFromNamespace);
    testLogName(mRecorder, logFromClassWithLogTypeMember, "ClassWithLogType");
    testLogName(mRecorder, logFromClassWithLogTypeStatic, "ClassWithLogType");
}

namespace
{
    std::string innerLogger()
    {
        LL_INFOS() << "inside" << LL_ENDL;
        return "moo";
    }

    std::string outerLogger()
    {
        LL_INFOS() << "outside(" << innerLogger() << ")" << LL_ENDL;
        return "bar";
    }

    class LogWhileLogging
    {
    public:
        void print(std::ostream& out) const
        {
            LL_INFOS() << "logging" << LL_ENDL;
            out << "baz";
        }
    };

    std::ostream& operator<<(std::ostream& out, const LogWhileLogging& l)
        { l.print(out); return out; }

    void metaLogger()
    {
        LogWhileLogging l;
        LL_INFOS() << "meta(" << l << ")" << LL_ENDL;
    }

}

TEST_F(LLErrorTest, NestedLogging)
    // handle nested logging
{
    outerLogger();
    EXPECT_TRUE(messageFieldEquals(0, MSG_FIELD, "inside"));
    EXPECT_TRUE(messageFieldEquals(1, MSG_FIELD, "outside(moo)"));
    EXPECT_TRUE(messageCountIs(2));

    metaLogger();
    EXPECT_TRUE(messageFieldEquals(2, MSG_FIELD, "logging"));
    EXPECT_TRUE(messageFieldEquals(3, MSG_FIELD, "meta(baz)"));
    EXPECT_TRUE(messageCountIs(4));
}

TEST_F(LLErrorTest, ErrsHandling)
    // special handling of LL_ERRS() calls
{
    std::string location = errorReturningLocation();

    EXPECT_TRUE(messageFieldEquals(0, LOCATION_FIELD, location));
    EXPECT_TRUE(messageFieldEquals(0, MSG_FIELD, "die"));
    EXPECT_TRUE(messageCountIs(1));

    EXPECT_TRUE(fatalWasCalled) << "fatal callback called";
}

namespace
{
    std::string roswell()
    {
        return "1947-07-08T03:04:05Z";
    }

    void ufoSighting()
    {
        LL_INFOS() << "ufo" << LL_ENDL;
    }
}

TEST_F(LLErrorTest, TimeInOutput)
    // time in output (for recorders that need it)
{
    LLError::setTimeFunction(roswell);

    setWantsTime(false);
    ufoSighting();
    EXPECT_TRUE(messageFieldEquals(0, MSG_FIELD, "ufo"));
    EXPECT_TRUE(messageDoesNotContain(0, roswell()));

    setWantsTime(true);
    ufoSighting();
    EXPECT_TRUE(messageFieldEquals(1, MSG_FIELD, "ufo"));
    EXPECT_TRUE(messageFieldEquals(1, TIME_FIELD, roswell()));
}

TEST_F(LLErrorTest, OutputOrder)
    // output order
{
    LLError::setTimeFunction(roswell);
    setWantsTime(true);

    std::string location,
                function;
    writeReturningLocationAndFunction(location, function);

    EXPECT_EQ(message(0),
                  roswell() + " INFO " + "# " /* no tag */ + location + " " + function + " : " + "apple")
        << "order is time level tags location function message";
}

TEST_F(LLErrorTest, MultipleRecorders)
    // multiple recorders
{
    LLError::RecorderPtr altRecorder(new TestRecorder());
    LLError::addRecorder(altRecorder);

    LL_INFOS() << "boo" << LL_ENDL;

    EXPECT_TRUE(messageFieldEquals(0, MSG_FIELD, "boo"));
    EXPECT_EQ(std::dynamic_pointer_cast<TestRecorder>(altRecorder)->countMessages(), 1) << "alt recorder count";
    EXPECT_THAT(std::dynamic_pointer_cast<TestRecorder>(altRecorder)->message(0), HasSubstr("boo")) << "alt recorder message 0";

    LLError::setTimeFunction(roswell);

    LLError::RecorderPtr anotherRecorder(new TestRecorder());
    std::dynamic_pointer_cast<TestRecorder>(anotherRecorder)->showTime(true);
    LLError::addRecorder(anotherRecorder);

    LL_INFOS() << "baz" << LL_ENDL;

    std::string when = roswell();

    EXPECT_TRUE(messageDoesNotContain(1, when));
    EXPECT_EQ(std::dynamic_pointer_cast<TestRecorder>(altRecorder)->countMessages(), 2) << "alt recorder count";
    EXPECT_THAT(std::dynamic_pointer_cast<TestRecorder>(altRecorder)->message(1), Not(HasSubstr(when))) << "alt recorder message 1";
    EXPECT_EQ(std::dynamic_pointer_cast<TestRecorder>(anotherRecorder)->countMessages(), 1) << "another recorder count";
    EXPECT_THAT(std::dynamic_pointer_cast<TestRecorder>(anotherRecorder)->message(0), HasSubstr(when)) << "another recorder message 0";

    LLError::removeRecorder(altRecorder);
    LLError::removeRecorder(anotherRecorder);
}

class TestAlpha
{
    LOG_CLASS(TestAlpha);
public:
    static void doDebug()   { LL_DEBUGS() << "add dice" << LL_ENDL; }
    static void doInfo()    { LL_INFOS()  << "any idea" << LL_ENDL; }
    static void doWarn()    { LL_WARNS()  << "aim west" << LL_ENDL; }
    static void doError()   { CATCH(LL_ERRS(), "ate eels"); }
    static void doAll() { doDebug(); doInfo(); doWarn(); doError(); }
};

class TestBeta
{
    LOG_CLASS(TestBeta);
public:
    static void doDebug()   { LL_DEBUGS() << "bed down" << LL_ENDL; }
    static void doInfo()    { LL_INFOS()  << "buy iron" << LL_ENDL; }
    static void doWarn()    { LL_WARNS()  << "bad word" << LL_ENDL; }
    static void doError()   { CATCH(LL_ERRS(), "big easy"); }
    static void doAll() { doDebug(); doInfo(); doWarn(); doError(); }
};

TEST_F(LLErrorTest, FilterByClass)
    // filtering by class
{
    LLError::setDefaultLevel(LLError::LEVEL_WARN);
    LLError::setClassLevel("TestBeta", LLError::LEVEL_INFO);

    TestAlpha::doAll();
    TestBeta::doAll();

    EXPECT_TRUE(messageFieldEquals(0, MSG_FIELD, "aim west"));
    EXPECT_TRUE(messageFieldEquals(1, MSG_FIELD, "ate eels"));
    EXPECT_TRUE(messageFieldEquals(2, MSG_FIELD, "buy iron"));
    EXPECT_TRUE(messageFieldEquals(3, MSG_FIELD, "bad word"));
    EXPECT_TRUE(messageFieldEquals(4, MSG_FIELD, "big easy"));
    EXPECT_TRUE(messageCountIs(5));
}

TEST_F(LLErrorTest, FilterByFunctionOverridesClass)
    // filtering by function, and that it will override class filtering
{
    LLError::setDefaultLevel(LLError::LEVEL_DEBUG);
    LLError::setClassLevel("TestBeta", LLError::LEVEL_WARN);
    LLError::setFunctionLevel("TestBeta::doInfo", LLError::LEVEL_DEBUG);
    LLError::setFunctionLevel("TestBeta::doError", LLError::LEVEL_NONE);

    TestBeta::doAll();
    EXPECT_TRUE(messageFieldEquals(0, MSG_FIELD, "buy iron"));
    EXPECT_TRUE(messageFieldEquals(1, MSG_FIELD, "bad word"));
    EXPECT_TRUE(messageCountIs(2));
}

TEST_F(LLErrorTest, FilterByFileOverriddenByClassAndFunction)
    // filtering by file
    // and that it is overridden by both class and function filtering
{
    LLError::setDefaultLevel(LLError::LEVEL_DEBUG);
    LLError::setFileLevel(LLError::abbreviateFile(__FILE__),
                                LLError::LEVEL_WARN);
    LLError::setClassLevel("TestAlpha", LLError::LEVEL_INFO);
    LLError::setFunctionLevel("TestAlpha::doError",
                                LLError::LEVEL_NONE);
    LLError::setFunctionLevel("TestBeta::doError",
                                LLError::LEVEL_NONE);

    TestAlpha::doAll();
    TestBeta::doAll();
    EXPECT_TRUE(messageFieldEquals(0, MSG_FIELD, "any idea"));
    EXPECT_TRUE(messageFieldEquals(1, MSG_FIELD, "aim west"));
    EXPECT_TRUE(messageFieldEquals(2, MSG_FIELD, "bad word"));
    EXPECT_TRUE(messageCountIs(3));
}

TEST_F(LLErrorTest, CachedFilterLookup)
    // proper cached, efficient lookup of filtering
{
    LLError::setDefaultLevel(LLError::LEVEL_NONE);

    TestAlpha::doInfo();
    EXPECT_TRUE(messageCountIs(0));
    EXPECT_EQ(LLError::shouldLogCallCount(), 1) << "first check";
    TestAlpha::doInfo();
    EXPECT_TRUE(messageCountIs(0));
    EXPECT_EQ(LLError::shouldLogCallCount(), 1) << "second check";

    LLError::setClassLevel("TestAlpha", LLError::LEVEL_DEBUG);
    TestAlpha::doInfo();
    EXPECT_TRUE(messageCountIs(1));
    EXPECT_EQ(LLError::shouldLogCallCount(), 2) << "third check";
    TestAlpha::doInfo();
    EXPECT_TRUE(messageCountIs(2));
    EXPECT_EQ(LLError::shouldLogCallCount(), 2) << "fourth check";

    LLError::setClassLevel("TestAlpha", LLError::LEVEL_WARN);
    TestAlpha::doInfo();
    EXPECT_TRUE(messageCountIs(2));
    EXPECT_EQ(LLError::shouldLogCallCount(), 3) << "fifth check";
    TestAlpha::doInfo();
    EXPECT_TRUE(messageCountIs(2));
    EXPECT_EQ(LLError::shouldLogCallCount(), 3) << "sixth check";
}

TEST_F(LLErrorTest, ConfigureFromLLSD)
    // configuration from LLSD
{
    LLSD config;
    config["print-location"] = true;
    config["default-level"] = "DEBUG";

    LLSD set1;
    set1["level"] = "WARN";
    set1["files"][0] = LLError::abbreviateFile(__FILE__);

    LLSD set2;
    set2["level"] = "INFO";
    set2["classes"][0] = "TestAlpha";

    LLSD set3;
    set3["level"] = "NONE";
    set3["functions"][0] = "TestAlpha::doError";
    set3["functions"][1] = "TestBeta::doError";

    config["settings"][0] = set1;
    config["settings"][1] = set2;
    config["settings"][2] = set3;

    LLError::configure(config);

    TestAlpha::doAll();
    TestBeta::doAll();
    EXPECT_TRUE(messageFieldEquals(0, MSG_FIELD, "any idea"));
    EXPECT_TRUE(messageFieldEquals(1, MSG_FIELD, "aim west"));
    EXPECT_TRUE(messageFieldEquals(2, MSG_FIELD, "bad word"));
    EXPECT_TRUE(messageCountIs(3));

    // make sure reconfiguring works
    LLSD config2;
    config2["default-level"] = "WARN";

    LLError::configure(config2);

    TestAlpha::doAll();
    TestBeta::doAll();
    EXPECT_TRUE(messageFieldEquals(3, MSG_FIELD, "aim west"));
    EXPECT_TRUE(messageFieldEquals(4, MSG_FIELD, "ate eels"));
    EXPECT_TRUE(messageFieldEquals(5, MSG_FIELD, "bad word"));
    EXPECT_TRUE(messageFieldEquals(6, MSG_FIELD, "big easy"));
    EXPECT_TRUE(messageCountIs(7));
}

TEST_F(LLErrorTest, EscapedByDefault)
    // backslash, return, and newline are escaped with backslashes
{
    LLError::setDefaultLevel(LLError::LEVEL_DEBUG);
    writeMsgNeedsEscaping();
    EXPECT_TRUE(messageFieldEquals(0, MSG_FIELD, "backslash\\\\"));
    EXPECT_TRUE(messageFieldEquals(1, MSG_FIELD, "newline\\nafternewline"));
    EXPECT_TRUE(messageFieldEquals(2, MSG_FIELD, "return\\rafterreturn"));
    EXPECT_TRUE(messageFieldEquals(3, MSG_FIELD, "backslash\\\\backslash\\\\"));
    EXPECT_TRUE(messageFieldEquals(4, MSG_FIELD, "backslash\\\\newline\\nanothernewline\\nafternewline"));
    EXPECT_TRUE(messageFieldEquals(5, MSG_FIELD, "backslash\\\\returnnewline\\r\\n\\\\afterbackslash"));
    EXPECT_TRUE(messageCountIs(6));
}

namespace
{
    std::string writeTagWithSpaceReturningLocation()
    {
        int this_line = __LINE__; CATCH(LL_DEBUGS("Write Tag"), "not allowed");
        return locationString(this_line);
    }
};

TEST_F(LLErrorTest, SpaceNotAllowedInTag)
    // space character is not allowed in a tag
{
    LLError::setDefaultLevel(LLError::LEVEL_DEBUG);
    fatalWasCalled = false;

    std::string location = writeTagWithSpaceReturningLocation();
    std::string expected = "Space is not allowed in a log tag at " + location;
    EXPECT_TRUE(messageFieldEquals(0, LEVEL_FIELD, "ERROR"));
    EXPECT_TRUE(messageFieldEquals(0, MSG_FIELD, expected));
    EXPECT_TRUE(fatalWasCalled) << "fatal callback called";
}

/* Tests left:
    handling of classes without LOG_CLASS

    live update of filtering from file

    syslog recorder
    file recorder
    cerr/stderr recorder
    fixed buffer recorder
    windows recorder

    mutex use when logging (?)
    strange careful about to crash handling (?)
*/
