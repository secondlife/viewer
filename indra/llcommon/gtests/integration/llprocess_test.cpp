/**
 * @file   llprocess_test.cpp
 * @author Nat Goodspeed
 * @date   2011-12-19
 * @brief  Test for llprocess.
 *
 * $LicenseInfo:firstyear=2011&license=viewerlgpl$
 * Copyright (c) 2011, Linden Research, Inc.
 * $/LicenseInfo$
 */

// Precompiled header
#include "linden_common.h"
// associated header
#include "llprocess.h"
// STL headers
#include <vector>
#include <list>
// std headers
#include <chrono>
#include <fstream>
#include <thread>
// external library headers
#include "llapr.h"
#include "apr_thread_proc.h"
#include <boost/algorithm/string/find_iterator.hpp>
#include <boost/algorithm/string/finder.hpp>
// other Linden headers
#include "support/llcommontest.h"
#include "namedtempfile.h"
#include "catch_and_store_what_in.h"
#include "stringize.h"
#include "llsdutil.h"
#include "llevents.h"
#include "llstring.h"
#include "support/wrapllerrs.h"     // CaptureLog

#if defined(LL_WINDOWS)
#define sleep(secs) _sleep((secs) * 1000)
#define EOL "\r\n"
#else
#define EOL "\n"
#include <sys/wait.h>
#endif

std::string apr_strerror_helper(apr_status_t rv)
{
    char errbuf[256];
    apr_strerror(rv, errbuf, sizeof(errbuf));
    return errbuf;
}

/*****************************************************************************
*   Helpers
*****************************************************************************/

#define aprchk(expr) ASSERT_TRUE(aprchk_(#expr, (expr)))
static ::testing::AssertionResult aprchk_(const char* call, apr_status_t rv,
                                          apr_status_t expected=APR_SUCCESS)
{
    if (rv != expected)
    {
        return ::testing::AssertionFailure()
            << call << " => " << rv << ": " << apr_strerror_helper(rv)
            << " (expected " << expected << ")";
    }
    return ::testing::AssertionSuccess();
}

/**
 * Read specified file using std::getline(). It is assumed to be an error if
 * the file is empty: don't use this function if that's an acceptable case.
 * Last line will not end with '\n'; this is to facilitate the usual case of
 * string compares with a single line of output.
 * @param pathname The file to read.
 * @param desc Optional description of the file for error message;
 * defaults to "in <pathname>"
 */
static std::string readfile(const std::filesystem::path& pathname, const std::string& desc="")
{
    std::string use_desc(desc);
    if (use_desc.empty())
    {
        use_desc = "in " + pathname.string();
    }
    llifstream  inf(pathname.c_str());
    std::string output;
    if (!std::getline(inf, output))
    {
        llgtest::fail("No output " + use_desc);
    }
    std::string more;
    while (std::getline(inf, more))
    {
        output += '\n' + more;
    }
    return output;
}

#if LL_WINDOWS
static std::string readfile_if_present(const std::string& pathname)
{
    std::ifstream inf(pathname.c_str());
    if (!inf.is_open())
    {
        return "";
    }
    return std::string((std::istreambuf_iterator<char>(inf)),
                       std::istreambuf_iterator<char>());
}
#endif

/// Looping on LLProcess::isRunning() must now be accompanied by pumping
/// "mainloop" -- otherwise the status won't update and you get an infinite
/// loop.
void yield(int seconds=1)
{
    // This function simulates waiting for another viewer frame
    sleep(seconds);
    LLEventPumps::instance().obtain("mainloop").post(LLSD());
}

constexpr int EOF_EVENT_RETRY_COUNT = 20;
constexpr auto EOF_EVENT_RETRY_DELAY = std::chrono::milliseconds(50);

void waitfor(LLProcess& proc, int timeout=60)
{
    int i = 0;
    for ( ; i < timeout && proc.isRunning(); ++i)
    {
        yield();
    }
    // Pump once more after the process exits to flush any final events such as EOF.
    yield(0);
    if (i >= timeout)
    {
        llgtest::fail("process took longer than " + std::to_string(timeout) + " seconds to terminate");
    }
}

void waitfor(LLProcess::handle h, const std::string& desc, int timeout=60)
{
    int i = 0;
    for ( ; i < timeout && LLProcess::isRunning(h, desc); ++i)
    {
        yield();
    }
    // Pump once more after the process exits to flush any final events such as EOF.
    yield(0);
    if (i >= timeout)
    {
        llgtest::fail("process took longer than " + std::to_string(timeout) + " seconds to terminate");
    }
}

/**
 * Construct an LLProcess to run a Python script.
 */
struct PythonProcessLauncher
{
    /**
     * @param desc Arbitrary description for error messages
     * @param script Python script, any form acceptable to NamedTempFile,
     * typically either a std::string or an expression of the form
     * (lambda::_1 << "script content with " << variable_data)
     */
    template <typename CONTENT>
    PythonProcessLauncher(const std::string& desc, const CONTENT& script):
        mDesc(desc),
        mScript("py", script)
    {
        auto PYTHON(LLStringUtil::getenv("PYTHON"));
        if (PYTHON.empty())
        {
            llgtest::fail("Set $PYTHON to the Python interpreter");
        }

        mParams.desc = desc + " script";
        mParams.executable = PYTHON;
        mParams.args.add(mScript.getPath().string());
    }

    /// Launch Python script; verify that it launched
    void launch()
    {
        mPy = LLProcess::create(mParams);
        if (! mPy)
        {
            // On Windows, if APR_LOG is set, our version of APR's
            // apr_create_proc() logs to the specified file. If this test
            // failed, try to report that log.
            const char* APR_LOG = getenv("APR_LOG");
            if (APR_LOG && *APR_LOG)
            {
                llifstream inf(APR_LOG);
                if (! inf.is_open())
                {
                    LL_WARNS() << "Couldn't open '" << APR_LOG << "'" << LL_ENDL;
                }
                else
                {
                    LL_WARNS() << "==============================" << LL_ENDL;
                    LL_WARNS() << "From '" << APR_LOG << "':" << LL_ENDL;
                    std::string line;
                    while (std::getline(inf, line))
                    {
                        LL_WARNS() << line << LL_ENDL;
                    }
                    LL_WARNS() << "==============================" << LL_ENDL;
                }
            }
            llgtest::fail("Couldn't launch " + mDesc + " script");
        }
    }

    /// Run Python script and wait for it to complete.
    void run()
    {
        launch();
        // One of the irritating things about LLProcess is that
        // there's no API to wait for the child to terminate -- but given
        // its use in our graphics-intensive interactive viewer, it's
        // understandable.
        waitfor(*mPy);
    }

    /**
     * Run a Python script using LLProcess, expecting that it will
     * write to the file passed as its sys.argv[1]. Retrieve that output.
     *
     * Until January 2012, LLProcess provided distressingly few
     * mechanisms for a child process to communicate back to its caller --
     * not even its return code. We've introduced a convention by which we
     * create an empty temp file, pass the name of that file to our child
     * as sys.argv[1] and expect the script to write its output to that
     * file. This function implements the C++ (parent process) side of
     * that convention.
     */
    std::string run_read()
    {
        NamedTempFile out("out", ""); // placeholder
        // pass name of this temporary file to the script
        mParams.args.add(out.getPath().string());
        run();
        // assuming the script wrote to that file, read it
        std::string desc = "from " + mDesc + " script";
        return readfile(out.getPath(), desc);
    }

    LLProcess::Params mParams;
    LLProcessPtr mPy;
    std::string mDesc;
    NamedExtTempFile mScript;
};

#if LL_WINDOWS
namespace
{
    static constexpr const char* AUTOKILL_HELPER_SCRIPT_ENV = "LLPROCESS_AUTOKILL_HELPER_SCRIPT";
    static constexpr const char* AUTOKILL_HELPER_PIDFILE_ENV = "LLPROCESS_AUTOKILL_HELPER_PIDFILE";
    static constexpr const char* AUTOKILL_HELPER_RELEASE_ENV = "LLPROCESS_AUTOKILL_HELPER_RELEASE";
    static constexpr const char* AUTOKILL_HELPER_COUNT_ENV = "LLPROCESS_AUTOKILL_HELPER_COUNT";
    static constexpr int AUTOKILL_HELPER_RELEASE_TIMEOUT_SECONDS = 60;
    static constexpr int AUTOKILL_HELPER_PID_TIMEOUT_SECONDS = 15;
    static constexpr DWORD AUTOKILL_HELPER_POLL_INTERVAL_MS = 100;
    static constexpr DWORD AUTOKILL_CHILD_TERMINATION_TIMEOUT_MS = 5000;
    static constexpr int AUTOKILL_HELPER_INVALID_ENV_EXIT = 2;
    static constexpr int AUTOKILL_HELPER_INVALID_COUNT_EXIT = 3;
    static constexpr int AUTOKILL_HELPER_LAUNCH_FAILURE_EXIT = 4;

    struct ScopedEnvironmentVariable
    {
        ScopedEnvironmentVariable(const char* name, const std::string& value):
            mName(name),
            mHadValue(false)
        {
            DWORD size = GetEnvironmentVariableA(name, nullptr, 0);
            if (size > 0)
            {
                std::vector<char> buffer(size);
                DWORD copied = GetEnvironmentVariableA(name, buffer.data(), size);
                if (copied > 0)
                {
                    mHadValue = true;
                    mOldValue.assign(buffer.data(), copied);
                }
            }
            SetEnvironmentVariableA(name, value.c_str());
        }

        ~ScopedEnvironmentVariable()
        {
            SetEnvironmentVariableA(mName.c_str(), mHadValue ? mOldValue.c_str() : nullptr);
        }

        std::string mName;
        std::string mOldValue;
        bool mHadValue;
    };

