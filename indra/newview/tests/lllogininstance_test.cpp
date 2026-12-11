/**
 * @file   lllogininstance_test.cpp
 * @brief  Test for lllogininstance.cpp.
 *
 * $LicenseInfo:firstyear=2008&license=viewerlgpl$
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

// Precompiled header
#include "../llviewerprecompiledheaders.h"
// Own header
#include "../llsecapi.h"
#include "../llviewernetwork.h"
#include "../lllogininstance.h"

 // Needed for Auth Test
 #include "../llhasheduniqueid.h"

// STL headers
// std headers
// external library headers
// other Linden headers
#include "../test/lltut.h"
#include "llevents.h"
#include "llnotificationsutil.h"
#include "lltrans.h"
#include "workqueue.h"

#include <functional>
#include <map>
#include <set>

#if defined(LL_WINDOWS)
#pragma warning(disable: 4355)      // using 'this' in base-class ctor initializer expr
#pragma warning(disable: 4702)      // disable 'unreachable code' so we can safely use skip().
#endif

// Constants
const std::string VIEWERLOGIN_URI("viewerlogin_uri");
const std::string VIEWERLOGIN_GRIDLABEL("viewerlogin_grid");

const std::string APPVIEWER_SERIALNUMBER("appviewer_serialno");

const std::string VIEWERLOGIN_CHANNEL("invalid_channel");
const std::string VIEWERLOGIN_VERSION("invalid_version");

// Link seams.

//-----------------------------------------------------------------------------
static LLEventStream gTestPump("test_pump");

#include "../llslurl.h"
#include "../llstartup.h"
LLSLURL LLStartUp::sStartSLURL;
LLSLURL& LLStartUp::getStartSLURL() { return sStartSLURL; }
std::string LLStartUp::getUserId() { return ""; };

#include "lllogin.h"

static std::string gLoginURI;
static LLSD gLoginCreds;
static bool gDisconnectCalled = false;
static int gConnectCount = 0;

#include "../llviewerwindow.h"
void LLViewerWindow::setShowProgress(bool show) {}
LLProgressView * LLViewerWindow::getProgressView(void) const { return 0; }

LLViewerWindow* gViewerWindow;

std::string LLTrans::getString(std::string_view xml_desc, const LLStringUtil::format_map_t& args, bool def_string)
{
    return std::string("test_trans");
}

// Strings the stubbed LLTrans knows, by name. findString() fails for any other name, so
// tests can exercise the fallback for a message_id this viewer doesn't have.
static std::map<std::string, std::string, std::less<>> gKnownStrings;

bool LLTrans::findString(std::string& result, std::string_view xml_desc, const LLSD& args)
{
    auto found = gKnownStrings.find(xml_desc);
    if (found == gKnownStrings.end())
    {
        return false;
    }
    result = found->second;
    // substitute [KEY] from args, so tests can see message_args were passed through
    for (LLSD::map_const_iterator it = args.beginMap(); it != args.endMap(); ++it)
    {
        LLStringUtil::replaceString(result, "[" + it->first + "]", it->second.asString());
    }
    return true;
}

class LLLogin::Impl
{
};
LLLogin::LLLogin() {}
LLLogin::~LLLogin() {}
LLEventPump& LLLogin::getEventPump() { return gTestPump; }
void LLLogin::connect(const std::string& uri, const LLSD& credentials)
{
    gLoginURI = uri;
    gLoginCreds = credentials;
    ++gConnectCount;
}

void LLLogin::disconnect()
{
    gDisconnectCalled = true;
}

LLSD LLCredential::getLoginParams()
{
    LLSD result = LLSD::emptyMap();

    // legacy credential
    result["passwd"] = "$1$testpasssd";
    result["first"] = "myfirst";
    result["last"] ="mylast";
    return result;
}
void LLCredential::identifierType(std::string &idType)
{
}

void LLCredential::authenticatorType(std::string &idType)
{
}

// The last notification shown through LLNotificationsUtil, and how many have been shown.
static std::string gNotifyName;
static LLSD gNotifyArgs;
static std::function<void (const LLSD&, const LLSD&)> gNotifyFunctor;
static int gNotifyCount = 0;

LLNotificationPtr LLNotificationsUtil::add(const std::string& name,
                                           const LLSD& substitutions,
                                           const LLSD& payload,
                                           std::function<void (const LLSD&, const LLSD&)> functor)
{
    gNotifyName = name;
    gNotifyArgs = substitutions;
    gNotifyFunctor = functor;
    ++gNotifyCount;
    return LLNotificationPtr((LLNotification*)NULL);
}

LLNotificationPtr LLNotificationsUtil::add(const std::string& name, const LLSD& args)
{
    return LLNotificationPtr((LLNotification*)NULL);
}

//-----------------------------------------------------------------------------
#include "../llviewernetwork.h"
LLGridManager::~LLGridManager()
{
}

bool LLGridManager::addGrid(LLSD& grid_data)
{
    return true;
}
LLGridManager::LLGridManager()
:
    mIsInProductionGrid(false)
{
}

void LLGridManager::getLoginURIs(std::vector<std::string>& uris)
{
    uris.push_back(VIEWERLOGIN_URI);
}

void LLGridManager::addSystemGrid(const std::string& label,
                                  const std::string& name,
                                  const std::string& login,
                                  const std::string& helper,
                                  const std::string& login_page,
                                  const std::string& update_url_base,
                                  const std::string& web_profile_url,
                                  const std::string& login_id)
{
}
std::map<std::string, std::string> LLGridManager::getKnownGrids()
{
    std::map<std::string, std::string> result;
    return result;
}

void LLGridManager::setGridChoice(const std::string& grid_name)
{
}

bool LLGridManager::isInProductionGrid()
{
    return false;
}

std::string LLGridManager::getSLURLBase(const std::string& grid_name)
{
    return "myslurl";
}
std::string LLGridManager::getAppSLURLBase(const std::string& grid_name)
{
    return "myappslurl";
}
std::string LLGridManager::getGridId(const std::string& grid)
{
    return std::string();
}

//-----------------------------------------------------------------------------
#include "../llviewercontrol.h"
LLControlGroup gSavedSettings("Global");

LLControlGroup::LLControlGroup(const std::string& name) :
    LLInstanceTracker<LLControlGroup, std::string>(name){}
LLControlGroup::~LLControlGroup() {}
void LLControlGroup::setBOOL(std::string_view name, bool val) {}
// settings whose getBOOL() returns true; every other one is false
static std::set<std::string, std::less<>> gTrueSettings;
bool LLControlGroup::getBOOL(std::string_view name) { return gTrueSettings.find(name) != gTrueSettings.end(); }
F32 LLControlGroup::getF32(std::string_view name) { return 0.0f; }
U32 LLControlGroup::saveToFile(const std::string& filename, bool nondefault_only) { return 1; }
void LLControlGroup::setString(std::string_view name, const std::string& val) {}
std::string LLControlGroup::getString(std::string_view name) { return "test_string"; }
LLControlVariable* LLControlGroup::declareBOOL(const std::string& name, bool initial_val, const std::string& comment, LLControlVariable::ePersist persist) { return NULL; }
LLControlVariable* LLControlGroup::declareString(const std::string& name, const std::string &initial_val, const std::string& comment, LLControlVariable::ePersist persist) { return NULL; }

#include "lluicolortable.h"
void LLUIColorTable::saveUserSettings(void)const {}

//-----------------------------------------------------------------------------
#include "../llversioninfo.h"

bool llHashedUniqueID(unsigned char* id)
{
    memcpy( id, "66666666666666666666666666666666", MD5HEX_STR_SIZE );
    return true;
}

//-----------------------------------------------------------------------------
#include "../llappviewer.h"
void LLAppViewer::forceQuit(void) {}
LLAppViewer * LLAppViewer::sInstance = 0;

//-----------------------------------------------------------------------------
#include "llnotifications.h"
#include "llfloaterreg.h"
static std::string gTOSType;
static LLEventPump * gTOSReplyPump = NULL;

LLPointer<LLSecAPIHandler> gSecAPIHandler;

//static
LLFloater* LLFloaterReg::showInstance(std::string_view name, const LLSD& key, bool focus)
{
    gTOSType = name;
    gTOSReplyPump = &LLEventPumps::instance().obtain(key["reply_pump"]);
    return NULL;
}

//----------------------------------------------------------------------------
#include "../llprogressview.h"
void LLProgressView::setText(std::string const &){}
void LLProgressView::setPercent(float){}
void LLProgressView::setMessage(std::string const &){}

//-----------------------------------------------------------------------------
// LLNotifications
class MockNotifications : public LLNotificationsInterface
{
    std::function<void (const LLSD&, const LLSD&)> mResponder;
    int mAddedCount;

public:
    MockNotifications() :
        mResponder(0),
        mAddedCount(0)
    {
    }

    virtual ~MockNotifications() {}

    /* virtual */ LLNotificationPtr add(
                    const std::string& name,
                    const LLSD& substitutions,
                    const LLSD& payload,
                    LLNotificationFunctorRegistry::ResponseFunctor functor)
    {
        mResponder = functor;
        mAddedCount++;
        return LLNotificationPtr((LLNotification*)NULL);
    }

    void sendYesResponse()
    {
        LLSD notification;
        LLSD response;
        response = 1;
        mResponder(notification, response);
    }

    void sendNoResponse()
    {
        LLSD notification;
        LLSD response;
        response = 2;
        mResponder(notification, response);
    }

    void sendBogusResponse()
    {
        LLSD notification;
        LLSD response;
        response = 666;
        mResponder(notification, response);
    }

    int addedCount() { return mAddedCount; }
};

