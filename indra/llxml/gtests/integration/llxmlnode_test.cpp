/**
 * @file llxmlnode_test.cpp
 * @date  November 2026
 * @brief LLXMLNode unit tests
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

#include "linden_common.h"

#include "support/llcommontest.h"

#include "llxmlnode.h"

#include <vector>
#include <string>

namespace
{

// Build a root node with several named children, added in a
// specific, intentionally non-alphabetical, non-pointer-value
// order, to make sure that order isn't accidentally preserved by
// some unrelated coincidence (e.g. insertion order happening to
// match address order).
LLXMLNodePtr makeTestTree()
{
    LLXMLNodePtr root = new LLXMLNode("root", false);

    const char* names[] = { "alpha", "Great", "Alexandia", "Library", "Ptolemaic", "dynasty" };
    for (const char* name : names)
    {
        LLXMLNodePtr child = root->createChild(name, false);
        child->setStringValue(std::string(name));
    }

    return root;
}

// Collect the names of all direct children, in traversal order,
// using the public getFirstChild()/getNextSibling() API -- this is
// the only API that is documented/guaranteed to reflect actual
// document order.
std::vector<std::string> childNamesInOrder(LLXMLNodePtr node)
{
    std::vector<std::string> result;
    for (LLXMLNodePtr child = node->getFirstChild(); child.notNull();
         child = child->getNextSibling())
    {
        result.push_back(child->getName()->mString);
    }
    return result;
}

} // namespace

// deepCopy() must preserve the original child ordering
TEST(LLXMLNode, DeepCopyPreservesChildOrder)
{
    LLXMLNodePtr root = makeTestTree();

    std::vector<std::string> original_order = childNamesInOrder(root);

    LLXMLNodePtr copy = root->deepCopy();

    std::vector<std::string> copy_order = childNamesInOrder(copy);

    EXPECT_EQ(copy_order.size(), original_order.size()) << "deepCopy() preserves child count";
    EXPECT_EQ(copy_order, original_order) << "deepCopy() preserves child order";
}

// deepCopy() must preserve child ordering for nested (grandchild) trees too
TEST(LLXMLNode, DeepCopyPreservesNestedChildOrder)
{
    LLXMLNodePtr root = makeTestTree();

    // Attach a nested child tree, in a deliberately scrambled order, to
    // one of the top-level children.
    LLXMLNodePtr nested_parent;
    root->getChild("alpha", nested_parent, false);
    ASSERT_TRUE(nested_parent.notNull()) << "found 'alpha' child";

    const char* nested_names[] = { "zulu", "yankee", "xray", "whiskey" };
    for (const char* name : nested_names)
    {
        LLXMLNodePtr grandchild = nested_parent->createChild(name, false);
        grandchild->setStringValue(std::string(name));
    }

    std::vector<std::string> original_order = childNamesInOrder(nested_parent);

    LLXMLNodePtr copy = root->deepCopy();

    LLXMLNodePtr copied_parent;
    copy->getChild("alpha", copied_parent, false);
    ASSERT_TRUE(copied_parent.notNull()) << "found copied 'alpha' child";

    std::vector<std::string> copy_order = childNamesInOrder(copied_parent);

    EXPECT_EQ(copy_order.size(), original_order.size()) << "deepCopy() preserves nested child count";
    EXPECT_EQ(copy_order, original_order) << "deepCopy() preserves nested child order";
}

// deepCopy() must not share any child node pointers with the original --
// it is supposed to be a genuine deep copy.
TEST(LLXMLNode, DeepCopyChildrenAreDistinct)
{
    LLXMLNodePtr root = makeTestTree();
    LLXMLNodePtr copy = root->deepCopy();

    LLXMLNodePtr orig_child = root->getFirstChild();
    LLXMLNodePtr copy_child = copy->getFirstChild();

    ASSERT_TRUE(orig_child.notNull()) << "original has children";
    ASSERT_TRUE(copy_child.notNull()) << "copy has children";
    EXPECT_NE(orig_child.get(), copy_child.get()) << "deepCopy() children are distinct objects";

    // Mutating the copy must not affect the original.
    copy_child->setStringValue(std::string("mutated"));
    EXPECT_NE(orig_child->getValue(), copy_child->getValue()) << "mutating copy doesn't affect original";
}

// deepCopy() must preserve attribute values (order independent, since
// LLXMLAttribList is explicitly sorted by name via CompareAttributes).
TEST(LLXMLNode, DeepCopyPreservesAttributes)
{
    LLXMLNodePtr root = new LLXMLNode("root", false);
    root->createChild("zzz_attr", true)->setStringValue("z_value");
    root->createChild("aaa_attr", true)->setStringValue("a_value");

    LLXMLNodePtr copy = root->deepCopy();

    std::string value;
    EXPECT_TRUE(copy->getAttributeString("zzz_attr", value)) << "copy has 'zzz_attr'";
    EXPECT_EQ(value, std::string("z_value")) << "copy 'zzz_attr' value";

    EXPECT_TRUE(copy->getAttributeString("aaa_attr", value)) << "copy has 'aaa_attr'";
    EXPECT_EQ(value, std::string("a_value")) << "copy 'aaa_attr' value";
}
