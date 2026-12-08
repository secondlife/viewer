/**
 * @file   lllogininstance_test.cpp
 * @brief  Unit tests of LLLoginInstance (lllogininstance.cpp).
 *
 * $LicenseInfo:firstyear=2008&license=viewerlgpl$
 * Second Life Viewer Source Code
 * Copyright (C) 2010-2026, Linden Research, Inc.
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

// LLLoginInstance drives a login through LLLogin, reacting to the events
// LLLogin posts.  Here LLLogin is a double that records what it's asked to
// do and posts nothing itself: the tests post LLLogin's events on its pump.
// The rest of the viewer it calls is stubbed below; the stubs that should
// never be called fail the test.  (llversioninfo.cpp is built in.)

#include "llviewerprecompiledheaders.h"

#include "llgtest.h"
#include "newview_stub.h"

#include "lllogininstance.h"

#include "llappviewer.h"
#include "llfloaterreg.h"
#include "llhasheduniqueid.h"
#include "lllogin.h"
#include "llmachineid.h"
#include "llnotifications.h"
#include "llnotificationsutil.h"
#include "llprogressview.h"
#include "llsecapi.h"
#include "llslurl.h"
#include "llstartup.h"
#include "lltrans.h"
#include "lluicolortable.h"
#include "llversioninfo.h"
#include "llviewercontrol.h"
#include "llviewernetwork.h"
#include "llviewerwindow.h"

#include "llevents.h"

#include <functional>
#include <string>

#if defined(LL_WINDOWS)
#pragma warning(disable: 4355) // using 'this' in base-class ctor initializer expr
#endif

namespace
{

const std::string VIEWERLOGIN_URI("viewerlogin_uri");

// What the doubles below were asked to do.
struct Recorded
{
    // LLLogin
    std::string login_uri;
    LLSD        login_creds;
    bool        disconnected{ false };
    // LLFloaterReg::showInstance() (the TOS and critical message dialogs)
    std::string  dialog;
    LLSD         dialog_key;
    LLEventPump* dialog_reply_pump{ nullptr };
    // LLNotificationsUtil::add()
    std::string                                    notification;
    LLSD                                           notification_args;
    std::function<void(const LLSD&, const LLSD&)>  notification_responder;
};

Recorded sRecorded;

LLEventStream sLoginPump("test_login_pump");

} // namespace

/*---------------------------- LLLogin double -----------------------------*/

class LLLogin::Impl
{
};
LLLogin::LLLogin() {}
LLLogin::~LLLogin() {}
LLEventPump& LLLogin::getEventPump() { return sLoginPump; }
void LLLogin::connect(const std::string& uri, const LLSD& credentials)
{
    sRecorded.login_uri   = uri;
    sRecorded.login_creds = credentials;
}
void LLLogin::disconnect() { sRecorded.disconnected = true; }

/*----------------------- the rest of the viewer --------------------------*/

LLSLURL LLStartUp::sStartSLURL;
LLSLURL& LLStartUp::getStartSLURL() { return sStartSLURL; }
std::string LLStartUp::getUserId() { return ""; }

// LLLoginInstance calls gViewerWindow->setShowProgress() (when reconnecting,
// unconditionally), and these doubles don't use 'this', so gViewerWindow
// needn't point to one.
LLViewerWindow* gViewerWindow;
void LLViewerWindow::setShowProgress(bool) {}
LLProgressView* LLViewerWindow::getProgressView() const { return nullptr; }

void LLProgressView::setText(const std::string&) { LL_UNIT_STUB("llprogressview", "LLProgressView::setText()"); }
void LLProgressView::setPercent(float) { LL_UNIT_STUB("llprogressview", "LLProgressView::setPercent()"); }
void LLProgressView::setMessage(const std::string&) { LL_UNIT_STUB("llprogressview", "LLProgressView::setMessage()"); }

std::string LLTrans::getString(std::string_view, const LLStringUtil::format_map_t&, bool)
{
    return "test_trans";
}

LLSD LLCredential::getLoginParams()
{
    LLSD result = LLSD::emptyMap();
    result["passwd"] = "$1$testpasssd";
    result["first"]  = "myfirst";
    result["last"]   = "mylast";
    return result;
}
void LLCredential::identifierType(std::string&) {}
void LLCredential::authenticatorType(std::string&) {}

LLNotificationPtr LLNotificationsUtil::add(const std::string& name, const LLSD& substitutions, const LLSD&,
                                           std::function<void(const LLSD&, const LLSD&)> functor)
{
    sRecorded.notification           = name;
    sRecorded.notification_args      = substitutions;
    sRecorded.notification_responder = functor;
    return LLNotificationPtr();
}

LLNotificationPtr LLNotificationsUtil::add(const std::string& name, const LLSD& args)
{
    sRecorded.notification      = name;
    sRecorded.notification_args = args;
    return LLNotificationPtr();
}

