/**
 * @file   lazyeventapi_test.cpp
 * @author Nat Goodspeed
 * @date   2022-06-18
 * @brief  Test for lazyeventapi.
 *
 * $LicenseInfo:firstyear=2022&license=viewerlgpl$
 * Copyright (c) 2022, Linden Research, Inc.
 * $/LicenseInfo$
 */

// Precompiled header
#include "linden_common.h"
// associated header
#include "lazyeventapi.h"
// STL headers
// std headers
// external library headers
// other Linden headers
#include "support/llcommontest.h"
#include "llevents.h"
#include "llsdutil.h"

using ::testing::HasSubstr;

// observable side effect, solely for testing
static LLSD data;

// LLEventAPI listener subclass
class MyListener: public LLEventAPI
{
public:
    // need this trivial forwarding constructor
    // (of course do any other initialization your subclass requires)
    MyListener(const LL::LazyEventAPIParams& params):
        LLEventAPI(params)
    {}

    // example operation, registered by LazyEventAPI subclass below
    void set_data(const LLSD& event)
    {
        data = event["data"];
    }
};

// LazyEventAPI registrar subclass
class MyRegistrar: public LL::LazyEventAPI<MyListener>
{
    using super = LL::LazyEventAPI<MyListener>;
    using super::listener;
public:
    // LazyEventAPI subclass initializes like a classic LLEventAPI subclass
    // constructor, with API name and desc plus add() calls for the defined
    // operations
    MyRegistrar():
        super("Test", "This is a test LLEventAPI")
    {
        add("set", "This is a set operation", &listener::set_data);
    }
};
// Normally we'd declare a static instance of MyRegistrar -- but because we
// want to test both with and without, defer declaration to individual test
// methods.

class LazyEventAPI : public ::testing::Test
{
protected:
    LazyEventAPI()
    {
        // before every test, reset 'data'
        data.clear();
    }
    ~LazyEventAPI() override
    {
        // after every test, reset LLEventPumps
        LLEventPumps::deleteSingleton();
    }
};

TEST_F(LazyEventAPI, LazyEventAPI)
{
    // this is where the magic (should) happen
    // 'register' still a keyword until C++17
    MyRegistrar regster;
    LLEventPumps::instance().obtain("Test").post(llsd::map("op", "set", "data", "hey"));
    EXPECT_EQ(data.asString(), "hey") << "failed to set data";
}

TEST_F(LazyEventAPI, NoLazyEventAPI)
{
    // Because the MyRegistrar declaration in the LazyEventAPI test is local,
    // because it has been destroyed, we fully expect NOT to reach a
    // MyListener instance with this post.
    LLEventPumps::instance().obtain("Test").post(llsd::map("op", "set", "data", "moot"));
    EXPECT_FALSE(data.isDefined()) << "accidentally set data";
}

TEST_F(LazyEventAPI, LazyEventAPIMetadata)
{
    MyRegistrar regster;
    // Of course we have 'regster' in hand; we don't need to search for
    // it. But this next test verifies that we can find (all) LazyEventAPI
    // instances using LazyEventAPIBase::instance_snapshot. Normally we
    // wouldn't search; normally we'd just look at each instance in the
    // loop body.
    const MyRegistrar* found = nullptr;
    for (const auto& registrar : LL::LazyEventAPIBase::instance_snapshot())
        if ((found = dynamic_cast<const MyRegistrar*>(&registrar)))
            break;
    ASSERT_TRUE(found) << "Failed to find MyRegistrar via LLInstanceTracker";

    ASSERT_EQ(found->getName(), "Test") << "wrong API name";
    ASSERT_THAT(found->getDesc(), HasSubstr("test LLEventAPI")) << "wrong API desc";
    ASSERT_EQ(found->getDispatchKey(), "op") << "wrong API field";
    // Normally we'd just iterate over *found. But for test purposes,
    // actually capture the range of NameDesc pairs in a vector.
    std::vector<LL::LazyEventAPIBase::NameDesc> ops{ found->begin(), found->end() };
    ASSERT_EQ(ops.size(), 1u) << "failed to find operations";
    ASSERT_EQ(ops[0].first, "set") << "wrong operation name";
    ASSERT_THAT(ops[0].second, HasSubstr("set operation")) << "wrong operation desc";
    LLSD metadata{ found->getMetadata(ops[0].first) };
    ASSERT_EQ(metadata["name"].asString(), ops[0].first) << "bad metadata name";
    ASSERT_EQ(metadata["desc"].asString(), ops[0].second) << "bad metadata desc";
}