    std::string get_current_executable_path()
    {
        std::vector<char> buffer(MAX_PATH);
        for (;;)
        {
            DWORD length = GetModuleFileNameA(nullptr, buffer.data(), static_cast<DWORD>(buffer.size()));
            if (length == 0)
            {
                llgtest::fail("GetModuleFileNameA() failed");
            }
            if (length < buffer.size() &&
                (length < buffer.size() - 1 || buffer[length] == '\0'))
            {
                return std::string(buffer.data(), length);
            }
            buffer.resize(buffer.size() * 2);
        }
    }

    void run_autokill_helper_from_environment()
    {
        const std::string script = LLStringUtil::getenv(AUTOKILL_HELPER_SCRIPT_ENV);
        if (script.empty())
        {
            return;
        }

        const std::string pidfile = LLStringUtil::getenv(AUTOKILL_HELPER_PIDFILE_ENV);
        const std::string releasefile = LLStringUtil::getenv(AUTOKILL_HELPER_RELEASE_ENV);
        const std::string countstr = LLStringUtil::getenv(AUTOKILL_HELPER_COUNT_ENV);
        const std::string python = LLStringUtil::getenv("PYTHON");
        int child_count = 1;
        if (!countstr.empty())
        {
            try
            {
                child_count = std::stoi(countstr);
            }
            catch (const std::exception& err)
            {
                LL_WARNS("LLProcess") << "Invalid autokill helper child count '"
                                       << countstr << "': " << err.what() << LL_ENDL;
                std::exit(AUTOKILL_HELPER_INVALID_COUNT_EXIT);
            }
        }

        if (pidfile.empty() || releasefile.empty() || python.empty() || child_count < 1)
        {
            std::exit(AUTOKILL_HELPER_INVALID_ENV_EXIT);
        }

        std::vector<LLProcessPtr> children;
        children.reserve(child_count);
        std::ofstream out(pidfile.c_str(), std::ios::trunc);
        for (int i = 0; i < child_count; ++i)
        {
            LLProcess::Params params;
            params.executable = python;
            params.args.add(script);
            params.autokill = true;
            params.attached = false;
            LLProcessPtr child = LLProcess::create(params);
            if (!child)
            {
                std::exit(AUTOKILL_HELPER_LAUNCH_FAILURE_EXIT);
            }
            children.push_back(child);
            out << child->getProcessID() << '\n';
        }
        out.flush();
        out.close();

        for (DWORD elapsed_ms = 0;
             elapsed_ms < AUTOKILL_HELPER_RELEASE_TIMEOUT_SECONDS * 1000;
             elapsed_ms += AUTOKILL_HELPER_POLL_INTERVAL_MS)
        {
            if (readfile_if_present(releasefile) == "exit")
            {
                break;
            }
            Sleep(AUTOKILL_HELPER_POLL_INTERVAL_MS);
        }

        // Exit the helper process itself so the job handle closes and Windows
        // terminates the autokilled children.
        std::exit(0);
    }

    std::vector<DWORD> wait_for_helper_pids(
        const std::string& pidfile,
        int expected_count,
        int timeout = AUTOKILL_HELPER_PID_TIMEOUT_SECONDS)
    {
        for (int i = 0;
             i < (timeout * 1000) / static_cast<int>(AUTOKILL_HELPER_POLL_INTERVAL_MS);
             ++i)
        {
            std::ifstream inf(pidfile.c_str());
            std::vector<DWORD> pids;
            DWORD pid = 0;
            while (inf >> pid)
            {
                pids.push_back(pid);
            }
            if (static_cast<int>(pids.size()) == expected_count)
            {
                return pids;
            }
            Sleep(AUTOKILL_HELPER_POLL_INTERVAL_MS);
            LLEventPumps::instance().obtain("mainloop").post(LLSD());
        }
        llgtest::fail(STRINGIZE("expected " << expected_count
                                << " child pids within " << timeout
                                << " seconds"));
    }

    void verify_autokill_on_helper_exit(const std::string& desc, int child_count)
    {
        NamedExtTempFile child_script("py",
            "import time\n"
            "time.sleep(30)\n");
        NamedTempFile pidfile("pid", "");
        NamedTempFile releasefile("release", "");

        ScopedEnvironmentVariable helper_script(AUTOKILL_HELPER_SCRIPT_ENV, child_script.getPath().string());
        ScopedEnvironmentVariable helper_pidfile(AUTOKILL_HELPER_PIDFILE_ENV, pidfile.getPath().string());
        ScopedEnvironmentVariable helper_release(AUTOKILL_HELPER_RELEASE_ENV, releasefile.getPath().string());
        ScopedEnvironmentVariable helper_count(AUTOKILL_HELPER_COUNT_ENV, std::to_string(child_count));

        LLProcess::Params params;
        params.executable = get_current_executable_path();
        params.desc = desc + " helper";
        LLProcessPtr helper = LLProcess::create(params);
        ASSERT_TRUE(helper) << "helper launched";

        std::vector<DWORD> pids = wait_for_helper_pids(pidfile.getPath().string(), child_count);
        std::vector<HANDLE> handles;
        handles.reserve(pids.size());
        for (DWORD pid : pids)
        {
            // SYNCHRONIZE lets the test wait for the child to terminate, while
            // PROCESS_QUERY_LIMITED_INFORMATION keeps the requested access minimal.
            HANDLE handle = OpenProcess(SYNCHRONIZE | PROCESS_QUERY_LIMITED_INFORMATION, false, pid);
            ASSERT_NE(handle, nullptr) << "opened child process handle for pid " << pid;
            handles.push_back(handle);
        }

        {
            std::ofstream out(releasefile.getPath(), std::ios::trunc);
            out << "exit";
        }

        waitfor(*helper);
        EXPECT_EQ(helper->getStatus().mState, LLProcess::EXITED) << "helper exited";

        for (HANDLE handle : handles)
        {
            EXPECT_EQ(WaitForSingleObject(handle, AUTOKILL_CHILD_TERMINATION_TIMEOUT_MS),
                      WAIT_OBJECT_0) << "autokilled child exited";
            CloseHandle(handle);
        }
    }
}
#endif

/// convenience function for PythonProcessLauncher::run()
template <typename CONTENT>
static void python(const std::string& desc, const CONTENT& script)
{
    PythonProcessLauncher py(desc, script);
    py.run();
}

/// convenience function for PythonProcessLauncher::run_read()
template <typename CONTENT>
static std::string python_out(const std::string& desc, const CONTENT& script)
{
    PythonProcessLauncher py(desc, script);
    return py.run_read();
}

/// Create a temporary directory and clean it up later.
class NamedTempDir
{
public:
    NamedTempDir(const NamedTempDir&) = delete;
    NamedTempDir& operator=(const NamedTempDir&) = delete;

    NamedTempDir():
        mPath(NamedTempFile::temp_path()),
        mCreated(std::filesystem::create_directories(mPath))
    {
        mPath = std::filesystem::canonical(mPath);
    }

    ~NamedTempDir()
    {
        if (mCreated)
        {
            std::filesystem::remove_all(mPath);
        }
    }

    std::string getName() const { return mPath.string(); }

private:
    std::filesystem::path mPath;
    bool mCreated;
};

/*****************************************************************************
*   Tests
*****************************************************************************/
namespace
{
    class LLProcessTest : public ::testing::Test
    {
    protected:
        LLProcessTest()
        {
#if LL_WINDOWS
            run_autokill_helper_from_environment();
#endif
        }

        /// The running test's name, used to describe its child processes.
        static std::string get_test_name()
        {
            return ::testing::UnitTest::GetInstance()->current_test_info()->name();
        }

        LLAPRPool pool;
    };

    struct Item
    {
        Item(): tries(0) {}
        unsigned    tries;
        std::string which;
        std::string what;
    };

/*==========================================================================*|
#define tabent(symbol) { symbol, #symbol }
    static struct ReasonCode
    {
        int code;
        const char* name;
    } reasons[] =
    {
        tabent(APR_OC_REASON_DEATH),
        tabent(APR_OC_REASON_UNWRITABLE),
        tabent(APR_OC_REASON_RESTART),
        tabent(APR_OC_REASON_UNREGISTER),
        tabent(APR_OC_REASON_LOST),
        tabent(APR_OC_REASON_RUNNING)
    };
#undef tabent
|*==========================================================================*/

    struct WaitInfo
    {
        WaitInfo(apr_proc_t* child_):
            child(child_),
            rv(-1),                 // we haven't yet called apr_proc_wait()
            rc(0),                   // child's exit code
            why(apr_exit_why_e(0))
        {}
        apr_proc_t* child;          // which subprocess
        apr_status_t rv;            // return from apr_proc_wait()
        int rc;                     // child's exit code
        apr_exit_why_e why;         // APR_PROC_EXIT, APR_PROC_SIGNAL, APR_PROC_SIGNAL_CORE
    };

    void child_status_callback(int reason, void* data, int status)
    {
/*==========================================================================*|
        std::string reason_str;
        for (const ReasonCode& rcp : reasons)
        {
            if (reason == rcp.code)
            {
                reason_str = rcp.name;
                break;
            }
        }
        if (reason_str.empty())
        {
            reason_str = STRINGIZE("unknown reason " << reason);
        }
        std::cout << "child_status_callback(" << reason_str << ")\n";
|*==========================================================================*/

        if (reason == APR_OC_REASON_DEATH || reason == APR_OC_REASON_LOST)
        {
            // Somewhat oddly, APR requires that you explicitly unregister
            // even when it already knows the child has terminated.
            apr_proc_other_child_unregister(data);

            WaitInfo* wi(static_cast<WaitInfo*>(data));
            // It's just wrong to call apr_proc_wait() here. The only way APR
            // knows to call us with APR_OC_REASON_DEATH is that it's already
            // reaped this child process, so calling wait() will only produce
            // "huh?" from the OS. We must rely on the status param passed in,
            // which unfortunately comes straight from the OS wait() call.
//          wi->rv = apr_proc_wait(wi->child, &wi->rc, &wi->why, APR_NOWAIT);
            wi->rv = APR_CHILD_DONE; // fake apr_proc_wait() results
#if defined(LL_WINDOWS)
            wi->why = APR_PROC_EXIT;
            wi->rc  = status;         // no encoding on Windows (no signals)
#else  // Posix
            if (WIFEXITED(status))
            {
                wi->why = APR_PROC_EXIT;
                wi->rc  = WEXITSTATUS(status);
            }
            else if (WIFSIGNALED(status))
            {
                wi->why = APR_PROC_SIGNAL;
                wi->rc  = WTERMSIG(status);
            }
            else                    // uh, shouldn't happen?
            {
                wi->why = APR_PROC_EXIT;
                wi->rc  = status;   // someone else will have to decode
            }
#endif // Posix
        }
    }
} // anonymous namespace

