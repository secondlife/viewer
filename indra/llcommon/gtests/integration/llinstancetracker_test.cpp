/**
 * @file   llinstancetracker_test.cpp
 * @author Nat Goodspeed
 * @date   2009-11-10
 * @brief  Test for llinstancetracker.
 *
 * $LicenseInfo:firstyear=2009&license=viewerlgpl$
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

// Precompiled header
#include "linden_common.h"
// associated header
#include "llinstancetracker.h"
// STL headers
#include <string>
#include <vector>
#include <set>
#include <algorithm>                // std::sort()
#include <stdexcept>
// std headers
// other Linden headers
#include "support/llcommontest.h"

struct Badness: public std::runtime_error
{
    Badness(const std::string& what): std::runtime_error(what) {}
};

struct Keyed: public LLInstanceTracker<Keyed, std::string>
{
    Keyed(const std::string& name):
        LLInstanceTracker<Keyed, std::string>(name),
        mName(name)
    {}
    std::string mName;
};

struct Unkeyed: public LLInstanceTracker<Unkeyed>
{
    Unkeyed(const std::string& thrw="")
    {
        // LLInstanceTracker should respond appropriately if a subclass
        // constructor throws an exception. Specifically, it should run
        // LLInstanceTracker's destructor and remove itself from the
        // underlying container.
        if (! thrw.empty())
        {
            throw Badness(thrw);
        }
    }
};

TEST(LLInstanceTracker, KeyedInstanceLifespan)
{
    ASSERT_EQ(Keyed::instanceCount(), 0);
    {
        Keyed one("one");
        ASSERT_EQ(Keyed::instanceCount(), 1);
        auto found = Keyed::getInstance("one");
        ASSERT_TRUE(bool(found)) << "couldn't find stack Keyed";
        ASSERT_EQ(found.get(), &one) << "found wrong Keyed instance";
        {
            std::unique_ptr<Keyed> two(new Keyed("two"));
            ASSERT_EQ(Keyed::instanceCount(), 2);
            auto found = Keyed::getInstance("two");
            ASSERT_TRUE(bool(found)) << "couldn't find heap Keyed";
            ASSERT_EQ(found.get(), two.get()) << "found wrong Keyed instance";
        }
        ASSERT_EQ(Keyed::instanceCount(), 1);
    }
    auto found = Keyed::getInstance("one");
    EXPECT_FALSE(bool(found)) << "Keyed key lives too long";
    EXPECT_EQ(Keyed::instanceCount(), 0);
}

TEST(LLInstanceTracker, UnkeyedInstanceLifespan)
{
    ASSERT_EQ(Unkeyed::instanceCount(), 0);
    std::weak_ptr<Unkeyed> dangling;
    {
        Unkeyed one;
        ASSERT_EQ(Unkeyed::instanceCount(), 1);
        std::weak_ptr<Unkeyed> found = one.getWeak();
        ASSERT_FALSE(found.expired());
        {
            std::unique_ptr<Unkeyed> two(new Unkeyed);
            ASSERT_EQ(Unkeyed::instanceCount(), 2);
        }
        ASSERT_EQ(Unkeyed::instanceCount(), 1);
        // store a weak pointer to a temp Unkeyed instance
        dangling = found;
    } // make that instance vanish
    // check the now-invalid pointer to the destroyed instance
    EXPECT_TRUE(dangling.expired()) << "weak_ptr<Unkeyed> failed to track destruction";
    EXPECT_EQ(Unkeyed::instanceCount(), 0);
}

TEST(LLInstanceTracker, KeyedSnapshots)
{
    Keyed one("one"), two("two"), three("three");
    // We don't want to rely on the underlying container delivering keys
    // in any particular order. That allows us the flexibility to
    // reimplement LLInstanceTracker using, say, a hash map instead of a
    // std::map. We DO insist that every key appear exactly once.
    typedef std::vector<std::string> StringVector;
    auto snap = Keyed::key_snapshot();
    StringVector keys(snap.begin(), snap.end());
    std::sort(keys.begin(), keys.end());
    ASSERT_EQ(keys.size(), 3u);
    StringVector::const_iterator ki(keys.begin());
    EXPECT_EQ(*ki++, "one");
    EXPECT_EQ(*ki++, "three");
    EXPECT_EQ(*ki++, "two");
    // Use EXPECT_TRUE() here because EXPECT_EQ would want to display
    // mismatched values, and frankly that wouldn't help much.
    EXPECT_TRUE(ki == keys.end()) << "didn't reach end";

    // Use a somewhat different approach to order independence with
    // instance_snapshot(): explicitly capture the instances we know in a
    // set, and delete them as we iterate through.
    typedef std::set<Keyed*> InstanceSet;
    InstanceSet instances;
    instances.insert(&one);
    instances.insert(&two);
    instances.insert(&three);
    for (auto& ref : Keyed::instance_snapshot())
    {
        EXPECT_EQ(instances.erase(&ref), 1u) << "spurious instance";
    }
    EXPECT_EQ(instances.size(), 0u) << "unreported instance";
}

TEST(LLInstanceTracker, UnkeyedSnapshot)
{
    Unkeyed one, two, three;
    typedef std::set<Unkeyed*> KeySet;

    KeySet instances;
    instances.insert(&one);
    instances.insert(&two);
    instances.insert(&three);

    for (auto& ref : Unkeyed::instance_snapshot())
    {
        EXPECT_EQ(instances.erase(&ref), 1u) << "spurious instance";
    }

    EXPECT_EQ(instances.size(), 0u) << "unreported instance";
}

TEST(LLInstanceTracker, DeleteKeyedWithOutstandingInstanceSnapshot)
{
    std::string desc("delete Keyed with outstanding instance_snapshot");
    Keyed* keyed = new Keyed(desc);
    // capture a snapshot but do not yet traverse it
    auto snapshot = Keyed::instance_snapshot();
    // delete the one instance
    delete keyed;
    // traversing the snapshot should reflect the deletion
    // avoid EXPECT_EQ() because it requires the ability to stream the
    // two values to std::ostream
    EXPECT_TRUE(snapshot.begin() == snapshot.end());
}

TEST(LLInstanceTracker, DeleteKeyedWithOutstandingKeySnapshot)
{
    std::string desc("delete Keyed with outstanding key_snapshot");
    Keyed* keyed = new Keyed(desc);
    // capture a snapshot but do not yet traverse it
    auto snapshot = Keyed::key_snapshot();
    // delete the one instance
    delete keyed;
    // traversing the snapshot should reflect the deletion
    // avoid EXPECT_EQ() because it requires the ability to stream the
    // two values to std::ostream
    EXPECT_TRUE(snapshot.begin() == snapshot.end());
}

TEST(LLInstanceTracker, DeleteUnkeyedWithOutstandingInstanceSnapshot)
{
    std::string what;
    Unkeyed* unkeyed = new Unkeyed;
    // capture a snapshot but do not yet traverse it
    auto snapshot = Unkeyed::instance_snapshot();
    // delete the one instance
    delete unkeyed;
    // traversing the snapshot should reflect the deletion
    // avoid EXPECT_EQ() because it requires the ability to stream the
    // two values to std::ostream
    EXPECT_TRUE(snapshot.begin() == snapshot.end());
}

TEST(LLInstanceTracker, ExceptionInSubclassCtor)
{
    typedef std::set<Unkeyed*> InstanceSet;
    InstanceSet existing;
    // We can't use the iterator-range InstanceSet constructor because
    // beginInstances() returns an iterator that dereferences to an
    // Unkeyed&, not an Unkeyed*.
    for (auto& ref : Unkeyed::instance_snapshot())
    {
        existing.insert(&ref);
    }
    try
    {
        // We don't expect the assignment to take place because we expect
        // Unkeyed to respond to the non-empty string param by throwing.
        // We know the LLInstanceTracker base-class constructor will have
        // run before Unkeyed's constructor, therefore the new instance
        // will have added itself to the underlying set. The whole
        // question is, when Unkeyed's constructor throws, will
        // LLInstanceTracker's destructor remove it from the set? I
        // realize we're testing the C++ implementation more than
        // Unkeyed's implementation, but this seems an important point to
        // nail down.
        new Unkeyed("throw");
    }
    catch (const Badness&)
    {
    }
    // Ensure that every member of the new, updated set of Unkeyed
    // instances was also present in the original set. If that's not true,
    // it's because our new Unkeyed ended up in the updated set despite
    // its constructor exception.
    for (auto& ref : Unkeyed::instance_snapshot())
    {
        EXPECT_TRUE(existing.find(&ref) != existing.end()) << "failed to remove instance";
    }
}
