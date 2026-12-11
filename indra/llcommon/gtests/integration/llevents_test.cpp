/**
 * @file   llevents_test.cpp
 * @author Nat Goodspeed
 * @date   2008-09-12
 * @brief  Test of llevents.h
 *
 * $LicenseInfo:firstyear=2008&license=viewerlgpl$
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

#if LL_WINDOWS
#pragma warning (disable : 4675) // "resolved by ADL" -- just as I want!
#endif

// Precompiled header
#include "linden_common.h"
// associated header
// UGLY HACK! We want to verify state internal to the classes without
// providing public accessors.
#define testable public
#include "llevents.h"
#undef testable
// STL headers
// std headers
#include <iostream>
#include <typeinfo>
// external library headers
#include <boost/bind.hpp>
// other Linden headers
#include "support/listener.h"
#include "support/llcommontest.h"
#include "catch_and_store_what_in.h"
#include "stringize.h"

template<typename T>
T make(const T& value)
{
    return value;
}

using ::testing::HasSubstr;

/*****************************************************************************
 *   Tests
 *****************************************************************************/
class LLEvents : public ::testing::Test
{
protected:
    LLEvents() :
        pumps(LLEventPumps::instance()),
        listener0("first"),
        listener1("second")
    {
    }
    LLEventPumps& pumps;
    Listener listener0;
    Listener listener1;

    // Use as ASSERT_TRUE(check_listener(...)).
    ::testing::AssertionResult check_listener(const std::string& desc, const Listener& listener, LLSD::Integer got)
    {
        LLSD::Integer actual(listener.getLastEvent().asInteger());
        if (actual == got)
        {
            return ::testing::AssertionSuccess();
        }
        return ::testing::AssertionFailure()
            << STRINGIZE(listener << ' ' << desc) << ": got " << actual << ", expected " << got;
    }
};

TEST_F(LLEvents, BasicOperations)
{
    // basic operations
    // Having to modify this to track the statically-
    // constructed pumps in other TUT modules in this giant monolithic test
    // executable isn't such a hot idea.
    // ASSERT_EQ(pumps.mPumpMap.size(), 1) << "initial pump";
    size_t initial_pumps(pumps.mPumpMap.size());
    LLEventPump& per_frame(pumps.obtain("per-frame"));
    ASSERT_EQ(pumps.mPumpMap.size(), initial_pumps + 1) << "first explicit pump";
    // Verify that per_frame was instantiated as an LLEventStream.
    ASSERT_TRUE(dynamic_cast<LLEventStream*> (&per_frame)) << "LLEventStream leaf class";
    ASSERT_TRUE(per_frame.enabled()) << "enabled";
    // Trivial test, but posting an event to an EventPump with no
    // listeners should not blow up. The test is relevant because defining
    // a boost::signal with a non-void return signature, using the default
    // combiner, blows up if there are no listeners. This is because the
    // default combiner is defined to return the value returned by the
    // last listener, which is meaningless if there were no listeners.
    per_frame.post(0);
    LLBoundListener connection = listener0.listenTo(per_frame);
    ASSERT_TRUE(connection.connected()) << "connected";
    ASSERT_TRUE(!connection.blocked()) << "not blocked";
    per_frame.post(1);
    ASSERT_TRUE(check_listener("received", listener0, 1));
    { // block the connection
        LLEventPump::Blocker block(connection);
        ASSERT_TRUE(connection.blocked()) << "blocked";
        per_frame.post(2);
        ASSERT_TRUE(check_listener("not updated", listener0, 1));
    } // unblock
    ASSERT_TRUE(!connection.blocked()) << "unblocked";
    per_frame.post(3);
    ASSERT_TRUE(check_listener("unblocked", listener0, 3));
    LLBoundListener sameConnection = per_frame.getListener(listener0.getName());
    ASSERT_TRUE(sameConnection.connected()) << "still connected";
    ASSERT_TRUE(!sameConnection.blocked()) << "still not blocked";
    { // block it again
        LLEventPump::Blocker block(sameConnection);
        ASSERT_TRUE(sameConnection.blocked()) << "re-blocked";
        per_frame.post(4);
        ASSERT_TRUE(check_listener("re-blocked", listener0, 3));
    } // unblock
    std::string threw = catch_what<LLEventPump::DupListenerName>(
        [&per_frame, this](){
            // NOTE: boost::bind() saves its arguments by VALUE! If you pass
            // an object instance rather than a pointer, you'll end up binding
            // to an internal copy of that instance! Use boost::ref() to
            // capture a reference instead.
            per_frame.listen(listener0.getName(), // note bug, dup name
                             boost::bind(&Listener::call, boost::ref(listener1), _1));
        });
    ASSERT_EQ(threw, std::string("DupListenerName: "
                              "Attempt to register duplicate listener name '") +
                              listener0.getName() + "' on " + typeid(per_frame).name() +
                              " '" + per_frame.getName() + "'");
    // do it right this time
    listener1.listenTo(per_frame);
    per_frame.post(5);
    ASSERT_TRUE(check_listener("got", listener0, 5));
    ASSERT_TRUE(check_listener("got", listener1, 5));
    per_frame.enable(false);
    per_frame.post(6);
    ASSERT_TRUE(check_listener("didn't get", listener0, 5));
    ASSERT_TRUE(check_listener("didn't get", listener1, 5));
    per_frame.enable();
    per_frame.post(7);
    ASSERT_TRUE(check_listener("got", listener0, 7));
    ASSERT_TRUE(check_listener("got", listener1, 7));
    per_frame.stopListening(listener0.getName());
    ASSERT_TRUE(! connection.connected()) << "disconnected 0";
    ASSERT_TRUE(! sameConnection.connected()) << "disconnected 1";
    per_frame.post(8);
    ASSERT_TRUE(check_listener("disconnected", listener0, 7));
    ASSERT_TRUE(check_listener("still connected", listener1, 8));
    per_frame.stopListening(listener1.getName());
    per_frame.post(9);
    ASSERT_TRUE(check_listener("disconnected", listener1, 8));
}

