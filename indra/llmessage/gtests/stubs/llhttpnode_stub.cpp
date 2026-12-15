/**
 * @file llhttpnode_stub.cpp
 * @brief Unit-test stub of LLHTTPNode (llhttpnode.cpp).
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

#include "llhttpnode.h"

const std::string CONTEXT_HEADERS("headers");
const std::string CONTEXT_PATH("path");
const std::string CONTEXT_QUERY_STRING("query-string");
const std::string CONTEXT_REQUEST("request");
const std::string CONTEXT_RESPONSE("response");
const std::string CONTEXT_VERB("verb");
const std::string CONTEXT_WILDCARD("wildcard");

class LLHTTPNode::Impl
{
};

#define LL_HTTPNODE_STUB(function) LL_UNIT_STUB("llhttpnode", function)

LLHTTPNode::LLHTTPNode() : impl(*new Impl) {}
LLHTTPNode::~LLHTTPNode() { delete &impl; }

LLSD LLHTTPNode::simpleGet() const { LL_HTTPNODE_STUB("LLHTTPNode::simpleGet()"); return {}; }
LLSD LLHTTPNode::simplePut(const LLSD&) const { LL_HTTPNODE_STUB("LLHTTPNode::simplePut()"); return {}; }
LLSD LLHTTPNode::simplePost(const LLSD&) const { LL_HTTPNODE_STUB("LLHTTPNode::simplePost()"); return {}; }
LLSD LLHTTPNode::simpleDel(const LLSD&) const { LL_HTTPNODE_STUB("LLHTTPNode::simpleDel()"); return {}; }
void LLHTTPNode::get(ResponsePtr, const LLSD&) const { LL_HTTPNODE_STUB("LLHTTPNode::get()"); }
void LLHTTPNode::put(ResponsePtr, const LLSD&, const LLSD&) const { LL_HTTPNODE_STUB("LLHTTPNode::put()"); }
void LLHTTPNode::post(ResponsePtr, const LLSD&, const LLSD&) const { LL_HTTPNODE_STUB("LLHTTPNode::post()"); }
void LLHTTPNode::del(ResponsePtr, const LLSD&) const { LL_HTTPNODE_STUB("LLHTTPNode::del()"); }
void LLHTTPNode::options(ResponsePtr, const LLSD&) const { LL_HTTPNODE_STUB("LLHTTPNode::options()"); }
LLHTTPNode* LLHTTPNode::getChild(const std::string&, LLSD&) const { LL_HTTPNODE_STUB("LLHTTPNode::getChild()"); return nullptr; }
bool LLHTTPNode::handles(const LLSD&, LLSD&) const { LL_HTTPNODE_STUB("LLHTTPNode::handles()"); return false; }
bool LLHTTPNode::validate(const std::string&, LLSD&) const { LL_HTTPNODE_STUB("LLHTTPNode::validate()"); return false; }
const LLHTTPNode* LLHTTPNode::traverse(const std::string&, LLSD&) const { LL_HTTPNODE_STUB("LLHTTPNode::traverse()"); return nullptr; }
void LLHTTPNode::addNode(const std::string&, LLHTTPNode*) { LL_HTTPNODE_STUB("LLHTTPNode::addNode()"); }
LLSD LLHTTPNode::allNodePaths() const { LL_HTTPNODE_STUB("LLHTTPNode::allNodePaths()"); return {}; }
const LLHTTPNode* LLHTTPNode::rootNode() const { LL_HTTPNODE_STUB("LLHTTPNode::rootNode()"); return nullptr; }
const LLHTTPNode* LLHTTPNode::findNode(const std::string&) const { LL_HTTPNODE_STUB("LLHTTPNode::findNode()"); return nullptr; }
void LLHTTPNode::describe(Description&) const { LL_HTTPNODE_STUB("LLHTTPNode::describe()"); }
const LLChainIOFactory* LLHTTPNode::getProtocolHandler() const { LL_HTTPNODE_STUB("LLHTTPNode::getProtocolHandler()"); return nullptr; }

LLHTTPNode::Response::~Response() {}
void LLHTTPNode::Response::notFound(const std::string&) { LL_HTTPNODE_STUB("Response::notFound(message)"); }
void LLHTTPNode::Response::notFound() { LL_HTTPNODE_STUB("Response::notFound()"); }
void LLHTTPNode::Response::methodNotAllowed() { LL_HTTPNODE_STUB("Response::methodNotAllowed()"); }
void LLHTTPNode::Response::statusUnknownError(S32) { LL_HTTPNODE_STUB("Response::statusUnknownError()"); }
void LLHTTPNode::Response::addHeader(const std::string&, const std::string&) { LL_HTTPNODE_STUB("Response::addHeader()"); }