TEST_F(LLProcessTest, RawAprNonblockingIO)
{
    // Create a script file in a temporary place.
    NamedExtTempFile script("py",
        "from __future__ import print_function" EOL
        "import sys" EOL
        "import time" EOL
        EOL
        "time.sleep(2)" EOL
        "print('stdout after wait',file=sys.stdout)" EOL
        "sys.stdout.flush()" EOL
        "time.sleep(2)" EOL
        "print('stderr after wait',file=sys.stderr)" EOL
        "sys.stderr.flush()" EOL
    );

    // Arrange to track the history of our interaction with child: what we
    // fetched, which pipe it came from, how many tries it took before we
    // got it.
    std::vector<Item> history;
    history.push_back(Item());

    // Run the child process.
    apr_procattr_t *procattr = NULL;
    aprchk(apr_procattr_create(&procattr, pool.getAPRPool()));
    aprchk(apr_procattr_io_set(procattr, APR_CHILD_BLOCK, APR_CHILD_BLOCK, APR_CHILD_BLOCK));
    aprchk(apr_procattr_cmdtype_set(procattr, APR_PROGRAM_PATH));

    std::vector<const char*> argv;
    apr_proc_t child;
#if defined(LL_WINDOWS)
    argv.push_back("python");
#else
    argv.push_back("python3");
#endif
    // Have to have a named copy of this std::string so its c_str() value
    // will persist.
    std::string scriptname(script.getPath().string());
    argv.push_back(scriptname.c_str());
    argv.push_back(NULL);

    aprchk(apr_proc_create(&child, argv[0],
                           &argv[0],
                           NULL, // if we wanted to pass explicit environment
                           procattr,
                           pool.getAPRPool()));

    // We do not want this child process to outlive our APR pool. On
    // destruction of the pool, forcibly kill the process. Tell APR to try
    // SIGTERM and wait 3 seconds. If that didn't work, use SIGKILL.
    apr_pool_note_subprocess(pool.getAPRPool(), &child, APR_KILL_AFTER_TIMEOUT);

    // arrange to call child_status_callback()
    WaitInfo wi(&child);
    apr_proc_other_child_register(&child, child_status_callback, &wi, child.in, pool.getAPRPool());

    // TODO:
    // Stuff child.in until it (would) block to verify EWOULDBLOCK/EAGAIN.
    // Have child script clear it later, then write one more line to prove
    // that it gets through.

    // Monitor two different output pipes. Because one will be closed
    // before the other, keep them in a list so we can drop whichever of
    // them is closed first.
    typedef std::pair<std::string, apr_file_t*> DescFile;
    typedef std::list<DescFile> DescFileList;
    DescFileList outfiles;
    outfiles.push_back(DescFile("out", child.out));
    outfiles.push_back(DescFile("err", child.err));

    while (! outfiles.empty())
    {
        // This peculiar for loop is designed to let us erase(dfli). With
        // a list, that invalidates only dfli itself -- but even so, we
        // lose the ability to increment it for the next item. So at the
        // top of every loop, while dfli is still valid, increment
        // dflnext. Then before the next iteration, set dfli to dflnext.
        for (DescFileList::iterator
                 dfli(outfiles.begin()), dflnext(outfiles.begin()), dflend(outfiles.end());
             dfli != dflend; dfli = dflnext)
        {
            // Only valid to increment dflnext once we're sure it's not
            // already at dflend.
            ++dflnext;

            char buf[4096];

            apr_status_t rv = apr_file_gets(buf, sizeof(buf), dfli->second);
            if (APR_STATUS_IS_EOF(rv))
            {
//              std::cout << "(EOF on " << dfli->first << ")\n";
//              history.back().which = dfli->first;
//              history.back().what  = "*eof*";
//              history.push_back(Item());
                outfiles.erase(dfli);
                continue;
            }
            if (rv == EWOULDBLOCK || rv == EAGAIN)
            {
//              std::cout << "(waiting; apr_file_gets(" << dfli->first << ") => " << rv << ": " << manager.strerror(rv) << ")\n";
                ++history.back().tries;
                continue;
            }
            ASSERT_TRUE(aprchk_("apr_file_gets(buf, sizeof(buf), dfli->second)", rv));
            // Is it even possible to get APR_SUCCESS but read 0 bytes?
            // Hope not, but defend against that anyway.
            if (buf[0])
            {
//              std::cout << dfli->first << ": " << buf;
                history.back().which = dfli->first;
                history.back().what.append(buf);
                if (buf[strlen(buf) - 1] == '\n')
                    history.push_back(Item());
                else
                {
                    // Just for pretty output... if we only read a partial
                    // line, terminate it.
//                  std::cout << "...\n";
                }
            }
        }
        // Do this once per tick, as we expect the viewer will
        apr_proc_other_child_refresh_all(APR_OC_REASON_RUNNING);
        sleep(1);
    }
    apr_file_close(child.in);
    apr_file_close(child.out);
    apr_file_close(child.err);

    // Okay, we've broken the loop because our pipes are all closed. If we
    // haven't yet called wait, give the callback one more chance. This
    // models the fact that unlike this small test program, the viewer
    // will still be running.
    if (wi.rv == -1)
    {
        std::cout << "last gasp apr_proc_other_child_refresh_all()\n";
        apr_proc_other_child_refresh_all(APR_OC_REASON_RUNNING);
    }

    if (wi.rv == -1)
    {
        std::cout << "child_status_callback(APR_OC_REASON_DEATH) wasn't called" << std::endl;
        wi.rv = apr_proc_wait(wi.child, &wi.rc, &wi.why, APR_NOWAIT);
    }
//  std::cout << "child done: rv = " << rv << " (" << manager.strerror(rv) << "), why = " << why << ", rc = " << rc << '\n';
    ASSERT_TRUE(aprchk_("apr_proc_wait(wi->child, &wi->rc, &wi->why, APR_NOWAIT)", wi.rv, APR_CHILD_DONE));

    // Beyond merely executing all the above successfully, verify that we
    // obtained expected output -- and that we duly got control while
    // waiting, proving the non-blocking nature of these pipes.
    [&]()
    {
        EXPECT_EQ(wi.why, APR_PROC_EXIT);
        EXPECT_EQ(wi.rc, 0);

        unsigned i = 0;
        ASSERT_GT(history.size(), i);
        EXPECT_NE(history[i].tries, 0u) << "blocking I/O on child pipe (0)";
        EXPECT_EQ(history[i].which, "out");
        EXPECT_EQ(history[i].what,  "stdout after wait" EOL);
//      ++i;
//      EXPECT_EQ(history[i].which, "out");
//      EXPECT_EQ(history[i].what,  "*eof*");
        ++i;
        ASSERT_GT(history.size(), i);
        EXPECT_NE(history[i].tries, 0u) << "blocking I/O on child pipe (1)";
        EXPECT_EQ(history[i].which, "err");
        EXPECT_EQ(history[i].what,  "stderr after wait" EOL);
//      ++i;
//      EXPECT_EQ(history[i].which, "err");
//      EXPECT_EQ(history[i].what,  "*eof*");
    }();

    // If we didn't get expected results, dump whatever we did get to help
    // diagnose.
    if (HasFailure())
    {
        std::cout << "History:\n";
        for (const Item& item : history)
        {
            std::string what(item.what);
            if ((! what.empty()) && what[what.length() - 1] == '\n')
            {
                what.erase(what.length() - 1);
                if ((! what.empty()) && what[what.length() - 1] == '\r')
                {
                    what.erase(what.length() - 1);
                    what.append("\\r");
                }
                what.append("\\n");
            }
            std::cout << "  " << item.which << ": '" << what << "' ("
                      << item.tries << " tries)\n";
        }
        std::cout << std::flush;
    }
}

TEST_F(LLProcessTest, SetWorkingDirectory)
{
    // We want to test setWorkingDirectory(). But what directory is
    // guaranteed to exist on every machine, under every OS? Have to
    // create one. Naturally, ensure we clean it up when done.
    NamedTempDir tempdir;
    PythonProcessLauncher py(get_test_name(),
                             "from __future__ import with_statement\n"
                             "import os, sys\n"
                             "with open(sys.argv[1], 'w') as f:\n"
                             "    f.write(os.path.normcase(os.path.normpath(os.getcwd())))\n");
    // Before running, call setWorkingDirectory()
    py.mParams.cwd = tempdir.getName();
    std::string expected{ tempdir.getName() };
#if LL_WINDOWS
    // SIGH, don't get tripped up by "C:" != "c:" --
    // but on the Mac, using tolower() fails because "/users" != "/Users"!
    expected = utf8str_tolower(expected);
#endif
    EXPECT_EQ(py.run_read(), expected) << "os.getcwd()";
}