TEST_F(LLEvents, CallstopReturningTrue)
{
    // callstop() returning true
    LLEventPump& per_frame(pumps.obtain("per-frame"));
    listener0.reset(0);
    listener1.reset(0);
    LLBoundListener bound0 = listener0.listenTo(per_frame, &Listener::callstop);
    LLBoundListener bound1 = listener1.listenTo(per_frame, &Listener::call,
                                                // after listener0
                                                make<LLEventPump::NameList>(LLEventPump::NameList{ listener0.getName() }));
    ASSERT_TRUE(per_frame.enabled()) << "enabled";
    ASSERT_TRUE(bound0.connected()) << "connected 0";
    ASSERT_TRUE(!bound0.blocked()) << "unblocked 0";
    ASSERT_TRUE(bound1.connected()) << "connected 1";
    ASSERT_TRUE(!bound1.blocked()) << "unblocked 1";
    per_frame.post(1);
    ASSERT_TRUE(check_listener("got", listener0, 1));
    // Because listener0.callstop() returns true, control never reaches listener1.call().
    ASSERT_TRUE(check_listener("got", listener1, 0));
}

bool chainEvents(Listener& someListener, const LLSD& event)
{
    // Make this call so we can watch for side effects for test purposes.
    someListener.call(event);
    // This function represents a recursive event chain -- or some other
    // scenario in which an event handler raises additional events.
    int value = event.asInteger();
    if (value)
    {
        LLEventPumps::instance().obtain("login").post(value - 1);
    }
    return false;
}

TEST_F(LLEvents, ExplicitlyInstantiatedLLEventStream)
{
    // explicitly-instantiated LLEventStream
    // Explicitly instantiate an LLEventStream, and verify that it
    // self-registers with LLEventPumps
    size_t registered = pumps.mPumpMap.size();
    size_t owned = pumps.mOurPumps.size();
    LLEventPump* localInstance;
    {
        LLEventStream myEventStream("stream");
        localInstance = &myEventStream;
        LLEventPump& stream(pumps.obtain("stream"));
        ASSERT_TRUE(&stream == localInstance) << "found named LLEventStream instance";
        ASSERT_EQ(pumps.mPumpMap.size(), registered + 1) << "registered new instance";
        ASSERT_EQ(pumps.mOurPumps.size(), owned) << "explicit instance not owned";
    } // destroy myEventStream -- should unregister
    ASSERT_EQ(pumps.mPumpMap.size(), registered) << "destroyed instance unregistered";
    ASSERT_EQ(pumps.mOurPumps.size(), owned) << "destroyed instance not owned";
    LLEventPump& stream(pumps.obtain("stream"));
    ASSERT_TRUE(&stream != localInstance) << "new LLEventStream instance";
    ASSERT_EQ(pumps.mPumpMap.size(), registered + 1) << "obtain()ed instance registered";
    ASSERT_EQ(pumps.mOurPumps.size(), owned + 1) << "obtain()ed instance owned";
}

