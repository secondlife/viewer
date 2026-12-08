/**
 * @file llcorehttputil_stub.cpp
 * @brief Unit-test stub of LLCoreHttpUtil::HttpCoroutineAdapter (llcorehttputil.cpp).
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

#include "llmessage_stub.h"

#include "llcorehttputil.h"

// Every coprocedure pool coroutine gets an adapter, so making one doesn't
// fail; using it does.
LLCoreHttpUtil::HttpCoroutineAdapter::HttpCoroutineAdapter(std::string, LLCore::HttpRequest::policy_t)
{
}

LLCoreHttpUtil::HttpCoroutineAdapter::~HttpCoroutineAdapter()
{
}

void LLCoreHttpUtil::HttpCoroutineAdapter::cancelSuspendedOperation()
{
    LL_UNIT_STUB("llcorehttputil", "HttpCoroutineAdapter::cancelSuspendedOperation()");
}
