/**
 * @file llfontfreetype.cpp
 * @brief Freetype font library wrapper
 *
 * $LicenseInfo:firstyear=2002&license=viewerlgpl$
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

#include "linden_common.h"

#include "llfontfreetype.h"
#include "llfontgl.h"

// Freetype stuff
#include <ft2build.h>
#ifdef LL_WINDOWS
#include <freetype2\freetype\ftsystem.h>
#endif
#include "llfontfreetypesvg.h"

// For some reason, this won't work if it's not wrapped in the ifdef
#ifdef FT_FREETYPE_H
#include FT_FREETYPE_H
#include FT_MULTIPLE_MASTERS_H
#endif

#include "lldir.h"
#include "llerror.h"
#include "llimage.h"
#include "llimagepng.h"
//#include "llimagej2c.h"
#include "llmath.h" // Linden math
#include "llstring.h"
//#include "imdebug.h"
#include "llfontbitmapcache.h"
#include "llgl.h"
#include "llwindow.h"

#define ENABLE_OT_SVG_SUPPORT

FT_Render_Mode gFontRenderMode = FT_RENDER_MODE_NORMAL;

LLFontManager *gFontManagerp = nullptr;

FT_Library gFTLibrary = nullptr;

//static
void LLFontManager::initClass()
{
    if (!gFontManagerp)
    {
        gFontManagerp = new LLFontManager;
    }
}

//static
void LLFontManager::cleanupClass()
{
    delete gFontManagerp;
    gFontManagerp = nullptr;
}

LLFontManager::LLFontManager()
{
    int error;
    error = FT_Init_FreeType(&gFTLibrary);
    if (error)
    {
        // Clean up freetype libs.
        LL_ERRS() << "Freetype initialization failure!" << LL_ENDL;
        FT_Done_FreeType(gFTLibrary);
    }

#ifdef ENABLE_OT_SVG_SUPPORT
    SVG_RendererHooks hooks = {
        LLFontFreeTypeSvgRenderer::OnInit,
        LLFontFreeTypeSvgRenderer::OnFree,
        LLFontFreeTypeSvgRenderer::OnRender,
        LLFontFreeTypeSvgRenderer::OnPresetGlypthSlot,
    };
    FT_Property_Set(gFTLibrary, "ot-svg", "svg-hooks", &hooks);
#endif
}

LLFontManager::~LLFontManager()
{
    FT_Done_FreeType(gFTLibrary);
    unloadAllFonts();
}


LLFontGlyphInfo::LLFontGlyphInfo(U32 index, EFontGlyphType glyph_type)
:   mGlyphIndex(index),
    mGlyphType(glyph_type),
    mChar(0),
    mWidth(0),          // In pixels
    mHeight(0),         // In pixels
    mXAdvanceRaw(0.f),  // In pixels
    mYAdvance(0.f),     // In pixels
    mXBitmapOffset(0),  // Offset to the origin in the bitmap
    mYBitmapOffset(0),  // Offset to the origin in the bitmap
    mXBearing(0),       // Distance from baseline to left in pixels
    mYBearing(0),       // Distance from baseline to top in pixels
    mLsbDelta(0),
    mRsbDelta(0),
    mBitmapEntry(std::make_pair(EFontGlyphType::Unspecified, -1)) // Which bitmap in the bitmap cache contains this glyph
{
}

LLFontGlyphInfo::LLFontGlyphInfo(const LLFontGlyphInfo& fgi)
    : mGlyphIndex(fgi.mGlyphIndex)
    , mGlyphType(fgi.mGlyphType)
    , mChar(fgi.mChar)
    , mWidth(fgi.mWidth)
    , mHeight(fgi.mHeight)
    , mXAdvanceRaw(fgi.mXAdvanceRaw)
    , mYAdvance(fgi.mYAdvance)
    , mXBitmapOffset(fgi.mXBitmapOffset)
    , mYBitmapOffset(fgi.mYBitmapOffset)
    , mXBearing(fgi.mXBearing)
    , mYBearing(fgi.mYBearing)
    , mLsbDelta(fgi.mLsbDelta)
    , mRsbDelta(fgi.mRsbDelta)
{
    mBitmapEntry = fgi.mBitmapEntry;
}

LLFontFreetype::LLFontFreetype()
:   mFontBitmapCachep(new LLFontBitmapCache),
    mAscender(0.f),
    mDescender(0.f),
    mLineHeight(0.f),
    mIsFallback(false),
    mHinting(EFontHinting::FORCE_AUTOHINT),
    mFTFace(nullptr),
    mRenderGlyphCount(0),
    mStyle(0),
    mPointSize(0),
    mMaxDigitWidth(0.0f)
{
}


LLFontFreetype::~LLFontFreetype()
{
    // Clean up freetype libs.
    if (mFTFace)
        FT_Done_Face(mFTFace);
    mFTFace = nullptr;

    // Delete glyph info
    std::for_each(mCharGlyphInfoMap.begin(), mCharGlyphInfoMap.end(), DeletePairedPointer());
    mCharGlyphInfoMap.clear();

    delete mFontBitmapCachep;
    // mFallbackFonts cleaned up by LLPointer destructor
}

bool LLFontFreetype::loadFace(const std::string& filename, F32 point_size, F32 vert_dpi, F32 horz_dpi, S32 weight, bool is_fallback, S32 face_n, EFontHinting hinting, S32 flags)
{
    // Don't leak face objects.  This is also needed to deal with
    // changed font file names.
    if (mFTFace)
    {
        FT_Done_Face(mFTFace);
        mFTFace = nullptr;
    }

    FT_Open_Args openArgs;
    memset( &openArgs, 0, sizeof( openArgs ) );
    openArgs.memory_base = gFontManagerp->loadFont( filename, openArgs.memory_size );

    if( !openArgs.memory_base )
        return false;

    openArgs.flags = FT_OPEN_MEMORY;
    int error = FT_Open_Face( gFTLibrary, &openArgs, face_n, &mFTFace );

    if (error)
        return false;

    mIsFallback = is_fallback;
    mHinting = hinting;
    mFontFlags = flags;
    mWeight = weight;
    mFaceIndex = face_n;
    mVertDPI = vert_dpi;
    mHorzDPI = horz_dpi;

    bool variable_font = false;
    if (weight >= 0)
    {
        variable_font = setVariationAxis("wght", static_cast<F32>(weight));

        // For Inter, also set optical size based on point size
        // This makes text look better at different sizes
        setVariationAxis("opsz", point_size);
    }

    F32 pixels_per_em = (point_size / 72.f)*vert_dpi; // Size in inches * dpi

    error = FT_Set_Char_Size(mFTFace,    /* handle to face object           */
                            0,       /* char_width in 1/64th of points  */
                            (S32)(point_size*64),   /* char_height in 1/64th of points */
                            (U32)horz_dpi,     /* horizontal device resolution    */
                            (U32)vert_dpi);   /* vertical device resolution      */

    if (error)
    {
        // Clean up freetype libs.
        FT_Done_Face(mFTFace);

        mFTFace = nullptr;
        return false;
    }

    F32 y_max, y_min, x_max, x_min;
    F32 ems_per_unit = 1.f/ mFTFace->units_per_EM;
    F32 pixels_per_unit = pixels_per_em * ems_per_unit;

    // Get size of bbox in pixels
    y_max = mFTFace->bbox.yMax * pixels_per_unit;
    y_min = mFTFace->bbox.yMin * pixels_per_unit;
    x_max = mFTFace->bbox.xMax * pixels_per_unit;
    x_min = mFTFace->bbox.xMin * pixels_per_unit;
    mAscender = mFTFace->ascender * pixels_per_unit;
    mDescender = -mFTFace->descender * pixels_per_unit;
    mLineHeight = mFTFace->height * pixels_per_unit;

    S32 max_char_width = ll_round(0.5f + (x_max - x_min));
    S32 max_char_height = ll_round(0.5f + (y_max - y_min));

    mFontBitmapCachep->init(max_char_width, max_char_height);

    if (!mFTFace->charmap)
    {
        //LL_INFOS() << " no unicode encoding, set whatever encoding there is..." << LL_ENDL;
        FT_Set_Charmap(mFTFace, mFTFace->charmaps[0]);
    }

    if (!mIsFallback)
    {
        // Add the default glyph
        addGlyphFromFont(this, 0, 0, EFontGlyphType::Grayscale);
    }

    mName = filename;
    mPointSize = point_size;

    mStyle = LLFontGL::NORMAL;
    if(mFTFace->style_flags & FT_STYLE_FLAG_BOLD)
    {
        mStyle |= LLFontGL::BOLD;
    }
    else if (flags & LLFontGL::BOLD)
    {
        // FontGL applies programmatic bolding to fonts that are a part of 'bold' descriptor but don't have the bold style set.
        // Ex: Inter SemiBold doesn't have FT_STYLE_FLAG_BOLD and without this style it would be bolded programmatically.
        mStyle |= LLFontGL::BOLD;
    }
    else if (weight >= 600 && variable_font)
    {
        // If the font is heavy enough, consider it bold and avoid programmatic bolding
        // even if it doesn't have the bold style set.
        mStyle |= LLFontGL::BOLD;
    }

    if(mFTFace->style_flags & FT_STYLE_FLAG_ITALIC)
    {
        mStyle |= LLFontGL::ITALIC;
    }

    return true;
}

