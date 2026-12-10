/**
 * @file llmaterialid_stub.cpp
 * @brief Unit-test stub of LLMaterialID (llmaterialid.cpp).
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

#include "llprimitive_stub.h"

#include "llmaterialid.h"

LLMaterialID::LLMaterialID() = default;

const U8* LLMaterialID::get() const
{
    LL_UNIT_STUB("llmaterialid", "LLMaterialID::get()");
    return mID;
}

void LLMaterialID::set(const void*)
{
    LL_UNIT_STUB("llmaterialid", "LLMaterialID::set()");
}
