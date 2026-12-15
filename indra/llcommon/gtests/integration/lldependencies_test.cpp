/**
 * @file   lldependencies_test.cpp
 * @author Nat Goodspeed
 * @date   2008-09-17
 * @brief  Test of lldependencies.h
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

// Precompiled header
#include "linden_common.h"
// STL headers
#include <iostream>
#include <set>
#include <string>
#include <vector>
// associated header
#include "../lldependencies.h"
// other Linden headers
#include "support/llcommontest.h"

#if LL_WINDOWS
#pragma warning (disable : 4675) // "resolved by ADL" -- just as I want!
#endif

/*****************************************************************************
*   Helpers
*****************************************************************************/
typedef LLDependencies<> StringDeps;
typedef StringDeps::KeyList StringList;

// We use the very cool boost::assign::list_of() construct to specify vectors
// of strings inline. For reasons on which I'm not entirely clear, though, it
// needs a helper function. You can use list_of() to construct an implicit
// StringList (std::vector<std::string>) by conversion, e.g. for a function
// parameter -- but if you simply write StringList(list_of("etc.")), you get
// ambiguity errors. Shrug!
template<typename CONTAINER>
CONTAINER make(const CONTAINER& data)
{
    return data;
}

const std::string& extract_key(const LLDependencies<>::value_type& entry)
{
    return entry.first;
}

// helper to return a StringList of keys from LLDependencies::sort()
StringList sorted_keys(LLDependencies<>& deps)
{
    // 1. Call deps.sort(), returning a value_type range of (key, node) pairs.
    // 2. Use make_transform_range() to obtain a range of just keys.
    // 3. Use instance_from_range to instantiate a StringList from that range.
    // 4. Return by value "slices" instance_from_range<StringList> (a subclass
    //    of StringList) to its base class StringList.
    return instance_from_range<StringList>(make_transform_range(deps.sort(), extract_key));
}

template<typename RANGE>
bool is_empty(const RANGE& range)
{
    return boost::begin(range) == boost::end(range);
}

TEST(LLDependencies, QuickBrownFox)
{
    StringDeps deps;
    StringList empty;
    // The quick brown fox jumps over the lazy yellow dog.
    // (note, "The" and "the" are distinct, else this test wouldn't work)
    deps.add("lazy");
    EXPECT_EQ(sorted_keys(deps), (StringList{"lazy"}));
    deps.add("jumps");
    EXPECT_TRUE(deps.get("lazy") != nullptr) << "found lazy";
    EXPECT_TRUE(deps.get("dog.") == nullptr) << "not found dog.";
    // NOTE: Maybe it's overkill to test each of these intermediate
    // results before all the interdependencies have been specified. My
    // thought is simply that if the order changes, I'd like to know why.
    // A change to the implementation of boost::topological_sort() would
    // be an acceptable reason, and you can simply update the expected
    // test output.
    EXPECT_EQ(sorted_keys(deps), (StringList{ "lazy", "jumps" }));
    deps.add("The", 0, empty, { "fox", "dog." });
    // Test key accessors
    EXPECT_TRUE(is_empty(deps.get_before_range("bogus"))) << "empty before deps for missing key";
    EXPECT_TRUE(is_empty(deps.get_before_range("jumps"))) << "empty before deps for jumps";
    EXPECT_EQ(instance_from_range< std::set<std::string> >(deps.get_before_range("The")), (std::set<std::string>{ "dog.", "fox" }));
    // resume building dependencies
    EXPECT_EQ(sorted_keys(deps), (StringList{ "lazy", "jumps", "The" }));
    deps.add("the", 0, { "The" });
    EXPECT_EQ(sorted_keys(deps), (StringList{ "lazy", "jumps", "The", "the" }));
    deps.add("fox", 0, { "The" }, { "jumps" });
    EXPECT_EQ(sorted_keys(deps), (StringList{ "lazy", "The", "the", "fox", "jumps" }));
    deps.add("the", 0, { "The" }); // same, see if cache works
    EXPECT_EQ(sorted_keys(deps), (StringList{ "lazy", "The", "the", "fox", "jumps" }));
    deps.add("jumps", 0, empty, { "over" }); // update jumps deps
    EXPECT_EQ(sorted_keys(deps), (StringList{ "lazy", "The", "the", "fox", "jumps" }));
    /*==========================================================================*|
    // It drives me nuts that this test doesn't work in the test
    // framework, because -- for reasons unknown -- running the test
    // framework on Mac OS X 10.5 Leopard and Windows XP Pro, the catch
    // clause below doesn't catch the exception. Something about the TUT
    // test framework?!? The identical code works fine in a standalone
    // test program. Commenting out the test for now, in hopes that our
    // real builds will be able to catch Cycle exceptions...
    try
    {
        // We've already specified fox -> jumps and jumps -> over. Try an
        // impossible constraint.
        deps.add("over", 0, empty, list_of("fox"));
    }
    catch (const StringDeps::Cycle& e)
    {
        std::cout << "Cycle detected: " << e.what() << '\n';
        // It's legal to add() an impossible constraint because we don't
        // detect the cycle until sort(). So sort() can't know the minimum set
        // of nodes to remove to make the StringDeps object valid again.
        // Therefore we must break the cycle by hand.
        deps.remove("over");
    }
|*==========================================================================*/
    deps.add("dog.", 0, { "yellow", "lazy" });
    EXPECT_EQ(instance_from_range< std::set<std::string> >(deps.get_after_range("dog.")), (std::set<std::string>{ "lazy", "yellow" }));
    EXPECT_EQ(sorted_keys(deps), (StringList{ "lazy", "The", "the", "fox", "jumps", "dog." }));
    deps.add("quick", 0, { "The" }, { "fox", "brown" });
    EXPECT_EQ(sorted_keys(deps), (StringList{ "lazy", "The", "the", "quick", "fox", "jumps", "dog." }));
    deps.add("over", 0, { "jumps" }, { "yellow", "the" });
    EXPECT_EQ(sorted_keys(deps), (StringList{ "lazy", "The", "quick", "fox", "jumps", "over", "the", "dog." }));
    deps.add("yellow", 0, { "the" }, { "lazy" });
    EXPECT_EQ(sorted_keys(deps), (StringList{ "The", "quick", "fox", "jumps", "over", "the", "yellow", "lazy", "dog." }));
    deps.add("brown");
    // By now the dependencies are pretty well in place. A change to THIS
    // order should be viewed with suspicion.
    EXPECT_EQ(sorted_keys(deps), (StringList{ "The", "quick", "brown", "fox", "jumps", "over", "the", "yellow", "lazy", "dog." }));

    StringList keys(StringList{ "The", "brown", "dog.", "fox", "jumps", "lazy", "over", "quick", "the", "yellow" });
    EXPECT_EQ(instance_from_range<StringList>(deps.get_key_range()), keys);
    EXPECT_EQ(instance_from_range<StringList>(make_transform_range(deps.get_range(), extract_key)), keys);
    // blow off get_node_range() because they're all LLDependenciesEmpty instances
}

