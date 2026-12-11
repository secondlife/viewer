/**
 * @file message_test.cpp
 * @date 2007-04
 * @brief LLDataPacker test cases.
 *
 * $LicenseInfo:firstyear=2007&license=viewerlgpl$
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

#include "support/llcommontest.h"

#include "llhttpconstants.h"
#include "llapr.h"
#include "llmessageconfig.h"
#include "llsdserialize.h"
#include "message.h"
#include "message_prehash.h"

#include <sstream>

namespace
{
    struct Response : public LLHTTPNode::Response
    {
        virtual void result(const LLSD&) {}
        virtual void status(S32 code, const std::string& message)
        {
            mStatus = code;
        }
        virtual void extendedResult(S32 code, const std::string& message, const LLSD& headers) { }
        virtual void extendedResult(S32 code, const LLSD& result, const LLSD& headers) { }
        S32 mStatus;
    };
}

class LLMessageSystemTest : public ::testing::Test
{
protected:
    std::string mTestConfigDir;
    std::string mSep;

    void SetUp() override
    {
        static bool init = false;
        if(!init)
        {
            ll_init_apr();
            //init_prehash_data();
            init = true;
        }
        const F32 circuit_heartbeat_interval=5;
        const F32 circuit_timeout=100;


        // currently test disconnected message system
        start_messaging_system("notafile", 13035,
                               1,
                               0,
                               0,
                               false,
                               "notasharedsecret",
                               NULL,
                               false,
                               circuit_heartbeat_interval,
                               circuit_timeout
                               );
        // generate temp dir
        std::ostringstream ostr;
#if LL_WINDOWS
        mSep = "\\";
        ostr << "C:" << mSep;
#else
        mSep = "/";
        ostr << mSep << "tmp" << mSep;
#endif
        LLUUID random;
        random.generate();
        ostr << "message-test-" << random;
        mTestConfigDir = ostr.str();
        LLFile::mkdir(mTestConfigDir);
        writeConfigFile(LLSD());
        LLMessageConfig::initClass("simulator", ostr.str());
    }

    void TearDown() override
    {
        // not end_messaging_system()
        delete static_cast<LLMessageSystem*>(gMessageSystem);
        gMessageSystem = NULL;

        // rm contents of temp dir
        std::ostringstream ostr;
        ostr << mTestConfigDir << mSep << "message.xml";
        int rmfile = LLFile::remove(ostr.str());
        EXPECT_EQ(rmfile, 0) << "rmfile value";

        // rm temp dir
        int rmdir = LLFile::remove(mTestConfigDir);
        EXPECT_EQ(rmdir, 0) << "rmdir value";
    }

    void writeConfigFile(const LLSD& config)
    {
        std::string ostr(mTestConfigDir + mSep + "message.xml");
        llofstream file(ostr.c_str());
        if (file.is_open())
        {
            LLSDSerialize::toPrettyXML(config, file);
        }
        file.close();
    }
};

// dispatch unknown message
TEST_F(LLMessageSystemTest, DispatchUnknownMessage)
{
    const char* name = "notamessasge";
    const LLSD message;
    const LLPointer<Response> response = new Response();
    gMessageSystem->dispatch(name, message, response);
    EXPECT_EQ(response->mStatus, HTTP_NOT_FOUND);
}