S32 LLNotification::getSelectedOption(const LLSD& notification, const LLSD& response)
{
    return response.asInteger();
}

//-----------------------------------------------------------------------------
#include "../llmachineid.h"
unsigned char gMACAddress[MAC_ADDRESS_BYTES] = {77,21,46,31,89,2};

S32 LLMachineID::getUniqueID(unsigned char *unique_id, size_t len)
{
    memcpy(unique_id, gMACAddress, len);
    return 1;
}
S32 LLMachineID::getLegacyID(unsigned char *unique_id, size_t len)
{
    return 0;
}
//-----------------------------------------------------------------------------
// misc
std::string xml_escape_string(const std::string& in)
{
    return in;
}

/*****************************************************************************
*   TUT
*****************************************************************************/
namespace tut
{
    struct lllogininstance_data
    {
        lllogininstance_data() :
            logininstance(LLLoginInstance::getInstance()),
            // LLLoginInstance posts the MFA prompt to the main loop; runMainLoop() runs it
            mainloop("mainloop")
        {
            // Global initialization
            gLoginURI.clear();
            gLoginCreds.clear();
            gDisconnectCalled = false;
            gConnectCount = 0;

            gNotifyName.clear();
            gNotifyArgs.clear();
            gNotifyFunctor = nullptr;
            gNotifyCount = 0;
            gKnownStrings.clear();
            gTrueSettings.clear();

            gTOSType = ""; // Set to invalid value.
            gTOSReplyPump = 0; // clear the callback.


            gSavedSettings.declareBOOL("NoInventoryLibrary", false, "", LLControlVariable::PERSIST_NO);
            gSavedSettings.declareBOOL("ConnectAsGod", false, "", LLControlVariable::PERSIST_NO);
            gSavedSettings.declareBOOL("UseDebugMenus", false, "", LLControlVariable::PERSIST_NO);
            gSavedSettings.declareString("ClientSettingsFile", "test_settings.xml", "", LLControlVariable::PERSIST_NO);
            gSavedSettings.declareString("NextLoginLocation", "", "", LLControlVariable::PERSIST_NO);
            gSavedSettings.declareBOOL("LoginLastLocation", false, "", LLControlVariable::PERSIST_NO);
            gSavedSettings.declareBOOL("CmdLineSkipUpdater", true, "", LLControlVariable::PERSIST_NO);

            LLSD authenticator = LLSD::emptyMap();
            LLSD identifier = LLSD::emptyMap();
            identifier["type"] = "agent";
            identifier["first_name"] = "testfirst";
            identifier["last_name"] = "testlast";
            authenticator["passwd"] = "testpass";
            agentCredential = new LLCredential();
            agentCredential->setCredentialData(identifier, authenticator);

            authenticator = LLSD::emptyMap();
            identifier = LLSD::emptyMap();
            identifier["type"] = "account";
            identifier["username"] = "testuser";
            authenticator["secret"] = "testsecret";
            accountCredential = new LLCredential();
            accountCredential->setCredentialData(identifier, authenticator);

            logininstance->setNotificationsInterface(&notifications);
            logininstance->setPlatformInfo("win", "1.3.5", "Windows Bogus Version 100.6.6.6");
        }