S32 LLFontFreetype::getNumFaces(const std::string& filename)
{
    if (mFTFace)
    {
        FT_Done_Face(mFTFace);
        mFTFace = nullptr;
    }

    S32 num_faces = 1;

    FT_Open_Args openArgs;
    memset( &openArgs, 0, sizeof( openArgs ) );
    openArgs.memory_base = gFontManagerp->loadFont( filename, openArgs.memory_size );
    if( !openArgs.memory_base )
        return 0;
    openArgs.flags = FT_OPEN_MEMORY;
    int error = FT_Open_Face( gFTLibrary, &openArgs, 0, &mFTFace );

    if (error)
        return 0;
    else
        num_faces = mFTFace->num_faces;

    FT_Done_Face(mFTFace);
    mFTFace = nullptr;

    return num_faces;
}

void LLFontFreetype::addFallbackFont(const LLPointer<LLFontFreetype>& fallback_font,
                                     const char_functor_t& functor) const
{
    mFallbackFonts.emplace_back(fallback_font, functor);
}

F32 LLFontFreetype::getLineHeight() const
{
    return mLineHeight;
}

F32 LLFontFreetype::getAscenderHeight() const
{
    return mAscender;
}

F32 LLFontFreetype::getDescenderHeight() const
{
    return mDescender;
}

F32 LLFontFreetype::getXAdvance(llwchar wch) const
{
    if (mFTFace == nullptr)
        return 0.0;

    // Return existing info only if it is current
    LLFontGlyphInfo* gi = getGlyphInfo(wch, EFontGlyphType::Unspecified);
    if (gi)
    {
        if (wch >= '0' && wch <= '9' && mMaxDigitWidth > 0.0f)
        {
            return mMaxDigitWidth;
        }
        return gi->mXAdvanceRaw;
    }
    else
    {
        char_glyph_info_map_t::iterator found_it = mCharGlyphInfoMap.find((llwchar)0);
        if (found_it != mCharGlyphInfoMap.end())
        {
            return found_it->second->mXAdvanceRaw;
        }
    }

    // Last ditch fallback - no glyphs defined at all.
    return (F32)mFontBitmapCachep->getMaxCharWidth();
}