TEST_F(LLEvents, StopListening)
{
    // stopListening()
    LLEventPump& login(pumps.obtain("login"));
    listener0.listenTo(login);
    login.stopListening(listener0.getName());
    // should not throw because stopListening() should have removed name
    listener0.listenTo(login, &Listener::callstop);
    LLBoundListener wrong = login.getListener("bogus");
    ASSERT_TRUE(!wrong.connected()) << "bogus connection disconnected";
    ASSERT_TRUE(wrong.blocked()) << "bogus connection blocked";
}

TEST_F(LLEvents, ChainingLLEventPumpInstances)
{
    // chaining LLEventPump instances
    LLEventPump& upstream(pumps.obtain("upstream"));
    // One potentially-useful construct is to chain LLEventPumps together.
    // Among other things, this allows you to turn subsets of listeners on
    // and off in groups.
    LLEventPump& filter0(pumps.obtain("filter0"));
    LLEventPump& filter1(pumps.obtain("filter1"));
    upstream.listen(filter0.getName(), boost::bind(&LLEventPump::post, boost::ref(filter0), _1));
    upstream.listen(filter1.getName(), boost::bind(&LLEventPump::post, boost::ref(filter1), _1));
    listener0.listenTo(filter0);
    listener1.listenTo(filter1);
    listener0.reset(0);
    listener1.reset(0);
    upstream.post(1);
    ASSERT_TRUE(check_listener("got unfiltered", listener0, 1));
    ASSERT_TRUE(check_listener("got unfiltered", listener1, 1));
    filter0.enable(false);
    upstream.post(2);
    ASSERT_TRUE(check_listener("didn't get filtered", listener0, 1));
    ASSERT_TRUE(check_listener("got filtered", listener1, 2));
}

