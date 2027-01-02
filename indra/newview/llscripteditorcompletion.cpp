/**
 * @file llscripteditorcompletion.cpp
 * @brief Code completion for the script editor: suggestions, parameter hints and placeholders
 *
 * These are LLScriptEditor members, kept in their own file to keep llscripteditor.cpp readable.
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

#include "llscripteditor.h"

#include "llscriptautocomplete.h"
#include "llviewercontrol.h"

#include <algorithm>
#include <iterator>
#include <set>
#include <utility>
#include <vector>

namespace
{
    constexpr size_t AUTOCOMPLETE_MAX_ROWS = 200;

    bool isCompletionIdentChar(llwchar c)
    {
        return c == '_' || (c < 0x80 && LLStringOps::isAlnum((char)c));
    }

    bool isCompletionIdentStart(llwchar c)
    {
        return c == '_' || (c < 0x80 && LLStringOps::isAlpha((char)c));
    }

    struct CompletionToken
    {
        std::string mText;  // empty for the identifier under the cursor
        bool        mIdent = false;
        S32         mPos = 0;   // index of the token's first character
    };

    // Lua long bracket: [[ or [=[ ... Returns the level or -1 if pos does not start one.
    S32 getLongBracketLevel(const LLWString& text, S32 pos)
    {
        const S32 size = (S32)text.size();
        if (pos >= size || text[pos] != '[')
        {
            return -1;
        }
        S32 level = 0;
        S32 i = pos + 1;
        while (i < size && text[i] == '=')
        {
            ++level;
            ++i;
        }
        return (i < size && text[i] == '[') ? level : -1;
    }

    // Returns the index just after the closing long bracket of the given level, or -1 if there is none.
    S32 findLongBracketEnd(const LLWString& text, S32 pos, S32 level)
    {
        const S32 size = (S32)text.size();
        for (S32 i = pos; i < size; ++i)
        {
            if (text[i] != ']')
            {
                continue;
            }
            S32 j = i + 1;
            S32 eq = 0;
            while (j < size && text[j] == '=')
            {
                ++eq;
                ++j;
            }
            if (eq == level && j < size && text[j] == ']')
            {
                return j + 1;
            }
        }
        return -1;
    }

    // Splits a script into identifier and punctuation tokens, skipping comments, strings and numbers.
    // Scanning stops at end_pos. Returns true if end_pos lies inside a comment or a string.
    // The identifier that contains skip_pos is added with empty text, so it is not offered as a declaration.
    bool tokenizeScript(const LLWString& text, S32 end_pos, bool luau, std::vector<CompletionToken>* tokens, S32 skip_pos)
    {
        const S32 size = (S32)text.size();
        const S32 len = llclamp(end_pos, 0, size);
        S32 i = 0;
        while (i < len)
        {
            const llwchar c = text[i];
            const llwchar n = (i + 1 < size) ? text[i + 1] : 0;

            if (!luau && c == '/' && n == '/')
            {
                while (i < len && text[i] != '\n')
                {
                    ++i;
                }
                if (i >= len)
                {
                    return true;
                }
                continue;
            }

            if (!luau && c == '/' && n == '*')
            {
                S32 j = i + 2;
                while (j + 1 < size && !(text[j] == '*' && text[j + 1] == '/'))
                {
                    ++j;
                }
                if (j + 1 >= size || j + 2 > len)
                {
                    return true;
                }
                i = j + 2;
                continue;
            }

            if (luau && c == '-' && n == '-')
            {
                S32 level = getLongBracketLevel(text, i + 2);
                if (level >= 0)
                {
                    S32 end = findLongBracketEnd(text, i + 2, level);
                    if (end < 0 || end > len)
                    {
                        return true;
                    }
                    i = end;
                    continue;
                }
                while (i < len && text[i] != '\n')
                {
                    ++i;
                }
                if (i >= len)
                {
                    return true;
                }
                continue;
            }

            if (luau && c == '[')
            {
                S32 level = getLongBracketLevel(text, i);
                if (level >= 0)
                {
                    S32 end = findLongBracketEnd(text, i + 1, level);
                    if (end < 0 || end > len)
                    {
                        return true;
                    }
                    i = end;
                    if (tokens)
                    {
                        tokens->push_back({ "\"", false, i });
                    }
                    continue;
                }
            }

            if (c == '"' || (luau && (c == '\'' || c == '`')))
            {
                S32 j = i + 1;
                while (j < size && text[j] != c)
                {
                    j += (text[j] == '\\') ? 2 : 1;
                }
                if (j >= len)
                {
                    return true;
                }
                i = j + 1;
                if (tokens)
                {
                    tokens->push_back({ "\"", false, i });
                }
                continue;
            }

            if (isCompletionIdentStart(c))
            {
                S32 j = i;
                while (j < size && isCompletionIdentChar(text[j]))
                {
                    ++j;
                }
                if (tokens)
                {
                    CompletionToken token;
                    token.mIdent = true;
                    token.mPos = i;
                    if (skip_pos < i || skip_pos > j)
                    {
                        token.mText = wstring_to_utf8str(text.substr(i, j - i));
                    }
                    tokens->push_back(token);
                }
                i = j;
                continue;
            }

            if (c < 0x80 && LLStringOps::isDigit((char)c))
            {
                S32 j = i;
                while (j < size && (isCompletionIdentChar(text[j]) || text[j] == '.'))
                {
                    ++j;
                }
                if (tokens)
                {
                    tokens->push_back({ "0", false, i });
                }
                i = j;
                continue;
            }

            if (tokens && !LLStringOps::isSpace(c))
            {
                tokens->push_back({ wstring_to_utf8str(LLWString(1, c)), false, i });
            }
            ++i;
        }
        return false;
    }

    // LSL: "<" opens a vector or rotation when it starts an operand, as in "(<", ", <", "= <" or "return <".
    // ponytail: heuristic, "<1, a > b, 0>" closes early; a real expression parser would handle that
    bool isVectorOpen(const std::vector<CompletionToken>& tokens, size_t k)
    {
        if (k == 0)
        {
            return true;
        }
        const CompletionToken& prev = tokens[k - 1];
        if (prev.mIdent)
        {
            return prev.mText == "return";
        }
        return prev.mText != ")" && prev.mText != "]" && prev.mText != ">" && prev.mText != "0" && prev.mText != "\"";
    }

    LLScriptCompletionItem makeCompletion(const std::string& name, LLScriptCompletionItem::EKind kind,
                                          const std::string& detail, bool has_args = false)
    {
        LLScriptCompletionItem item;
        item.mName = name;
        item.mNameLower = name;
        LLStringUtil::toLower(item.mNameLower);
        item.mDetail = detail;
        item.mKind = kind;
        item.mHasArgs = has_args;
        return item;
    }

    void addCompletion(script_completion_items_t& items, const std::string& name, LLScriptCompletionItem::EKind kind,
                       const std::string& detail, bool has_args = false)
    {
        if (!name.empty())
        {
            items.push_back(makeCompletion(name, kind, detail, has_args));
        }
    }

    // Joins the tokens of a parameter list starting just after "(" into "type name, type name".
    std::string getParameterText(const std::vector<CompletionToken>& tokens, size_t start)
    {
        std::string params;
        bool last_ident = false;
        for (size_t k = start; k < tokens.size(); ++k)
        {
            const CompletionToken& token = tokens[k];
            if (!token.mIdent && (token.mText == ")" || token.mText == "{" || token.mText == ";"))
            {
                break;
            }
            if (token.mIdent)
            {
                if (last_ident)
                {
                    params += " ";
                }
                params += token.mText;
                last_ident = true;
            }
            else
            {
                params += (token.mText == ",") ? ", " : token.mText;
                last_ident = false;
            }
        }
        return params;
    }

    enum ECompletionContext
    {
        COMPLETION_CONTEXT_ANY,         // no filtering (Luau)
        COMPLETION_CONTEXT_GLOBAL,      // outside any block: declarations
        COMPLETION_CONTEXT_STATE,       // directly inside a state: event handlers
        COMPLETION_CONTEXT_PARAMETERS,  // an event's parameter list
        COMPLETION_CONTEXT_CODE         // inside a function or event body
    };

    void collectLSLDeclarations(const LLWString& text, const std::vector<CompletionToken>& tokens,
                                script_completion_items_t& items, std::vector<LLScriptBlock>& blocks)
    {
        static const std::set<std::string> lsl_types = {
            "integer", "float", "string", "key", "vector", "rotation", "quaternion", "list" };
        static const std::set<std::string> lsl_reserved = {
            "if", "else", "for", "while", "do", "return", "state", "default", "jump", "print" };

        const S32 text_size = (S32)text.size();

        // Match the braces first, so every declaration knows where its block ends
        std::vector<S32> block_close(tokens.size(), text_size);
        {
            std::vector<size_t> stack;
            for (size_t k = 0; k < tokens.size(); ++k)
            {
                const CompletionToken& token = tokens[k];
                if (token.mIdent)
                {
                    continue;
                }
                if (token.mText == "{")
                {
                    stack.push_back(k);
                }
                else if (token.mText == "}" && !stack.empty())
                {
                    block_close[stack.back()] = token.mPos;
                    stack.pop_back();
                }
            }
        }

        std::vector<size_t> open_blocks;           // token indices of the "{" around the current token
        script_completion_items_t pending_params;       // parameters waiting for their function or event body
        S32 paren_depth = 0;

        for (size_t k = 0; k < tokens.size(); ++k)
        {
            const CompletionToken& token = tokens[k];
            if (!token.mIdent)
            {
                if (token.mText == "{")
                {
                    LLScriptBlock block;
                    block.mOpen = token.mPos;
                    block.mClose = block_close[k];
                    block.mIsState = (k >= 1 && tokens[k - 1].mIdent && tokens[k - 1].mText == "default")
                                  || (k >= 2 && tokens[k - 1].mIdent && tokens[k - 2].mIdent && tokens[k - 2].mText == "state");
                    blocks.push_back(block);

                    // Parameters are visible in the body that follows them
                    for (LLScriptCompletionItem& param : pending_params)
                    {
                        param.mScopeStart = block.mOpen;
                        param.mScopeEnd = block.mClose;
                        items.push_back(param);
                    }
                    pending_params.clear();
                    paren_depth = 0;
                    open_blocks.push_back(k);
                }
                else if (token.mText == "}")
                {
                    if (!open_blocks.empty())
                    {
                        open_blocks.pop_back();
                    }
                }
                else if (token.mText == "(")
                {
                    ++paren_depth;
                }
                else if (token.mText == ")")
                {
                    paren_depth = llmax(0, paren_depth - 1);
                }
                else if (token.mText == ";")
                {
                    pending_params.clear();
                    paren_depth = 0;
                }
                continue;
            }
            if (token.mText.empty() || lsl_types.count(token.mText) || lsl_reserved.count(token.mText))
            {
                continue;
            }

            const CompletionToken* prev = (k > 0) ? &tokens[k - 1] : nullptr;
            const bool next_paren = (k + 1 < tokens.size()) && !tokens[k + 1].mIdent && tokens[k + 1].mText == "(";
            const bool global_level = open_blocks.empty();

            LLScriptCompletionItem item;
            if (prev && prev->mIdent && lsl_types.count(prev->mText))
            {
                if (next_paren && global_level && paren_depth == 0)
                {
                    std::string params = getParameterText(tokens, k + 2);
                    item = makeCompletion(token.mText, LLScriptCompletionItem::KIND_USER_FUNCTION,
                                          prev->mText + " " + token.mText + "(" + params + ")", !params.empty());
                }
                else
                {
                    item = makeCompletion(token.mText, LLScriptCompletionItem::KIND_VARIABLE, prev->mText);
                }
            }
            else if (global_level && paren_depth == 0 && next_paren && (!prev || prev->mText == "}" || prev->mText == ";"))
            {
                std::string params = getParameterText(tokens, k + 2);
                item = makeCompletion(token.mText, LLScriptCompletionItem::KIND_USER_FUNCTION,
                                      token.mText + "(" + params + ")", !params.empty());
            }
            else
            {
                continue;
            }

            item.mDeclStart = token.mPos;
            item.mDeclEnd = token.mPos + (S32)token.mText.size();

            if (item.mKind == LLScriptCompletionItem::KIND_VARIABLE && paren_depth > 0)
            {
                pending_params.push_back(item);
            }
            else
            {
                if (item.mKind == LLScriptCompletionItem::KIND_VARIABLE && !global_level)
                {
                    // Local variable: visible in its block
                    item.mScopeStart = tokens[open_blocks.back()].mPos;
                    item.mScopeEnd = block_close[open_blocks.back()];
                }
                items.push_back(item);
            }
        }
    }

    // Adds the parameters of a Luau function whose "(" is at open_paren. Returns the parameter text.
    std::string collectLuauParameters(const std::vector<CompletionToken>& tokens, size_t open_paren, script_completion_items_t& items)
    {
        std::string params;
        bool after_colon = false;
        for (size_t k = open_paren + 1; k < tokens.size(); ++k)
        {
            const CompletionToken& token = tokens[k];
            if (!token.mIdent)
            {
                if (token.mText == ")")
                {
                    break;
                }
                if (token.mText == ":")
                {
                    after_colon = true;
                }
                else if (token.mText == ",")
                {
                    after_colon = false;
                }
                continue;
            }
            if (!after_colon && !token.mText.empty())
            {
                addCompletion(items, token.mText, LLScriptCompletionItem::KIND_VARIABLE, "parameter");
                if (!params.empty())
                {
                    params += ", ";
                }
                params += token.mText;
            }
        }
        return params;
    }

    void collectLuauDeclarations(const std::vector<CompletionToken>& tokens, script_completion_items_t& items)
    {
        auto is_punct = [&tokens](size_t k, const char* text)
        {
            return k < tokens.size() && !tokens[k].mIdent && tokens[k].mText == text;
        };
        auto is_ident = [&tokens](size_t k)
        {
            return k < tokens.size() && tokens[k].mIdent;
        };

        for (size_t k = 0; k < tokens.size(); ++k)
        {
            const CompletionToken& token = tokens[k];
            if (!token.mIdent)
            {
                continue;
            }

            if (token.mText == "function")
            {
                size_t name_pos = k + 1;
                if (is_punct(name_pos, "("))
                {
                    collectLuauParameters(tokens, name_pos, items); // anonymous function
                    continue;
                }
                if (!is_ident(name_pos))
                {
                    continue;
                }
                // Skip "a.b" and "a:b" method names, but keep their parameters
                size_t paren = name_pos + 1;
                bool method = false;
                while ((is_punct(paren, ".") || is_punct(paren, ":")) && is_ident(paren + 1))
                {
                    method = true;
                    paren += 2;
                }
                if (!is_punct(paren, "("))
                {
                    continue;
                }
                std::string params = collectLuauParameters(tokens, paren, items);
                if (!method)
                {
                    const std::string& name = tokens[name_pos].mText;
                    addCompletion(items, name, LLScriptCompletionItem::KIND_USER_FUNCTION,
                                  "function " + name + "(" + params + ")", !params.empty());
                }
            }
            else if (token.mText == "local")
            {
                if (is_ident(k + 1) && tokens[k + 1].mText == "function")
                {
                    continue; // handled by the "function" branch
                }
                size_t pos = k + 1;
                while (is_ident(pos))
                {
                    addCompletion(items, tokens[pos].mText, LLScriptCompletionItem::KIND_VARIABLE, "local");
                    ++pos;
                    if (is_punct(pos, ":") && is_ident(pos + 1))
                    {
                        pos += 2; // type annotation
                    }
                    if (!is_punct(pos, ","))
                    {
                        break;
                    }
                    ++pos;
                }
            }
            else if (token.mText == "for")
            {
                size_t pos = k + 1;
                while (is_ident(pos) && tokens[pos].mText != "in")
                {
                    addCompletion(items, tokens[pos].mText, LLScriptCompletionItem::KIND_VARIABLE, "loop variable");
                    ++pos;
                    if (!is_punct(pos, ","))
                    {
                        break;
                    }
                    ++pos;
                }
            }
        }
    }
}

namespace
{
    // "void llSetText(string text, vector color, float alpha)" -> { "string_text", "vector_color", "float_alpha" }
    std::vector<std::string> getCompletionParameterNames(const std::string& signature)
    {
        std::vector<std::string> names;
        const size_t open = signature.find('(');
        const size_t close = signature.rfind(')');
        if (open == std::string::npos || close == std::string::npos || close <= open + 1)
        {
            return names;
        }

        const std::string args = signature.substr(open + 1, close - open - 1);
        size_t pos = 0;
        while (pos <= args.size())
        {
            size_t comma = args.find(',', pos);
            if (comma == std::string::npos)
            {
                comma = args.size();
            }
            std::string arg = args.substr(pos, comma - pos);
            LLStringUtil::trim(arg);
            // Join type and name into one placeholder: "integer channel" -> "integer_channel"
            std::string joined;
            for (char ch : arg)
            {
                if (ch == ' ' || ch == '\t')
                {
                    if (!joined.empty() && joined.back() != '_')
                    {
                        joined += '_';
                    }
                }
                else
                {
                    joined += ch;
                }
            }
            arg = joined;
            if (!arg.empty())
            {
                names.push_back(arg);
            }
            pos = comma + 1;
        }
        return names;
    }
}

S32 LLScriptEditor::getCompletionWordStart(const LLWString& text, S32 cursor) const
{
    S32 start = llclamp(cursor, 0, (S32)text.size());
    while (start > 0 && (isCompletionIdentChar(text[start - 1]) || (mLuauLanguage && text[start - 1] == '.')))
    {
        --start;
    }
    return start;
}

void LLScriptEditor::buildCompletionKeywordIndex()
{
    LLKeywords& keywords = getKeywords();
    const size_t source_count = (size_t)std::distance(keywords.begin(), keywords.end());
    if (mCompletionKeywordsValid
        && mCompletionKeywordsGeneration == mKeywordsGeneration
        && mCompletionKeywordsLuau == mLuauLanguage
        && mCompletionKeywordsCount == source_count)
    {
        return;
    }

    mCompletionKeywords.clear();
    mCompletionKeywords.reserve(source_count);

    for (LLKeywords::keyword_iterator_t it = keywords.begin(); it != keywords.end(); ++it)
    {
        const LLKeywordToken* token = it->second;
        if (!token)
        {
            continue;
        }

        LLScriptCompletionItem::EKind kind;
        switch (token->getType())
        {
            case LLKeywordToken::TT_FUNCTION: kind = LLScriptCompletionItem::KIND_FUNCTION; break;
            case LLKeywordToken::TT_EVENT:    kind = LLScriptCompletionItem::KIND_EVENT; break;
            case LLKeywordToken::TT_CONSTANT: kind = LLScriptCompletionItem::KIND_CONSTANT; break;
            case LLKeywordToken::TT_TYPE:     kind = LLScriptCompletionItem::KIND_TYPE; break;
            case LLKeywordToken::TT_CONTROL:
            case LLKeywordToken::TT_SECTION:
            case LLKeywordToken::TT_WORD:     kind = LLScriptCompletionItem::KIND_KEYWORD; break;
            default:                          continue;
        }

        const LLWString& wname = token->getToken();
        if (wname.empty() || !isCompletionIdentStart(wname[0]))
        {
            continue;
        }
        bool valid_name = true;
        for (llwchar c : wname)
        {
            if (!isCompletionIdentChar(c) && c != '.')
            {
                valid_name = false;
                break;
            }
        }
        if (!valid_name)
        {
            continue;
        }

        std::string tooltip = wstring_to_utf8str(token->getToolTip());
        std::string detail = tooltip.substr(0, tooltip.find('\n'));
        LLStringUtil::trim(detail);
        if (!detail.empty() && detail.back() == ';')
        {
            detail.pop_back();
        }

        bool has_args = false;
        if (kind == LLScriptCompletionItem::KIND_FUNCTION)
        {
            size_t open = detail.find('(');
            size_t close = detail.rfind(')');
            has_args = (open != std::string::npos && close != std::string::npos && close > open + 1);
        }

        addCompletion(mCompletionKeywords, wstring_to_utf8str(wname), kind, detail, has_args);
        mCompletionKeywords.back().mDescription = tooltip;
    }

    std::sort(mCompletionKeywords.begin(), mCompletionKeywords.end(),
        [](const LLScriptCompletionItem& a, const LLScriptCompletionItem& b)
        {
            return a.mNameLower != b.mNameLower ? a.mNameLower < b.mNameLower : a.mName < b.mName;
        });

    mCompletionKeywordsGeneration = mKeywordsGeneration;
    mCompletionKeywordsLuau = mLuauLanguage;
    mCompletionKeywordsCount = source_count;
    mCompletionKeywordsValid = true;
}

void LLScriptEditor::updateScriptSymbolCache()
{
    // Rescan only when the text (or the language) changed
    const S32 generation = getTextGeneration();
    if (mScriptSymbolsValid && mScriptSymbolsGeneration == generation && mScriptSymbolsLuau == mLuauLanguage)
    {
        return;
    }

    mScriptSymbols.clear();
    mScriptBlocks.clear();

    const LLWString& text = getWText();
    std::vector<CompletionToken> tokens;
    tokenizeScript(text, (S32)text.size(), mLuauLanguage, &tokens, -1);

    if (mLuauLanguage)
    {
        collectLuauDeclarations(tokens, mScriptSymbols);
    }
    else
    {
        collectLSLDeclarations(text, tokens, mScriptSymbols, mScriptBlocks);
    }

    for (LLScriptCompletionItem& item : mScriptSymbols)
    {
        item.mFromScript = true;
    }

    mScriptSymbolsGeneration = generation;
    mScriptSymbolsLuau = mLuauLanguage;
    mScriptSymbolsValid = true;
}

S32 LLScriptEditor::getCompletionContext(S32 pos) const
{
    if (mLuauLanguage)
    {
        return COMPLETION_CONTEXT_ANY;
    }

    const LLScriptBlock* innermost = nullptr;
    for (const LLScriptBlock& block : mScriptBlocks)
    {
        if (block.mOpen < pos && pos <= block.mClose && (!innermost || block.mOpen > innermost->mOpen))
        {
            innermost = &block;
        }
    }

    if (!innermost)
    {
        return COMPLETION_CONTEXT_GLOBAL;
    }
    if (!innermost->mIsState)
    {
        return COMPLETION_CONTEXT_CODE;
    }

    // Directly inside a state: an unclosed "(" means we are in an event's parameter list
    const LLWString& text = getWText();
    S32 depth = 0;
    for (S32 i = innermost->mOpen + 1; i < pos && i < (S32)text.size(); ++i)
    {
        if (text[i] == '(')
        {
            ++depth;
        }
        else if (text[i] == ')' || text[i] == '{' || text[i] == '}')
        {
            depth = 0;
        }
    }
    return depth > 0 ? COMPLETION_CONTEXT_PARAMETERS : COMPLETION_CONTEXT_STATE;
}

void LLScriptEditor::showCompletions(bool manual)
{
    static LLCachedControl<bool> autocomplete_enabled(gSavedSettings, "ScriptEditorAutocomplete", true);
    static LLCachedControl<S32> min_typed_chars(gSavedSettings, "ScriptEditorAutocompleteMinChars", 3);

    LLScriptAutocompleteHelper& helper = LLScriptAutocompleteHelper::instance();
    if (mReadOnly || hasSelection() || (!manual && !autocomplete_enabled))
    {
        helper.hideHelper(this);
        return;
    }

    const LLWString& wtext = getWText();
    const S32 cursor = llclamp(mCursorPos, 0, (S32)wtext.size());
    const S32 start = getCompletionWordStart(wtext, cursor);
    const S32 typed = cursor - start;

    bool can_show = true;
    if (typed > 0 && !isCompletionIdentStart(wtext[start]))
    {
        can_show = false; // a number, not a name
    }
    else if (!manual && typed < llclamp((S32)min_typed_chars, 1, 20))
    {
        can_show = false;
    }
    else if (!mLuauLanguage && start > 0 && wtext[start - 1] == '.')
    {
        can_show = false; // vector/rotation member such as pos.x
    }
    else if (tokenizeScript(wtext, start, mLuauLanguage, nullptr, -1))
    {
        can_show = false; // inside a comment or a string
    }

    if (!can_show)
    {
        helper.hideHelper(this);
        return;
    }

    const std::string prefix = wstring_to_utf8str(wtext.substr(start, typed));
    std::string prefix_lower = prefix;
    LLStringUtil::toLower(prefix_lower);

    buildCompletionKeywordIndex();
    updateScriptSymbolCache();
    const S32 context = getCompletionContext(start);

    // What fits where the cursor is
    auto allowed_here = [context](const LLScriptCompletionItem& item)
    {
        switch (context)
        {
            case COMPLETION_CONTEXT_GLOBAL:
                return item.mKind != LLScriptCompletionItem::KIND_FUNCTION
                    && item.mKind != LLScriptCompletionItem::KIND_EVENT
                    && item.mKind != LLScriptCompletionItem::KIND_USER_FUNCTION;
            case COMPLETION_CONTEXT_STATE:
                return item.mKind == LLScriptCompletionItem::KIND_EVENT;
            case COMPLETION_CONTEXT_PARAMETERS:
                return item.mKind == LLScriptCompletionItem::KIND_TYPE;
            case COMPLETION_CONTEXT_CODE:
                return item.mKind != LLScriptCompletionItem::KIND_EVENT;
            default:
                return true;
        }
    };

    // Script names: only those visible at the cursor, and not the name being typed
    auto in_scope = [cursor, start, &prefix](const LLScriptCompletionItem& item)
    {
        if (item.mDeclStart >= 0 && cursor >= item.mDeclStart && cursor <= item.mDeclEnd)
        {
            return false;
        }
        if (item.mDeclStart < 0 && item.mName == prefix)
        {
            return false; // Luau: the declaration being typed
        }
        if (item.mScopeStart < 0)
        {
            return true;
        }
        return cursor > item.mScopeStart && cursor <= item.mScopeEnd && item.mDeclStart < start;
    };

    script_completion_items_t matches;
    std::set<std::string> seen;
    auto consider = [&](const LLScriptCompletionItem& item)
    {
        if (item.mNameLower.compare(0, prefix_lower.size(), prefix_lower) == 0
            && allowed_here(item)
            && (!item.mFromScript || in_scope(item))
            && seen.insert(item.mName).second)
        {
            matches.push_back(item);
        }
    };
    // Script names first: a local variable is more useful than a same-named library entry
    for (const LLScriptCompletionItem& item : mScriptSymbols)
    {
        consider(item);
    }
    for (const LLScriptCompletionItem& item : mCompletionKeywords)
    {
        consider(item);
    }

    // A fully typed name closes the list, except for functions and events: picking those still
    // fills in the parameters. The list closes once "(" or any other character is typed.
    if (matches.empty() || (!manual && matches.size() == 1 && matches[0].mName == prefix
                            && !matches[0].isCallable() && matches[0].mKind != LLScriptCompletionItem::KIND_EVENT))
    {
        helper.hideHelper(this);
        return;
    }

    // Recently picked first, then names from the script, then exact-case matches, then alphabetical
    std::stable_sort(matches.begin(), matches.end(),
        [&prefix, &helper](const LLScriptCompletionItem& a, const LLScriptCompletionItem& b)
        {
            S32 a_recent = helper.getRecentRank(a.mName);
            S32 b_recent = helper.getRecentRank(b.mName);
            a_recent = (a_recent < 0) ? S32_MAX : a_recent;
            b_recent = (b_recent < 0) ? S32_MAX : b_recent;
            if (a_recent != b_recent)
            {
                return a_recent < b_recent;
            }
            if (a.mFromScript != b.mFromScript)
            {
                return a.mFromScript;
            }
            const bool a_exact = a.mName.compare(0, prefix.size(), prefix) == 0;
            const bool b_exact = b.mName.compare(0, prefix.size(), prefix) == 0;
            if (a_exact != b_exact)
            {
                return a_exact;
            }
            return a.mNameLower != b.mNameLower ? a.mNameLower < b.mNameLower : a.mName < b.mName;
        });

    const size_t total = matches.size();
    if (matches.size() > AUTOCOMPLETE_MAX_ROWS)
    {
        matches.resize(AUTOCOMPLETE_MAX_ROWS);
    }

    mAutocompleteManual = manual;
    const LLRect word_rect = getLocalRectFromDocIndex(start);
    helper.showHelper(this, word_rect.mLeft, word_rect.mBottom, word_rect.mTop, matches, total,
                      [this](const LLScriptCompletionItem& item) { commitCompletion(item); });
}

void LLScriptEditor::commitCompletion(const LLScriptCompletionItem& item)
{
    if (mReadOnly)
    {
        return;
    }

    LLScriptAutocompleteHelper::instance().addRecent(item.mName);

    const LLWString& wtext = getWText();
    const S32 cursor = llclamp(mCursorPos, 0, (S32)wtext.size());
    const S32 start = getCompletionWordStart(wtext, cursor);
    // Replace the whole name, also when the cursor is in the middle of it, and keep any existing arguments
    S32 end = cursor;
    while (end < (S32)wtext.size() && isCompletionIdentChar(wtext[end]))
    {
        ++end;
    }
    S32 paren = end;
    while (paren < (S32)wtext.size() && (wtext[paren] == ' ' || wtext[paren] == '\t'))
    {
        ++paren;
    }
    const bool next_is_paren = paren < (S32)wtext.size() && wtext[paren] == '(';

    LLWString insert_text = utf8str_to_wstring(item.mName);
    S32 new_cursor = start + (S32)insert_text.size();
    S32 select_start = -1;
    S32 select_end = -1;
    bool add_semicolon = false;
    if (item.mKind == LLScriptCompletionItem::KIND_EVENT && !next_is_paren)
    {
        // Events are declared, not called: insert the full parameter list with types,
        // e.g. "touch_start(integer total_number)"
        const size_t open = item.mDetail.find('(');
        const size_t close = item.mDetail.rfind(')');
        if (open != std::string::npos && close != std::string::npos && close > open)
        {
            insert_text += utf8str_to_wstring(item.mDetail.substr(open, close - open + 1));
            new_cursor = start + (S32)insert_text.size();

            const bool next_is_brace = [&]()
            {
                for (S32 i = end; i < (S32)wtext.size(); ++i)
                {
                    if (!LLStringOps::isSpace(wtext[i]))
                    {
                        return wtext[i] == '{';
                    }
                }
                return false;
            }();

            if (!mLuauLanguage && !next_is_brace)
            {
                // Add the body on new lines, indented like the current line, with the cursor inside:
                //   touch_start(integer num_detected)
                //   {
                //       |
                //   }
                LLWString indent;
                S32 line_start = start;
                while (line_start > 0 && wtext[line_start - 1] != '\n')
                {
                    --line_start;
                }
                for (S32 i = line_start; i < start && (wtext[i] == ' ' || wtext[i] == '\t'); ++i)
                {
                    indent += wtext[i];
                }
                const LLWString inner_indent = indent + utf8str_to_wstring("    ");

                insert_text += utf8str_to_wstring("\n") + indent + utf8str_to_wstring("{\n") + inner_indent;
                new_cursor = start + (S32)insert_text.size();
                insert_text += utf8str_to_wstring("\n") + indent + utf8str_to_wstring("}");
            }
        }
    }
    else if (item.isCallable())
    {
        if (next_is_paren)
        {
            new_cursor += paren - end + 1; // step into the existing parentheses
        }
        else
        {
            // Fill in the parameter names as placeholders and select the first one, so typing replaces it
            const std::vector<std::string> params = getCompletionParameterNames(item.mDetail);
            std::string args;
            for (size_t i = 0; i < params.size(); ++i)
            {
                if (i > 0)
                {
                    args += ", ";
                }
                args += params[i];
            }
            insert_text += utf8str_to_wstring("(" + args + ")");

            // End the statement with ";" when the call stands on its own (or is assigned),
            // but not inside parentheses or a list, and not if more code follows on the line
            add_semicolon = !mLuauLanguage && isCallStatement(wtext, start, end);
            if (add_semicolon)
            {
                insert_text += utf8str_to_wstring(";");
            }

            if (!params.empty())
            {
                select_start = new_cursor + 1;
                select_end = select_start + (S32)utf8str_to_wstring(params[0]).size();
                new_cursor = select_end;
            }
            else
            {
                new_cursor += item.mHasArgs ? 1 : (add_semicolon ? 3 : 2);
            }
        }
    }

    if (end > start)
    {
        // Grouped with the insert below so a single undo restores the typed text
        remove(start, end - start, true);
    }
    insert(start, insert_text, false, LLTextSegmentPtr());
    if (select_start >= 0)
    {
        selectByCursorPosition(select_start, select_end);
        // Tab / Shift+Tab now move between the placeholders
        mSnippetActive = true;
        mSnippetNameStart = start;
        mSnippetName = utf8str_to_wstring(item.mName);
        mSnippetSemicolon = add_semicolon;
    }
    else
    {
        setCursorPos(new_cursor);
    }
    updateParamHint();
}

bool LLScriptEditor::findCallContext(const LLWString& text, S32 cursor, std::string& name, S32& name_start, S32& param_index) const
{
    std::vector<CompletionToken> tokens;
    if (tokenizeScript(text, cursor, mLuauLanguage, &tokens, -1))
    {
        return false; // inside a comment or a string
    }

    // Keep a stack of open brackets, so commas count only between the arguments of the innermost call,
    // not inside nested calls, lists or LSL vectors such as <1, 0, 0>
    struct Frame
    {
        char mKind;     // '(', '[' or '<'
        S32  mOpen;     // token index
        S32  mCommas;
    };
    std::vector<Frame> stack;
    for (S32 k = 0; k < (S32)tokens.size(); ++k)
    {
        const CompletionToken& token = tokens[k];
        if (token.mIdent)
        {
            continue;
        }

        const std::string& t = token.mText;
        if (t == "(" || t == "[")
        {
            stack.push_back({ t[0], k, 0 });
        }
        else if (!mLuauLanguage && t == "<" && isVectorOpen(tokens, k))
        {
            stack.push_back({ '<', k, 0 });
        }
        else if (t == ">" && !stack.empty() && stack.back().mKind == '<')
        {
            stack.pop_back();
        }
        else if (t == ")" || t == "]")
        {
            while (!stack.empty() && stack.back().mKind == '<')
            {
                stack.pop_back(); // unclosed vector
            }
            if (!stack.empty() && stack.back().mKind == ((t == ")") ? '(' : '['))
            {
                stack.pop_back();
            }
        }
        else if (t == ",")
        {
            if (!stack.empty())
            {
                ++stack.back().mCommas;
            }
        }
        else if (t == ";" || t == "{" || t == "}")
        {
            stack.clear();
        }
    }

    // The innermost call, looking through vectors and plain parentheses such as <1, (2 > 1), 0>, but not lists
    for (auto it = stack.rbegin(); it != stack.rend(); ++it)
    {
        if (it->mKind == '[')
        {
            return false; // list literal
        }
        const S32 k = it->mOpen;
        if (it->mKind == '<' || k == 0 || !tokens[k - 1].mIdent || tokens[k - 1].mText.empty())
        {
            continue; // vector or plain parentheses
        }

        S32 first = k - 1;
        name = tokens[first].mText;
        // Luau library names such as ll.Say
        while (mLuauLanguage && first >= 2 && !tokens[first - 1].mIdent && tokens[first - 1].mText == "."
               && tokens[first - 2].mIdent && !tokens[first - 2].mText.empty())
        {
            first -= 2;
            name = tokens[first].mText + "." + name;
        }
        name_start = tokens[first].mPos;
        param_index = it->mCommas;
        return true;
    }
    return false;
}

bool LLScriptEditor::findSignature(const std::string& name, std::string& signature)
{
    buildCompletionKeywordIndex();
    for (const LLScriptCompletionItem& item : mCompletionKeywords)
    {
        if (item.mKind == LLScriptCompletionItem::KIND_FUNCTION && item.mName == name)
        {
            signature = item.mDetail;
            return true;
        }
    }

    updateScriptSymbolCache();
    for (const LLScriptCompletionItem& item : mScriptSymbols)
    {
        if (item.mKind == LLScriptCompletionItem::KIND_USER_FUNCTION
            && item.mName == name && item.mDetail.find('(') != std::string::npos)
        {
            signature = item.mDetail;
            return true;
        }
    }
    return false;
}

void LLScriptEditor::updateParamHint()
{
    static LLCachedControl<bool> autocomplete_enabled(gSavedSettings, "ScriptEditorAutocomplete", true);

    LLScriptAutocompleteHelper& helper = LLScriptAutocompleteHelper::instance();
    if (mReadOnly || !autocomplete_enabled || !hasFocus())
    {
        helper.hideParamHint(this);
        return;
    }

    const LLWString& wtext = getWText();
    const S32 cursor = llclamp(mCursorPos, 0, (S32)wtext.size());

    std::string name;
    std::string signature;
    S32 name_start = 0;
    S32 param_index = 0;
    if (!findCallContext(wtext, cursor, name, name_start, param_index) || !findSignature(name, signature))
    {
        helper.hideParamHint(this);
        return;
    }

    const LLRect name_rect = getLocalRectFromDocIndex(name_start);
    helper.showParamHint(this, name_rect.mLeft, name_rect.mTop, name_rect.mBottom, signature, param_index);
}

bool LLScriptEditor::isCallStatement(const LLWString& text, S32 start, S32 cursor) const
{
    // Nothing but whitespace may follow on the same line
    for (S32 i = cursor; i < (S32)text.size() && text[i] != '\n'; ++i)
    {
        if (!LLStringOps::isSpace(text[i]))
        {
            return false;
        }
    }

    // Walk back to the start of the statement: an unclosed "(" or "[" means we are inside an expression
    std::vector<CompletionToken> tokens;
    tokenizeScript(text, start, mLuauLanguage, &tokens, -1);
    S32 depth = 0;
    for (S32 k = (S32)tokens.size() - 1; k >= 0; --k)
    {
        const CompletionToken& token = tokens[k];
        if (token.mIdent)
        {
            continue;
        }
        if (token.mText == ")" || token.mText == "]")
        {
            ++depth;
        }
        else if (token.mText == "(" || token.mText == "[")
        {
            if (depth == 0)
            {
                return false;
            }
            --depth;
        }
        else if (depth == 0 && (token.mText == ";" || token.mText == "{" || token.mText == "}"))
        {
            return true;
        }
    }
    return true;
}

bool LLScriptEditor::getSnippetArguments(std::vector<std::pair<S32, S32>>& args, S32& open, S32& close) const
{
    const LLWString& text = getWText();
    const S32 size = (S32)text.size();
    open = mSnippetNameStart + (S32)mSnippetName.size();
    close = -1;
    args.clear();

    // The call must still be where it was inserted
    if (open >= size || text.compare(mSnippetNameStart, mSnippetName.size(), mSnippetName) != 0 || text[open] != '(')
    {
        return false;
    }

    // Split the arguments at top-level commas, not those inside nested brackets or LSL vectors
    S32 depth = 0;
    S32 vector_depth = 0;
    S32 arg_start = open + 1;
    for (S32 i = open + 1; i < size && close < 0; ++i)
    {
        const llwchar c = text[i];
        if (c == '"' || (mLuauLanguage && c == '\''))
        {
            S32 j = i + 1;
            while (j < size && text[j] != c)
            {
                j += (text[j] == '\\') ? 2 : 1;
            }
            i = j;
            continue;
        }
        if (!mLuauLanguage && c == '<' && depth == 0)
        {
            // A vector starts an operand, as in "(<", ", <" or "= <"
            S32 p = i - 1;
            while (p > open && LLStringOps::isSpace(text[p]))
            {
                --p;
            }
            if (text[p] < 0x80 && std::string("(,=[<+-*/%!&|").find((char)text[p]) != std::string::npos)
            {
                ++vector_depth;
            }
            continue;
        }
        if (c == '>' && vector_depth > 0 && depth == 0)
        {
            --vector_depth;
            continue;
        }
        if (c == '(' || c == '[' || c == '{')
        {
            ++depth;
        }
        else if (c == ')' || c == ']' || c == '}')
        {
            if (depth == 0)
            {
                vector_depth = 0;
                if (c != ')')
                {
                    break;
                }
                args.emplace_back(arg_start, i);
                close = i;
            }
            else
            {
                --depth;
            }
        }
        else if (c == ',' && depth == 0 && vector_depth == 0)
        {
            args.emplace_back(arg_start, i);
            arg_start = i + 1;
        }
    }
    return close >= 0;
}