F32 LLFontFreetype::getXAdvance(const LLFontGlyphInfo* glyph) const
{
    if (mFTFace == nullptr)
        return 0.0;

    // Use max digit width for tabular numbers
    if (mWeight > 0 && glyph->mChar >= '0' && glyph->mChar <= '9' && mMaxDigitWidth > 0.0f)
    {
        return mMaxDigitWidth;
    }

    return glyph->mXAdvanceRaw;
}

F32 LLFontFreetype::getXKerning(llwchar char_left, llwchar char_right) const
{
    if (mFTFace == nullptr)
        return 0.0;

    //llassert(!mIsFallback);
    LLFontGlyphInfo* left_glyph_info = getGlyphInfo(char_left, EFontGlyphType::Unspecified);;
    // Kern this puppy.
    LLFontGlyphInfo* right_glyph_info = getGlyphInfo(char_right, EFontGlyphType::Unspecified);

    return getXKerning(left_glyph_info, right_glyph_info);
}

F32 LLFontFreetype::getXKerning(const LLFontGlyphInfo* left_glyph_info, const LLFontGlyphInfo* right_glyph_info) const
{
    if (mFTFace == nullptr)
        return 0.0;

    U32 left_glyph = 0;
    U32 right_glyph = 0;

    if (left_glyph_info)
    {
        if (mWeight > 0 && left_glyph_info->mChar >= '0' && left_glyph_info->mChar <= '9')
        {
            // Disable kerning for digits when using tabular numbers
            return 0.0;
        }
        left_glyph = left_glyph_info->mGlyphIndex;
    }
    if (right_glyph_info)
    {
        if (mWeight > 0 && right_glyph_info->mChar >= '0' && right_glyph_info->mChar <= '9')
        {
            // Disable kerning for digits when using tabular numbers
            return 0.0;
        }
        right_glyph = right_glyph_info->mGlyphIndex;
    }

    FT_Vector  delta;

    llverify(!FT_Get_Kerning(mFTFace, left_glyph, right_glyph, FT_KERNING_UNFITTED, &delta));

    // Apply the FreeType auto-hinter's subpixel side-bearing correction between
    // adjacent glyphs. When the hinter has shifted the right side of the left
    // glyph or the left side of the right glyph, (rsb_delta - lsb_delta) is the
    // sub-pixel nudge that keeps spacing visually even.
    F32 delta_correction = 0.0f;
    if (left_glyph_info && right_glyph_info)
    {
        // According to FreeType docs, these delta values should only trigger
        // discrete ±1 pixel adjustments when they cross certain thresholds.
        // Substructing delta_diff from delta.x doesn't work as well as treating
        // it as a thresholds
        S32 delta_diff = left_glyph_info->mRsbDelta - right_glyph_info->mLsbDelta;
        if (delta_diff > 32)
            delta_correction = -1.0f;
        else if (delta_diff < -31)
            delta_correction = 1.0f;
    }

    // ft_kerning_unfitted mode always returns 26.6 fixed-point values
    return (F32)(delta.x * (1.f / 64.f)) + delta_correction;
}

bool LLFontFreetype::hasGlyph(llwchar wch) const
{
    llassert(!mIsFallback);
    return(mCharGlyphInfoMap.find(wch) != mCharGlyphInfoMap.end());
}

bool LLFontFreetype::hasFallbackPath(const std::string& path) const
{
    for (const fallback_font_t& pair : mFallbackFonts)
    {
        if (pair.first->getName() == path)
        {
            return true;
        }
    }
    return false;
}