        LLLoginInstance* logininstance;
        LLPointer<LLCredential> agentCredential;
        LLPointer<LLCredential> accountCredential;
        MockNotifications notifications;
        LL::WorkQueue mainloop;

        void runMainLoop()
        {
            mainloop.runPending();
        }

        // Post a login failure asking for an MFA code. An empty method leaves mfa_method out,
        // as a login that predates email MFA does.
        void postMFAChallenge(const std::string& method,
                              const std::string& message_id,
                              const std::string& message = std::string(),
                              const LLSD& message_args = LLSD())
        {
            LLSD response;
            response["state"] = "offline";
            response["change"] = "fail.login";
            response["progress"] = 0.0;
            response["transfer_rate"] = 7;
            response["data"]["reason"] = "mfa_challenge";
            response["data"]["message_id"] = message_id;
            if (!message.empty())
            {
                response["data"]["message"] = message;
            }
            if (message_args.isDefined())
            {
                response["data"]["message_args"] = message_args;
            }
            if (!method.empty())
            {
                response["data"]["mfa_method"] = method;
            }
            gTestPump.post(response);
            runMainLoop();
        }

        // Post a login failure asking the resident to accept the terms of service.
        void postTOSFailure()
        {
            LLSD response;
            response["state"] = "offline";
            response["change"] = "fail.login";
            response["progress"] = 0.0;
            response["transfer_rate"] = 7;
            response["data"]["reason"] = "tos";
            gTestPump.post(response);
        }

