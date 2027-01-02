/**
 * @file lleventpoll.cpp
 * @brief Implementation of the LLEventPoll class.
 *
 * $LicenseInfo:firstyear=2006&license=viewerlgpl$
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

#include "llviewerprecompiledheaders.h"

#include "lleventpoll.h"
#include "llappviewer.h"
#include "llagent.h"

#include "llsdserialize.h"
#include "lleventtimer.h"
#include "llviewerregion.h"
#include "message.h"
#include "lltrans.h"
#include "llcoros.h"
#include "lleventcoro.h"
#include "llcorehttputil.h"
#include "lleventfilter.h"

namespace LLEventPolling
{
namespace Details
{

    class LLEventPollImpl: public std::enable_shared_from_this<LLEventPollImpl>
    {
    public:
        LLEventPollImpl(const LLHost &sender);

        void start(const std::string &url);
        void stop();

    private:
        // Coroutines can outlive the class that issues them, so use a weak_ptr.
        static void                     eventPollCoro(std::weak_ptr<LLEventPollImpl> weakSelf, std::string url);
        static void                     checkCoro();

        void                            handleMessage(const std::string& msg_name, const LLSD& body);
        void                            handleMessage(const LLSD &content);

        LLAtomicBool                    mDone;
        std::string                     mSenderIp;
        int                             mCounter;
        LLCoreHttpUtil::HttpCoroutineAdapter::wptr_t mAdapter;

        static int                      sNextCounter;
    };


    // We will wait RETRY_SECONDS + (errorCount * RETRY_SECONDS_INC) before retrying after an error.
    // This means we attempt to recover relatively quickly but back off giving more time to recover
    // until we finally give up after MAX_EVENT_POLL_HTTP_ERRORS attempts.
    constexpr F32 EVENT_POLL_ERROR_RETRY_SECONDS = 1.f;
    constexpr F32 EVENT_POLL_ERROR_RETRY_SECONDS_INC = 3.f;
    constexpr S32 MAX_EVENT_POLL_ERRORS = 15; // ~5 minutes, by the above rules.
    constexpr F64 MIN_SECONDS_PASSED = 10.0; // Minimum time we expect the server to hold the request.

    int LLEventPollImpl::sNextCounter = 1;


    LLEventPollImpl::LLEventPollImpl(const LLHost &sender) :
        mDone(false),
        mSenderIp(),
        mCounter(sNextCounter++)

    {

        mSenderIp = sender.getIPandPort();
    }

    void LLEventPollImpl::handleMessage(const std::string &msg_name, const LLSD &body)
    {
        LL_PROFILE_ZONE_SCOPED_CATEGORY_APP;
        if (LLApp::isExiting())
        {
            return;
        }
        LLSD message;
        message["sender"] = mSenderIp;
        message["body"] = body;

        LLMessageSystem::dispatch(msg_name, message);
    }

    void LLEventPollImpl::handleMessage(const LLSD& content)
    {
        LL_PROFILE_ZONE_SCOPED_CATEGORY_APP;
        std::string msg_name = content["message"].asString();
        LLSD message;
        message["sender"] = mSenderIp;
        message["body"] = content["body"];

        LLMessageSystem::dispatch(msg_name, message);
    }

    void LLEventPollImpl::start(const std::string &url)
    {
        if (!url.empty())
        {
            std::string coroname =
                LLCoros::instance().launch("LLEventPollImpl::eventPollCoro",
                    boost::bind(&LLEventPollImpl::eventPollCoro, this->weak_from_this(), url));
            LL_INFOS("LLEventPollImpl") << coroname << " with  url '" << url << LL_ENDL;
        }
    }

    void LLEventPollImpl::stop()
    {
        mDone = true;

        LLCoreHttpUtil::HttpCoroutineAdapter::ptr_t adapter = mAdapter.lock();
        if (adapter)
        {
            LL_INFOS() << "requesting stop for event poll coroutine <" << mCounter << ">" << LL_ENDL;
            // cancel the yielding operation if any.
            adapter->cancelSuspendedOperation();
        }
        else
        {
            LL_INFOS() << "Coroutine for poll <" << mCounter << "> previously stopped.  No action taken." << LL_ENDL;
        }
    }

    // static
    void LLEventPollImpl::eventPollCoro(std::weak_ptr<LLEventPollImpl> weakSelf, std::string url)
    {
        LLCoreHttpUtil::HttpCoroutineAdapter::ptr_t httpAdapter;
        LLCore::HttpRequest::ptr_t httpRequest = std::make_shared<LLCore::HttpRequest>();
        LLAppCoreHttp& app_core_http(LLAppViewer::instance()->getAppCoreHttp());
        LLCore::HttpRequest::policy_t httpPolicy = app_core_http.getPolicy(LLAppCoreHttp::AP_LONG_POLL);
        LLSD acknowledge;
        int errorCount = 0;
        int counter = 0; // saved on the stack for logging.
        LLTimer message_time;
        std::string senderIp;

        {
            // eventPollCoro can be not on a main thread.
            auto self = weakSelf.lock();
            if (!self)
            {
                LL_DEBUGS("LLEventPollImpl") << "LLEventPollImpl destroyed before coroutine could start." << LL_ENDL;
                return;
            }
            if (self->mDone)
            {
                LL_DEBUGS("LLEventPollImpl") << "LLEventPollImpl done before coroutine could start." << LL_ENDL;
                return;
            }
            httpAdapter = std::make_shared<LLCoreHttpUtil::HttpCoroutineAdapter>("EventPoller", httpPolicy);
            counter = self->mCounter; // saved on the stack for logging.
            senderIp = self->mSenderIp;
            self->mAdapter = httpAdapter;
        }

        LL_DEBUGS("LLEventPollImpl") << " <" << counter << "> entering coroutine." << LL_ENDL;

        // This is a loop with its own waitToRetry implementation,
        // so disable retries.
        LLCore::HttpOptions::ptr_t httpOpts = std::make_shared<LLCore::HttpOptions>();
        httpOpts->setRetries(0);

        LL::WorkQueue::ptr_t main_queue = nullptr;

        // HACK -- grab the mainloop workqueue to move execution of the handler
        // to a place that's safe in the main thread
#if 1
        main_queue = LL::WorkQueue::getInstance("mainloop");
#endif

        // continually poll for a server update until we've been flagged as
        // finished
        for (;;)
        {
            checkCoro();

            LLSD request;

            {
                auto self = weakSelf.lock();
                if (!self || self->mDone)
                {
                    LL_DEBUGS("LLEventPollImpl") << " <" << counter << "> owner gone or done, leaving coroutine." << LL_ENDL;
                    break;
                }

                request["ack"] = acknowledge;
                request["done"] = self->mDone;
            }

            message_time.reset();

//          LL_DEBUGS("LLEventPollImpl::eventPollCoro") << "<" << counter << "> request = "
//              << LLSDXMLStreamer(request) << LL_ENDL;

            LL_DEBUGS("LLEventPollImpl") << " <" << counter << "> posting and yielding." << LL_ENDL;
            LLSD result = httpAdapter->postAndSuspend(httpRequest, url, request, httpOpts);

            checkCoro();

//          LL_DEBUGS("LLEventPollImpl::eventPollCoro") << "<" << counter << "> result = "
//              << LLSDXMLStreamer(result) << LL_ENDL;

            if (gDisconnected)
            {
                // Lost connection or disconnected during quit, don't process sim/region update
                // messages, they might populate some cleaned up classes (LLWorld, region and object list)
                LL_INFOS("LLEventPollImpl") << "Dropping event messages" << LL_ENDL;
                break;
            }

            {
                auto self = weakSelf.lock();
                if (!self || self->mDone)
                {
                    LL_DEBUGS("LLEventPollImpl") << " <" << counter << "> owner gone or done after suspend, leaving coroutine." << LL_ENDL;
                    break;
                }
                senderIp = self->mSenderIp;
            }

            LLSD &httpResults = result["http_result"];
            LLCore::HttpStatus status = LLCoreHttpUtil::HttpCoroutineAdapter::getStatusFromLLSD(httpResults);

            if (!status)
            {
                if (status == LLCore::HttpStatus(LLCore::HttpStatus::EXT_CURL_EASY, CURLE_OPERATION_TIMEDOUT) // A standard timeout, no events.
                    || status == LLCore::HttpStatus(HTTP_BAD_GATEWAY) // An expected 'No events' case.
                    || status == LLCore::HttpStatus(HTTP_INTERNAL_ERROR)
                    || status == LLCore::HttpStatus(HTTP_SERVICE_UNAVAILABLE)
                    || status == LLCore::HttpStatus(HTTP_GATEWAY_TIME_OUT))
                {
                    // getElapsedSeconds() is static (global time); use the instance timer
                    if (message_time.getElapsedTimeF64() < MIN_SECONDS_PASSED)
                    {
                        // Server is supposed to hold request for 20 to 30 seconds.
                        // If it didn't hold the request at least for 10s, treat as an error.
                        LL_WARNS("LLEventPollImpl") << "Response arrived too early, status: " << status.toTerseString()
                            << ", time passed: " << message_time.getElapsedTimeF64() << LL_ENDL;
                    }
                    else
                    {
                        // Timeout, expected and means 'no events'. Request is to be re-issued immediately.
                        // Current definition of a timeout is any of :
                        // - libcurl easy 28 status code
                        // - Linden 499 special http status code
                        // - RFC - standard 502 - 504 http status codes
                        LL_DEBUGS("LLEventPollImpl") << "No events, from: " << senderIp <<" status: " << (S32)status.getStatus() << LL_ENDL;
                        errorCount = 0;
                        continue;
                    }
                }
                else if ((status == LLCore::HttpStatus(LLCore::HttpStatus::LLCORE, LLCore::HE_OP_CANCELED)) ||
                        (status == LLCore::HttpStatus(HTTP_NOT_FOUND)))
                {   // Event polling for this server has been canceled.  In
                    // some cases the server gets ahead of the viewer and will
                    // return a 404 error (Not Found) before the cancel event
                    // comes back in the queue
                    LL_WARNS("LLEventPollImpl") << "<" << counter << "> Canceling coroutine, status: " << status.toTerseString() << LL_ENDL;
                    break;
                }
                else if (!status.isHttpStatus())
                {
                    // Some LLCore or LIBCurl error was returned.
                    LL_WARNS("LLEventPollImpl") << "<" << counter << "> Error from poll request returned from libraries. " << status.toTerseString() << LL_ENDL;
                }
                else
                {
                    LL_WARNS("LLEventPollImpl") << "<" << counter << "> Error result from LLCoreHttpUtil::HttpCoroHandler. Code "
                        << status.toTerseString() << ": '" << httpResults["message"] << "'" << LL_ENDL;
                }

                if (errorCount < MAX_EVENT_POLL_ERRORS)
                {   // An unanticipated error has been received from our poll
                    // request. Calculate a timeout and wait for it to expire(sleep)
                    // before trying again.  The sleep time is increased by 3 seconds
                    // for each consecutive error.

                    F32 waitToRetry = EVENT_POLL_ERROR_RETRY_SECONDS
                        + errorCount * EVENT_POLL_ERROR_RETRY_SECONDS_INC;

                    ++errorCount;

                    LL_WARNS("LLEventPollImpl") << "<" << counter << "> Retrying in " << waitToRetry <<
                        " seconds, error count is now " << errorCount << LL_ENDL;

                    llcoro::suspendUntilTimeout(waitToRetry);

                    checkCoro();

                    if (gDisconnected)
                        break;

                    {
                        auto self = weakSelf.lock();
                        if (!self || self->mDone)
                        {
                            LL_DEBUGS("LLEventPollImpl") << " <" << counter << "> owner gone or done after suspend, leaving coroutine." << LL_ENDL;
                            break;
                        }
                        senderIp = self->mSenderIp;
                    }
                    LL_INFOS("LLEventPollImpl") << "<" << counter << "> About to retry request." << LL_ENDL;
                    continue;
                }
                else
                {
                    // At this point we have given up and the viewer will not receive HTTP messages from the simulator.
                    // IMs, teleports, about land, selecting land, region crossing and more will all fail.
                    // They are essentially disconnected from the region even though some things may still work.
                    // Since things won't get better until they relog we force a disconnect now.
                    {
                        auto self = weakSelf.lock();
                        if (self)
                        {
                            self->mDone = true;
                        }
                    }

                    // *NOTE:Mani - The following condition check to see if this failing event poll
                    // is attached to the Agent's main region. If so we disconnect the viewer.
                    // Else... its a child region and we just leave the dead event poll stopped and
                    // continue running.
                    if (gAgent.getRegion() && gAgent.getRegion()->getHost().getIPandPort() == senderIp)
                    {
                        LL_WARNS("LLEventPollImpl") << "< " << counter << "> Forcing disconnect due to stalled main region event poll." << LL_ENDL;
                        LLAppViewer::instance()->forceDisconnect(LLTrans::getString("AgentLostConnection"));
                    }
                    else
                    {
                        LL_WARNS("LLEventPollImpl") << "< " << counter << "> Stopping event poll for " << senderIp << " due to failures." << LL_ENDL;
                    }
                    break;
                }
            }

            errorCount = 0;

            if (!result.isMap() ||
                !result.has("events") ||
                !result["events"].isArray() ||
                !result.has("id"))
            {
                LL_WARNS("LLEventPollImpl") << " <" << counter << "> received event poll with no events or id key: " << result << LL_ENDL;
                continue;
            }

            acknowledge = result["id"];
            LLSD &events = result["events"];

            if (acknowledge.isUndefined())
            {
                LL_WARNS("LLEventPollImpl") << " id undefined" << LL_ENDL;
            }

            // was LL_INFOS() but now that CoarseRegionUpdate is TCP @ 1/second, it'd be too verbose for viewer logs. -MG
            LL_DEBUGS("LLEventPollImpl") << " <" << counter << "> " << events.size() << "events (id " << acknowledge << ")" << LL_ENDL;


            LLSD::array_iterator i = events.beginArray();
            LLSD::array_iterator end = events.endArray();
            for (; i != end; ++i)
            {
                if (i->has("message"))
                {
                    if (main_queue)
                    {
                        // Shuttle copy to a sensible spot in the main thread instead
                        // of wherever this coroutine happens to be executing

                        LL::WorkQueue::Work work;
                        {
                            // LLSD is too smart for it's own good and may act like a smart
                            // pointer for the content of (*i), so instead of passing (*i)
                            // pass a prepared name and copy the body
                            std::string msg_name = (*i)["message"].asString();

                            // Create a deep copy using binary serialization
                            try
                            {
                                std::stringstream body_stream;
                                LLSDSerialize::toBinary((*i)["body"], body_stream);
                                std::string body_str = body_stream.str();
                                (*i)["body"].clear();
                                work = [weakSelf, msg_name, body_str]()
                                {
                                    auto lockedSelf = weakSelf.lock();
                                    if (!lockedSelf)
                                    {
                                        LL_DEBUGS("LLEventPollImpl") << "Dropping message '" << msg_name
                                            << "' for destroyed LLEventPollImpl." << LL_ENDL;
                                        return;
                                    }
                                    try
                                    {
                                        LLSD body;
                                        std::istringstream istr(body_str);
                                        LLSDSerialize::fromBinary(body, istr, body_str.size());
                                        lockedSelf->handleMessage(msg_name, body);
                                    }
                                    catch (std::bad_alloc&)
                                    {
                                        LLError::LLUserWarningMsg::showOutOfMemory();
                                        LL_ERRS("LLCoros") << "Bad memory allocation in handleMessage() for " << msg_name << LL_ENDL;
                                    }
                                };
                            }
                            catch (std::bad_alloc&)
                            {
                                LLError::LLUserWarningMsg::showOutOfMemory();
                                LL_ERRS("LLCoros") << "Bad memory allocation in eventPollCoro for " << msg_name << LL_ENDL;
                            }
                        }
                        main_queue->post(work);
                    }
                    else
                    {
                        try
                        {
                            auto lockedSelf = weakSelf.lock();
                            if (lockedSelf)
                            {
                                lockedSelf->handleMessage(*i);
                            }
                        }
                        catch (std::bad_alloc&)
                        {
                            LLError::LLUserWarningMsg::showOutOfMemory();
                            LL_ERRS("LLCoros") << "Bad memory allocation in handleMessage() for " << (*i)["message"].asString() << LL_ENDL;
                        }
                    }
                }
            }
        }
        LL_DEBUGS("LLEventPollImpl") << " <" << counter << "> Leaving coroutine." << LL_ENDL;
    }

    // A copy of LLCoros::checkStop() sans isRunning check and with isError,
    // as LLEventPoll might need to survive for a bit longer than a normal coro.
    void LLEventPollImpl::checkCoro()
    {
        if (LLCoros::wasDeleted())
        {
            LLTHROW(LLCoros::Shutdown("LLCoros was deleted"));
        }
        // do this AFTER the check above, because getName() depends on
        // get_CoroData(), which depends on the local_ptr in our instance().
        if (LLCoros::getName().empty())
        {
            // Our Stop exception and its subclasses are intended to stop loitering
            // coroutines. Don't throw it from the main coroutine.
            return;
        }
        if (LLApp::isStopped())
        {
            LLTHROW(LLCoros::Stopped("viewer is stopped"));
        }
        if (LLApp::isError())
        {
            LLTHROW(LLCoros::Stopped("viewer is in an error state"));
        }
    }

}
}


LLEventPoll::LLEventPoll(const std::string& poll_url, const LLHost& sender):
    mImpl()
{
    mImpl = std::make_shared<LLEventPolling::Details::LLEventPollImpl>(sender);
    mImpl->start(poll_url);
}

LLEventPoll::~LLEventPoll()
{
    mImpl->stop();

}