LLFontGlyphInfo* LLFontFreetype::addGlyph(llwchar wch, EFontGlyphType glyph_type) const
{
    if (!mFTFace)
    {
        return nullptr;
    }

    llassert(!mIsFallback);
    llassert(glyph_type < EFontGlyphType::Count);
    //LL_DEBUGS() << "Adding new glyph for " << wch << " to font" << LL_ENDL;

    // Initialize char to glyph map
    FT_UInt glyph_index = FT_Get_Char_Index(mFTFace, wch);
    if (glyph_index == 0)
    {
        // No corresponding glyph in this font: look for a glyph in fallback
        // fonts.
        size_t count = mFallbackFonts.size();
        if (LLStringOps::isEmoji(wch))
        {
            // This is a "genuine" emoji (in the range 0x1f000-0x20000): print
            // it using the emoji font(s) if possible. HB
            for (size_t i = 0; i < count; ++i)
            {
                const fallback_font_t& pair = mFallbackFonts[i];
                if (!pair.second || !pair.second(wch))
                {
                    // If this font does not have a functor, or the character
                    // does not pass the functor, reject it. Note: we keep the
                    // functor test (despite the fact we already tested for
                    // LLStringOps::isEmoji(wch) above), in case we would use
                    // different, more restrictive or partionned functors in
                    // the future with several different emoji fonts. HB
                    continue;
                }
                glyph_index = FT_Get_Char_Index(pair.first->mFTFace, wch);
                if (glyph_index)
                {
                    return addGlyphFromFont(pair.first, wch, glyph_index,
                                            glyph_type);
                }
            }
        }
        // Then try and find a monochrome fallback font that could print this
        // glyph: such fonts do *not* have a functor. We give priority to
        // monochrome fonts for non-genuine emojis so that UI elements which
        // used to render with them before the emojis font introduction (e.g.
        // check marks in menus, or LSL dialogs text and buttons) do render the
        // same way as they always did. HB
        std::vector<size_t> emoji_fonts_idx;
        for (size_t i = 0; i < count; ++i)
        {
            const fallback_font_t& pair = mFallbackFonts[i];
            if (pair.second)
            {
                // If this font got a functor, remember the index for later and
                // try the next fallback font. HB
                emoji_fonts_idx.push_back(i);
                continue;
            }
            glyph_index = FT_Get_Char_Index(pair.first->mFTFace, wch);
            if (glyph_index)
            {
                return addGlyphFromFont(pair.first, wch, glyph_index,
                                        glyph_type);
            }
        }
        // Everything failed so far: this character is not a genuine emoji,
        // neither a special character known from our monochrome fallback
        // fonts: make a last try, using the emoji font(s), but ignoring the
        // functor to render using whatever (colorful) glyph that might be
        // available in such fonts for this character. HB
        for (size_t j = 0, count2 = emoji_fonts_idx.size(); j < count2; ++j)
        {
            const fallback_font_t& pair = mFallbackFonts[emoji_fonts_idx[j]];
            glyph_index = FT_Get_Char_Index(pair.first->mFTFace, wch);
            if (glyph_index)
            {
                return addGlyphFromFont(pair.first, wch, glyph_index,
                                        glyph_type);
            }
        }

        // Nothing above covers this char: ask the OS for a font that does,
        // load it and attach it.
        if (mAttemptedFallbackChars.insert(wch).second)
        {
            LLFontFallbackMatch match = LLWindow::findFallbackFontForChar(wch);
            if (!match.mPath.empty() && !hasFallbackPath(match.mPath))
            {
                LLPointer<LLFontFreetype> fallback = new LLFontFreetype;
                if (fallback->loadFace(match.mPath, mPointSize, mVertDPI, mHorzDPI,
                                       /*weight*/ -1, /*is_fallback*/ true,
                                       match.mFaceIndex, mHinting, mFontFlags))
                {
                    glyph_index = FT_Get_Char_Index(fallback->mFTFace, wch);
                    if (glyph_index)
                    {
                        LL_DEBUGS("Font") << "Lazy OS fallback for U+" << std::hex << (U32)wch << std::dec
                                          << ": " << match.mPath << " (face " << match.mFaceIndex << ")" << LL_ENDL;
                        addFallbackFont(fallback, nullptr);
                        return addGlyphFromFont(fallback, wch, glyph_index, glyph_type);
                    }
                    // Matched font doesn't actually cover wch: discard it.
                }
            }
        }
    }

    auto range_it = mCharGlyphInfoMap.equal_range(wch);
    char_glyph_info_map_t::iterator iter =
        std::find_if(range_it.first, range_it.second,
                     [&glyph_type](const char_glyph_info_map_t::value_type& entry)
                     {
                        return entry.second->mGlyphType == glyph_type;
                     });
    if (iter == range_it.second)
    {
        return addGlyphFromFont(this, wch, glyph_index, glyph_type);
    }
    return nullptr;
}

