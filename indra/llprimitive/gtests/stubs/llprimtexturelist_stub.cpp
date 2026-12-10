/**
 * @file llprimtexturelist_stub.cpp
 * @brief Unit-test stub of LLPrimTextureList (llprimtexturelist.cpp).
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

#include "llprimtexturelist.h"
#include "llmaterialid.h"
#include "lltextureentry.h"

LLPrimTextureList::LLPrimTextureList() {}
LLPrimTextureList::~LLPrimTextureList() {}

#define LL_TEXTURELIST_STUB(function) LL_UNIT_STUB("llprimtexturelist", "LLPrimTextureList::" function)

S32 LLPrimTextureList::size() const { LL_TEXTURELIST_STUB("size()"); return 0; }
void LLPrimTextureList::setSize(S32) { LL_TEXTURELIST_STUB("setSize()"); }
void LLPrimTextureList::copy(const LLPrimTextureList&) { LL_TEXTURELIST_STUB("copy()"); }
void LLPrimTextureList::take(LLPrimTextureList&) { LL_TEXTURELIST_STUB("take()"); }
void LLPrimTextureList::setAllIDs(const LLUUID&) { LL_TEXTURELIST_STUB("setAllIDs()"); }
LLTextureEntry* LLPrimTextureList::getTexture(const U8) const { LL_TEXTURELIST_STUB("getTexture()"); return nullptr; }
LLMaterialPtr LLPrimTextureList::getMaterialParams(const U8) { LL_TEXTURELIST_STUB("getMaterialParams()"); return {}; }
S32 LLPrimTextureList::copyTexture(const U8, const LLTextureEntry&) { LL_TEXTURELIST_STUB("copyTexture()"); return TEM_CHANGE_NONE; }
S32 LLPrimTextureList::setID(const U8, const LLUUID&) { LL_TEXTURELIST_STUB("setID()"); return TEM_CHANGE_NONE; }
S32 LLPrimTextureList::setColor(const U8, const LLColor3&) { LL_TEXTURELIST_STUB("setColor(LLColor3)"); return TEM_CHANGE_NONE; }
S32 LLPrimTextureList::setColor(const U8, const LLColor4&) { LL_TEXTURELIST_STUB("setColor(LLColor4)"); return TEM_CHANGE_NONE; }
S32 LLPrimTextureList::setAlpha(const U8, const F32) { LL_TEXTURELIST_STUB("setAlpha()"); return TEM_CHANGE_NONE; }
S32 LLPrimTextureList::setScale(const U8, const F32, const F32) { LL_TEXTURELIST_STUB("setScale()"); return TEM_CHANGE_NONE; }
S32 LLPrimTextureList::setScaleS(const U8, const F32) { LL_TEXTURELIST_STUB("setScaleS()"); return TEM_CHANGE_NONE; }
S32 LLPrimTextureList::setScaleT(const U8, const F32) { LL_TEXTURELIST_STUB("setScaleT()"); return TEM_CHANGE_NONE; }
S32 LLPrimTextureList::setOffset(const U8, const F32, const F32) { LL_TEXTURELIST_STUB("setOffset()"); return TEM_CHANGE_NONE; }
S32 LLPrimTextureList::setOffsetS(const U8, const F32) { LL_TEXTURELIST_STUB("setOffsetS()"); return TEM_CHANGE_NONE; }
S32 LLPrimTextureList::setOffsetT(const U8, const F32) { LL_TEXTURELIST_STUB("setOffsetT()"); return TEM_CHANGE_NONE; }
S32 LLPrimTextureList::setRotation(const U8, const F32) { LL_TEXTURELIST_STUB("setRotation()"); return TEM_CHANGE_NONE; }
S32 LLPrimTextureList::setBumpShinyFullbright(const U8, const U8) { LL_TEXTURELIST_STUB("setBumpShinyFullbright()"); return TEM_CHANGE_NONE; }
S32 LLPrimTextureList::setMediaTexGen(const U8, const U8) { LL_TEXTURELIST_STUB("setMediaTexGen()"); return TEM_CHANGE_NONE; }
S32 LLPrimTextureList::setBumpMap(const U8, const U8) { LL_TEXTURELIST_STUB("setBumpMap()"); return TEM_CHANGE_NONE; }
S32 LLPrimTextureList::setBumpShiny(const U8, const U8) { LL_TEXTURELIST_STUB("setBumpShiny()"); return TEM_CHANGE_NONE; }
S32 LLPrimTextureList::setFullbright(const U8, const U8) { LL_TEXTURELIST_STUB("setFullbright()"); return TEM_CHANGE_NONE; }
S32 LLPrimTextureList::setShiny(const U8, const U8) { LL_TEXTURELIST_STUB("setShiny()"); return TEM_CHANGE_NONE; }
S32 LLPrimTextureList::setTexGen(const U8, const U8) { LL_TEXTURELIST_STUB("setTexGen()"); return TEM_CHANGE_NONE; }
S32 LLPrimTextureList::setMediaFlags(const U8, const U8) { LL_TEXTURELIST_STUB("setMediaFlags()"); return TEM_CHANGE_NONE; }
S32 LLPrimTextureList::setGlow(const U8, const F32) { LL_TEXTURELIST_STUB("setGlow()"); return TEM_CHANGE_NONE; }
S32 LLPrimTextureList::setMaterialID(const U8, const LLMaterialID&) { LL_TEXTURELIST_STUB("setMaterialID()"); return TEM_CHANGE_NONE; }
S32 LLPrimTextureList::setMaterialParams(const U8, const LLMaterialPtr) { LL_TEXTURELIST_STUB("setMaterialParams()"); return TEM_CHANGE_NONE; }