TEST_F(LLProcessTest, Arguments)
{
    PythonProcessLauncher py(get_test_name(),
                             "from __future__ import with_statement, print_function\n"
                             "import sys\n"
                             // note nonstandard output-file arg!
                             "with open(sys.argv[3], 'w') as f:\n"
                             "    for arg in sys.argv[1:]:\n"
                             "        print(arg,file=f)\n");
    // We expect that PythonProcessLauncher has already appended
    // its own NamedTempFile to mParams.args (sys.argv[0]).
    py.mParams.args.add("first arg");          // sys.argv[1]
    py.mParams.args.add("second arg");         // sys.argv[2]
    // run_read() appends() one more argument, hence [3]
    std::string output(py.run_read());
    boost::split_iterator<std::string::const_iterator>
        li(output, boost::first_finder("\n")), lend;
    ASSERT_TRUE(li != lend) << "didn't get first arg";
    std::string arg(li->begin(), li->end());
    EXPECT_EQ(arg, "first arg");
    ++li;
    ASSERT_TRUE(li != lend) << "didn't get second arg";
    arg.assign(li->begin(), li->end());
    EXPECT_EQ(arg, "second arg");
    ++li;
    ASSERT_TRUE(li != lend) << "didn't get output filename?!";
    arg.assign(li->begin(), li->end());
    EXPECT_FALSE(arg.empty()) << "output filename empty?!";
    ++li;
    EXPECT_TRUE(li == lend) << "too many args";
}

TEST_F(LLProcessTest, Exit0)
{
    PythonProcessLauncher py(get_test_name(),
                             "import sys\n"
                             "sys.exit(0)\n");
    py.run();
    EXPECT_EQ(py.mPy->getStatus().mState, LLProcess::EXITED) << "Status.mState";
    EXPECT_EQ(py.mPy->getStatus().mData,  0) << "Status.mData";
}

TEST_F(LLProcessTest, Exit2)
{
    PythonProcessLauncher py(get_test_name(),
                             "import sys\n"
                             "sys.exit(2)\n");
    py.run();
    EXPECT_EQ(py.mPy->getStatus().mState, LLProcess::EXITED) << "Status.mState";
    EXPECT_EQ(py.mPy->getStatus().mData,  2) << "Status.mData";
}

TEST_F(LLProcessTest, SyntaxError)
{
    PythonProcessLauncher py(get_test_name(),
                             "syntax_error:\n");
    py.mParams.files.add(LLProcess::FileParam()); // inherit stdin
    py.mParams.files.add(LLProcess::FileParam()); // inherit stdout
    py.mParams.files.add(LLProcess::FileParam().type("pipe")); // pipe for stderr
    py.run();
    EXPECT_EQ(py.mPy->getStatus().mState, LLProcess::EXITED) << "Status.mState";
    EXPECT_EQ(py.mPy->getStatus().mData,  1) << "Status.mData";
    std::istream& rpipe(py.mPy->getReadPipe(LLProcess::STDERR).get_istream());
    std::vector<char> buffer(4096);
    rpipe.read(&buffer[0], buffer.size());
    std::streamsize got(rpipe.gcount());
    ASSERT_NE(got, 0) << "Nothing read from stderr pipe";
    std::string data(&buffer[0], got);
    EXPECT_THAT(data, ::testing::HasSubstr("\nSyntaxError:")) << "Didn't find 'SyntaxError:'";
}

TEST_F(LLProcessTest, ExplicitKill)
{
    PythonProcessLauncher py(get_test_name(),
                             "from __future__ import with_statement\n"
                             "import sys, time\n"
                             "with open(sys.argv[1], 'w') as f:\n"
                             "    f.write('ok')\n"
                             "# now sleep; expect caller to kill\n"
                             "time.sleep(120)\n"
                             "# if caller hasn't managed to kill by now, bad\n"
                             "with open(sys.argv[1], 'w') as f:\n"
                             "    f.write('bad')\n");
    NamedTempFile out("out", "not started");
    py.mParams.args.add(out.getPath().string());
    py.launch();
    // Wait for the script to wake up and do its first write
    int i = 0, timeout = 60;
    for ( ; i < timeout; ++i)
    {
        yield();
        if (readfile(out.getPath(), "from kill() script") == "ok")
            break;
    }
    // If we broke this loop because of the counter, something's wrong
    ASSERT_LT(i, timeout) << "script never started";
    // script has performed its first write and should now be sleeping.
    py.mPy->kill();
    // wait for the script to terminate... one way or another.
    waitfor(*py.mPy);
#if LL_WINDOWS
    EXPECT_EQ(py.mPy->getStatus().mState, LLProcess::EXITED) << "Status.mState";
    EXPECT_EQ(py.mPy->getStatus().mData,  -1) << "Status.mData";
#else
    EXPECT_EQ(py.mPy->getStatus().mState, LLProcess::KILLED) << "Status.mState";
    EXPECT_EQ(py.mPy->getStatus().mData,  SIGTERM) << "Status.mData";
#endif
    // If kill() failed, the script would have woken up on its own and
    // overwritten the file with 'bad'. But if kill() succeeded, it should
    // not have had that chance.
    EXPECT_EQ(readfile(out.getPath()), "ok") << get_test_name() << " script output";
}

TEST_F(LLProcessTest, ImplicitKill)
{
    NamedTempFile out("out", "not started");
    LLProcess::handle phandle(0);
    {
        PythonProcessLauncher py(get_test_name(),
                                 "from __future__ import with_statement\n"
                                 "import sys, time\n"
                                 "with open(sys.argv[1], 'w') as f:\n"
                                 "    f.write('ok')\n"
                                 "# now sleep; expect caller to kill\n"
                                 "time.sleep(120)\n"
                                 "# if caller hasn't managed to kill by now, bad\n"
                                 "with open(sys.argv[1], 'w') as f:\n"
                                 "    f.write('bad')\n");
        py.mParams.args.add(out.getPath().string());
        py.launch();
        // Capture handle for later
        phandle = py.mPy->getProcessHandle();
        // Wait for the script to wake up and do its first write
        int i = 0, timeout = 60;
        for ( ; i < timeout; ++i)
        {
            yield();
            if (readfile(out.getPath(), "from kill() script") == "ok")
                break;
        }
        // If we broke this loop because of the counter, something's wrong
        ASSERT_LT(i, timeout) << "script never started";
        // Script has performed its first write and should now be sleeping.
        // Destroy the LLProcess, which should kill the child.
    }
    // wait for the script to terminate... one way or another.
    waitfor(phandle, "kill() script");
    // If kill() failed, the script would have woken up on its own and
    // overwritten the file with 'bad'. But if kill() succeeded, it should
    // not have had that chance.
    EXPECT_EQ(readfile(out.getPath()), "ok") << get_test_name() << " script output";
}

TEST_F(LLProcessTest, AutokillFalse)
{
    NamedTempFile from("from", "not started");
    NamedTempFile to("to", "");
    LLProcess::handle phandle(0);
    {
        PythonProcessLauncher py(get_test_name(),
                                 "from __future__ import with_statement\n"
                                 "import sys, time\n"
                                 "with open(sys.argv[1], 'w') as f:\n"
                                 "    f.write('ok')\n"
                                 "# wait for 'go' from test program\n"
                                 "for i in range(60):\n"
                                 "    time.sleep(1)\n"
                                 "    with open(sys.argv[2]) as f:\n"
                                 "        go = f.read()\n"
                                 "    if go == 'go':\n"
                                 "        break\n"
                                 "else:\n"
                                 "    with open(sys.argv[1], 'w') as f:\n"
                                 "        f.write('never saw go')\n"
                                 "    sys.exit(1)\n"
                                 "# okay, saw 'go', write 'ack'\n"
                                 "with open(sys.argv[1], 'w') as f:\n"
                                 "    f.write('ack')\n");
        py.mParams.args.add(from.getPath().string());
        py.mParams.args.add(to.getPath().string());
        py.mParams.autokill = false;
        py.launch();
        // Capture handle for later
        phandle = py.mPy->getProcessHandle();
        // Wait for the script to wake up and do its first write
        int i = 0, timeout = 60;
        for ( ; i < timeout; ++i)
        {
            yield();
            if (readfile(from.getPath(), "from autokill script") == "ok")
                break;
        }
        // If we broke this loop because of the counter, something's wrong
        ASSERT_LT(i, timeout) << "script never started";
        // Now destroy the LLProcess, which should NOT kill the child!
    }
    // If the destructor killed the child anyway, give it time to die
    yield(2);
    // How do we know it's not terminated? By making it respond to
    // a specific stimulus in a specific way.
    {
        llofstream outf(to.getPath());
        outf << "go";
    } // flush and close.
    // now wait for the script to terminate... one way or another.
    waitfor(phandle, "autokill script");
    // If the LLProcess destructor implicitly called kill(), the
    // script could not have written 'ack' as we expect.
    EXPECT_EQ(readfile(from.getPath()), "ack") << get_test_name() << " script output";
}