LLFontGlyphInfo* LLFontFreetype::addGlyphFromFont(const LLFontFreetype *fontp, llwchar wch, U32 glyph_index, EFontGlyphType requested_glyph_type) const
{
    LL_PROFILE_ZONE_SCOPED;
    if (mFTFace == nullptr)
        return nullptr;

    llassert(!mIsFallback);
    fontp->renderGlyph(requested_glyph_type, glyph_index, wch);

    const FT_Pixel_Mode pixel_mode = static_cast<FT_Pixel_Mode>(fontp->mFTFace->glyph->bitmap.pixel_mode);
    bool use_placeholder = false;
    EFontGlyphType bitmap_glyph_type = EFontGlyphType::Unspecified;
    switch (pixel_mode)
    {
        case FT_PIXEL_MODE_MONO:
        case FT_PIXEL_MODE_GRAY:
        case FT_PIXEL_MODE_GRAY2:
        case FT_PIXEL_MODE_GRAY4:
        case FT_PIXEL_MODE_LCD:
        case FT_PIXEL_MODE_LCD_V:
            bitmap_glyph_type = EFontGlyphType::Grayscale;
            break;
        case FT_PIXEL_MODE_BGRA:
            bitmap_glyph_type = EFontGlyphType::Color;
            break;
        default:
            // Some fonts produce pixel modes we don't know how to upload.
            // Show a placeholder.
            LL_WARNS("Font") << "Unsupported FreeType pixel_mode "
                << (S32)fontp->mFTFace->glyph->bitmap.pixel_mode
                << " for char U+" << std::hex << (U32)wch << std::dec
                << "; using placeholder." << LL_ENDL;
            bitmap_glyph_type = EFontGlyphType::Grayscale;
            use_placeholder = true;
            break;
    }
    S32 width = fontp->mFTFace->glyph->bitmap.width;
    S32 height = fontp->mFTFace->glyph->bitmap.rows;

    // LCD/LCD_V bitmaps pack 3 subpixels (R,G,B) per logical pixel along the
    // hinted axis; collapse that axis back down to logical glyph dimensions
    // since we're downsampling to plain grayscale.
    if (pixel_mode == FT_PIXEL_MODE_LCD)
    {
        width /= 3;
    }
    else if (pixel_mode == FT_PIXEL_MODE_LCD_V)
    {
        height /= 3;
    }

    if (use_placeholder && (width <= 0 || height <= 0))
    {
        // No usable size info (common for FT_PIXEL_MODE_NONE); fall back to
        // the font's nominal glyph cell so the placeholder is visible and
        // participates sanely in layout.
        width = llmax((S32)(mFTFace->size->metrics.max_advance >> 6), 1);
        height = llmax((S32)(mFTFace->size->metrics.height >> 6), 1);
    }

    S32 pos_x, pos_y;
    U32 bitmap_num;
    mFontBitmapCachep->nextOpenPos(width, pos_x, pos_y, bitmap_glyph_type, bitmap_num);

    LLFontGlyphInfo* gi = new LLFontGlyphInfo(glyph_index, requested_glyph_type);
    gi->mChar = wch;
    gi->mXBitmapOffset = pos_x;
    gi->mYBitmapOffset = pos_y;
    gi->mBitmapEntry = std::make_pair(bitmap_glyph_type, bitmap_num);
    gi->mWidth = width;
    gi->mHeight = height;
    gi->mXBearing = use_placeholder ? 0 : fontp->mFTFace->glyph->bitmap_left;
    gi->mYBearing = use_placeholder ? height : fontp->mFTFace->glyph->bitmap_top;
    // FreeType fills these when the glyph has been auto-hinted; they describe how
    // much the hinter nudged the left/right side bearings (in 26.6 pixels). Keep
    // them so inter-glyph spacing can be corrected in getXKerning().
    gi->mLsbDelta = use_placeholder ? 0 : (S32)fontp->mFTFace->glyph->lsb_delta;
    gi->mRsbDelta = use_placeholder ? 0 : (S32)fontp->mFTFace->glyph->rsb_delta;
    // Convert these from 26.6 units to float pixels.
    gi->mXAdvanceRaw = use_placeholder ? (F32)(width + 1) : fontp->mFTFace->glyph->advance.x / 64.f;
    gi->mYAdvance = use_placeholder ? 0.f : fontp->mFTFace->glyph->advance.y / 64.f;

    if (mWeight > 0 && wch >= '0' && wch <= '9')
    {
        // Digits are supposed to be preloaded, and buffers
        // refresh when new chars get added (mGeneration),
        // so this lazy load should not cause any issues.
        mMaxDigitWidth = llmax(mMaxDigitWidth, gi->mXAdvanceRaw);
    }

    insertGlyphInfo(wch, gi);

    if (requested_glyph_type != bitmap_glyph_type)
    {
        LLFontGlyphInfo* gi_temp = new LLFontGlyphInfo(*gi);
        gi_temp->mGlyphType = bitmap_glyph_type;
        insertGlyphInfo(wch, gi_temp);
    }

    if (use_placeholder)
    {
        // Draw a simple hollow box ("tofu") as the missing-glyph indicator:
        // full coverage on the border, none in the interior.
        // Might be better to use a .nodef glyph, but it isn't guaranteed
        // to have the suported pixel mode.
        std::vector<U8> box_data(width * height, 0);
        for (S32 x = 0; x < width; ++x)
        {
            box_data[x] = 255;                              // top row
            box_data[(height - 1) * width + x] = 255;        // bottom row
        }
        for (S32 y = 0; y < height; ++y)
        {
            box_data[y * width] = 255;                       // left column
            box_data[y * width + (width - 1)] = 255;         // right column
        }

        setSubImageLuminanceAlpha(pos_x, pos_y, bitmap_num, width, height, box_data.data(), width);
    }
    else if (pixel_mode == FT_PIXEL_MODE_MONO
        || pixel_mode == FT_PIXEL_MODE_GRAY
        || pixel_mode == FT_PIXEL_MODE_GRAY2
        || pixel_mode == FT_PIXEL_MODE_GRAY4)
    {
        U8 *buffer_data = fontp->mFTFace->glyph->bitmap.buffer;
        S32 buffer_row_stride = fontp->mFTFace->glyph->bitmap.pitch;
        U8 *tmp_graydata = nullptr;

        if (pixel_mode == FT_PIXEL_MODE_MONO
            || pixel_mode == FT_PIXEL_MODE_GRAY2
            || pixel_mode == FT_PIXEL_MODE_GRAY4)
        {
            // need to expand packed N-bit bitmap to 8-bit graymap.
            if (buffer_row_stride < 0 && height > 0)
            {
                buffer_data -= (height - 1) * buffer_row_stride;
            }
            S32 bits_per_pixel = (pixel_mode == FT_PIXEL_MODE_MONO) ? 1
                : (pixel_mode == FT_PIXEL_MODE_GRAY2) ? 2
                : 4;
            S32 pixels_per_byte = 8 / bits_per_pixel;
            U32 max_val = (1u << bits_per_pixel) - 1;
            tmp_graydata = new U8[width * height];
            S32 xpos, ypos;
            for (ypos = 0; ypos < height; ++ypos)
            {
                S32 bm_row_offset = buffer_row_stride * ypos;
                for (xpos = 0; xpos < width; ++xpos)
                {
                    S32 bm_col_offsetbyte = xpos / pixels_per_byte;
                    U32 shift_from_msb = (pixels_per_byte - 1 - (xpos % pixels_per_byte)) * bits_per_pixel;
                    U32 val = (buffer_data[bm_row_offset + bm_col_offsetbyte] >> shift_from_msb) & max_val;
                    tmp_graydata[width * ypos + xpos] =
                        (U8)((val * 255) / max_val);
                }
            }
            // use newly-built graymap.
            buffer_data = tmp_graydata;
            buffer_row_stride = width;
        }

        setSubImageLuminanceAlpha(pos_x,
                                    pos_y,
                                    bitmap_num,
                                    width,
                                    height,
                                    buffer_data,
                                    buffer_row_stride);

        if (tmp_graydata)
            delete[] tmp_graydata;
    }
    else if (pixel_mode == FT_PIXEL_MODE_LCD
             || pixel_mode == FT_PIXEL_MODE_LCD_V)
    {
        // Downsample RGB subpixel triplets to plain 8-bit grayscale luma.
        const U8* src = fontp->mFTFace->glyph->bitmap.buffer;
        S32 src_pitch = fontp->mFTFace->glyph->bitmap.pitch;
        if (src_pitch < 0 && fontp->mFTFace->glyph->bitmap.rows > 0)
        {
            src -= (static_cast<S32>(fontp->mFTFace->glyph->bitmap.rows) - 1) * src_pitch;
        }
        U8* tmp_graydata = new U8[width * height];

        for (S32 ypos = 0; ypos < height; ++ypos)
        {
            for (S32 xpos = 0; xpos < width; ++xpos)
            {
                const U8* px = (pixel_mode == FT_PIXEL_MODE_LCD)
                    ? (src + ypos * src_pitch + xpos * 3)
                    : (src + (ypos * 3) * src_pitch + xpos);
                U32 r, g, b;
                if (pixel_mode == FT_PIXEL_MODE_LCD)
                {
                    r = px[0]; g = px[1]; b = px[2];
                }
                else // LCD_V: subpixels stacked vertically, one row apart
                {
                    r = px[0 * src_pitch];
                    g = px[1 * src_pitch];
                    b = px[2 * src_pitch];
                }
                tmp_graydata[ypos * width + xpos] = (U8)((r + g + b) / 3);
            }
        }

        setSubImageLuminanceAlpha(pos_x, pos_y, bitmap_num, width, height, tmp_graydata, width);
        delete[] tmp_graydata;
    }
    else if (pixel_mode == FT_PIXEL_MODE_BGRA)
    {
        setSubImageBGRA(pos_x,
                        pos_y,
                        bitmap_num,
                        fontp->mFTFace->glyph->bitmap.width,
                        fontp->mFTFace->glyph->bitmap.rows,
                        fontp->mFTFace->glyph->bitmap.buffer,
                        llabs(fontp->mFTFace->glyph->bitmap.pitch));
    } else {
        llassert(false);
    }

    LLImageGL *image_gl = mFontBitmapCachep->getImageGL(bitmap_glyph_type, bitmap_num);
    LLImageRaw *image_raw = mFontBitmapCachep->getImageRaw(bitmap_glyph_type, bitmap_num);
    if (image_gl && image_raw)
    {
        image_gl->setSubImage(image_raw, 0, 0, image_gl->getWidth(), image_gl->getHeight());
    }
    else
    {
        llassert(false); //images were just inserted by nextOpenPos, they shouldn't be missing
    }

    return gi;
}

