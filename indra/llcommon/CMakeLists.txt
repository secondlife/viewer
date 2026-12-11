# -*- cmake -*-

project(llcommon)

include(00-Common)
include(LLCommon)
include(bugsplat)
include(Linking)
include(Boost)
include(LLSharedLibs)
include(Copy3rdPartyLibs)
include(ZLIBNG)
include(Tracy)
include(SSE2NEON)

set(llcommon_SOURCE_FILES
    apply.cpp
    commoncontrol.cpp
    indra_constants.cpp
    lazyeventapi.cpp
    llapp.cpp
    llapr.cpp
    llassettype.cpp
    llatomic.cpp
    llbase64.cpp
    llbitpack.cpp
    llcallbacklist.cpp
    llcleanup.cpp
    llcommon.cpp
    llcommonutils.cpp
    llcoros.cpp
    llcrc.cpp
    llcriticaldamp.cpp
    lldate.cpp
    lldeadmantimer.cpp
    lldependencies.cpp
    lldictionary.cpp
    llerror.cpp
    llevent.cpp
    lleventapi.cpp
    lleventcoro.cpp
    lleventdispatcher.cpp
    lleventfilter.cpp
    llevents.cpp
    lleventtimer.cpp
    llexception.cpp
    llfasttimer.cpp
    llfile.cpp
    llfindlocale.cpp
    llfixedbuffer.cpp
    llformat.cpp
    llframetimer.cpp
    llheartbeat.cpp
    llheteromap.cpp
    llinitparam.cpp
    llinitdestroyclass.cpp
    llinstancetracker.cpp
    llkeybind.cpp
    llleap.cpp
    llleaplistener.cpp
    llliveappconfig.cpp
    lllivefile.cpp
    llmd5.cpp
    llmemory.cpp
    llmemorystream.cpp
    llmetrics.cpp
    llmetricperformancetester.cpp
    llmortician.cpp
    llmutex.cpp
    llpointer.cpp
    llptrto.cpp
    llpredicate.cpp
    llprocess.cpp
    llprocessor.cpp
    llprocinfo.cpp
    llqueuedthread.cpp
    llrand.cpp
    llrefcount.cpp
    llrun.cpp
    llsd.cpp
    llsdjson.cpp
    llsdparam.cpp
    llsdserialize.cpp
    llsdserialize_xml.cpp
    llsdutil.cpp
    llsingleton.cpp
    llstacktrace.cpp
    llstreamtools.cpp
    llstring.cpp
    llstringtable.cpp
    llsys.cpp
    lltempredirect.cpp
    llthread.cpp
    llthreadsafequeue.cpp
    lltimer.cpp
    lltrace.cpp
    lltraceaccumulators.cpp
    lltracerecording.cpp
    lltracethreadrecorder.cpp
    lluri.cpp
    lluriparser.cpp
    lluuid.cpp
    llwatchdog.cpp
    llworkerthread.cpp
    hbxxh.cpp
    u64.cpp
    threadpool.cpp
    workqueue.cpp
    StackWalker.cpp
    )

