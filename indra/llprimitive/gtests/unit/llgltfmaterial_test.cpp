/**
 * @file llgltfmaterial_test.cpp
 * @brief Unit tests of LLGLTFMaterial (llgltfmaterial.cpp).
 *
 * $LicenseInfo:firstyear=2023&license=viewerlgpl$
 * Second Life Viewer Source Code
 * Copyright (C) 2023-2026, Linden Research, Inc.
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

#include "llgtest.h"

#include "llgltfmaterial.h"

#include "llfile.h"

#include <algorithm>
#include <string>

namespace
{

// A positive 32-bit float with a long string representation
constexpr F32 TEST_FRACTION = 1.09045365e-32f;
// A larger one, for values that get zeroed below a threshold
constexpr F32 TEST_FRACTION_BIG = 0.109045f;

using TextureInfo = LLGLTFMaterial::TextureInfo;

std::vector<TextureInfo> allTextureInfos()
{
    std::vector<TextureInfo> infos;
    for (U32 i = 0; i < LLGLTFMaterial::GLTF_TEXTURE_INFO_COUNT; ++i)
    {
        infos.push_back(TextureInfo(i));
    }
    return infos;
}

void applyTextureIds(LLGLTFMaterial& material)
{
    material.setBaseColorId(LLUUID::generateNewID());
    material.setNormalId(LLUUID::generateNewID());
    material.setOcclusionRoughnessMetallicId(LLUUID::generateNewID());
    material.setEmissiveId(LLUUID::generateNewID());
}

void applyTextureTransforms(LLGLTFMaterial& material)
{
    for (TextureInfo i : allTextureInfos())
    {
        material.setTextureOffset(i, LLVector2(TEST_FRACTION, TEST_FRACTION));
        material.setTextureScale(i, LLVector2(TEST_FRACTION, TEST_FRACTION));
        material.setTextureRotation(i, TEST_FRACTION);
    }
}

void applyFactors(LLGLTFMaterial& material)
{
    material.setBaseColorFactor(LLColor4(TEST_FRACTION_BIG, TEST_FRACTION_BIG, TEST_FRACTION_BIG, TEST_FRACTION_BIG));
    material.setEmissiveColorFactor(LLColor3(TEST_FRACTION_BIG, TEST_FRACTION_BIG, TEST_FRACTION_BIG));
    material.setMetallicFactor(TEST_FRACTION);
    material.setRoughnessFactor(TEST_FRACTION);
}

LLGLTFMaterial createTestMaterial()
{
    LLGLTFMaterial material;
    applyTextureIds(material);
    applyTextureTransforms(material);
    applyFactors(material);
    material.setAlphaCutoff(TEST_FRACTION);
    // These are the defaults, so as overrides they're marked in the extras.
    material.setAlphaMode(LLGLTFMaterial::ALPHA_MODE_OPAQUE, true);
    material.setDoubleSided(false, true);
    return material;
}

// Checks that 'material' survives conversion to JSON and back, and that the
// JSON does too.
void expectSerializes(const LLGLTFMaterial& material, const std::string& what)
{
    SCOPED_TRACE(what);
    const std::string json_in = material.asJSON();
    LLGLTFMaterial    material_out;
    std::string       warn_msg;
    std::string       error_msg;
    EXPECT_TRUE(material_out.fromJSON(json_in, warn_msg, error_msg));
    EXPECT_EQ(warn_msg, "");
    EXPECT_EQ(error_msg, "");
    EXPECT_TRUE(material == material_out) << "the material changed when read back";
    EXPECT_EQ(material_out.asJSON(), json_in);
}

} // namespace

// If fields are added or changed, these tests should be updated (and
// consider updating LLGLTFMaterial's ASSET_VERSION).
TEST(LLGLTFMaterialTest, FieldsHaventChanged)
{
#if ADDRESS_SIZE != 32 && LL_WINDOWS
    // The size depends on the compiler, so only one platform checks it.
    EXPECT_EQ(sizeof(LLGLTFMaterial), 232u);
#endif
    EXPECT_EQ(U32(LLGLTFMaterial::GLTF_TEXTURE_INFO_COUNT), 4u);
}

// Occlusion and metallic-roughness share a texture (they're only told apart
// for asset validation; see lluploadmaterial.cpp).
TEST(LLGLTFMaterialTest, OcclusionIsMetallicRoughness)
{
    EXPECT_EQ(LLGLTFMaterial::GLTF_TEXTURE_INFO_METALLIC_ROUGHNESS, LLGLTFMaterial::GLTF_TEXTURE_INFO_OCCLUSION);
}

// Setting double sided or alpha mode to its default, as an override, marks
// it overridden; either way, it serializes.
TEST(LLGLTFMaterialTest, DoubleSidedAndAlphaModeOverrides)
{
    for (bool double_sided : { false, true })
    {
        for (bool for_override : { false, true })
        {
            LLGLTFMaterial material;
            material.setDoubleSided(double_sided, for_override);
            EXPECT_EQ(material.mOverrideDoubleSided, !double_sided && for_override)
                << "double sided " << double_sided << ", for override " << for_override;
            expectSerializes(material, "double sided = " + std::to_string(double_sided));
        }
    }

    for (LLGLTFMaterial::AlphaMode alpha_mode :
         { LLGLTFMaterial::ALPHA_MODE_OPAQUE, LLGLTFMaterial::ALPHA_MODE_BLEND, LLGLTFMaterial::ALPHA_MODE_MASK })
    {
        for (bool for_override : { false, true })
        {
            LLGLTFMaterial material;
            material.setAlphaMode(alpha_mode, for_override);
            EXPECT_EQ(material.mOverrideAlphaMode, alpha_mode == LLGLTFMaterial::ALPHA_MODE_OPAQUE && for_override)
                << "alpha mode " << alpha_mode << ", for override " << for_override;
            expectSerializes(material, "alpha mode = " + std::to_string(alpha_mode));
        }
    }
}

TEST(LLGLTFMaterialTest, TransformSerializes)
{
    LLGLTFMaterial material;
    LLGLTFMaterial::TextureTransform& transform = material.mTextureTransform[LLGLTFMaterial::GLTF_TEXTURE_INFO_BASE_COLOR];
    transform.mOffset[VX] = 1.f;
    transform.mOffset[VY] = 2.f;
    transform.mScale[VX]  = 0.05f;
    transform.mScale[VY]  = 100.f;
    transform.mRotation   = 1.571f;
    expectSerializes(material, "material with transform");
}

// What's at its default isn't written.
TEST(LLGLTFMaterialTest, DefaultsArentSerialized)
{
    const std::string json = LLGLTFMaterial().asJSON();
    for (const char* property : { "pbrMetallicRoughness", "normalTexture", "emissiveTexture", "occlusionTexture" })
    {
        EXPECT_EQ(json.find(property), std::string::npos) << property;
    }

    LLGLTFMaterial metallic;
    metallic.setMetallicFactor(0.5);
    const std::string metallic_json = metallic.asJSON();
    for (const char* property : { "baseColorTexture", "metallicRoughnessTexture" })
    {
        EXPECT_EQ(metallic_json.find(property), std::string::npos) << property;
    }
}

TEST(LLGLTFMaterialTest, ValuesSurviveSerialization)
{
    expectSerializes(createTestMaterial(), "full material");

    LLGLTFMaterial ids;
    applyTextureIds(ids);
    expectSerializes(ids, "texture IDs only");

    // (The old tut test applied texture ids here too, so never tested
    // transforms on their own.)
    LLGLTFMaterial transforms;
    applyTextureTransforms(transforms);
    expectSerializes(transforms, "texture transforms only");

    LLGLTFMaterial factors;
    applyFactors(factors);
    expectSerializes(factors, "scaling/tint factors only");
}

TEST(LLGLTFMaterialTest, DefaultIsANoOpOverride)
{
    const LLGLTFMaterial asset  = createTestMaterial();
    LLGLTFMaterial       render = asset;
    render.applyOverride(LLGLTFMaterial::sDefault);
    EXPECT_TRUE(render == asset);
}

TEST(LLGLTFMaterialTest, TransformOverridesApply)
{
    LLGLTFMaterial override_material;
    applyTextureTransforms(override_material);
    LLGLTFMaterial render;
    render.applyOverride(override_material);
    EXPECT_TRUE(render == override_material);
}

TEST(LLGLTFMaterialTest, NonDefaultFlagOverridesApply)
{
    LLGLTFMaterial override_material;
    override_material.setAlphaMode(LLGLTFMaterial::ALPHA_MODE_BLEND, true);
    override_material.setDoubleSided(true, true);

    LLGLTFMaterial render;
    render.applyOverride(override_material);
    EXPECT_TRUE(render == override_material);
}

// An override back to a default value applies over a non-default value.
TEST(LLGLTFMaterialTest, DefaultFlagOverridesApply)
{
    LLGLTFMaterial override_material;
    override_material.setAlphaMode(LLGLTFMaterial::ALPHA_MODE_OPAQUE, true);
    override_material.setDoubleSided(false, true);

    LLGLTFMaterial render;
    render.setAlphaMode(LLGLTFMaterial::ALPHA_MODE_BLEND, false);
    render.setDoubleSided(true, false);
    render.applyOverride(override_material);

    // The override flags themselves aren't of interest.
    override_material.mOverrideDoubleSided = false;
    override_material.mOverrideAlphaMode   = false;
    EXPECT_TRUE(render == override_material);
}

// An override's texture replaces the asset's, including with a null id.
TEST(LLGLTFMaterialTest, TextureOverridesApply)
{
    const LLUUID override_textures[] = { LLUUID::null, LLUUID::generateNewID() };
    const LLUUID asset_textures[]    = { LLUUID::generateNewID(), LLUUID::null };
    for (size_t i = 0; i < 2; ++i)
    {
        LLGLTFMaterial override_material;
        LLGLTFMaterial render;
        for (TextureInfo j : allTextureInfos())
        {
            override_material.setTextureId(j, override_textures[i], true);
            render.setTextureId(j, asset_textures[i], false);
        }

        render.applyOverride(override_material);

        for (TextureInfo j : allTextureInfos())
        {
            EXPECT_EQ(render.mTextureId[j], override_textures[i])
                << "override " << override_textures[i] << " over " << asset_textures[i] << ", texture " << j;
        }
    }
}

// Overriding with a default value sets the override flag; overriding with a
// non-default value clears it.
TEST(LLGLTFMaterialTest, DefaultValueFlagsDontPersist)
{
    for (S32 alpha_mode : { LLGLTFMaterial::ALPHA_MODE_BLEND, LLGLTFMaterial::ALPHA_MODE_MASK })
    {
        LLGLTFMaterial material;
        material.setAlphaMode(LLGLTFMaterial::ALPHA_MODE_OPAQUE, true);
        EXPECT_TRUE(material.mOverrideAlphaMode);
        material.setAlphaMode(alpha_mode, true);
        EXPECT_FALSE(material.mOverrideAlphaMode) << "alpha mode " << alpha_mode;
    }

    LLGLTFMaterial material;
    material.setDoubleSided(false, true);
    EXPECT_TRUE(material.mOverrideDoubleSided);
    material.setDoubleSided(true, true);
    EXPECT_FALSE(material.mOverrideDoubleSided);
}

/*------------------------------- getHash() --------------------------------*/

