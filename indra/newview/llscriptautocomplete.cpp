/**
 * @file llscriptautocomplete.cpp
 * @brief Code completion popup for the script editor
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

#include "llviewerprecompiledheaders.h"

#include "llscriptautocomplete.h"

#include "llfloaterreg.h"
#include "llfocusmgr.h"
#include "llscrolllistctrl.h"
#include "llscrolllistitem.h"
#include "lltextbox.h"
#include "lluictrl.h"
#include "lluicolortable.h"
#include "llviewercontrol.h"
#include <algorithm>

constexpr char SCRIPT_AUTOCOMPLETE_FLOATER[] = "script_autocomplete";
constexpr char SCRIPT_PARAM_HINT_FLOATER[] = "script_param_hint";

//
// LLScriptAutocompleteHelper
//

bool LLScriptAutocompleteHelper::isActive(const LLUICtrl* ctrl) const
{
    return ctrl && mHostHandle.get() == ctrl;
}

void LLScriptAutocompleteHelper::showHelper(LLUICtrl* host_ctrl, S32 local_x, S32 local_y, S32 local_flip_y,
                                      const script_completion_items_t& items, size_t total, commit_callback_t commit_cb)
{
    if (!host_ctrl)
    {
        return;
    }

    if (mHelperHandle.isDead())
    {
        LLFloater* helper_floater = LLFloaterReg::getInstance(SCRIPT_AUTOCOMPLETE_FLOATER);
        if (!helper_floater)
        {
            LL_WARNS("ScriptAutocomplete") << "Cannot create script autocomplete floater." << LL_ENDL;
            return;
        }
        mHelperHandle = helper_floater->getHandle();
        mHelperCommitConn = helper_floater->setCommitCallback(
            [this](LLUICtrl*, const LLSD& param) { onCommitItem(param.asInteger()); });
    }

    S32 floater_x = 0, floater_y = 0, flip_x = 0, flip_y = 0;
    if (!host_ctrl->localPointToOtherView(local_x, local_y, &floater_x, &floater_y, gFloaterView) ||
        !host_ctrl->localPointToOtherView(local_x, local_flip_y, &flip_x, &flip_y, gFloaterView))
    {
        LL_WARNS("ScriptAutocomplete") << "Cannot show script autocomplete for non-floater controls." << LL_ENDL;
        return;
    }

    setHostCtrl(host_ctrl);
    mItems = items;
    mTotal = total;
    mCommitCb = commit_cb;

    LLFloater* helper_floater = mHelperHandle.get();
    LLRect rect = helper_floater->getRect();
    S32 top = floater_y;
    if (top - rect.getHeight() < 0)
    {
        // Not enough room below the line: put the list above it
        top = flip_y + rect.getHeight();
    }
    rect.setLeftTopAndSize(floater_x, top, rect.getWidth(), rect.getHeight());
    helper_floater->setRect(rect);

    if (helper_floater->isShown())
    {
        helper_floater->onOpen(LLSD());
    }
    else
    {
        helper_floater->openFloater(LLSD());
    }
}

void LLScriptAutocompleteHelper::hideHelper(const LLUICtrl* ctrl)
{
    if (ctrl && !isActive(ctrl))
    {
        return;
    }

    setHostCtrl(nullptr);
}

bool LLScriptAutocompleteHelper::handleKey(const LLUICtrl* ctrl, KEY key, MASK mask)
{
    if (mHelperHandle.isDead() || !isActive(ctrl))
    {
        return false;
    }

    return mHelperHandle.get()->handleKey(key, mask, true);
}

void LLScriptAutocompleteHelper::onCommitItem(S32 index)
{
    if (!mHostHandle.isDead() && mCommitCb && index >= 0 && index < (S32)mItems.size())
    {
        // Copy: the callback can re-open the helper and replace mItems
        const LLScriptCompletionItem item = mItems[index];
        commit_callback_t cb = mCommitCb;
        hideHelper(getHostCtrl());
        cb(item);
        return;
    }

    hideHelper(getHostCtrl());
}

void LLScriptAutocompleteHelper::setHostCtrl(LLUICtrl* host_ctrl)
{
    const LLUICtrl* cur_host_ctrl = mHostHandle.get();
    if (cur_host_ctrl == host_ctrl)
    {
        return;
    }

    mHostCtrlFocusLostConn.disconnect();
    mHostHandle.markDead();
    mCommitCb = {};
    mItems.clear();
    mTotal = 0;

    if (!host_ctrl && !mHelperHandle.isDead())
    {
        mHelperHandle.get()->closeFloater();
    }

    if (host_ctrl)
    {
        mHostHandle = host_ctrl->getHandle();
        mHostCtrlFocusLostConn = host_ctrl->setFocusLostCallback(
            [this](LLFocusableElement*)
            {
                // The scroll list takes focus when clicked: give it back to the editor
                LLFloater* helper_floater = mHelperHandle.get();
                if (helper_floater && gFocusMgr.childHasKeyboardFocus(helper_floater))
                {
                    if (LLUICtrl* host = getHostCtrl())
                    {
                        host->setFocus(true);
                    }
                    return;
                }

                hideHelper(getHostCtrl());
            });
    }
}

void LLScriptAutocompleteHelper::addRecent(const std::string& name)
{
    constexpr size_t MAX_RECENT = 30;
    mRecent.erase(std::remove(mRecent.begin(), mRecent.end(), name), mRecent.end());
    mRecent.insert(mRecent.begin(), name);
    if (mRecent.size() > MAX_RECENT)
    {
        mRecent.resize(MAX_RECENT);
    }
}

S32 LLScriptAutocompleteHelper::getRecentRank(const std::string& name) const
{
    auto it = std::find(mRecent.begin(), mRecent.end(), name);
    return (it == mRecent.end()) ? -1 : (S32)(it - mRecent.begin());
}

bool LLScriptAutocompleteHelper::isParamHintActive(const LLUICtrl* ctrl) const
{
    return ctrl && mHintHostHandle.get() == ctrl;
}

void LLScriptAutocompleteHelper::showParamHint(LLUICtrl* host_ctrl, S32 local_x, S32 local_y, S32 local_flip_y,
                                         const std::string& signature, S32 param_index)
{
    if (!host_ctrl)
    {
        return;
    }

    // Split "void llSetText(string text, vector color, float alpha)" into prefix, parameters and suffix
    const size_t open = signature.find('(');
    const size_t close = signature.rfind(')');
    if (open == std::string::npos || close == std::string::npos || close < open)
    {
        hideParamHint(host_ctrl);
        return;
    }
    const std::string prefix = signature.substr(0, open + 1);
    const std::string suffix = signature.substr(close);
    std::vector<std::string> params;
    const std::string args = signature.substr(open + 1, close - open - 1);
    size_t pos = 0;
    while (pos < args.size())
    {
        size_t comma = args.find(',', pos);
        if (comma == std::string::npos)
        {
            comma = args.size();
        }
        std::string param = args.substr(pos, comma - pos);
        LLStringUtil::trim(param);
        params.push_back(param);
        pos = comma + 1;
    }

    if (mHintHandle.isDead())
    {
        LLFloater* hint_floater = LLFloaterReg::getInstance(SCRIPT_PARAM_HINT_FLOATER);
        if (!hint_floater)
        {
            LL_WARNS("ScriptAutocomplete") << "Cannot create script parameter hint floater." << LL_ENDL;
            return;
        }
        mHintHandle = hint_floater->getHandle();
    }

    S32 floater_x = 0, floater_y = 0, flip_x = 0, flip_y = 0;
    if (!host_ctrl->localPointToOtherView(local_x, local_y, &floater_x, &floater_y, gFloaterView) ||
        !host_ctrl->localPointToOtherView(local_x, local_flip_y, &flip_x, &flip_y, gFloaterView))
    {
        return;
    }

    setHintHostCtrl(host_ctrl);

    LLFloaterScriptParamHint* hint_floater = static_cast<LLFloaterScriptParamHint*>(mHintHandle.get());
    hint_floater->setHint(prefix, params, suffix, param_index);

    LLRect rect = hint_floater->getRect();
    S32 top = floater_y + rect.getHeight();
    if (top > gFloaterView->getRect().getHeight())
    {
        // No room above the line: put the hint below it
        top = flip_y;
    }
    rect.setLeftTopAndSize(floater_x, top, rect.getWidth(), rect.getHeight());
    hint_floater->setRect(rect);

    if (!hint_floater->isShown())
    {
        hint_floater->openFloater(LLSD());
    }
    gFloaterView->adjustToFitScreen(hint_floater, false);
}

void LLScriptAutocompleteHelper::hideParamHint(const LLUICtrl* ctrl)
{
    if (ctrl && !isParamHintActive(ctrl))
    {
        return;
    }

    setHintHostCtrl(nullptr);
}

void LLScriptAutocompleteHelper::setHintHostCtrl(LLUICtrl* host_ctrl)
{
    if (mHintHostHandle.get() == host_ctrl)
    {
        return;
    }

    mHintFocusLostConn.disconnect();
    mHintHostHandle.markDead();

    if (!host_ctrl && !mHintHandle.isDead())
    {
        mHintHandle.get()->closeFloater();
    }

    if (host_ctrl)
    {
        mHintHostHandle = host_ctrl->getHandle();
        mHintFocusLostConn = host_ctrl->setFocusLostCallback(
            [this](LLFocusableElement*)
            {
                // Clicking the suggestion list briefly takes focus: keep the hint then
                LLFloater* helper_floater = mHelperHandle.get();
                if (helper_floater && gFocusMgr.childHasKeyboardFocus(helper_floater))
                {
                    return;
                }
                hideParamHint(mHintHostHandle.get());
            });
    }
}

//
// LLFloaterScriptParamHint
//

LLFloaterScriptParamHint::LLFloaterScriptParamHint(const LLSD& key)
:   LLFloater(key),
    mText(nullptr)
{
    setFocusStealsFrontmost(false);
    setAutoFocus(false);
}

bool LLFloaterScriptParamHint::postBuild()
{
    mText = getChild<LLTextBox>("hint_text");
    return LLFloater::postBuild();
}

void LLFloaterScriptParamHint::setHint(const std::string& prefix, const std::vector<std::string>& params,
                                       const std::string& suffix, S32 highlight_index)
{
    const LLFontGL* font = LLFontGL::getFontSansSerifSmall();
    const LLFontGL* bold_font = LLFontGL::getFontSansSerifSmallBold();

    LLStyle::Params normal_style;
    normal_style.font = font;
    normal_style.color = LLUIColorTable::instance().getColor("ToolTipTextColor");

    LLStyle::Params highlight_style;
    highlight_style.font = bold_font;
    highlight_style.color = LLUIColorTable::instance().getColor("EmphasisColor");

    mText->setText(LLStringUtil::null);
    mText->appendText(prefix, false, normal_style);
    S32 width = font->getWidth(prefix) + font->getWidth(suffix);
    for (size_t i = 0; i < params.size(); ++i)
    {
        if (i > 0)
        {
            mText->appendText(", ", false, normal_style);
            width += font->getWidth(std::string(", "));
        }
        const bool highlight = ((S32)i == highlight_index);
        mText->appendText(params[i], false, highlight ? highlight_style : normal_style);
        width += (highlight ? bold_font : font)->getWidth(params[i]);
    }
    mText->appendText(suffix, false, normal_style);

    // Fit the floater to the text
    constexpr S32 PADDING = 16;
    constexpr S32 MAX_WIDTH = 900;
    LLRect rect = getRect();
    rect.setLeftTopAndSize(rect.mLeft, rect.mTop, llmin(width + PADDING, MAX_WIDTH), rect.getHeight());
    setRect(rect);
}

//
// LLFloaterScriptAutocomplete
//

LLFloaterScriptAutocomplete::LLFloaterScriptAutocomplete(const LLSD& key)
:   LLFloater(key),
    mList(nullptr),
    mDescription(nullptr)
{
    setFocusStealsFrontmost(false);
    setBackgroundVisible(false);
    setAutoFocus(false);
}

bool LLFloaterScriptAutocomplete::postBuild()
{
    mList = getChild<LLScrollListCtrl>("completion_list");
    mDescription = getChild<LLTextBox>("description");
    mList->setCommitOnKeyboardMovement(false);
    mList->setCommitCallback([this](LLUICtrl*, const LLSD&) { commitSelected(); });

    return LLFloater::postBuild();
}

void LLFloaterScriptAutocomplete::onOpen(const LLSD& key)
{
    LLScriptAutocompleteHelper& helper = LLScriptAutocompleteHelper::instance();
    mList->clearRows();

    const script_completion_items_t& items = helper.items();
    for (size_t i = 0; i < items.size(); ++i)
    {
        const LLScriptCompletionItem& item = items[i];

        std::string kind_string;
        switch (item.mKind)
        {
            case LLScriptCompletionItem::KIND_FUNCTION:      kind_string = getString("kind_function"); break;
            case LLScriptCompletionItem::KIND_EVENT:         kind_string = getString("kind_event"); break;
            case LLScriptCompletionItem::KIND_CONSTANT:      kind_string = getString("kind_constant"); break;
            case LLScriptCompletionItem::KIND_TYPE:          kind_string = getString("kind_type"); break;
            case LLScriptCompletionItem::KIND_USER_FUNCTION: kind_string = getString("kind_user_function"); break;
            case LLScriptCompletionItem::KIND_VARIABLE:      kind_string = getString("kind_variable"); break;
            case LLScriptCompletionItem::KIND_KEYWORD:
            default:                                         kind_string = getString("kind_keyword"); break;
        }

        LLSD element;
        element["value"] = (S32)i;
        element["columns"][0]["column"] = "kind";
        element["columns"][0]["value"] = kind_string;
        element["columns"][1]["column"] = "name";
        element["columns"][1]["value"] = item.mName;
        element["columns"][2]["column"] = "detail";
        element["columns"][2]["value"] = item.mDetail;
        mList->addElement(element);
    }

    if (helper.total() > items.size())
    {
        LLStringUtil::format_map_t args;
        args["[COUNT]"] = llformat("%d", (S32)items.size());
        args["[TOTAL]"] = llformat("%d", (S32)helper.total());

        LLSD element;
        element["enabled"] = false;
        element["value"] = -1;
        element["columns"][0]["column"] = "kind";
        element["columns"][0]["value"] = LLStringUtil::null;
        element["columns"][1]["column"] = "name";
        element["columns"][1]["value"] = getString("showing_count", args);
        element["columns"][2]["column"] = "detail";
        element["columns"][2]["value"] = LLStringUtil::null;
        mList->addElement(element);
    }

    mList->selectFirstItem();
    mList->scrollToShowSelected();
    updateDescription();
    gFloaterView->adjustToFitScreen(this, false);
}

void LLFloaterScriptAutocomplete::updateDescription()
{
    std::string description;
    if (LLScrollListItem* item = mList->getFirstSelected())
    {
        const S32 index = item->getValue().asInteger();
        const script_completion_items_t& items = LLScriptAutocompleteHelper::instance().items();
        if (index >= 0 && index < (S32)items.size())
        {
            description = items[index].mDescription.empty() ? items[index].mDetail : items[index].mDescription;
        }
    }
    mDescription->setText(description);
}

bool LLFloaterScriptAutocomplete::handleKey(KEY key, MASK mask, bool called_from_parent)
{
    if (mask != MASK_NONE)
    {
        return false;
    }

    switch (key)
    {
        case KEY_UP:
            mList->selectPrevItem();
            mList->scrollToShowSelected();
            updateDescription();
            return true;
        case KEY_DOWN:
            mList->selectNextItem();
            mList->scrollToShowSelected();
            updateDescription();
            return true;
        case KEY_PAGE_UP:
        case KEY_PAGE_DOWN:
        {
            constexpr S32 page = 8; // LLScrollListCtrl::getLinesPerPage() is private
            for (S32 i = 0; i < page; ++i)
            {
                if (key == KEY_PAGE_UP)
                {
                    mList->selectPrevItem();
                }
                else
                {
                    mList->selectNextItem();
                }
            }
            mList->scrollToShowSelected();
            updateDescription();
            return true;
        }
        case KEY_RETURN:
        {
            static LLCachedControl<bool> enter_accepts(gSavedSettings, "ScriptEditorAutocompleteEnterAccepts", true);
            if (!enter_accepts)
            {
                // Only Tab accepts: close the list and let the editor add the line break
                LLScriptAutocompleteHelper::instance().hideHelper();
                return false;
            }
            if (!commitSelected())
            {
                LLScriptAutocompleteHelper::instance().hideHelper();
            }
            return true;
        }
        case KEY_TAB:
            // Accept the highlighted entry. Swallow the key so no indent is added.
            if (!commitSelected())
            {
                LLScriptAutocompleteHelper::instance().hideHelper();
            }
            return true;
        case KEY_ESCAPE:
            LLScriptAutocompleteHelper::instance().hideHelper();
            return true;
        default:
            break;
    }

    // Everything else goes to the script editor
    return false;
}

void LLFloaterScriptAutocomplete::onClose(bool app_quitting)
{
    if (!app_quitting)
    {
        LLScriptAutocompleteHelper::instance().hideHelper();
    }
}

void LLFloaterScriptAutocomplete::goneFromFront()
{
    // The parameter hint opening on top of the list must not close it
    LLFloater* frontmost = gFloaterView->getFrontmost();
    if (frontmost && frontmost->getName() == SCRIPT_PARAM_HINT_FLOATER)
    {
        return;
    }
    LLScriptAutocompleteHelper::instance().hideHelper();
}

bool LLFloaterScriptAutocomplete::commitSelected()
{
    LLScrollListItem* item = mList->getFirstSelected();
    if (!item || !item->getEnabled())
    {
        return false;
    }

    S32 index = item->getValue().asInteger();
    if (index < 0)
    {
        return false;
    }

    setValue(index);
    onCommit();
    return true;
}