set(llcommon_HEADER_FILES
    CMakeLists.txt

    always_return.h
    apply.h
    chrono.h
    classic_callback.h
    commoncontrol.h
    fsyspath.h
    function_types.h
    indra_constants.h
    lazyeventapi.h
    linden_common.h
    llalignedarray.h
    llapp.h
    llapr.h
    llassettype.h
    llatomic.h
    llbase64.h
    llbitpack.h
    llboost.h
    llcallbacklist.h
    llcleanup.h
    llcommon.h
    llcommonutils.h
    llcond.h
    llcoros.h
    llcrc.h
    llcriticaldamp.h
    lldate.h
    lldeadmantimer.h
    lldefs.h
    lldependencies.h
    lldepthstack.h
    lldictionary.h
    lldoubledispatch.h
    llendianswizzle.h
    llerror.h
    llerrorcontrol.h
    llevent.h
    lleventapi.h
    lleventcoro.h
    lleventdispatcher.h
    lleventfilter.h
    llevents.h
    lleventemitter.h
    llexception.h
    llfasttimer.h
    llfile.h
    llfindlocale.h
    llfixedbuffer.h
    llformat.h
    llframetimer.h
    llhandle.h
    llhash.h
    llheartbeat.h
    llheteromap.h
    llindexedvector.h
    llinitdestroyclass.h
    llinitparam.h
    llinstancetracker.h
    llinstancetrackersubclass.h
    llkeybind.h
    llkeythrottle.h
    llleap.h
    llleaplistener.h
    llliveappconfig.h
    lllivefile.h
    llmainthreadtask.h
    llmd5.h
    llmemory.h
    llmemorystream.h
    llmetrics.h
    llmetricperformancetester.h
    llmortician.h
    llmutex.h
    llnametable.h
    llpointer.h
    llprofiler.h
    llprofilercategories.h
    llpounceable.h
    llpredicate.h
    llpreprocessor.h
    llpriqueuemap.h
    llprocess.h
    llprocessor.h
    llprocinfo.h
    llptrto.h
    llqueuedthread.h
    llrand.h
    llrefcount.h
    llregex.h
    llregistry.h
    llrun.h
    llsafehandle.h
    llsd.h
    llsdjson.h
    llsdparam.h
    llsdserialize.h
    llsdserialize_xml.h
    llsdutil.h
    llsimplehash.h
    llsingleton.h
    llstacktrace.h
    llstl.h
    llstreamtools.h
    llstrider.h
    llstring.h
    llstringtable.h
    llstaticstringtable.h
    llstatsaccumulator.h
    llsys.h
    lltempredirect.h
    llthread.h
    llthreadlocalstorage.h
    llthreadsafequeue.h
    lltimer.h
    lltrace.h
    lltraceaccumulators.h
    lltracerecording.h
    lltracethreadrecorder.h
    lltreeiterators.h
    llunits.h
    llunittype.h
    lluri.h
    lluriparser.h
    lluuid.h
    llwatchdog.h
    llwin32headers.h
    llworkerthread.h
    hbxxh.h
    lockstatic.h
    stdtypes.h
    stringize.h
    threadpool.h
    threadpool_fwd.h
    threadsafeschedule.h
    tuple.h
    u64.h
    workqueue.h
    StackWalker.h
    )

if (DARWIN)
  list(APPEND llcommon_HEADER_FILES llsys_objc.h)
  list(APPEND llcommon_SOURCE_FILES llsys_objc.mm)

  set_source_files_properties(
    llsys_objc.mm
    PROPERTIES
    SKIP_PRECOMPILE_HEADERS TRUE
  )
endif (DARWIN)

if (USE_TRACY)
  list(APPEND llcommon_SOURCE_FILES llprofiler.cpp)

  # Skip precompiled headers on these files due to special compilation needs
  set_source_files_properties(
    llfasttimer.cpp
    llprofiler.cpp
    PROPERTIES
    SKIP_PRECOMPILE_HEADERS TRUE
  )
endif ()

list(APPEND llcommon_SOURCE_FILES ${llcommon_HEADER_FILES})

add_library (llcommon ${llcommon_SOURCE_FILES})

target_link_libraries(
        llcommon
        ll::apr
        ll::expat
        ll::zlib-ng
        ll::boost
        ll::oslibraries
        ll::tracy
        ll::sse2neon
    )

