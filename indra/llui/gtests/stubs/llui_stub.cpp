/**
 * @file llui_stub.cpp
 * @brief Unit-test stubs of llui.cpp's LLInitParam specializations for colors and fonts.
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

#include "llui_stub.h"

#include "llui.h" // declares the specializations

#define LL_UI_STUB(function) LL_UNIT_STUB("llui", function)

namespace LLInitParam
{
    ParamValue<LLUIColor>::ParamValue(const LLUIColor& color) : super_t(color) {}
    void ParamValue<LLUIColor>::updateValueFromBlock() { LL_UI_STUB("ParamValue<LLUIColor>::updateValueFromBlock()"); }
    void ParamValue<LLUIColor>::updateBlockFromValue(bool) { LL_UI_STUB("ParamValue<LLUIColor>::updateBlockFromValue()"); }
    bool ParamCompare<LLUIColor, false>::equals(const LLUIColor&, const LLUIColor&)
    {
        LL_UI_STUB("ParamCompare<LLUIColor>::equals()");
        return false;
    }

    ParamValue<const LLFontGL*>::ParamValue(const LLFontGL* fontp) : super_t(fontp) {}
    void ParamValue<const LLFontGL*>::updateValueFromBlock() { LL_UI_STUB("ParamValue<const LLFontGL*>::updateValueFromBlock()"); }
    void ParamValue<const LLFontGL*>::updateBlockFromValue(bool) { LL_UI_STUB("ParamValue<const LLFontGL*>::updateBlockFromValue()"); }
    bool ParamCompare<const LLFontGL*, false>::equals(const LLFontGL*, const LLFontGL*)
    {
        LL_UI_STUB("ParamCompare<const LLFontGL*>::equals()");
        return false;
    }

    void TypeValues<LLFontGL::ShadowType>::declareValues() { LL_UI_STUB("TypeValues<LLFontGL::ShadowType>::declareValues()"); }
}