S32 LLNotification::getSelectedOption(const LLSD&, const LLSD& response)
{
    return response.asInteger();
}

LLGridManager::LLGridManager() : mIsInProductionGrid(false) {}
LLGridManager::~LLGridManager() {}
void LLGridManager::getLoginURIs(std::vector<std::string>& uris) { uris.push_back(VIEWERLOGIN_URI); }
std::string LLGridManager::getGridId(const std::string&) { return {}; }
bool LLGridManager::isInProductionGrid() { return false; }
bool LLGridManager::addGrid(LLSD&)
{
    LL_UNIT_STUB("llviewernetwork", "LLGridManager::addGrid()");
    return true;
}
void LLGridManager::addSystemGrid(const std::string&, const std::string&, const std::string&, const std::string&,
                                  const std::string&, const std::string&, const std::string&, const std::string&)
{
    LL_UNIT_STUB("llviewernetwork", "LLGridManager::addSystemGrid()");
}
std::map<std::string, std::string> LLGridManager::getKnownGrids()
{
    LL_UNIT_STUB("llviewernetwork", "LLGridManager::getKnownGrids()");
    return {};
}
void LLGridManager::setGridChoice(const std::string&) { LL_UNIT_STUB("llviewernetwork", "LLGridManager::setGridChoice()"); }
std::string LLGridManager::getSLURLBase(const std::string&) { return "myslurl"; }
std::string LLGridManager::getAppSLURLBase(const std::string&) { return "myappslurl"; }

// Settings: every BOOL is false, every string "test_string".
LLControlGroup gSavedSettings("Global");
LLControlGroup::LLControlGroup(const std::string& name) : LLInstanceTracker<LLControlGroup, std::string>(name) {}
LLControlGroup::~LLControlGroup() {}
bool LLControlGroup::getBOOL(std::string_view) { return false; }
void LLControlGroup::setBOOL(std::string_view, bool) {}
F32 LLControlGroup::getF32(std::string_view) { return 0.f; }
std::string LLControlGroup::getString(std::string_view) { return "test_string"; }
void LLControlGroup::setString(std::string_view, const std::string&) {}
U32 LLControlGroup::saveToFile(const std::string&, bool)
{
    LL_UNIT_STUB("llcontrol", "LLControlGroup::saveToFile()");
    return 1;
}
LLControlVariable* LLControlGroup::declareBOOL(const std::string&, bool, const std::string&, LLControlVariable::ePersist)
{
    LL_UNIT_STUB("llcontrol", "LLControlGroup::declareBOOL()");
    return nullptr;
}
LLControlVariable* LLControlGroup::declareString(const std::string&, const std::string&, const std::string&,
                                                 LLControlVariable::ePersist)
{
    LL_UNIT_STUB("llcontrol", "LLControlGroup::declareString()");
    return nullptr;
}

void LLUIColorTable::saveUserSettings() const { LL_UNIT_STUB("lluicolortable", "LLUIColorTable::saveUserSettings()"); }

bool llHashedUniqueID(unsigned char* id)
{
    memcpy(id, "66666666666666666666666666666666", MD5HEX_STR_SIZE);
    return true;
}

LLAppViewer* LLAppViewer::sInstance = nullptr;
void LLAppViewer::forceQuit() { LL_UNIT_STUB("llappviewer", "LLAppViewer::forceQuit()"); }

// There's no secure store: LLLoginInstance carries on without one.
LLPointer<LLSecAPIHandler> gSecAPIHandler;

// The TOS and critical message dialogs.
LLFloater* LLFloaterReg::showInstance(std::string_view name, const LLSD& key, bool)
{
    sRecorded.dialog            = name;
    sRecorded.dialog_key        = key;
    sRecorded.dialog_reply_pump = &LLEventPumps::instance().obtain(key["reply_pump"]);
    return nullptr;
}

unsigned char gMACAddress[MAC_ADDRESS_BYTES] = { 77, 21, 46, 31, 89, 2 };
S32 LLMachineID::getUniqueID(unsigned char* unique_id, size_t len)
{
    memcpy(unique_id, gMACAddress, len);
    return 1;
}
S32 LLMachineID::getLegacyID(unsigned char*, size_t)
{
    return 0;
}

std::string xml_escape_string(const std::string& in)
{
    return in;
}

/*--------------------------------- tests ---------------------------------*/