TEST_F(LLProcessTest, AttachedFalse)
{
    // almost just like autokill=false, except set autokill=true with
    // attached=false.
    NamedTempFile from("from", "not started");
    NamedTempFile to("to", "");
    LLProcess::handle phandle(0);
    {
        PythonProcessLauncher py(get_test_name(),
                                 "from __future__ import with_statement\n"
                                 "import sys, time\n"
                                 "with open(sys.argv[1], 'w') as f:\n"
                                 "    f.write('ok')\n"
                                 "# wait for 'go' from test program\n"
                                 "for i in range(60):\n"
                                 "    time.sleep(1)\n"
                                 "    with open(sys.argv[2]) as f:\n"
                                 "        go = f.read()\n"
                                 "    if go == 'go':\n"
                                 "        break\n"
                                 "else:\n"
                                 "    with open(sys.argv[1], 'w') as f:\n"
                                 "        f.write('never saw go')\n"
                                 "    sys.exit(1)\n"
                                 "# okay, saw 'go', write 'ack'\n"
                                 "with open(sys.argv[1], 'w') as f:\n"
                                 "    f.write('ack')\n");
        py.mParams.args.add(from.getPath().string());
        py.mParams.args.add(to.getPath().string());
        py.mParams.autokill = true;
        py.mParams.attached = false;
        py.launch();
        // Capture handle for later
        phandle = py.mPy->getProcessHandle();
        // Wait for the script to wake up and do its first write
        int i = 0, timeout = 60;
        for ( ; i < timeout; ++i)
        {
            yield();
            if (readfile(from.getPath(), "from autokill script") == "ok")
                break;
        }
        // If we broke this loop because of the counter, something's wrong
        ASSERT_LT(i, timeout) << "script never started";
        // Now destroy the LLProcess, which should NOT kill the child!
    }
    // If the destructor killed the child anyway, give it time to die
    yield(2);
    // How do we know it's not terminated? By making it respond to
    // a specific stimulus in a specific way.
    {
        llofstream outf(to.getPath());
        outf << "go";
    } // flush and close.
    // now wait for the script to terminate... one way or another.
    waitfor(phandle, "autokill script");
    // If the LLProcess destructor implicitly called kill(), the
    // script could not have written 'ack' as we expect.
    EXPECT_EQ(readfile(from.getPath()), "ack") << get_test_name() << " script output";
}

TEST_F(LLProcessTest, BogusFileParam)
{
    CaptureLog recorder;
    PythonProcessLauncher py(get_test_name(),
        "from __future__ import print_function\n"
        "print('Hello world')\n");
    py.mParams.files.add(LLProcess::FileParam("bogus"));
    py.mPy = LLProcess::create(py.mParams);
    ASSERT_FALSE(py.mPy) << "should have rejected 'bogus'";
    std::string message(recorder.messageWith("bogus"));
    EXPECT_THAT(message, ::testing::HasSubstr("stdin")) << "did not name 'stdin'";
}

TEST_F(LLProcessTest, FileFileParam)
{
    // Replace this test with one or more real 'file' tests when we
    // implement 'file' support
    PythonProcessLauncher py(get_test_name(),
        "from __future__ import print_function\n"
        "print('Hello world')\n");
    py.mParams.files.add(LLProcess::FileParam());
    py.mParams.files.add(LLProcess::FileParam("file"));
    py.mPy = LLProcess::create(py.mParams);
    EXPECT_FALSE(py.mPy) << "should have rejected 'file'";
}

TEST_F(LLProcessTest, TpipeFileParam)
{
    // Replace this test with one or more real 'tpipe' tests when we
    // implement 'tpipe' support
    CaptureLog recorder;
    PythonProcessLauncher py(get_test_name(),
        "from __future__ import print_function\n"
        "print('Hello world')\n");
    py.mParams.files.add(LLProcess::FileParam());
    py.mParams.files.add(LLProcess::FileParam("tpipe"));
    py.mPy = LLProcess::create(py.mParams);
    ASSERT_FALSE(py.mPy) << "should have rejected 'tpipe'";
    std::string message(recorder.messageWith("tpipe"));
    EXPECT_THAT(message, ::testing::HasSubstr("stdout")) << "did not name 'stdout'";
}

TEST_F(LLProcessTest, NpipeFileParam)
{
    // Replace this test with one or more real 'npipe' tests when we
    // implement 'npipe' support
    CaptureLog recorder;
    PythonProcessLauncher py(get_test_name(),
        "from __future__ import print_function\n"
        "print('Hello world')\n");
    py.mParams.files.add(LLProcess::FileParam());
    py.mParams.files.add(LLProcess::FileParam());
    py.mParams.files.add(LLProcess::FileParam("npipe"));
    py.mPy = LLProcess::create(py.mParams);
    ASSERT_FALSE(py.mPy) << "should have rejected 'npipe'";
    std::string message(recorder.messageWith("npipe"));
    EXPECT_THAT(message, ::testing::HasSubstr("stderr")) << "did not name 'stderr'";
}

TEST_F(LLProcessTest, InternalPipeNameWarning)
{
    CaptureLog recorder;
    PythonProcessLauncher py(get_test_name(),
                             "import sys\n"
                             "sys.exit(7)\n");
    py.mParams.files.add(LLProcess::FileParam("pipe", "somename"));
    py.run();                   // verify that it did launch anyway
    EXPECT_EQ(py.mPy->getStatus().mState, LLProcess::EXITED) << "Status.mState";
    EXPECT_EQ(py.mPy->getStatus().mData,  7) << "Status.mData";
    std::string message(recorder.messageWith("not yet supported"));
    EXPECT_THAT(message, ::testing::HasSubstr("somename"))
        << "log message did not mention internal pipe name";
}