TEST_F(LLEvents, ListenerDependencyOrder)
{
    // listener dependency order
    typedef LLEventPump::NameList NameList;
    LLEventPump& button(pumps.obtain("button"));
    Collect collector;
    button.listen("Mary",
                  boost::bind(&Collect::add, boost::ref(collector), "Mary", _1),
                  // state that "Mary" must come after "checked"
                  make<NameList>(NameList{ "checked" }));
    button.listen("checked",
                  boost::bind(&Collect::add, boost::ref(collector), "checked", _1),
                  // "checked" must come after "spot"
                  make<NameList>(NameList{ "spot" }));
    button.listen("spot",
                  boost::bind(&Collect::add, boost::ref(collector), "spot", _1));
    button.post(1);
    ASSERT_EQ(collector.result, make<StringVec>(StringVec{ "spot", "checked", "Mary" }));
    collector.clear();
    button.stopListening("Mary");
    button.listen("Mary",
            boost::bind(&Collect::add, boost::ref(collector), "Mary", _1),
            LLEventPump::empty, // no after dependencies
            // now "Mary" must come before "spot"
                  make<NameList>(NameList{ "spot" }));
    button.post(2);
    ASSERT_EQ(collector.result, make<StringVec>(StringVec{ "Mary", "spot", "checked" }));
    collector.clear();
    button.stopListening("spot");
    std::string threw = catch_what<LLEventPump::Cycle>(
        [&button, &collector](){
            button.listen("spot",
                          boost::bind(&Collect::add, boost::ref(collector), "spot", _1),
                          // after "Mary" and "checked" -- whoops!
                          make<NameList>(NameList{ "Mary", "checked" }));
        });
    // Obviously the specific wording of the exception text can
    // change; go ahead and change the test to match.
    // Establish that it contains:
    // - the name and runtime type of the LLEventPump
    ASSERT_THAT(threw, HasSubstr(typeid(button).name())) << "LLEventPump type";
    ASSERT_THAT(threw, HasSubstr("'button'")) << "LLEventPump name";
    // - the name of the new listener that caused the problem
    ASSERT_THAT(threw, HasSubstr("'spot'")) << "new listener name";
    // - a synopsis of the problematic dependencies.
    ASSERT_THAT(threw, HasSubstr("\"Mary\" -> before (\"spot\")")) << "cyclic dependencies";
    ASSERT_THAT(threw, HasSubstr("after (\"spot\") -> \"checked\"")) << "cyclic dependencies";
    ASSERT_THAT(threw, HasSubstr("after (\"Mary\", \"checked\") -> \"spot\"")) << "cyclic dependencies";
    button.listen("yellow",
                  boost::bind(&Collect::add, boost::ref(collector), "yellow", _1), make<NameList>(NameList{ "checked" }));
    button.listen("shoelaces",
                  boost::bind(&Collect::add, boost::ref(collector), "shoelaces", _1), make<NameList>(NameList{ "checked" }));
    button.post(3);
    ASSERT_EQ(collector.result, make<StringVec>(StringVec{ "Mary", "checked", "yellow", "shoelaces" }));
    collector.clear();
    threw = catch_what<LLEventPump::OrderChange>(
        [&button, &collector](){
            button.listen("of",
                          boost::bind(&Collect::add, boost::ref(collector), "of", _1),
                          make<NameList>(NameList{ "shoelaces" }),
                          make<NameList>(NameList{ "yellow" }));
        });
    // Same remarks about the specific wording of the exception. Just
    // ensure that it contains enough information to clarify the
    // problem and what must be done to resolve it.
    ASSERT_THAT(threw, HasSubstr(typeid(button).name())) << "LLEventPump type";
    ASSERT_THAT(threw, HasSubstr("'button'")) << "LLEventPump name";
    ASSERT_THAT(threw, HasSubstr("'of'")) << "new listener name";
    ASSERT_THAT(threw, HasSubstr("'yellow'")) << "prev listener name";
    // std::cout << "Thrown Exception: " << threw << std::endl;
    ASSERT_THAT(threw, HasSubstr("was: Mary, checked, yellow, shoelaces")) << "old order";
    ASSERT_THAT(threw, HasSubstr("now: Mary, checked, shoelaces, of, yellow")) << "new order";
    button.post(4);
    ASSERT_EQ(collector.result, make<StringVec>(StringVec{ "Mary", "checked", "yellow", "shoelaces" }));
}

TEST_F(LLEvents, TweakedAndUntweakedLLEventPumpInstanceNames)
{
    // tweaked and untweaked LLEventPump instance names
    {   // nested scope
        // Hand-instantiate an LLEventStream...
        LLEventStream bob("bob");
        std::string threw = catch_what<LLEventPump::DupPumpName>(
            [](){
                // then another with a duplicate name.
                LLEventStream bob2("bob");
            });
        ASSERT_TRUE(!threw.empty()) << "Caught DupPumpName";
    }   // delete first 'bob'
    LLEventStream bob("bob");       // should work, previous one unregistered
    LLEventStream bob1("bob", true);// allowed to tweak name
    ASSERT_EQ(bob1.getName(), "bob1") << "tweaked LLEventStream name";
    std::vector<std::shared_ptr<LLEventStream> > streams;
    for (int i = 2; i <= 10; ++i)
    {
        streams.push_back(std::shared_ptr<LLEventStream>(new LLEventStream("bob", true)));
    }
    ASSERT_EQ(streams.back()->getName(), "bob10") << "last tweaked LLEventStream name";
}

// Define a function that accepts an LLListenerOrPumpName
void eventSource(const LLListenerOrPumpName& listener)
{
    // Pretend that some time has elapsed. Call listener immediately.
    listener(17);
}