namespace
{

class NullNotifications : public LLNotificationsInterface
{
public:
    LLNotificationPtr add(const std::string&, const LLSD&, const LLSD&, LLNotificationFunctorRegistry::ResponseFunctor) override
    {
        ADD_FAILURE() << "unexpected notification through the notifications interface";
        return LLNotificationPtr();
    }
};

// LLLoginInstance is a singleton, so it carries over from test to test;
// each test starts a new attempt with connect().
class LLLoginInstanceTest : public ::testing::Test
{
protected:
    void SetUp() override
    {
        sRecorded = Recorded();
        login().setNotificationsInterface(&mNotifications);
        login().setPlatformInfo("win", "1.3.5", "Windows Bogus Version 100.6.6.6");

        LLSD identifier;
        identifier["type"]       = "agent";
        identifier["first_name"] = "testfirst";
        identifier["last_name"]  = "testlast";
        LLSD authenticator;
        authenticator["passwd"] = "testpass";
        mCredential = new LLCredential();
        mCredential->setCredentialData(identifier, authenticator);
    }

    void TearDown() override
    {
        // Don't leave the singleton pointing at this test's notifications, or
        // listening for a dialog a failed test didn't answer.
        login().setNotificationsInterface(nullptr);
        LLEventPumps::instance().obtain("lllogininstance_tos_callback").stopListening("lllogininstance_tos");
    }

    static LLLoginInstance& login() { return *LLLoginInstance::getInstance(); }

    // Posts an event from LLLogin.
    static void post(const std::string& state, const std::string& change, const LLSD& data = LLSD())
    {
        LLSD event;
        event["state"]         = state;
        event["change"]        = change;
        event["progress"]      = state == "online" ? 1.0 : 0.0;
        event["transfer_rate"] = 7;
        event["data"]          = data;
        sLoginPump.post(event);
    }

    static void fail(const std::string& reason)
    {
        LLSD data;
        data["reason"] = reason;
        post("offline", "fail.login", data);
    }

    // Neither succeeded nor failed: still trying.
    static bool inProgress() { return !login().authSuccess() && !login().authFailure(); }

    static LLSD params() { return sRecorded.login_creds["params"]; }

    NullNotifications       mNotifications;
    LLPointer<LLCredential> mCredential;
};

} // namespace

TEST_F(LLLoginInstanceTest, SuccessThenDisconnect)
{
    login().connect(mCredential);
    EXPECT_EQ(sRecorded.login_uri, VIEWERLOGIN_URI) << "connects to the grid's login URI by default";
    EXPECT_TRUE(inProgress());

    post("online", "connect", "test_data");
    EXPECT_TRUE(login().authSuccess());
    EXPECT_EQ(login().getResponse().asString(), "test_data");

    login().disconnect();
    EXPECT_TRUE(sRecorded.disconnected);

    post("offline", "disconnect", "test_data");
    EXPECT_FALSE(login().authSuccess());
}

// What LLLoginInstance asks LLLogin to send.
TEST_F(LLLoginInstanceTest, LoginRequest)
{
    login().connect("testing-uri", mCredential);
    EXPECT_EQ(sRecorded.login_uri, "testing-uri");
    EXPECT_EQ(sRecorded.login_creds["method"].asString(), "login_to_simulator");

    LLSD p = params();
    // From the credential.
    EXPECT_EQ(p["first"].asString(), "myfirst");
    EXPECT_EQ(p["last"].asString(), "mylast");
    EXPECT_EQ(p["passwd"].asString(), "$1$testpasssd");
    // Not agreed until the user agrees.
    EXPECT_FALSE(p["agree_to_tos"].asBoolean());
    EXPECT_FALSE(p["read_critical"].asBoolean());
    // About the viewer.
    EXPECT_EQ(p["version"].asString(), LLVersionInfo::instance().getVersion());
    EXPECT_EQ(p["channel"].asString(), LLVersionInfo::instance().getChannel());
    EXPECT_EQ(p["platform"].asString(), "win");
    EXPECT_EQ(p["platform_version"].asString(), "1.3.5");
    EXPECT_EQ(p["platform_string"].asString(), "Windows Bogus Version 100.6.6.6");
    EXPECT_EQ(p["mac"].asString(), std::string(MD5HEX_STR_SIZE - 1, '6'));
    // The MFAHash setting is used when there's no secure store.
    EXPECT_EQ(p["mfa_hash"].asString(), "test_string");

    bool asks_for_inventory = false;
    bool asks_for_god       = false;
    for (const LLSD& option : llsd::inArray(sRecorded.login_creds["options"]))
    {
        asks_for_inventory |= option.asString() == "inventory-root";
        asks_for_god |= option.asString() == "god-connect";
    }
    EXPECT_TRUE(asks_for_inventory);
    EXPECT_FALSE(asks_for_god) << "ConnectAsGod is off";
}

TEST_F(LLLoginInstanceTest, BadCredentialsFail)
{
    login().connect(mCredential);
    fail("key");
    EXPECT_TRUE(login().authFailure());
}

/*---------------------- terms of service, and critical messages ----------------------*/