TEST(LLDependencies, NodeValuesAndIteratorRanges)
{
    typedef LLDependencies<std::string, int> NameIndexDeps;
    NameIndexDeps nideps;
    const NameIndexDeps& const_nideps(nideps);
    nideps.add("def", 2, { "ghi" });
    nideps.add("ghi", 3);
    nideps.add("abc", 1, { "def" });
    NameIndexDeps::range range(nideps.get_range());
    EXPECT_EQ(range.begin()->first, "abc");
    EXPECT_EQ(range.begin()->second, 1);
    range.begin()->second = 0;
    range.begin()->second = 1;
    NameIndexDeps::const_range const_range(const_nideps.get_range());
    NameIndexDeps::const_iterator const_iterator(const_range.begin());
    ++const_iterator;
    EXPECT_EQ(const_iterator->first, "def");
    EXPECT_EQ(const_iterator->second, 2);
//        NameIndexDeps::node_range node_range(nideps.get_node_range());
//        EXPECT_EQ(instance_from_range<std::vector<int> >(node_range), make< std::vector<int> >(list_of(1,2,3)));
//        *node_range.begin() = 0;
//        *node_range.begin() = 1;
    NameIndexDeps::const_node_range const_node_range(const_nideps.get_node_range());
    EXPECT_EQ(instance_from_range<std::vector<int>>(const_node_range), (std::vector<int>{ 1, 2, 3 }));
    NameIndexDeps::const_key_range const_key_range(const_nideps.get_key_range());
    EXPECT_EQ(instance_from_range<StringList>(const_key_range), (StringList{ "abc", "def", "ghi" }));
    NameIndexDeps::sorted_range sorted(const_nideps.sort());
    NameIndexDeps::sorted_iterator sortiter(sorted.begin());
    EXPECT_EQ(sortiter->first, "ghi");
    EXPECT_EQ(sortiter->second, 3);

    // test all iterator-flavored versions of get_after_range()
    StringList def{"def"};
    EXPECT_TRUE(is_empty(nideps.get_before_range(nideps.get_range().begin()))) << "empty abc before list";
    EXPECT_EQ(instance_from_range<StringList>(nideps.get_after_range(nideps.get_range().begin())),
                  def);
    EXPECT_EQ(instance_from_range<StringList>(const_nideps.get_after_range(const_nideps.get_range().begin())),
                  def);
//        EXPECT_EQ(instance_from_range<StringList>(nideps.get_after_range(nideps.get_node_range().begin())),
//                      def);
    EXPECT_EQ(instance_from_range<StringList>(const_nideps.get_after_range(const_nideps.get_node_range().begin())),
                  def);
    EXPECT_EQ(instance_from_range<StringList>(nideps.get_after_range(nideps.get_key_range().begin())),
                  def);
    // advance from "ghi" to "def", which must come after "ghi"
    ++sortiter;
    EXPECT_EQ(instance_from_range<StringList>(const_nideps.get_after_range(sortiter)), (StringList{ "ghi" }));
}
