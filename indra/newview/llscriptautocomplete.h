/**
 * @file llscriptautocomplete.h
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

#ifndef LL_LLSCRIPTAUTOCOMPLETE_H
#define LL_LLSCRIPTAUTOCOMPLETE_H

#include "llfloater.h"
#include "llhandle.h"
#include "llsingleton.h"

#include <boost/signals2.hpp>
#include <functional>
#include <string>
#include <vector>

class LLScrollListCtrl;
class LLTextBox;
class LLUICtrl;

// One entry in the completion list
struct LLScriptCompletionItem
{
    enum EKind
    {
        KIND_FUNCTION,      // library function (llSay, ll.Say, ...)
        KIND_EVENT,         // event handler (touch_start, ...)
        KIND_CONSTANT,      // library constant (PRIM_POSITION, ...)
        KIND_KEYWORD,       // flow control / section keyword (if, state, ...)
        KIND_TYPE,          // data type (integer, vector, ...)
        KIND_USER_FUNCTION, // function declared in the script
        KIND_VARIABLE       // variable or parameter declared in the script
    };

    std::string mName;
    std::string mNameLower;
    std::string mDetail;     // signature or short description shown next to the name
    std::string mDescription; // full help text shown under the list
    EKind       mKind = KIND_KEYWORD;
    bool        mHasArgs = false;

    // Declarations found in the script
    bool        mFromScript = false;
    S32         mDeclStart = -1;    // position of the declared name
    S32         mDeclEnd = -1;
    S32         mScopeStart = -1;   // block the name is visible in; -1 for global names
    S32         mScopeEnd = -1;

    bool isCallable() const
    {
        return mKind == KIND_FUNCTION || mKind == KIND_USER_FUNCTION;
    }
};

// A { } block of the script, used to tell where the cursor is
struct LLScriptBlock
{
    S32  mOpen = 0;
    S32  mClose = 0;
    bool mIsState = false;  // the body of "default" or "state name"
};

typedef std::vector<LLScriptCompletionItem> script_completion_items_t;

class LLScriptAutocompleteHelper : public LLSingleton<LLScriptAutocompleteHelper>
{
    LLSINGLETON(LLScriptAutocompleteHelper) {}
    ~LLScriptAutocompleteHelper() override {}

public:
    typedef std::function<void(const LLScriptCompletionItem&)> commit_callback_t;

    bool isActive(const LLUICtrl* ctrl) const;

    // local_x / local_y: point in host_ctrl coordinates that the popup's top left corner goes to.
    // local_flip_y: point the popup's bottom edge goes to if there is no room below.
    void showHelper(LLUICtrl* host_ctrl, S32 local_x, S32 local_y, S32 local_flip_y,
                    const script_completion_items_t& items, size_t total, commit_callback_t commit_cb);
    void hideHelper(const LLUICtrl* ctrl = nullptr);
    bool handleKey(const LLUICtrl* ctrl, KEY key, MASK mask);
    void onCommitItem(S32 index);

    const script_completion_items_t& items() const { return mItems; }
    size_t total() const { return mTotal; }

    // Names picked recently rank first. Returns -1 if the name was not picked recently.
    void addRecent(const std::string& name);
    S32  getRecentRank(const std::string& name) const;

    // Parameter hint shown above the line while typing the arguments of a call.
    // local_x / local_y: point in host_ctrl coordinates for the hint's bottom left corner.
    // local_flip_y: point the hint's top edge goes to if there is no room above.
    void showParamHint(LLUICtrl* host_ctrl, S32 local_x, S32 local_y, S32 local_flip_y,
                       const std::string& signature, S32 param_index);
    void hideParamHint(const LLUICtrl* ctrl = nullptr);
    bool isParamHintActive(const LLUICtrl* ctrl) const;

private:
    void setHostCtrl(LLUICtrl* host_ctrl);
    LLUICtrl* getHostCtrl() const { return mHostHandle.get(); }
    void setHintHostCtrl(LLUICtrl* host_ctrl);

    LLHandle<LLUICtrl>  mHostHandle;
    LLHandle<LLFloater> mHelperHandle;
    boost::signals2::connection mHostCtrlFocusLostConn;
    boost::signals2::connection mHelperCommitConn;
    commit_callback_t   mCommitCb;

    script_completion_items_t mItems;
    size_t mTotal = 0;
    std::vector<std::string> mRecent;   // most recent first

    LLHandle<LLUICtrl>  mHintHostHandle;
    LLHandle<LLFloater> mHintHandle;
    boost::signals2::connection mHintFocusLostConn;
};

class LLFloaterScriptAutocomplete : public LLFloater
{
public:
    LLFloaterScriptAutocomplete(const LLSD& key);

    bool postBuild() override;
    void onOpen(const LLSD& key) override;
    bool handleKey(KEY key, MASK mask, bool called_from_parent) override;
    void onClose(bool app_quitting) override;
    void goneFromFront() override;

private:
    bool commitSelected();
    void updateDescription();

    LLScrollListCtrl* mList;
    LLTextBox*        mDescription;
};

class LLFloaterScriptParamHint : public LLFloater
{
public:
    LLFloaterScriptParamHint(const LLSD& key);

    bool postBuild() override;

    // Shows "prefix(param, param, ...)suffix" with the param at highlight_index emphasized
    void setHint(const std::string& prefix, const std::vector<std::string>& params,
                 const std::string& suffix, S32 highlight_index);

private:
    LLTextBox* mText;
};

#endif // LL_LLSCRIPTAUTOCOMPLETE_H