LLFontGlyphInfo* LLFontFreetype::getGlyphInfo(llwchar wch, EFontGlyphType glyph_type) const
{
    std::pair<char_glyph_info_map_t::iterator, char_glyph_info_map_t::iterator> range_it = mCharGlyphInfoMap.equal_range(wch);

    char_glyph_info_map_t::iterator iter = (EFontGlyphType::Unspecified != glyph_type)
        ? std::find_if(range_it.first, range_it.second, [&glyph_type](const char_glyph_info_map_t::value_type& entry) { return entry.second->mGlyphType == glyph_type; })
        : range_it.first;
    if (iter != range_it.second)
    {
        return iter->second;
    }
    else
    {
        // this glyph doesn't yet exist, so render it and return the result
        return addGlyph(wch, (EFontGlyphType::Unspecified != glyph_type) ? glyph_type : EFontGlyphType::Grayscale);
    }
}

void LLFontFreetype::insertGlyphInfo(llwchar wch, LLFontGlyphInfo* gi) const
{
    llassert(gi->mGlyphType < EFontGlyphType::Count);
    std::pair<char_glyph_info_map_t::iterator, char_glyph_info_map_t::iterator> range_it = mCharGlyphInfoMap.equal_range(wch);

    char_glyph_info_map_t::iterator iter =
        std::find_if(range_it.first, range_it.second, [&gi](const char_glyph_info_map_t::value_type& entry) { return entry.second->mGlyphType == gi->mGlyphType; });
    if (iter != range_it.second)
    {
        delete iter->second;
        iter->second = gi;
    }
    else
    {
        mCharGlyphInfoMap.insert(std::make_pair(wch, gi));
    }
}

void LLFontFreetype::renderGlyph(EFontGlyphType bitmap_type, U32 glyph_index, llwchar wch) const
{
    if (mFTFace == nullptr)
        return;

    FT_Int32 load_flags = (FT_Int32)mHinting;
    if (EFontGlyphType::Color == bitmap_type)
    {
        // We may not actually get a color render so our caller should always examine mFTFace->glyph->bitmap.pixel_mode
        load_flags |= FT_LOAD_COLOR;
    }

    FT_Error error = FT_Load_Glyph(mFTFace, glyph_index, load_flags);
    if (FT_Err_Ok != error)
    {
        if (error == FT_Err_Out_Of_Memory)
        {
            LLError::LLUserWarningMsg::showOutOfMemory();
            LL_ERRS() << "Out of memory loading glyph for character " << llformat("U+%xu", U32(wch)) << LL_ENDL;
        }

        std::string message = llformat(
            "Error %d (%s) loading wchar %u glyph %u/%u: bitmap_type=%u, load_flags=%d",
            error, FT_Error_String(error), wch, glyph_index, mFTFace->num_glyphs, bitmap_type, load_flags);
        LL_WARNS_ONCE() << message << LL_ENDL;
        error = FT_Load_Glyph(mFTFace, glyph_index, load_flags ^ FT_LOAD_COLOR);
        if (FT_Err_Invalid_Outline == error
            || FT_Err_Invalid_Composite == error
            || (FT_Err_Ok != error && LLStringOps::isEmoji(wch)))
        {
            // value~0 always corresponds to the 'missing glyph'
            error = FT_Load_Glyph(mFTFace, 0, FT_LOAD_FORCE_AUTOHINT);
            if (FT_Err_Ok != error)
            {
                LL_ERRS() << "Loading fallback for char '" << (U32)wch << "', glyph " << glyph_index << " failed with error : " << (S32)error << LL_ENDL;
            }
        }
        llassert_always_msg(FT_Err_Ok == error, message.c_str());
    }

    // TODO: Make this more sturdy, make asserts/ll_errs conditional
    // to non-critical characters.
    // Temporarily leaving them for data gathering, but unicode chars
    // like emojis should not cause the app to crash and should either
    // fallback to some predetermined bitmap or simply return.

    // Verify glyph slot is valid
    if (!mFTFace->glyph)
    {
        LL_ERRS() << "FT_Load_Glyph succeeded but glyph slot is null for wchar " << llformat("U+%xu", U32(wch)) << LL_ENDL;
        return;
    }

    // Check if bitmap buffer is already allocated
    // It can potentially be preallocated for:
    // 1. SVG/color glyphs rendered by FreeType's SVG_RendererHooks
    // 2. Embedded bitmap fonts
    // 3. Some Color emoji that use FT_LOAD_COLOR
    if (!mFTFace->glyph->bitmap.buffer)
    {
        error = FT_Render_Glyph(mFTFace->glyph, gFontRenderMode);
        if (error != FT_Err_Ok)
        {
            std::string render_message = llformat(
                "Error %d (%s) rendering wchar %u glyph %u: format=%lu, pixel_mode=%d, render_mode=%d",
                error, FT_Error_String(error), wch, glyph_index,
                (unsigned long)mFTFace->glyph->format, mFTFace->glyph->bitmap.pixel_mode, gFontRenderMode);

            // Try with FT_RENDER_MODE_NORMAL as fallback
            if (gFontRenderMode != FT_RENDER_MODE_NORMAL)
            {
                LL_WARNS_ONCE() << render_message << LL_ENDL;
                error = FT_Render_Glyph(mFTFace->glyph, FT_RENDER_MODE_NORMAL);
                if (error != FT_Err_Ok)
                {
                    LL_ERRS() << "Fallback to FT_RENDER_MODE_NORMAL failed. " << render_message << LL_ENDL;
                }
            }
            else
            {
                LL_ERRS() << render_message << LL_ENDL;
            }
        }
    }

    mRenderGlyphCount++;
}

