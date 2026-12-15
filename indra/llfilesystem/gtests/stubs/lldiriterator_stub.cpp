/**
 * @file lldiriterator_stub.cpp
 * @brief Unit-test stub of LLDirIterator (lldiriterator.cpp).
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

#include "llfilesystem_stub.h"

#include "lldiriterator.h"

LLDirIterator::LLDirIterator(const std::string&, const std::string&) :
    mImpl(nullptr)
{
    LL_UNIT_STUB("lldiriterator", "LLDirIterator(dirname, mask)");
}

LLDirIterator::~LLDirIterator()
{
}

bool LLDirIterator::next(std::string&)
{
    LL_UNIT_STUB("lldiriterator", "LLDirIterator::next()");
    return false;
}