bool LLScriptEditor::jumpToPlaceholder(bool forward)
{
    const LLWString& text = getWText();
    std::vector<std::pair<S32, S32>> args;
    S32 open = 0;
    S32 close = -1;
    if (!getSnippetArguments(args, open, close))
    {
        mSnippetActive = false;
        return false;
    }

    S32 sel_start = mCursorPos;
    S32 sel_end = mCursorPos;
    if (hasSelection())
    {
        sel_start = llmin(mSelectionStart, mSelectionEnd);
        sel_end = llmax(mSelectionStart, mSelectionEnd);
    }

    if (close < 0 || sel_start <= open || sel_end > close)
    {
        // The cursor left the call: Tab goes back to indenting
        mSnippetActive = false;
        return false;
    }

    S32 current = 0;
    for (S32 a = 0; a < (S32)args.size(); ++a)
    {
        if (sel_start >= args[a].first && sel_start <= args[a].second)
        {
            current = a;
            break;
        }
    }

    const S32 target = forward ? current + 1 : current - 1;
    if (target >= (S32)args.size())
    {
        // Past the last parameter: continue after the closing parenthesis (and the ";" we added)
        const bool skip_semicolon = mSnippetSemicolon && close + 1 < (S32)text.size() && text[close + 1] == ';';
        setCursorPos(close + (skip_semicolon ? 2 : 1));
        mSnippetActive = false;
        updateParamHint();
        return true;
    }
    if (target < 0)
    {
        return true;
    }

    S32 start = args[target].first;
    S32 end = args[target].second;
    while (start < end && LLStringOps::isSpace(text[start]))
    {
        ++start;
    }
    while (end > start && LLStringOps::isSpace(text[end - 1]))
    {
        --end;
    }

    if (end > start)
    {
        selectByCursorPosition(start, end);
    }
    else
    {
        deselect();
        setCursorPos(start);
    }
    updateParamHint();
    return true;
}