void LLFontFreetype::reset(F32 vert_dpi, F32 horz_dpi)
{
    resetBitmapCache();
    loadFace(mName, mPointSize, vert_dpi ,horz_dpi, mWeight, mIsFallback, mFaceIndex, mHinting, mFontFlags);
    if (!mIsFallback)
    {
        // This is the head of the list - need to rebuild ourself and all fallbacks.
        if (mFallbackFonts.empty())
        {
            LL_WARNS() << "LLFontGL::reset(), no fallback fonts present" << LL_ENDL;
        }
        else
        {
            for (fallback_font_vector_t::iterator it = mFallbackFonts.begin(); it != mFallbackFonts.end(); ++it)
            {
                it->first->reset(vert_dpi, horz_dpi);
            }
        }
    }
}

void LLFontFreetype::resetBitmapCache()
{
    for (char_glyph_info_map_t::iterator it = mCharGlyphInfoMap.begin(), end_it = mCharGlyphInfoMap.end();
        it != end_it;
        ++it)
    {
        delete it->second;
    }
    mCharGlyphInfoMap.clear();
    mFontBitmapCachep->reset();
    mMaxDigitWidth = 0.0f;

    // Adding default glyph is skipped for fallback fonts here as well as in loadFace().
    // This if was added as fix for EXT-4971.
    if(!mIsFallback)
    {
        // Add the empty glyph
        addGlyphFromFont(this, 0, 0, EFontGlyphType::Grayscale);
    }
}

void LLFontFreetype::destroyGL()
{
    mFontBitmapCachep->destroyGL();
}

const std::string &LLFontFreetype::getName() const
{
    return mName;
}

static void dumpFontBitmap(const LLImageRaw* image_raw, const std::string& file_name)
{
    LLPointer<LLImagePNG> tmpImage = new LLImagePNG();
    if ( (tmpImage->encode(image_raw, 0.0f)) && (tmpImage->save(gDirUtilp->getExpandedFilename(LL_PATH_LOGS, file_name))) )
    {
        LL_INFOS("Font") << "Successfully saved " << file_name << LL_ENDL;
    }
    else
    {
        LL_WARNS("Font") << "Failed to save " << file_name << LL_ENDL;
    }
}

void LLFontFreetype::dumpFontBitmaps() const
{
    // Dump all the regular bitmaps (if any)
    for (int idx = 0, cnt = mFontBitmapCachep->getNumBitmaps(EFontGlyphType::Grayscale); idx < cnt; idx++)
    {
        dumpFontBitmap(mFontBitmapCachep->getImageRaw(EFontGlyphType::Grayscale, idx), llformat("%s_%d_%d_%d.png", mFTFace->family_name, (int)(mPointSize * 10), mStyle, idx));
    }

    // Dump all the color bitmaps (if any)
    for (int idx = 0, cnt = mFontBitmapCachep->getNumBitmaps(EFontGlyphType::Color); idx < cnt; idx++)
    {
        dumpFontBitmap(mFontBitmapCachep->getImageRaw(EFontGlyphType::Color, idx), llformat("%s_%d_%d_%d_clr.png", mFTFace->family_name, (int)(mPointSize * 10), mStyle, idx));
    }
}

const LLFontBitmapCache* LLFontFreetype::getFontBitmapCache() const
{
    return mFontBitmapCachep;
}

void LLFontFreetype::setStyle(U8 style)
{
    mStyle = style;
}

U8 LLFontFreetype::getStyle() const
{
    return mStyle;
}

bool LLFontFreetype::setSubImageBGRA(U32 x, U32 y, U32 bitmap_num, U16 width, U16 height, const U8* data, U32 stride) const
{
    LLImageRaw* image_raw = mFontBitmapCachep->getImageRaw(EFontGlyphType::Color, bitmap_num);
    llassert(!mIsFallback);
    if (!image_raw)
    {
        llassert(false);
        return false;
    }
    llassert(image_raw->getComponents() == 4);

    // NOTE: inspired by LLImageRaw::setSubImage()
    U32* image_data = (U32*)image_raw->getData();
    if (!image_data)
    {
        return false;
    }

    for (U32 idxRow = 0; idxRow < height; idxRow++)
    {
        const U32 nSrcRow = height - 1 - idxRow;
        const U32 nSrcOffset = nSrcRow * width * image_raw->getComponents();
        const U32 nDstOffset = (y + idxRow) * image_raw->getWidth() + x;

        for (U32 idxCol = 0; idxCol < width; idxCol++)
        {
            U32 nTemp = nSrcOffset + idxCol * 4;
            image_data[nDstOffset + idxCol] = data[nTemp + 3] << 24 | data[nTemp] << 16 | data[nTemp + 1] << 8 | data[nTemp + 2];
        }
    }

    return true;
}

