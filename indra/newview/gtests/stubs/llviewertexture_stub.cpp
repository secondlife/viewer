/**
 * @file llviewertexture_stub.cpp
 * @brief Unit-test stubs of the viewer's textures (llviewertexture.cpp, and
 *        llrender's llgltexture.cpp), for the world map tests.
 *
 * $LicenseInfo:firstyear=2012&license=viewerlgpl$
 * Second Life Viewer Source Code
 * Copyright (C) 2011-2026, Linden Research, Inc.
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

// The world map and its mipmap only touch textures once they have one, and
// the tests never give them one: making a texture needs the renderer.  So
// every texture function they refer to fails the test if it's called.

#include "linden_common.h"

#include "newview_stub.h"

#include "llviewertexture.h"
#include "llgltexture.h"

void LLViewerTexture::setBoostLevel(S32)
{
    LL_UNIT_STUB("llviewertexture", "LLViewerTexture::setBoostLevel()");
}

void LLGLTexture::setBoostLevel(S32)
{
    LL_UNIT_STUB("llgltexture", "LLGLTexture::setBoostLevel()");
}

void LLGLTexture::setAddressMode(LLTexUnit::eTextureAddressMode)
{
    LL_UNIT_STUB("llgltexture", "LLGLTexture::setAddressMode()");
}

LLViewerFetchedTexture* LLViewerTextureManager::getFetchedTexture(const LLUUID&, FTType, bool, LLGLTexture::EBoostLevel, S8,
                                                                  LLGLint, LLGLenum, LLHost)
{
    LL_UNIT_STUB("llviewertexture", "LLViewerTextureManager::getFetchedTexture()");
    return nullptr;
}

LLViewerFetchedTexture* LLViewerTextureManager::getFetchedTextureFromUrl(const std::string&, FTType, bool, LLGLTexture::EBoostLevel,
                                                                         S8, LLGLint, LLGLenum, const LLUUID&)
{
    LL_UNIT_STUB("llviewertexture", "LLViewerTextureManager::getFetchedTextureFromUrl()");
    return nullptr;
}