target_include_directories(llcommon PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_include_directories(llcommon PRIVATE ${CMAKE_SOURCE_DIR}/llmath)

if (USE_PRECOMPILED_HEADERS)
  target_precompile_headers(llcommon REUSE_FROM llprecompiled)
endif ()

add_dependencies(llcommon stage_third_party_libs)

if (LL_TESTS)
  include(LLAddGTest)

  # Test support shared by llcommon's tests (and usable by any test that
  # links llcommon): gtests/support/llcommon_test_environment.cpp sets
  # llcommon up as the old tut harness did -- APR, LLError with LL_ERRS
  # failing the test, the master LLTrace recorder, log messages printed only
  # for failing tests -- and gtests/support has GoogleTest versions of the
  # tut test helpers.  Include them as "support/<header>".  An OBJECT
  # library, so the environment's static registration is linked into every
  # test.
  add_library(llcommon_gtest_support OBJECT
    gtests/support/llcommon_test_environment.cpp
    gtests/support/llcommontest.h
    gtests/support/listener.h
    gtests/support/StringVec.h
    gtests/support/sync.h
    gtests/support/wrapllerrs.h
    )
  target_include_directories(llcommon_gtest_support PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}/gtests
    ${CMAKE_CURRENT_SOURCE_DIR}/gtests/support
    ${LIBS_OPEN_DIR}/test # catch_and_store_what_in.h, namedtempfile.h, debug.h
    )
  target_link_libraries(llcommon_gtest_support PUBLIC llgtest_main llcommon)
  set_target_properties(llcommon_gtest_support PROPERTIES FOLDER "Tests")

  # INTEGRATION TESTS
  #
  # llcommon can't be unit tested module by module: the test support itself
  # needs llcommon.  So each test links the whole library, and is an
  # integration test.  Each gets its own executable,
  # INTEGRATION_TEST_llcommon_<name>, built from
  # gtests/integration/<name>_test.cpp, so that tests of process-wide state
  # (singletons, LLError settings, LLApp) can't affect one another.
  function(llcommon_integration_test name)
    cmake_parse_arguments(ARG "" "" "LIBRARIES" ${ARGN})
    ll_add_gtest(llcommon_${name}
      TYPE INTEGRATION
      SOURCES gtests/integration/${name}_test.cpp
      LIBRARIES llcommon_gtest_support llcommon ${ARG_LIBRARIES}
      )
  endfunction ()

  llcommon_integration_test(apply)
  llcommon_integration_test(bitpack)
  llcommon_integration_test(classic_callback)
  llcommon_integration_test(commonmisc)
  llcommon_integration_test(lazyeventapi)
  llcommon_integration_test(llapp)
  llcommon_integration_test(llbase64)
  llcommon_integration_test(llcond)
  llcommon_integration_test(lldate)
  llcommon_integration_test(lldeadmantimer)
  llcommon_integration_test(lldependencies)
  llcommon_integration_test(lldoubledispatch)
  llcommon_integration_test(llerror)
  llcommon_integration_test(lleventcoro)
  llcommon_integration_test(lleventdispatcher)
  llcommon_integration_test(lleventfilter)
  llcommon_integration_test(llevents)
  llcommon_integration_test(llfile)
  llcommon_integration_test(llframetimer)
  llcommon_integration_test(llhttpdate)
  llcommon_integration_test(llheteromap)
  llcommon_integration_test(llinstancetracker)
  llcommon_integration_test(llleap)
  llcommon_integration_test(llmainthreadtask)
  llcommon_integration_test(llpounceable)
  llcommon_integration_test(llprocessor)
  llcommon_integration_test(llprocinfo)
  llcommon_integration_test(llrand)
  llcommon_integration_test(llsd)
  llcommon_integration_test(llsdserialize)
  llcommon_integration_test(llsdutil LIBRARIES llmath)
  llcommon_integration_test(llsingleton)
  llcommon_integration_test(llstreamtools)
  llcommon_integration_test(llstring)
  llcommon_integration_test(lltrace)
  llcommon_integration_test(lltreeiterators)
  llcommon_integration_test(llunits)
  llcommon_integration_test(lluri)
  llcommon_integration_test(stringize)
  llcommon_integration_test(threadsafeschedule)
  llcommon_integration_test(tuple)
  llcommon_integration_test(workqueue)

  # Not built:
  # - gtests/integration/llprocess_test.cpp is a known failure.
  # - gtests/integration/llexception_test.cpp isn't a regression test, and
  #   doesn't need to be run every build.  It's to help a developer make
  #   implementation choices about throwing and catching exceptions.
  # Either can be built with llcommon_integration_test(<name>).

  # Older GoogleTest tests, in one executable, INTEGRATION_TEST_llcommon.
  ll_add_gtest(llcommon
    TYPE INTEGRATION
    SOURCES
      gtests/llcrc_test.cpp
      gtests/lluuid_test.cpp
    LIBRARIES
      llcommon
    )
endif (LL_TESTS)