/*-------------- support for "get*Pipe() validation" test --------------*/
#define TEST_getPipe(PROCESS, GETPIPE, GETOPTPIPE, VALID, NOPIPE, BADPIPE) \
    do                                                                  \
    {                                                                   \
        std::string threw;                                              \
        /* Both the following calls should work. */                     \
        (PROCESS).GETPIPE(VALID);                                       \
        EXPECT_TRUE((PROCESS).GETOPTPIPE(VALID)) << #GETOPTPIPE "(" #VALID ") failed"; \
        /* pass obviously bogus PIPESLOT */                             \
        CATCH_IN(threw, LLProcess::NoPipe, (PROCESS).GETPIPE(LLProcess::FILESLOT(4))); \
        EXPECT_THAT(threw, ::testing::HasSubstr("no slot")) << "didn't reject bad slot"; \
        EXPECT_THAT(threw, ::testing::HasSubstr("4")) << "didn't mention bad slot num"; \
        EXPECT_FAIL_WITH_LOG(threw, (PROCESS).GETOPTPIPE(LLProcess::FILESLOT(4))); \
        /* pass NOPIPE */                                               \
        CATCH_IN(threw, LLProcess::NoPipe, (PROCESS).GETPIPE(NOPIPE));  \
        EXPECT_THAT(threw, ::testing::HasSubstr("not a monitored")) << "didn't reject non-pipe"; \
        EXPECT_FAIL_WITH_LOG(threw, (PROCESS).GETOPTPIPE(NOPIPE));      \
        /* pass BADPIPE: FILESLOT isn't empty but wrong direction */    \
        CATCH_IN(threw, LLProcess::NoPipe, (PROCESS).GETPIPE(BADPIPE)); \
        /* sneaky: GETPIPE is getReadPipe or getWritePipe */            \
        /* so skip "get" to obtain ReadPipe or WritePipe  :-P  */       \
        EXPECT_THAT(threw, ::testing::HasSubstr((#GETPIPE)+3)) << "didn't reject wrong pipe"; \
        EXPECT_FAIL_WITH_LOG(threw, (PROCESS).GETOPTPIPE(BADPIPE));     \
    } while (0)

/// For expecting exceptions. Execute CODE, catch EXCEPTION, store its what()
/// in std::string THREW, ensure it's not empty (i.e. EXCEPTION did happen).
#define CATCH_IN(THREW, EXCEPTION, CODE)                                \
    do                                                                  \
    {                                                                   \
        (THREW) = catch_what<EXCEPTION>([&](){                          \
                CODE;                                                   \
            });                                                         \
        ASSERT_FALSE((THREW).empty()) << "failed to throw " #EXCEPTION ": " #CODE; \
    } while (0)

#define EXPECT_FAIL_WITH_LOG(EXPECT, CODE)                              \
    do                                                                  \
    {                                                                   \
        CaptureLog recorder;                                            \
        EXPECT_FALSE(CODE) << #CODE " succeeded";                       \
        recorder.messageWith(EXPECT);                                   \
    } while (0)

TEST_F(LLProcessTest, GetPipeValidation)
{
    PythonProcessLauncher py(get_test_name(),
        "from __future__ import print_function\n"
        "print('this output is expected')\n");
    py.mParams.files.add(LLProcess::FileParam("pipe")); // pipe for  stdin
    py.mParams.files.add(LLProcess::FileParam());       // inherit stdout
    py.mParams.files.add(LLProcess::FileParam("pipe")); // pipe for stderr
    py.run();
    TEST_getPipe(*py.mPy, getWritePipe, getOptWritePipe,
        LLProcess::STDIN,   // VALID
        LLProcess::STDOUT,  // NOPIPE
        LLProcess::STDERR); // BADPIPE
    TEST_getPipe(*py.mPy, getReadPipe,  getOptReadPipe,
        LLProcess::STDERR,  // VALID
        LLProcess::STDOUT,  // NOPIPE
        LLProcess::STDIN);  // BADPIPE
}

TEST_F(LLProcessTest, TalkToStdinStdout)
{
    PythonProcessLauncher py(get_test_name(),
                             "from __future__ import print_function\n"
                             "import sys, time\n"
                             "print('ok')\n"
                             "sys.stdout.flush()\n"
                             "# wait for 'go' from test program\n"
                             "go = sys.stdin.readline()\n"
                             "if go != 'go\\n':\n"
                             "    sys.exit('expected \"go\", saw %r' % go)\n"
                             "print('ack')\n");
    py.mParams.files.add(LLProcess::FileParam("pipe")); // stdin
    py.mParams.files.add(LLProcess::FileParam("pipe")); // stdout
    py.launch();
    LLProcess::ReadPipe& childout(py.mPy->getReadPipe(LLProcess::STDOUT));
    int i, timeout = 60;
    for (i = 0; i < timeout && py.mPy->isRunning() && childout.size() < 3; ++i)
    {
        yield();
    }
    ASSERT_LT(i, timeout) << "script never started";
    EXPECT_EQ(childout.getline(), "ok") << "bad wakeup from stdin/stdout script";
    // important to get the implicit flush from std::endl
    py.mPy->getWritePipe().get_ostream() << "go" << std::endl;
    waitfor(*py.mPy);
    ASSERT_TRUE(childout.contains("\n")) << "script never replied";
    EXPECT_EQ(childout.getline(), "ack") << "child didn't ack";
    EXPECT_EQ(py.mPy->getStatus().mState, LLProcess::EXITED) << "bad child termination";
    EXPECT_EQ(py.mPy->getStatus().mData,  0) << "bad child exit code";
}

namespace
{
    struct EventListener
    {
        EventListener(const EventListener&) = delete;
        EventListener& operator=(const EventListener&) = delete;

        EventListener(LLEventPump& pump)
        {
            mConnection =
                pump.listen("EventListener", boost::bind(&EventListener::tick, this, _1));
        }

        bool tick(const LLSD& data)
        {
            mHistory.push_back(data);
            return false;
        }

        template <typename CALLABLE>
        void checkHistory(CALLABLE&& code)
        {
            // we expect this lambda to contain EXPECT_*() / ASSERT_*() checks
            std::forward<CALLABLE>(code)(mHistory);
            if (::testing::Test::HasFailure())
            {
                LL_INFOS() << "event history:" << LL_ENDL;
                for (const LLSD& item : mHistory)
                {
                    LL_INFOS() << item << LL_ENDL;
                }
            }
        }

        using Listory = std::list<LLSD>;
        Listory mHistory;
        LLTempBoundListener mConnection;
    };

    bool ack(std::ostream& out, const LLSD& data)
    {
        out << "continue" << std::endl;
        return false;
    }
} // anonymous namespace

TEST_F(LLProcessTest, ListenForReadPipeEvents)
{
    PythonProcessLauncher py(get_test_name(),
                             "import sys\n"
                             "sys.stdout.write('abc')\n"
                             "sys.stdout.flush()\n"
                             "sys.stdin.readline()\n"
                             "sys.stdout.write('def')\n"
                             "sys.stdout.flush()\n"
                             "sys.stdin.readline()\n"
                             "sys.stdout.write('ghi\\n')\n"
                             "sys.stdout.flush()\n"
                             "sys.stdin.readline()\n"
                             "sys.stdout.write('second line\\n')\n");
    py.mParams.files.add(LLProcess::FileParam("pipe")); // stdin
    py.mParams.files.add(LLProcess::FileParam("pipe")); // stdout
    py.launch();
    std::ostream& childin(py.mPy->getWritePipe(LLProcess::STDIN).get_ostream());
    LLProcess::ReadPipe& childout(py.mPy->getReadPipe(LLProcess::STDOUT));
    // lift the default limit; allow event to carry (some of) the actual data
    childout.setLimit(20);
    // listen for incoming data on childout
    EventListener listener(childout.getPump());
    // also listen with a function that prompts the child to continue
    // every time we see output
    LLTempBoundListener connection(
        childout.getPump().listen("ack", boost::bind(ack, boost::ref(childin), _1)));
    int i, timeout = 60;
    // wait through stuttering first line
    for (i = 0; i < timeout && py.mPy->isRunning() && ! childout.contains("\n"); ++i)
    {
        yield();
    }
    ASSERT_LT(i, timeout) << "couldn't get first line";
    // disconnect from listener
    listener.mConnection.disconnect();
    // finish out the run
    waitfor(*py.mPy);
    // now verify history
    listener.checkHistory(
        [](const EventListener::Listory& history)
        {
            auto li(history.begin()), lend(history.end());
            ASSERT_TRUE(li != lend) << "no events";
            EXPECT_EQ((*li)["data"].asString(), "abc") << "history[0]";
            EXPECT_EQ((*li)["len"].asInteger(), 3) << "history[0] len";
            ++li;
            ASSERT_TRUE(li != lend) << "only 1 event";
            EXPECT_EQ((*li)["data"].asString(), "abcdef") << "history[1]";
            EXPECT_EQ((*li)["len"].asInteger(), 6) << "history[1] len";
            ++li;
            ASSERT_TRUE(li != lend) << "only 2 events";
            EXPECT_EQ((*li)["data"].asString(), "abcdefghi" EOL) << "history[2]";
            EXPECT_EQ((*li)["len"].asInteger(), LLSD::Integer(9 + sizeof(EOL) - 1)) << "history[2] len";
            ++li;
            // We DO NOT expect a whole new event for the second line because we
            // disconnected.
            EXPECT_TRUE(li == lend) << "more than 3 events";
        });
}

TEST_F(LLProcessTest, ReadPipeEofEvent)
{
    PythonProcessLauncher py(get_test_name(),
        "import time\n"
        "time.sleep(1.5)\n");
    py.mParams.files.add(LLProcess::FileParam()); // stdin
    py.mParams.files.add(LLProcess::FileParam("pipe")); // stdout
    py.launch();
    LLProcess::ReadPipe& childout(py.mPy->getReadPipe(LLProcess::STDOUT));
    EventListener listener(childout.getPump());
    waitfor(*py.mPy);
    // On Windows the pipe-close EOF notification can trail the process exit
    // status by a short interval, so keep pumping for up to 1 second
    // (20 * 50 ms) until it arrives.
    for (int i = 0; i < EOF_EVENT_RETRY_COUNT && listener.mHistory.empty(); ++i)
    {
        std::this_thread::sleep_for(EOF_EVENT_RETRY_DELAY);
        LLEventPumps::instance().obtain("mainloop").post(LLSD());
    }
    // We can't be positive there will only be a single event, if the OS
    // (or any other intervening layer) does crazy buffering. What we want
    // to ensure is that there was exactly ONE event with "eof" true, and
    // that it was the LAST event.
    listener.checkHistory(
        [](const EventListener::Listory& history)
        {
            auto rli(history.rbegin()), rlend(history.rend());
            ASSERT_TRUE(rli != rlend) << "no events";
            EXPECT_TRUE((*rli)["eof"].asBoolean()) << "last event not \"eof\"";
            while (++rli != rlend)
            {
                EXPECT_FALSE((*rli)["eof"].asBoolean()) << "\"eof\" event not last";
            }
        });
}

TEST_F(LLProcessTest, SetLimit)
{
    PythonProcessLauncher py(get_test_name(),
                             "import sys\n"
                             "sys.stdout.write(sys.argv[1])\n");
    std::string abc("abcdefghijklmnopqrstuvwxyz");
    py.mParams.args.add(abc);
    py.mParams.files.add(LLProcess::FileParam()); // stdin
    py.mParams.files.add(LLProcess::FileParam("pipe")); // stdout
    py.launch();
    LLProcess::ReadPipe& childout(py.mPy->getReadPipe(LLProcess::STDOUT));
    // listen for incoming data on childout
    EventListener listener(childout.getPump());
    // but set limit
    childout.setLimit(10);
    EXPECT_EQ(childout.getLimit(), 10u) << "getLimit() after setlimit(10)";
    // okay, pump I/O to pick up output from child
    waitfor(*py.mPy);
    listener.checkHistory(
        [abc](const EventListener::Listory& history)
        {
            ASSERT_FALSE(history.empty()) << "no events";
            // For all we know, that data could have arrived in several different
            // bursts... probably not, but anyway, only check the last one.
            EXPECT_EQ(history.back()["len"].asInteger(), LLSD::Integer(abc.length()))
                << "event[\"len\"]";
            EXPECT_EQ(history.back()["data"].asString().length(), 10u)
                << "length of setLimit(10) data";
        });
}

TEST_F(LLProcessTest, PeekReadPipeData)
{
    PythonProcessLauncher py(get_test_name(),
                             "import sys\n"
                             "sys.stdout.write(sys.argv[1])\n");
    std::string abc("abcdefghijklmnopqrstuvwxyz");
    py.mParams.args.add(abc);
    py.mParams.files.add(LLProcess::FileParam()); // stdin
    py.mParams.files.add(LLProcess::FileParam("pipe")); // stdout
    py.launch();
    LLProcess::ReadPipe& childout(py.mPy->getReadPipe(LLProcess::STDOUT));
    // okay, pump I/O to pick up output from child
    waitfor(*py.mPy);
    // peek() with substr args
    EXPECT_EQ(childout.peek(), abc) << "peek()";
    EXPECT_EQ(childout.peek(23), abc.substr(23)) << "peek(23)";
    EXPECT_EQ(childout.peek(5, 3), abc.substr(5, 3)) << "peek(5, 3)";
    EXPECT_EQ(childout.peek(27, 2), "") << "peek(27, 2)";
    EXPECT_EQ(childout.peek(23, 5), "xyz") << "peek(23, 5)";
    // contains() -- we don't exercise as thoroughly as find() because the
    // contains() implementation is trivially (and visibly) based on find()
    EXPECT_FALSE(childout.contains(":")) << "contains(\":\")";
    EXPECT_FALSE(childout.contains(':')) << "contains(':')";
    EXPECT_TRUE(childout.contains("d")) << "contains(\"d\")";
    EXPECT_TRUE(childout.contains('d')) << "contains('d')";
    EXPECT_TRUE(childout.contains("klm")) << "contains(\"klm\")";
    EXPECT_FALSE(childout.contains("klx")) << "contains(\"klx\")";
    // find()
    EXPECT_EQ(childout.find(":"), LLProcess::ReadPipe::npos) << "find(\":\")";
    EXPECT_EQ(childout.find(':'), LLProcess::ReadPipe::npos) << "find(':')";
    EXPECT_EQ(childout.find("d"), 3u) << "find(\"d\")";
    EXPECT_EQ(childout.find('d'), 3u) << "find('d')";
    EXPECT_EQ(childout.find("d", 3), 3u) << "find(\"d\", 3)";
    EXPECT_EQ(childout.find('d', 3), 3u) << "find('d', 3)";
    EXPECT_EQ(childout.find("d", 4), LLProcess::ReadPipe::npos) << "find(\"d\", 4)";
    EXPECT_EQ(childout.find('d', 4), LLProcess::ReadPipe::npos) << "find('d', 4)";
    // The case of offset == end and offset > end are different. In the
    // first case, we can form a valid (albeit empty) iterator range and
    // search that. In the second, guard logic in the implementation must
    // realize we can't form a valid iterator range.
    EXPECT_EQ(childout.find("d", 26), LLProcess::ReadPipe::npos) << "find(\"d\", 26)";
    EXPECT_EQ(childout.find('d', 26), LLProcess::ReadPipe::npos) << "find('d', 26)";
    EXPECT_EQ(childout.find("d", 27), LLProcess::ReadPipe::npos) << "find(\"d\", 27)";
    EXPECT_EQ(childout.find('d', 27), LLProcess::ReadPipe::npos) << "find('d', 27)";
    EXPECT_EQ(childout.find("ghi"), 6u) << "find(\"ghi\")";
    EXPECT_EQ(childout.find("ghi"), 6u) << "find(\"ghi\", 6)";
    EXPECT_EQ(childout.find("ghi", 7), LLProcess::ReadPipe::npos) << "find(\"ghi\", 7)";
    EXPECT_EQ(childout.find("ghi", 26), LLProcess::ReadPipe::npos) << "find(\"ghi\", 26)";
    EXPECT_EQ(childout.find("ghi", 27), LLProcess::ReadPipe::npos) << "find(\"ghi\", 27)";
}

TEST_F(LLProcessTest, BadPostend)
{
    std::string pumpname("postend");
    EventListener listener(LLEventPumps::instance().obtain(pumpname));
    LLProcess::Params params;
    params.desc = get_test_name();
    params.postend = pumpname;
    LLProcessPtr child = LLProcess::create(params);
    ASSERT_FALSE(child) << "shouldn't have launched";
    listener.checkHistory(
        [&params](const EventListener::Listory& history)
        {
            ASSERT_EQ(history.size(), 1u) << "number of postend events";
            LLSD postend(history.front());
            EXPECT_FALSE(postend.has("id")) << "has id";
            EXPECT_EQ(postend["desc"].asString(), std::string(params.desc)) << "desc";
            EXPECT_EQ(postend["state"].asInteger(), LLProcess::UNSTARTED) << "state";
            EXPECT_FALSE(postend.has("data")) << "has data";
            std::string error(postend["string"]);
            // All we get from canned parameter validation is a bool, so the
            // "validation failed" message we ourselves generate can't mention
            // "executable" by name. Just check that it's nonempty.
            //EXPECT_THAT(error, ::testing::HasSubstr("executable")) << "error";
            EXPECT_FALSE(error.empty()) << "string";
        });
}

TEST_F(LLProcessTest, GoodPostend)
{
    PythonProcessLauncher py(get_test_name(),
                             "import sys\n"
                             "sys.exit(35)\n");
    std::string pumpname("postend");
    EventListener listener(LLEventPumps::instance().obtain(pumpname));
    py.mParams.postend = pumpname;
    py.launch();
    LLProcess::id childid(py.mPy->getProcessID());
    // Don't use waitfor(), which calls isRunning(); instead wait for an
    // event on pumpname.
    int i, timeout = 60;
    for (i = 0; i < timeout && listener.mHistory.empty(); ++i)
    {
        yield();
    }
    listener.checkHistory(
        [i, timeout, childid](const EventListener::Listory& history)
        {
            ASSERT_LT(i, timeout) << "no postend event";
            ASSERT_EQ(history.size(), 1u) << "number of postend events";
            LLSD postend(history.front());
            EXPECT_EQ(postend["id"].asInteger(), LLSD::Integer(childid)) << "id";
            EXPECT_FALSE(postend["desc"].asString().empty()) << "desc empty";
            EXPECT_EQ(postend["state"].asInteger(), LLProcess::EXITED) << "state";
            EXPECT_EQ(postend["data"].asInteger(),  35) << "data";
            std::string str(postend["string"]);
            EXPECT_THAT(str, ::testing::HasSubstr("exited")) << "string";
            EXPECT_THAT(str, ::testing::HasSubstr("35")) << "string";
        });
}

namespace
{
    struct PostendListener
    {
        PostendListener(LLProcess::ReadPipe& rpipe,
                        const std::string& pumpname,
                        const std::string& expect):
            mReadPipe(rpipe),
            mExpect(expect),
            mTriggered(false)
        {
            LLEventPumps::instance().obtain(pumpname)
                .listen("PostendListener", boost::bind(&PostendListener::postend, this, _1));
        }

        bool postend(const LLSD&)
        {
            mTriggered = true;
            EXPECT_EQ(mReadPipe.read(mReadPipe.size()), mExpect) << "postend listener";
            return false;
        }

        LLProcess::ReadPipe& mReadPipe;
        std::string mExpect;
        bool mTriggered;
    };
} // anonymous namespace

TEST_F(LLProcessTest, AllDataVisibleAtPostend)
{
    PythonProcessLauncher py(get_test_name(),
                             "import sys\n"
                             // note, no '\n' in written data
                             "sys.stdout.write('partial line')\n");
    std::string pumpname("postend");
    py.mParams.files.add(LLProcess::FileParam()); // stdin
    py.mParams.files.add(LLProcess::FileParam("pipe")); // stdout
    py.mParams.postend = pumpname;
    py.launch();
    PostendListener listener(py.mPy->getReadPipe(LLProcess::STDOUT),
                             pumpname,
                             "partial line");
    waitfor(*py.mPy);
    EXPECT_TRUE(listener.mTriggered) << "postend never triggered";
}

TEST_F(LLProcessTest, LargeStdinWrite)
{
    PythonProcessLauncher py(get_test_name(),
                             "import sys\n"
                             "expected = int(sys.argv[1])\n"
                             "data = sys.stdin.buffer.read(expected)\n"
                             "if len(data) != expected:\n"
                             "    print('short read %s' % len(data))\n"
                             "elif data != (b'x' * expected):\n"
                             "    print('payload mismatch')\n"
                             "else:\n"
                             "    print('ok')\n");
    const std::size_t payload_size = 1024 * 1024;
    const std::string payload(payload_size, 'x');
    py.mParams.args.add(stringize(payload_size));
    py.mParams.files.add(LLProcess::FileParam("pipe")); // stdin
    py.mParams.files.add(LLProcess::FileParam("pipe")); // stdout
    py.launch();

    LLProcess::ReadPipe& childout(py.mPy->getReadPipe(LLProcess::STDOUT));
    std::ostream& childin(py.mPy->getWritePipe(LLProcess::STDIN).get_ostream());
    childin.write(payload.data(), payload.size());
    childin.flush();

    int i, timeout = 20;
    for (i = 0; i < timeout && py.mPy->isRunning() && ! childout.contains("\n"); ++i)
    {
        yield();
    }
    ASSERT_LT(i, timeout) << "large stdin write timed out";
    ASSERT_TRUE(childout.contains("\n")) << "child never replied";
    EXPECT_EQ(childout.getline(), "ok") << "large stdin ack";
    waitfor(*py.mPy);
    EXPECT_EQ(py.mPy->getStatus().mState, LLProcess::EXITED) << "bad child termination";
    EXPECT_EQ(py.mPy->getStatus().mData, 0) << "bad child exit code";
}

TEST_F(LLProcessTest, AllThreePipesActive)
{
    PythonProcessLauncher py(get_test_name(),
                             "import sys\n"
                             "sys.stdout.write('stdout message\\n')\n"
                             "sys.stderr.write('stderr message\\n')\n"
                             "sys.stdout.flush()\n"
                             "sys.stderr.flush()\n"
                             "input_data = sys.stdin.readline()\n"
                             "sys.stdout.write('received: ' + input_data)\n");
    py.mParams.files.add(LLProcess::FileParam("pipe")); // stdin
    py.mParams.files.add(LLProcess::FileParam("pipe")); // stdout
    py.mParams.files.add(LLProcess::FileParam("pipe")); // stderr
    py.launch();

    LLProcess::ReadPipe& childout = py.mPy->getReadPipe(LLProcess::STDOUT);
    LLProcess::ReadPipe& childerr = py.mPy->getReadPipe(LLProcess::STDERR);

    // Wait for initial output
    int i, timeout = 60;
    for (i = 0; i < timeout && (!childout.contains("\n") || !childerr.contains("\n")); ++i)
    {
        yield();
    }
    ASSERT_LT(i, timeout) << "initial output timeout";

    EXPECT_EQ(childout.getline(), "stdout message") << "stdout message";
    EXPECT_EQ(childerr.getline(), "stderr message") << "stderr message";

    py.mPy->getWritePipe().get_ostream() << "test input" << std::endl;

    waitfor(*py.mPy);
    ASSERT_TRUE(childout.contains("\n")) << "script never replied";
    EXPECT_EQ(childout.getline(), "received: test input") << "echo response";
}

TEST_F(LLProcessTest, ProcessStateTransitions)
{
    PythonProcessLauncher py(get_test_name(),
                             "import time\n"
                             "time.sleep(1)\n");

    py.launch();

    // Immediately after launch
    LLProcess::Status status = py.mPy->getStatus();
    EXPECT_EQ(status.mState, LLProcess::RUNNING) << "post-launch state";
    EXPECT_TRUE(py.mPy->isRunning()) << "process is running";

    // After completion
    waitfor(*py.mPy);
    status = py.mPy->getStatus();
    EXPECT_EQ(status.mState, LLProcess::EXITED) << "post-completion state";
    EXPECT_FALSE(py.mPy->isRunning()) << "process is not running";
}

TEST_F(LLProcessTest, ReadPipeLimitWithRapidData)
{
    PythonProcessLauncher py(get_test_name(),
                         "import sys\n"
                         "for i in range(100):\n"
                         "    sys.stdout.write('line %d\\n' % i)\n"
                         "    sys.stdout.flush()\n");
    py.mParams.files.add(LLProcess::FileParam()); // stdin
    py.mParams.files.add(LLProcess::FileParam("pipe")); // stdout
    py.launch();

    LLProcess::ReadPipe& childout = py.mPy->getReadPipe(LLProcess::STDOUT);
    childout.setLimit(50); // Small limit

    EventListener listener(childout.getPump());
    waitfor(*py.mPy);

    // Verify that events respect the limit
    listener.checkHistory(
        [](const EventListener::Listory& history)
        {
            bool saw_data = false;
            for (const LLSD& event : history)
            {
                const std::string data = event["data"].asString();
                EXPECT_LE(data.length(), 50u) << "event data within limit";
                saw_data = saw_data || !data.empty();
            }
            EXPECT_TRUE(saw_data) << "saw at least one data event";
        });
}

TEST_F(LLProcessTest, NonexistentExecutable)
{
    LLProcess::Params params;
    params.executable = "/path/to/nonexistent/executable";
    std::string pumpname("postend_invalid");
    params.postend = pumpname;

    EventListener listener(LLEventPumps::instance().obtain(pumpname));

    LLProcessPtr child = LLProcess::create(params);
    ASSERT_FALSE(child) << "should not create invalid process";

    listener.checkHistory(
        [](const EventListener::Listory& history)
        {
            ASSERT_EQ(history.size(), 1u) << "got failure event";
            LLSD event = history.front();
            EXPECT_EQ(event["state"].asInteger(), LLProcess::UNSTARTED) << "state is UNSTARTED";
            EXPECT_FALSE(event["string"].asString().empty()) << "has error string";
        });
}

TEST_F(LLProcessTest, ProcessIdAndHandleValidity)
{
    PythonProcessLauncher py(get_test_name(),
                         "import time\n"
                         "time.sleep(1)\n");
    py.launch();

    LLProcess::id pid = py.mPy->getProcessID();
    LLProcess::handle handle = py.mPy->getProcessHandle();

    EXPECT_NE(pid, LLProcess::id(0)) << "PID is valid";
    EXPECT_NE(handle, LLProcess::handle(0)) << "handle is valid";

#if LL_WINDOWS
    // On Windows, verify handle is a valid process handle
    DWORD exitCode;
    ASSERT_NE(GetExitCodeProcess(handle, &exitCode), 0) << "GetExitCodeProcess succeeds";
    EXPECT_EQ(exitCode, DWORD(STILL_ACTIVE)) << "process still running";
#else
    // On POSIX, PID and handle should be the same
    EXPECT_EQ(pid, handle) << "PID equals handle";
    EXPECT_TRUE(py.mPy->isRunning()) << "process still running";
#endif

    waitfor(*py.mPy);
}

TEST_F(LLProcessTest, ReadPipeSearchAtBoundaries)
{
    PythonProcessLauncher py(get_test_name(),
                         "import sys\n"
                         "sys.stdout.write('abcdefghijklmnopqrstuvwxyz')\n");
    py.mParams.files.add(LLProcess::FileParam()); // stdin
    py.mParams.files.add(LLProcess::FileParam("pipe")); // stdout
    py.launch();

    LLProcess::ReadPipe& childout = py.mPy->getReadPipe(LLProcess::STDOUT);
    waitfor(*py.mPy);

    // Test find at exact end
    EXPECT_NE(childout.find("xyz", 23), LLProcess::ReadPipe::npos) << "find at end succeeds";
    EXPECT_EQ(childout.find("a", 30), LLProcess::ReadPipe::npos) << "find past end returns npos";

    // Test empty string search
    EXPECT_TRUE(childout.contains("")) << "contains empty string";

    // Test single char at boundaries
    EXPECT_EQ(childout.find('a', 0), 0u) << "find 'a' at 0";
    EXPECT_EQ(childout.find('z'), 25u) << "find 'z' at end";

    // Test peek at boundaries
    EXPECT_EQ(childout.peek(26), "") << "peek at exact size";
    EXPECT_EQ(childout.peek(30, 10), "") << "peek past end";
}

TEST_F(LLProcessTest, RapidProcessLifecycle)
{
    const int ITERATIONS = 10;

    for (int i = 0; i < ITERATIONS; ++i)
    {
        PythonProcessLauncher py(STRINGIZE(get_test_name() << " " << i),
                                 "import sys\n"
                                 "sys.exit(0)\n");
        py.run();
        EXPECT_EQ(py.mPy->getStatus().mState, LLProcess::EXITED) << "quick exit status";
        EXPECT_EQ(py.mPy->getStatus().mData, 0) << "quick exit code";
        // Let the process object destroy
    }

    // Give time for cleanup
    yield(0);
}

TEST_F(LLProcessTest, ProcessWithNoOutput)
{
    PythonProcessLauncher py(get_test_name(),
        "import time\n"
        "time.sleep(1)\n"
        "# Produce no output\n");
    py.mParams.files.add(LLProcess::FileParam()); // stdin
    py.mParams.files.add(LLProcess::FileParam("pipe")); // stdout
    py.mParams.files.add(LLProcess::FileParam("pipe")); // stderr
    py.launch();

    LLProcess::ReadPipe& childout = py.mPy->getReadPipe(LLProcess::STDOUT);
    LLProcess::ReadPipe& childerr = py.mPy->getReadPipe(LLProcess::STDERR);

    EventListener outListener(childout.getPump());
    EventListener errListener(childerr.getPump());

    waitfor(*py.mPy);
    // On Windows the pipe-close EOF notification can trail the process exit
    // status by a short interval, so keep pumping for up to 1 second
    // (20 * 50 ms) until both pipes report it.
    for (int i = 0;
         i < EOF_EVENT_RETRY_COUNT &&
         (outListener.mHistory.empty() || errListener.mHistory.empty());
         ++i)
    {
        std::this_thread::sleep_for(EOF_EVENT_RETRY_DELAY);
        LLEventPumps::instance().obtain("mainloop").post(LLSD());
    }

    EXPECT_EQ(childout.size(), 0u) << "stdout size";
    EXPECT_EQ(childerr.size(), 0u) << "stderr size";
    EXPECT_EQ(py.mPy->getStatus().mState, LLProcess::EXITED) << "process exited";

    auto check_eof = [](const EventListener::Listory& history, const std::string& which)
    {
        ASSERT_EQ(history.size(), 1u) << which << " events";
        const LLSD& event = history.front();
        EXPECT_TRUE(event["eof"].asBoolean()) << which << " eof event";
        EXPECT_EQ(event["len"].asInteger(), 0) << which << " len";
    };

    outListener.checkHistory(
        [&](const EventListener::Listory& history)
        {
            check_eof(history, "stdout");
        });

    errListener.checkHistory(
        [&](const EventListener::Listory& history)
        {
            check_eof(history, "stderr");
        });
}

TEST_F(LLProcessTest, TickCompletesQuicklyAfterKill)
{
    // Regression test: tick() must not block after kill() is called.
    // The old Windows code called WaitForSingleObject(..., 100) in tick(),
    // causing a 100 ms stall on the main thread. This test ensures that a
    // mainloop tick completes well under that threshold even when the child
    // process has been killed and may still be exiting.
    PythonProcessLauncher py(get_test_name(),
                             "import time\n"
                             "time.sleep(120)\n");
    py.launch();

    // Wait for the process to start up
    yield();
    ASSERT_TRUE(py.mPy->isRunning()) << "process started";

    // Send the kill signal
    py.mPy->kill();

    // Sleep longer than the tick threshold to ensure the child has had
    // time to exit at the OS level, so the next tick is likely to enter
    // the "process just exited" code path that used to block for 100 ms.
    std::this_thread::sleep_for(std::chrono::milliseconds(100));

    // Time a single mainloop tick: it must not block
    auto start = std::chrono::steady_clock::now();
    LLEventPumps::instance().obtain("mainloop").post(LLSD());
    auto elapsed_ms = std::chrono::duration_cast<std::chrono::milliseconds>(
        std::chrono::steady_clock::now() - start).count();

    EXPECT_LT(elapsed_ms, 75) << "tick() took " << elapsed_ms << " ms, expected < 75 ms";

    // Let the process fully exit so cleanup is orderly
    waitfor(*py.mPy);
}

TEST_F(LLProcessTest, DestructorCompletesQuicklyAfterKill)
{
    // Regression test: after an explicit kill() call the destructor must
    // not perform a blocking wait.  The old Windows code called
    // WaitForSingleObject(..., 100) in the destructor, causing a 100 ms
    // stall on the main thread.  With mKillCalled set to true, the
    // destructor skips the termination/wait block entirely.
    PythonProcessLauncher py(get_test_name(),
                             "import time\n"
                             "time.sleep(120)\n");
    py.launch();

    // Wait for the process to start up
    yield();
    ASSERT_TRUE(py.mPy->isRunning()) << "process started";

    // Kill the process (sets mKillCalled = true)
    py.mPy->kill();

    // Time how long the destructor takes
    auto start = std::chrono::steady_clock::now();
    py.mPy.reset();  // explicit destruction
    auto elapsed_ms = std::chrono::duration_cast<std::chrono::milliseconds>(
        std::chrono::steady_clock::now() - start).count();

    EXPECT_LT(elapsed_ms, 75) << "destructor took " << elapsed_ms << " ms, expected < 75 ms";
}

TEST_F(LLProcessTest, AutokillEnsuresChildTerminationOnParentExit)
{
#if !LL_WINDOWS
    GTEST_SKIP() << "Windows-specific test";
#else
    verify_autokill_on_helper_exit(get_test_name(), 1);
#endif
}

TEST_F(LLProcessTest, MultipleProcessesWithAutokill)
{
#if !LL_WINDOWS
    GTEST_SKIP() << "Windows-specific test";
#else
    verify_autokill_on_helper_exit(get_test_name(), 2);
#endif
}
