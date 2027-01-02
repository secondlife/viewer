/**
 * @file llfetchedgltfmaterial_test.cpp
 * @brief Unit tests of LLFetchedGLTFMaterial (llfetchedgltfmaterial.cpp).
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

// These tests cover copying a material.  Each face with a GLTF override gets
// a render material that is a copy of its base material, so whatever a copy
// carries is paid for once per face.

#include "llviewerprecompiledheaders.h"

#include "llgtest.h"
#include "newview_stub.h"

#include "llfetchedgltfmaterial.h"

#include "lllocalbitmaps.h"
#include "lltextureentry.h"
#include "llviewertexture.h"
#include "pipeline.h"

// The materials only hold references to their textures here, so the textures
// (llviewertexture.cpp) need to exist but not to do anything.
LLViewerTexture::LLViewerTexture(const LLUUID& id, bool usemipmaps) : LLGLTexture(usemipmaps), mID(id) {}
LLViewerTexture::~LLViewerTexture() {}
LLViewerFetchedTexture::LLViewerFetchedTexture(const LLUUID& id, FTType f_type, const LLHost&, bool usemipmaps)
    : LLViewerTexture(id, usemipmaps), mFTType(f_type)
{
}
LLViewerFetchedTexture::~LLViewerFetchedTexture() {}

// Everything else the module, or a texture's vtable, refers to.
S8 LLViewerTexture::getType() const
{
    LL_UNIT_STUB("llviewertexture", "LLViewerTexture::getType()");
    return 0;
}
bool LLViewerTexture::isMissingAsset() const
{
    LL_UNIT_STUB("llviewertexture", "LLViewerTexture::isMissingAsset()");
    return false;
}
void LLViewerTexture::dump()
{
    LL_UNIT_STUB("llviewertexture", "LLViewerTexture::dump()");
}
bool LLViewerTexture::bindDefaultImage(const S32)
{
    LL_UNIT_STUB("llviewertexture", "LLViewerTexture::bindDefaultImage()");
    return false;
}
bool LLViewerTexture::bindDebugImage(const S32)
{
    LL_UNIT_STUB("llviewertexture", "LLViewerTexture::bindDebugImage()");
    return false;
}
void LLViewerTexture::forceImmediateUpdate()
{
    LL_UNIT_STUB("llviewertexture", "LLViewerTexture::forceImmediateUpdate()");
}
bool LLViewerTexture::isActiveFetching()
{
    LL_UNIT_STUB("llviewertexture", "LLViewerTexture::isActiveFetching()");
    return false;
}
void LLViewerTexture::setBoostLevel(S32)
{
    LL_UNIT_STUB("llviewertexture", "LLViewerTexture::setBoostLevel()");
}
void LLViewerTexture::addTextureStats(F32, bool) const
{
    LL_UNIT_STUB("llviewertexture", "LLViewerTexture::addTextureStats()");
}
F32 LLViewerTexture::getMaxVirtualSize()
{
    LL_UNIT_STUB("llviewertexture", "LLViewerTexture::getMaxVirtualSize()");
    return 0.f;
}
void LLViewerTexture::setKnownDrawSize(S32, S32)
{
    LL_UNIT_STUB("llviewertexture", "LLViewerTexture::setKnownDrawSize()");
}
void LLViewerTexture::addFace(U32, LLFace*)
{
    LL_UNIT_STUB("llviewertexture", "LLViewerTexture::addFace()");
}
void LLViewerTexture::removeFace(U32, LLFace*)
{
    LL_UNIT_STUB("llviewertexture", "LLViewerTexture::removeFace()");
}
void LLViewerTexture::addVolume(U32, LLVOVolume*)
{
    LL_UNIT_STUB("llviewertexture", "LLViewerTexture::addVolume()");
}
void LLViewerTexture::removeVolume(U32, LLVOVolume*)
{
    LL_UNIT_STUB("llviewertexture", "LLViewerTexture::removeVolume()");
}
void LLViewerTexture::updateBindStatsForTester()
{
    LL_UNIT_STUB("llviewertexture", "LLViewerTexture::updateBindStatsForTester()");
}
S8 LLViewerFetchedTexture::getType() const
{
    LL_UNIT_STUB("llviewertexture", "LLViewerFetchedTexture::getType()");
    return 0;
}
void LLViewerFetchedTexture::forceImmediateUpdate()
{
    LL_UNIT_STUB("llviewertexture", "LLViewerFetchedTexture::forceImmediateUpdate()");
}
void LLViewerFetchedTexture::dump()
{
    LL_UNIT_STUB("llviewertexture", "LLViewerFetchedTexture::dump()");
}
void LLViewerFetchedTexture::processTextureStats()
{
    LL_UNIT_STUB("llviewertexture", "LLViewerFetchedTexture::processTextureStats()");
}
void LLViewerFetchedTexture::setBoostLevel(S32)
{
    LL_UNIT_STUB("llviewertexture", "LLViewerFetchedTexture::setBoostLevel()");
}
void LLViewerFetchedTexture::setKnownDrawSize(S32, S32)
{
    LL_UNIT_STUB("llviewertexture", "LLViewerFetchedTexture::setKnownDrawSize()");
}
bool LLViewerFetchedTexture::isActiveFetching()
{
    LL_UNIT_STUB("llviewertexture", "LLViewerFetchedTexture::isActiveFetching()");
    return false;
}
LLPointer<LLViewerFetchedTexture> LLViewerFetchedTexture::sWhiteImagep;
LLPointer<LLViewerFetchedTexture> LLViewerFetchedTexture::sFlatNormalImagep;
LLViewerFetchedTexture* LLViewerTextureManager::getFetchedTexture(const LLUUID&, FTType, bool, LLGLTexture::EBoostLevel, S8,
                                                                  LLGLint, LLGLenum, LLHost)
{
    LL_UNIT_STUB("llviewertexture", "LLViewerTextureManager::getFetchedTexture()");
    return nullptr;
}
bool LLPipeline::sShadowRender = false;
LLLocalBitmapTimer::LLLocalBitmapTimer() : LLEventTimer(1.f) {}
LLLocalBitmapTimer::~LLLocalBitmapTimer() {}
bool LLLocalBitmapTimer::tick()
{
    LL_UNIT_STUB("lllocalbitmaps", "LLLocalBitmapTimer::tick()");
    return false;
}
LLLocalBitmapMgr::LLLocalBitmapMgr() {}
LLLocalBitmapMgr::~LLLocalBitmapMgr() {}
void LLLocalBitmapMgr::associateGLTFMaterial(const LLUUID, LLGLTFMaterial*)
{
    LL_UNIT_STUB("lllocalbitmaps", "LLLocalBitmapMgr::associateGLTFMaterial()");
}

namespace
{

LLUUID addTexture(LLPointer<LLViewerFetchedTexture>& texture)
{
    LLUUID id = LLUUID::generateNewID();
    texture = new LLViewerFetchedTexture(id, FTT_DEFAULT);
    return id;
}

// Opens up the fetch state, which LLGLTFMaterialList drives in the viewer.
class TestMaterial : public LLFetchedGLTFMaterial
{
public:
    using LLFetchedGLTFMaterial::materialBegin;
    using LLFetchedGLTFMaterial::materialComplete;
};

} // namespace

// Faces register with their base material.  If a copy took the registrations
// along, N faces sharing a material would hold N copies of a set of up to N
// faces.
TEST(LLFetchedGLTFMaterialTest, CopyHasNoTextureEntries)
{
    LLTextureEntry face1, face2;
    LLFetchedGLTFMaterial base;
    base.addTextureEntry(&face1);
    base.addTextureEntry(&face2);

    LLFetchedGLTFMaterial copy(base);

    EXPECT_TRUE(copy.mTextureEntires.empty());
    EXPECT_EQ(base.mTextureEntires.size(), 2u);
}

// Assignment replaces what a material looks like, not which faces use it.
TEST(LLFetchedGLTFMaterialTest, AssignmentKeepsOwnTextureEntries)
{
    LLTextureEntry face1, face2;
    LLFetchedGLTFMaterial source, target;
    source.addTextureEntry(&face1);
    target.addTextureEntry(&face2);

    target = source;

    EXPECT_EQ(target.mTextureEntires, std::set<LLTextureEntry*>{ &face2 });
    EXPECT_EQ(source.mTextureEntires, std::set<LLTextureEntry*>{ &face1 });
}

TEST(LLFetchedGLTFMaterialTest, CopyAndSourceRegisterFacesSeparately)
{
    LLTextureEntry face1, face2;
    LLFetchedGLTFMaterial base;
    base.addTextureEntry(&face1);
    LLFetchedGLTFMaterial copy(base);

    copy.addTextureEntry(&face2);
    EXPECT_EQ(copy.mTextureEntires, std::set<LLTextureEntry*>{ &face2 });
    EXPECT_EQ(base.mTextureEntires, std::set<LLTextureEntry*>{ &face1 });

    base.removeTextureEntry(&face1);
    EXPECT_EQ(copy.mTextureEntires, std::set<LLTextureEntry*>{ &face2 });
    EXPECT_TRUE(base.mTextureEntires.empty());
}

TEST(LLFetchedGLTFMaterialTest, CopyKeepsMaterialProperties)
{
    LLFetchedGLTFMaterial base;
    base.setBaseColorId(LLUUID::generateNewID());
    base.setNormalId(LLUUID::generateNewID());
    base.setOcclusionRoughnessMetallicId(LLUUID::generateNewID());
    base.setEmissiveId(LLUUID::generateNewID());
    base.setBaseColorFactor(LLColor4(0.1f, 0.2f, 0.3f, 0.4f));
    base.setRoughnessFactor(0.25f);
    base.setTextureScale(LLGLTFMaterial::GLTF_TEXTURE_INFO_BASE_COLOR, LLVector2(2.f, 3.f));

    LLFetchedGLTFMaterial copy(base);

    // LLFetchedGLTFMaterial deletes operator==; compare as LLGLTFMaterial.
    const LLGLTFMaterial& base_properties = base;
    const LLGLTFMaterial& copy_properties = copy;
    EXPECT_TRUE(copy_properties == base_properties);
}

TEST(LLFetchedGLTFMaterialTest, CopySharesTextures)
{
    LLFetchedGLTFMaterial base;
    base.setBaseColorId(addTexture(base.mBaseColorTexture));
    base.setNormalId(addTexture(base.mNormalTexture));
    base.setOcclusionRoughnessMetallicId(addTexture(base.mMetallicRoughnessTexture));
    base.setEmissiveId(addTexture(base.mEmissiveTexture));
    for (LLPointer<LLViewerTexture>& texture : base.mLocalBakeTextures)
    {
        texture = new LLViewerFetchedTexture(LLUUID::generateNewID(), FTT_DEFAULT);
    }

    LLFetchedGLTFMaterial copy(base);

    EXPECT_EQ(copy.mBaseColorTexture.get(), base.mBaseColorTexture.get());
    EXPECT_EQ(copy.mNormalTexture.get(), base.mNormalTexture.get());
    EXPECT_EQ(copy.mMetallicRoughnessTexture.get(), base.mMetallicRoughnessTexture.get());
    EXPECT_EQ(copy.mEmissiveTexture.get(), base.mEmissiveTexture.get());
    for (U32 i = 0; i < LLGLTFMaterial::GLTF_TEXTURE_INFO_COUNT; ++i)
    {
        EXPECT_EQ(copy.mLocalBakeTextures[i].get(), base.mLocalBakeTextures[i].get()) << "texture " << i;
    }
}

TEST(LLFetchedGLTFMaterialTest, CopyKeepsFetchState)
{
    TestMaterial base;
    EXPECT_FALSE(LLFetchedGLTFMaterial(base).isFetching());
    EXPECT_FALSE(LLFetchedGLTFMaterial(base).isLoaded());

    base.materialBegin();
    EXPECT_TRUE(LLFetchedGLTFMaterial(base).isFetching());
    EXPECT_FALSE(LLFetchedGLTFMaterial(base).isLoaded());

    base.materialComplete(true);
    EXPECT_FALSE(LLFetchedGLTFMaterial(base).isFetching());
    EXPECT_TRUE(LLFetchedGLTFMaterial(base).isLoaded());
}