// getHash() hashes the material's memory, so it's very sensitive to field
// order.  If one of these fails, consult LLGLTFMaterial::getHash(), and
// optionally http://www.catb.org/esr/structure-packing/ for guidance on
// memory packing (whose effect is platform-dependent).
class LLGLTFMaterialHashTest : public ::testing::Test
{
protected:
    void SetUp() override
    {
        // Every field of mSource differs from sDefault, even where that makes
        // an invalid material.
        mSource = createTestMaterial();
        mSource.mTrackingIdToLocalTexture[LLUUID::generateNewID()] = LLUUID::generateNewID();
        mSource.mLocalTexDataDigest = 1;
        mSource.mAlphaMode          = LLGLTFMaterial::ALPHA_MODE_MASK;
        mSource.mDoubleSided        = true;
    }

    // Sets the field of mHashed to mSource's, returning whether that changed
    // mHashed's hash.
    template <typename T>
    ::testing::AssertionResult perturb(T LLGLTFMaterial::*field)
    {
        T& hashed_field = mHashed.*field;
        if (hashed_field == mSource.*field)
        {
            return ::testing::AssertionFailure() << "the field's test value is its default";
        }
        const auto before = mHashed.getHash();
        hashed_field      = mSource.*field;
        const auto after  = mHashed.getHash();
        if (after != before)
        {
            return ::testing::AssertionSuccess() << "changed the hash";
        }
        return ::testing::AssertionFailure() << "didn't change the hash";
    }

