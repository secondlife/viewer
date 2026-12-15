/**
 * @file llprimitive_stub.h
 * @brief Shared helper for llprimitive unit-test stubs.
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

#ifndef LL_LLPRIMITIVE_STUB_H
#define LL_LLPRIMITIVE_STUB_H

// llprimitive unit tests compile one module from source and link no other
// llprimitive code.  The other llprimitive functions that module refers to
// are replaced by stubs in this directory, and each stub fails the running
// test when it is called: a test that gets there depends on more than the
// module it is testing, so it is an integration test and belongs in
// INTEGRATION_TEST_llprimitive, not in a unit test.
//
// Constructors and destructors the module needs just to create the objects
// it works with don't fail; they leave the object empty.

#include "llgtest.h"

#define LL_UNIT_STUB(module, function)                                              \
    ADD_FAILURE() << "Unit test called " function ", which is stubbed out: it "     \
                  << "lives in " module ".cpp, outside the module under test. "     \
                  << "Tests that need the real " module " are integration tests."

#endif // LL_LLPRIMITIVE_STUB_H