        // Answer the MFA prompt as if the resident clicked one of its buttons.
        void answerMFAPrompt(const std::string& button, const std::string& token = std::string())
        {
            LLSD response;
            response[button] = true;
            response["token"] = token;
            gNotifyFunctor(LLSD(), response);
        }
    };

    typedef test_group<lllogininstance_data> lllogininstance_group;
    typedef lllogininstance_group::object lllogininstance_object;
    lllogininstance_group llsdmgr("LLLoginInstance");

    template<> template<>
    void lllogininstance_object::test<1>()
    {
        set_test_name("Test Simple Success And Disconnect");

        // Test default connect.
        logininstance->connect(agentCredential);

        ensure_equals("Default connect uri", gLoginURI, VIEWERLOGIN_URI);

        // Dummy success response.
        LLSD response;
        response["state"] = "online";
        response["change"] = "connect";
        response["progress"] = 1.0;
        response["transfer_rate"] = 7;
        response["data"] = "test_data";

        gTestPump.post(response);

        ensure("Success response", logininstance->authSuccess());
        ensure_equals("Test Response Data", logininstance->getResponse().asString(), "test_data");

        logininstance->disconnect();

        ensure_equals("Called Login Module Disconnect", gDisconnectCalled, true);

        response.clear();
        response["state"] = "offline";
        response["change"] = "disconnect";
        response["progress"] = 0.0;
        response["transfer_rate"] = 0;
        response["data"] = "test_data";

        gTestPump.post(response);

        ensure("Disconnected", !(logininstance->authSuccess()));
    }

    template<> template<>
    void lllogininstance_object::test<2>()
    {
        set_test_name("Test User TOS/Critical message Interaction");

        const std::string test_uri = "testing-uri";

        // Test default connect.
        logininstance->connect(test_uri, agentCredential);

        // connect should call LLLogin::connect to init gLoginURI and gLoginCreds.
        ensure_equals("Default connect uri", gLoginURI, "testing-uri");
        ensure_equals("Default for agree to tos", gLoginCreds["params"]["agree_to_tos"].asBoolean(), false);
        ensure_equals("Default for read critical", gLoginCreds["params"]["read_critical"].asBoolean(), false);

        // TOS failure response.
        LLSD response;
        response["state"] = "offline";
        response["change"] = "fail.login";
        response["progress"] = 0.0;
        response["transfer_rate"] = 7;
        response["data"]["reason"] = "tos";
        gTestPump.post(response);

        ensure_equals("TOS Dialog type", gTOSType, "message_tos");
        ensure("TOS callback given", gTOSReplyPump != 0);
        gTOSReplyPump->post(false); // Call callback denying TOS.
        ensure("No TOS, failed auth", logininstance->authFailure());

        // Start again.
        logininstance->connect(test_uri, agentCredential);
        gTestPump.post(response); // Fail for tos again.
        gTOSReplyPump->post(true); // Accept tos, should reconnect w/ agree_to_tos.
        ensure_equals("Accepted agree to tos", gLoginCreds["params"]["agree_to_tos"].asBoolean(), true);
        ensure("Incomplete login status", !logininstance->authFailure() && !logininstance->authSuccess());

        // Fail connection, attempt connect again.
        // The new request should have reset agree to tos to default.
        response["data"]["reason"] = "key"; // bad creds.
        gTestPump.post(response);
        ensure("TOS auth failure", logininstance->authFailure());

        logininstance->connect(test_uri, agentCredential);
        ensure_equals("Reset to default for agree to tos", gLoginCreds["params"]["agree_to_tos"].asBoolean(), false);

        // Critical Message failure response.
        logininstance->connect(test_uri, agentCredential);
        response["data"]["reason"] = "critical"; // Change response to "critical message"
        gTestPump.post(response);

        ensure_equals("TOS Dialog type", gTOSType, "message_critical");
        ensure("TOS callback given", gTOSReplyPump != 0);
        gTOSReplyPump->post(true);
        ensure_equals("Accepted read critical message", gLoginCreds["params"]["read_critical"].asBoolean(), true);
        ensure("Incomplete login status", !logininstance->authFailure() && !logininstance->authSuccess());

        // Fail then attempt new connection
        response["data"]["reason"] = "key"; // bad creds.
        gTestPump.post(response);
        ensure("TOS auth failure", logininstance->authFailure());
        logininstance->connect(test_uri, agentCredential);
        ensure_equals("Default for agree to tos", gLoginCreds["params"]["read_critical"].asBoolean(), false);
    }