bool LLScriptEditor::handleUnicodeCharHere(llwchar uni_char)
{
    if (mSwallowCompletionSpace)
    {
        mSwallowCompletionSpace = false;
        if (uni_char == ' ')
        {
            return true; // the space from Ctrl+Space
        }
    }

    if (uni_char == ')' && mSnippetActive && !mReadOnly && !hasSelection())
    {
        std::vector<std::pair<S32, S32>> args;
        S32 open = 0;
        S32 close = -1;
        if (getSnippetArguments(args, open, close) && mCursorPos == close)
        {
            const LLWString& text = getWText();
            const bool skip_semicolon = mSnippetSemicolon && close + 1 < (S32)text.size() && text[close + 1] == ';';
            setCursorPos(close + (skip_semicolon ? 2 : 1));
            mSnippetActive = false;
            LLScriptAutocompleteHelper::instance().hideHelper(this);
            updateParamHint();
            return true;
        }
    }

    const bool handled = LLTextEditor::handleUnicodeCharHere(uni_char);
    if (handled && !mReadOnly)
    {
        LLScriptAutocompleteHelper& helper = LLScriptAutocompleteHelper::instance();
        if (isCompletionIdentChar(uni_char) || (mLuauLanguage && uni_char == '.'))
        {
            showCompletions(helper.isActive(this) && mAutocompleteManual);
        }
        else
        {
            helper.hideHelper(this);
        }
        updateParamHint();
    }
    return handled;
}