void LLFontFreetype::setSubImageLuminanceAlpha(U32 x, U32 y, U32 bitmap_num, U32 width, U32 height, U8 *data, S32 stride) const
{
    LLImageRaw *image_raw = mFontBitmapCachep->getImageRaw(EFontGlyphType::Grayscale, bitmap_num);

    llassert(!mIsFallback);
    if (!image_raw)
    {
        llassert(false);
        return;
    }

    LLImageDataLock lock(image_raw);

    llassert(image_raw->getComponents() == 2);

    U8 *target = image_raw->getData();
    llassert(target);

    if (!data || !target)
    {
        return;
    }

    if (0 == stride)
        stride = width;

    U32 i, j;
    U32 to_offset;
    U32 from_offset;
    U32 target_width = image_raw->getWidth();
    for (i = 0; i < height; i++)
    {
        to_offset = (y + i)*target_width + x;
        from_offset = (height - 1 - i)*stride;
        for (j = 0; j < width; j++)
        {
            *(target + to_offset*2 + 1) = *(data + from_offset);
            to_offset++;
            from_offset++;
        }
    }
}

bool LLFontFreetype::setVariationAxis(const std::string& axis_tag, F32 value)
{
    if (!mFTFace)
        return false;

    // Check if this is a variable font
    FT_MM_Var* master = nullptr;
    if (FT_Get_MM_Var(mFTFace, &master) != 0)
    {
        // Not a variable font - this is not an error, just silently skip
        return false;
    }

    // Find the axis by tag (e.g., "wght" for weight)
    FT_UInt axis_index = 0;
    bool found = false;
    for (FT_UInt i = 0; i < master->num_axis; i++)
    {
        // Compare the 4-byte tag
        if (master->axis[i].tag == FT_MAKE_TAG(axis_tag[0], axis_tag[1], axis_tag[2], axis_tag[3]))
        {
            axis_index = i;
            found = true;

            // Clamp value to valid range for this axis
            F32 min_val = master->axis[i].minimum / 65536.0f;
            F32 max_val = master->axis[i].maximum / 65536.0f;
            value = llclamp(value, min_val, max_val);

            break;
        }
    }

    if (!found)
    {
        FT_Done_MM_Var(gFTLibrary, master);
        LL_WARNS_ONCE("Font") << "Axis '" << axis_tag << "' not found in font: " << mName << LL_ENDL;
        return false;
    }

    FT_UInt num_coords = master->num_axis;
    FT_Fixed* coords = new FT_Fixed[num_coords];

    // Get current coordinates
    FT_Get_Var_Design_Coordinates(mFTFace, num_coords, coords);

    // Update the specific axis
    coords[axis_index] = (FT_Fixed)(value * 65536.0f);

    // Set all coordinates
    int error = FT_Set_Var_Design_Coordinates(mFTFace, num_coords, coords);

    delete[] coords;
    FT_Done_MM_Var(gFTLibrary, master);

    if (error != 0)
    {
        LL_WARNS() << "Failed to set variation coordinates for " << axis_tag
            << " = " << value << " in font: " << mName << LL_ENDL;
        return false;
    }

    LL_DEBUGS("Font") << "Set " << axis_tag << " = " << value
        << " for font: " << mName << LL_ENDL;
    return true;
}


namespace ll
{
    namespace fonts
    {
        class LoadedFont
        {
            public:
            LoadedFont( std::string aName , std::string const &aAddress, std::size_t aSize )
            : mAddress( aAddress )
            {
                mName = aName;
                mSize = aSize;
                mRefs = 1;
            }
            std::string mName;
            std::string mAddress;
            std::size_t mSize;
            U32  mRefs;
        };
    }
}

U8 const* LLFontManager::loadFont( std::string const &aFilename, long &a_Size)
{
    try
    {
        a_Size = 0;
        std::map< std::string, std::shared_ptr<ll::fonts::LoadedFont> >::iterator itr = m_LoadedFonts.find(aFilename);
        if (itr != m_LoadedFonts.end())
        {
            ++itr->second->mRefs;
            // A possible overflow cannot happen here, as it is asserted that the size is less than std::numeric_limits<long>::max() a few lines below.
            a_Size = static_cast<long>(itr->second->mSize);
            return reinterpret_cast<U8 const*>(itr->second->mAddress.c_str());
        }

        auto strContent = LLFile::getContents(aFilename);

        if (strContent.empty())
            return nullptr;

        // For fontconfig a type of long is required, std::string::size() returns size_t. I think it is safe to limit this to 2GiB and not support fonts that huge (can that even be a thing?)
        llassert_always(strContent.size() < std::numeric_limits<long>::max());

        a_Size = static_cast<long>(strContent.size());

        auto pCache = std::make_shared<ll::fonts::LoadedFont>(aFilename, strContent, a_Size);
        itr = m_LoadedFonts.insert(std::make_pair(aFilename, pCache)).first;

        return reinterpret_cast<U8 const*>(itr->second->mAddress.c_str());
    }
    catch (const std::bad_alloc&)
    {
        LLError::LLUserWarningMsg::showOutOfMemory();
        LL_ERRS() << "Failed to load font. Out of memory." << LL_ENDL;
    }
    return nullptr;
}

void LLFontManager::unloadAllFonts()
{
    m_LoadedFonts.clear();
}