    template<> template<>
    void lllogininstance_object::test<3>()
    {
        set_test_name("Login request advertises the MFA methods the viewer supports");

        logininstance->connect(agentCredential);
        ensure_equals("mfa_methods", gLoginCreds["params"]["mfa_methods"].asString(), "totp,email");
        ensure_equals("no token on first attempt", gLoginCreds["params"]["token"].asString(), "");
    }

    template<> template<>
    void lllogininstance_object::test<4>()
    {
        set_test_name("Email MFA challenge shows the emailed-code prompt with localized text");

        gKnownStrings["MFAEmailCodeSent"] = "Code sent to the address on your account";

        // login sends empty message_args (and no address: Accounts doesn't provide one)
        logininstance->connect(agentCredential);
        postMFAChallenge("email", "MFAEmailCodeSent", "server text", LLSD::emptyMap());

        ensure_equals("prompt shown", gNotifyCount, 1);
        ensure_equals("email prompt", gNotifyName, "PromptMFATokenEmail");
        ensure_equals("localized text", gNotifyArgs["MESSAGE"].asString(), "Code sent to the address on your account");
        ensure("attempt still in progress", !logininstance->authFailure() && !logininstance->authSuccess());

        // with RememberUser, the prompt that offers to remember this computer
        gTrueSettings.insert("RememberUser");
        logininstance->connect(agentCredential);
        postMFAChallenge("email", "MFAEmailCodeSent");
        ensure_equals("email prompt with save", gNotifyName, "PromptMFATokenEmailWithSave");
    }

    template<> template<>
    void lllogininstance_object::test<5>()
    {
        set_test_name("MFA challenge without mfa_method shows the authenticator-app prompt");

        logininstance->connect(agentCredential);
        postMFAChallenge("", "LoginFailedAuthenticationMFARequired");
        ensure_equals("totp prompt", gNotifyName, "PromptMFAToken");

        logininstance->connect(agentCredential);
        postMFAChallenge("totp", "LoginFailedAuthenticationMFARequired");
        ensure_equals("explicit totp prompt", gNotifyName, "PromptMFAToken");

        gTrueSettings.insert("RememberUser");
        logininstance->connect(agentCredential);
        postMFAChallenge("", "LoginFailedAuthenticationMFARequired");
        ensure_equals("totp prompt with save", gNotifyName, "PromptMFATokenWithSave");
    }

    template<> template<>
    void lllogininstance_object::test<6>()
    {
        set_test_name("MFA prompt text falls back to login's message, then to the default");

        // message_id this viewer doesn't know: use the text login sent
        logininstance->connect(agentCredential);
        postMFAChallenge("email", "SomeNewerMessageId", "Text from login");
        ensure_equals("login's message", gNotifyArgs["MESSAGE"].asString(), "Text from login");

        // no usable message_id and no message: the generic MFA string
        logininstance->connect(agentCredential);
        postMFAChallenge("email", "");
        ensure_equals("default text", gNotifyArgs["MESSAGE"].asString(), "test_trans");
    }