    LLGLTFMaterial mSource;
    LLGLTFMaterial mHashed;
};

#define EXPECT_HASH_CHANGES(FIELD) EXPECT_TRUE(perturb(&LLGLTFMaterial::FIELD)) << #FIELD

TEST_F(LLGLTFMaterialHashTest, FieldsInTheHash)
{
    // Tracking ids aren't hashed, and come first: perturb them first.
    EXPECT_FALSE(perturb(&LLGLTFMaterial::mTrackingIdToLocalTexture)) << "mTrackingIdToLocalTexture";

    EXPECT_HASH_CHANGES(mLocalTexDataDigest);
    EXPECT_HASH_CHANGES(mTextureId);
    EXPECT_HASH_CHANGES(mTextureTransform);
    EXPECT_HASH_CHANGES(mBaseColor);
    EXPECT_HASH_CHANGES(mEmissiveColor);
    EXPECT_HASH_CHANGES(mMetallicFactor);
    EXPECT_HASH_CHANGES(mRoughnessFactor);
    EXPECT_HASH_CHANGES(mAlphaCutoff);
    EXPECT_HASH_CHANGES(mAlphaMode);
    EXPECT_HASH_CHANGES(mDoubleSided);
    EXPECT_HASH_CHANGES(mOverrideDoubleSided);
    EXPECT_HASH_CHANGES(mOverrideAlphaMode);
}

/*-------------------------------- fromJSON --------------------------------*/

// fromJSON() mustn't read buffers from files.
TEST(LLGLTFMaterialTest, FromJSONRejectsExternalBuffers)
{
    const char     buffer_data[] = "data";
    const fsyspath buffer_path   = fsyspath(LLFile::tmpdir()) / ("llgltfmaterial_" + LLUUID::generateNewID().asString() + ".bin");
    const S64      size          = sizeof(buffer_data) - 1;
    ASSERT_EQ(LLFile::write(buffer_path, buffer_data, 0, size), size) << "couldn't create " << buffer_path.string();

    std::string buffer_uri = buffer_path.string();
    std::replace(buffer_uri.begin(), buffer_uri.end(), '\\', '/');
    const std::string json = R"({"asset":{"version":"2.0"},"buffers":[{"uri":")" + buffer_uri + R"(","byteLength":4}]})";

    LLGLTFMaterial material;
    std::string    warn_msg;
    std::string    error_msg;
    const bool     parsed = material.fromJSON(json, warn_msg, error_msg);
    LLFile::remove(buffer_path);

    EXPECT_FALSE(parsed);
}