// The user has to agree to the terms of service: declining ends the attempt.
TEST_F(LLLoginInstanceTest, DecliningTOSFails)
{
    login().connect("testing-uri", mCredential);
    fail("tos");
    EXPECT_EQ(sRecorded.dialog, "message_tos");
    ASSERT_NE(sRecorded.dialog_reply_pump, nullptr) << "the dialog has nowhere to reply";
    EXPECT_TRUE(inProgress()) << "waiting for the user";

    sRecorded.dialog_reply_pump->post(false);
    EXPECT_TRUE(login().authFailure());
}

// Agreeing reconnects, saying so.
TEST_F(LLLoginInstanceTest, AgreeingToTOSReconnects)
{
    login().connect("testing-uri", mCredential);
    fail("tos");
    ASSERT_NE(sRecorded.dialog_reply_pump, nullptr);

    sRecorded.login_uri.clear();
    sRecorded.dialog_reply_pump->post(true);
    EXPECT_TRUE(params()["agree_to_tos"].asBoolean());
    EXPECT_TRUE(inProgress());
    // The reconnection goes to the grid's login URI, not the one connect()
    // was given.
    EXPECT_EQ(sRecorded.login_uri, VIEWERLOGIN_URI);

    // A later attempt has to agree again.
    fail("key");
    EXPECT_TRUE(login().authFailure());
    login().connect("testing-uri", mCredential);
    EXPECT_FALSE(params()["agree_to_tos"].asBoolean());
}

TEST_F(LLLoginInstanceTest, ReadingCriticalMessageReconnects)
{
    login().connect("testing-uri", mCredential);
    LLSD data;
    data["reason"]      = "critical";
    data["message"]     = "Read this";
    data["error_code"]  = 42;
    data["certificate"] = "cert";
    post("offline", "fail.login", data);

    EXPECT_EQ(sRecorded.dialog, "message_critical");
    EXPECT_EQ(sRecorded.dialog_key["message"].asString(), "Read this");
    EXPECT_EQ(sRecorded.dialog_key["error_code"].asInteger(), 42);
    EXPECT_EQ(sRecorded.dialog_key["certificate"].asString(), "cert");
    ASSERT_NE(sRecorded.dialog_reply_pump, nullptr);

    sRecorded.dialog_reply_pump->post(true);
    EXPECT_TRUE(params()["read_critical"].asBoolean());
    EXPECT_TRUE(inProgress());

    // A later attempt has to read it again.
    fail("key");
    EXPECT_TRUE(login().authFailure());
    login().connect("testing-uri", mCredential);
    EXPECT_FALSE(params()["read_critical"].asBoolean());
}

/*------------------------------ other failures ------------------------------*/

// A login refused for an update tells the user where to get it; the attempt
// fails when they've seen that.
TEST_F(LLLoginInstanceTest, RequiredUpdateTellsTheUser)
{
    login().connect(mCredential);
    LLSD data;
    data["reason"]                 = "update";
    data["message_args"]["VERSION"] = "9.9.9";
    post("offline", "fail.login", data);

    EXPECT_EQ(sRecorded.notification, "RequiredUpdate");
    EXPECT_EQ(sRecorded.notification_args["VERSION"].asString(), "9.9.9");
    // With no release notes URL yet, it's built from the base URL (here
    // LLTrans's "test_trans") and the version.
    EXPECT_EQ(sRecorded.notification_args["URL"].asString(), "test_trans/9.9.9.html");
    EXPECT_TRUE(inProgress()) << "waiting for the user";

    ASSERT_TRUE(sRecorded.notification_responder);
    sRecorded.notification_responder(LLSD(), LLSD());
    EXPECT_TRUE(login().authFailure());
}

// A failure with no reason or message LLLoginInstance knows is reported as
// unknown; the attempt fails when the user has seen that.
TEST_F(LLLoginInstanceTest, UnknownFailureTellsTheUser)
{
    login().connect(mCredential);
    fail("something new");

    EXPECT_EQ(sRecorded.notification, "LoginFailedUnknown");
    EXPECT_TRUE(inProgress());

    ASSERT_TRUE(sRecorded.notification_responder);
    sRecorded.notification_responder(LLSD(), LLSD());
    EXPECT_TRUE(login().authFailure());
}

// An "indeterminate" event (a redirect, which LLLogin follows) shows its
// message as progress.
TEST_F(LLLoginInstanceTest, IndeterminateShowsProgress)
{
    LLSD progress;
    LLTempBoundListener listener = LLEventPumps::instance().obtain("LLProgressView").listen(
        "test_progress", [&progress](const LLSD& event) { progress = event; return false; });

    login().connect(mCredential);
    LLSD data;
    data["message"] = "Redirecting";
    post("offline", "indeterminate", data);

    EXPECT_EQ(progress["desc"].asString(), "Redirecting");
    EXPECT_TRUE(inProgress());
}