    template<> template<>
    void lllogininstance_object::test<7>()
    {
        set_test_name("Email MFA prompt buttons: resend, continue and cancel");

        logininstance->connect(agentCredential);
        postMFAChallenge("email", "MFAEmailCodeSent");
        ensure_equals("one connect so far", gConnectCount, 1);

        // Resend code: log in again with no token, so login emails a new code
        answerMFAPrompt("resend", "123456");
        ensure_equals("resend reconnects", gConnectCount, 2);
        ensure_equals("resend sends no token", gLoginCreds["params"]["token"].asString(), "");
        ensure("attempt still in progress after resend", !logininstance->authFailure() && !logininstance->authSuccess());

        // login comes back with the prompt again; Continue submits the code, whitespace stripped
        postMFAChallenge("email", "MFAEmailCodeSent");
        answerMFAPrompt("continue", " 123 456\n");
        ensure_equals("continue reconnects", gConnectCount, 3);
        ensure_equals("token submitted", gLoginCreds["params"]["token"].asString(), "123456");

        // a wrong code brings the prompt back; Cancel ends the attempt
        postMFAChallenge("email", "MFAEmailCodeWrong");
        ensure_equals("email prompt again", gNotifyName, "PromptMFATokenEmail");
        answerMFAPrompt("cancel");
        ensure_equals("cancel does not reconnect", gConnectCount, 3);
        ensure("cancel fails the attempt", logininstance->authFailure());
    }

    template<> template<>
    void lllogininstance_object::test<8>()
    {
        set_test_name("TOS during email MFA requests a fresh code instead of reprompting");

        logininstance->connect(agentCredential);
        postMFAChallenge("email", "MFAEmailCodeSent");
        answerMFAPrompt("continue", "123456");
        ensure_equals("token submitted", gLoginCreds["params"]["token"].asString(), "123456");

        const int prompts = gNotifyCount;
        const int connects = gConnectCount;

        postTOSFailure();
        ensure("TOS callback given", gTOSReplyPump != 0);
        gTOSReplyPump->post(true);
        runMainLoop();

        ensure_equals("no prompt for the spent code", gNotifyCount, prompts);
        ensure_equals("reconnected", gConnectCount, connects + 1);
        ensure_equals("spent code not resent", gLoginCreds["params"]["token"].asString(), "");
        ensure("agreed to TOS", gLoginCreds["params"]["agree_to_tos"].asBoolean());
    }

    template<> template<>
    void lllogininstance_object::test<9>()
    {
        set_test_name("TOS during authenticator-app MFA prompts for a new code");

        logininstance->connect(agentCredential);
        postMFAChallenge("totp", "LoginFailedAuthenticationMFARequired");
        answerMFAPrompt("continue", "654321");

        const int prompts = gNotifyCount;
        const int connects = gConnectCount;

        postTOSFailure();
        ensure("TOS callback given", gTOSReplyPump != 0);
        gTOSReplyPump->post(true);
        runMainLoop();

        ensure_equals("prompted again", gNotifyCount, prompts + 1);
        ensure_equals("authenticator prompt", gNotifyName, "PromptMFAToken");
        ensure_equals("no reconnect until a code is entered", gConnectCount, connects);

        answerMFAPrompt("continue", "111222");
        ensure_equals("reconnected with the new code", gLoginCreds["params"]["token"].asString(), "111222");
        ensure("agreed to TOS", gLoginCreds["params"]["agree_to_tos"].asBoolean());
    }

    template<> template<>
    void lllogininstance_object::test<10>()
    {
        set_test_name("Email MFA send-throttle prompt fills in the wait from message_args");

        // login says how long to wait before a new code can be requested, as MINUTES
        gKnownStrings["MFAEmailCodeSendThrottled"] = "Wait [MINUTES] minutes without requesting another code";

        LLSD wait_args;
        wait_args["MINUTES"] = "20";

        logininstance->connect(agentCredential);
        postMFAChallenge("email", "MFAEmailCodeSendThrottled", "server text", wait_args);

        ensure_equals("email prompt", gNotifyName, "PromptMFATokenEmail");
        ensure_equals("wait filled in from message_args", gNotifyArgs["MESSAGE"].asString(),
                      "Wait 20 minutes without requesting another code");

        // an id this viewer lacks (an older viewer talking to a newer login) shows login's own text
        gKnownStrings.erase("MFAEmailCodeSendThrottled");
        logininstance->connect(agentCredential);
        postMFAChallenge("email", "MFAEmailCodeSendThrottled", "Login's text, wait 20 minutes", wait_args);
        ensure_equals("login's message", gNotifyArgs["MESSAGE"].asString(), "Login's text, wait 20 minutes");
    }
}