TEST_F(LLEvents, LLListenerOrPumpName)
{
    // LLListenerOrPumpName
    // Passing a boost::bind() expression to LLListenerOrPumpName
    listener0.reset(0);
    eventSource(boost::bind(&Listener::call, boost::ref(listener0), _1));
    ASSERT_TRUE(check_listener("got by listener", listener0, 17));
    // Passing a string LLEventPump name to LLListenerOrPumpName
    listener0.reset(0);
    LLEventStream random("random");
    listener0.listenTo(random);
    eventSource("random");
    ASSERT_TRUE(check_listener("got by pump name", listener0, 17));
    std::string threw = catch_what<LLListenerOrPumpName::Empty>(
        [](){
            LLListenerOrPumpName empty;
            empty(17);
        });

    ASSERT_TRUE(!threw.empty()) << "threw Empty";
}

class TempListener: public Listener
{
public:
    TempListener(const std::string& name, bool& liveFlag) :
        Listener(name), mLiveFlag(liveFlag)
    {
        mLiveFlag = true;
    }

    virtual ~TempListener()
    {
        mLiveFlag = false;
    }

private:
    bool& mLiveFlag;
};

TEST_F(LLEvents, ListenBoostBindTempListener)
{
    // listen(boost::bind(...TempListener...))
    // listen() can't do anything about a plain TempListener instance:
    // it's not managed with shared_ptr, nor is it an LLEventTrackable subclass
    bool live = false;
    LLEventPump& heaptest(pumps.obtain("heaptest"));
    LLBoundListener connection;
    {
        TempListener tempListener("temp", live);
        ASSERT_TRUE(live) << "TempListener constructed";
        connection = heaptest.listen(tempListener.getName(),
                                     boost::bind(&Listener::call,
                                                 boost::ref(tempListener),
                                                 _1));
        heaptest.post(1);
        ASSERT_TRUE(check_listener("received", tempListener, 1));
    } // presumably this will make newListener go away?
    // verify that
    ASSERT_TRUE(!live) << "TempListener destroyed";
    // This is the case against which we can't defend. Don't even try to
    // post to heaptest -- that would engage Undefined Behavior.
    // Cautiously inspect connection...
    ASSERT_TRUE(connection.connected()) << "misleadingly connected";
    // then disconnect by hand.
    heaptest.stopListening("temp");
}

class TempTrackableListener: public TempListener, public LLEventTrackable
{
public:
    TempTrackableListener(const std::string& name, bool& liveFlag):
        TempListener(name, liveFlag)
    {}
};

TEST_F(LLEvents, ListenBoostBindTempTrackableListenerRef)
{
    // listen(boost::bind(...TempTrackableListener ref...))
    bool live = false;
    LLEventPump& heaptest(pumps.obtain("heaptest"));
    LLBoundListener connection;
    {
        TempTrackableListener tempListener("temp", live);
        ASSERT_TRUE(live) << "TempTrackableListener constructed";
        connection = heaptest.listen(tempListener.getName(),
                                     boost::bind(&TempTrackableListener::call,
                                                 boost::ref(tempListener), _1));
        heaptest.post(1);
        ASSERT_TRUE(check_listener("received", tempListener, 1));
    } // presumably this will make tempListener go away?
    // verify that
    ASSERT_TRUE(! live) << "TempTrackableListener destroyed";
    ASSERT_TRUE(! connection.connected()) << "implicit disconnect";
    // now just make sure we don't blow up trying to access a freed object!
    heaptest.post(2);
}

TEST_F(LLEvents, ListenBoostBindTempTrackableListenerPointer)
{
    // listen(boost::bind(...TempTrackableListener pointer...))
    bool live = false;
    LLEventPump& heaptest(pumps.obtain("heaptest"));
    LLBoundListener connection;
    {
        TempTrackableListener* newListener(new TempTrackableListener("temp", live));
        ASSERT_TRUE(live) << "TempTrackableListener constructed";
        connection = heaptest.listen(newListener->getName(),
                                     boost::bind(&TempTrackableListener::call,
                                                 newListener, _1));
        heaptest.post(1);
        ASSERT_TRUE(check_listener("received", *newListener, 1));
        // explicitly destroy newListener
        delete newListener;
    }
    // verify that
    ASSERT_TRUE(! live) << "TempTrackableListener destroyed";
    ASSERT_TRUE(! connection.connected()) << "implicit disconnect";
    // now just make sure we don't blow up trying to access a freed object!
    heaptest.post(2);
}