bool LLScriptEditor::handleMouseDown(S32 x, S32 y, MASK mask)
{
    if (LLScriptAutocompleteHelper::instanceExists())
    {
        LLScriptAutocompleteHelper::instance().hideHelper(this);
    }
    const bool handled = LLTextEditor::handleMouseDown(x, y, mask);
    updateParamHint();
    return handled;
}

bool LLScriptEditor::handleScrollWheel(S32 x, S32 y, S32 clicks)
{
    if (LLScriptAutocompleteHelper::instanceExists())
    {
        LLScriptAutocompleteHelper::instance().hideHelper(this);
        LLScriptAutocompleteHelper::instance().hideParamHint(this);
    }
    return LLTextEditor::handleScrollWheel(x, y, clicks);
}

// Undo and redo arrive through the Edit menu shortcuts, not handleKeyHere(): close the list and refresh the hint here
void LLScriptEditor::undo()
{
    LLTextEditor::undo();
    mSnippetActive = false;
    hideCompletionPopups();
    updateParamHint();
}

void LLScriptEditor::redo()
{
    LLTextEditor::redo();
    mSnippetActive = false;
    hideCompletionPopups();
    updateParamHint();
}

bool LLScriptEditor::handleCompletionKey(KEY key, MASK mask)
{
    const bool ctrl_space = (key == ' ' && mask == MASK_CONTROL);
    mSwallowCompletionSpace = false;
    if (ctrl_space && !mReadOnly)
    {
        showCompletions(true);
        mSwallowCompletionSpace = true; // drop the space character that follows the key press
        return true;
    }

    LLScriptAutocompleteHelper& completion = LLScriptAutocompleteHelper::instance();
    if (completion.isActive(this) && completion.handleKey(this, key, mask))
    {
        return true;
    }

    if (key == KEY_TAB && (mask == MASK_NONE || mask == MASK_SHIFT) && !mReadOnly && mSnippetActive
        && jumpToPlaceholder(mask == MASK_NONE))
    {
        return true;
    }

    if (key == KEY_ESCAPE && mask == MASK_NONE && completion.isParamHintActive(this))
    {
        completion.hideParamHint(this);
        mSnippetActive = false;
        return true;
    }
    return false;
}

void LLScriptEditor::onCompletionKeyHandled(KEY key, bool handled)
{
    if (!handled || key == KEY_SHIFT || key == KEY_CONTROL || key == KEY_ALT)
    {
        return;
    }

    if (LLScriptAutocompleteHelper::instance().isActive(this))
    {
        // Backspace, delete, cursor movement, undo...: refresh or close the list
        showCompletions(mAutocompleteManual);
    }
    updateParamHint();
}

void LLScriptEditor::hideCompletionPopups()
{
    if (LLScriptAutocompleteHelper::instanceExists())
    {
        LLScriptAutocompleteHelper::instance().hideHelper(this);
        LLScriptAutocompleteHelper::instance().hideParamHint(this);
    }
}
