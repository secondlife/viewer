# -*- cmake -*-

project(llcorehttp)

include(00-Common)
include(CURL)
include(OpenSSL)
include(NGHTTP2)
include(ZLIBNG)
include(LLCoreHttp)
include(LLAddBuildTest)
include(LLCommon)
include(Tut)
include(bugsplat)
include(websocketpp)

set(llcorehttp_SOURCE_FILES
    bufferarray.cpp
    bufferstream.cpp
    httpcommon.cpp
    llhttpconstants.cpp
    httpheaders.cpp
    httpoptions.cpp
    httprequest.cpp
    httpresponse.cpp
    httpstats.cpp
    llwebsocketmgr.cpp
    lljsonrpcws.cpp
    _httplibcurl.cpp
    _httpopcancel.cpp
    _httpoperation.cpp
    _httpoprequest.cpp
    _httpopsetget.cpp
    _httpopsetpriority.cpp
    _httppolicy.cpp
    _httppolicyclass.cpp
    _httppolicyglobal.cpp
    _httpreplyqueue.cpp
    _httprequestqueue.cpp
    _httpservice.cpp
    _refcounted.cpp
    )

set(llcorehttp_HEADER_FILES
    CMakeLists.txt

    bufferarray.h
    bufferstream.h
    httpcommon.h
    llhttpconstants.h
    httphandler.h
    httpheaders.h
    httpoptions.h
    httprequest.h
    httpresponse.h
    httpstats.h
    llwebsocketmgr.h
    lljsonrpcws.h
    _httpinternal.h
    _httplibcurl.h
    _httpopcancel.h
    _httpoperation.h
    _httpoprequest.h
    _httpopsetget.h
    _httpopsetpriority.h
    _httppolicy.h
    _httppolicyclass.h
    _httppolicyglobal.h
    _httpreadyqueue.h
    _httpreplyqueue.h
    _httprequestqueue.h
    _httpservice.h
    _mutex.h
    _refcounted.h
    _thread.h
    )

if (DARWIN OR LINUX)
  # Boost headers define unused members in condition_variable so...
  set_source_files_properties(${llcorehttp_SOURCE_FILES}
                              PROPERTIES COMPILE_FLAGS -Wno-unused-variable)
endif (DARWIN OR LINUX)

list(APPEND llcorehttp_SOURCE_FILES ${llcorehttp_HEADER_FILES})

add_library (llcorehttp ${llcorehttp_SOURCE_FILES})
target_link_libraries(
        llcorehttp
        llmath
        llcommon
        ll::libcurl
        ll::openssl
        ll::nghttp2
        ll::websocketpp
  )
target_include_directories( llcorehttp INTERFACE ${CMAKE_CURRENT_SOURCE_DIR})
# llmessage depends on llcorehttp, yet llcorehttp also depends on llmessage (at least for includes).
# Cannot/Should not use target_link_libraries here to add llmessage to the dependencies, as that would
# lead to circular dependencies (or in case of cmake, the first project declaring it's dependencies wins)
target_include_directories( llcorehttp PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/../llmessage)

if (USE_PRECOMPILED_HEADERS)
  target_precompile_headers(llcorehttp REUSE_FROM llprecompiled)
endif ()

# tests
set(LLCOREHTTP_TESTS ON CACHE BOOL
    "Build and run llcorehttp integration tests specifically")
if (LL_TESTS AND LLCOREHTTP_TESTS)
  include(LLAddGTest)

  # INTEGRATION TESTS
  #
  # Against the real llcorehttp, llmessage and llcommon libraries.  All link
  # llcommon_gtest_support (see indra/llcommon/CMakeLists.txt), which sets
  # llcommon up as the old tut harness did.  gtests/support has helpers
  # shared by these tests.
  set(llcorehttp_test_LIBRARIES
      llcommon_gtest_support
      llcorehttp
      llmessage
      llcommon
      )
  set(llcorehttp_test_INCLUDE_DIRS
      ${CMAKE_CURRENT_SOURCE_DIR}
      ${CMAKE_CURRENT_SOURCE_DIR}/gtests
      )

  # The HTTP stack.  The HttpRequest tests talk to a local HTTP server, which
  # tests/test_llcorehttp_peer.py starts, passing its port in $LL_TEST_PORT,
  # before running the tests.  If http_proxy is in the current environment
  # (e.g. to fetch s3-proxy autobuild packages), it's suppressed for these
  # tests: it screws them up.
  ll_add_gtest(llcorehttp
    TYPE INTEGRATION
    SOURCES
      gtests/support/llcorehttp_test.cpp
      gtests/support/llcorehttp_test.h
      gtests/integration/bufferarray_test.cpp
      gtests/integration/bufferstream_test.cpp
      gtests/integration/httpheaders_test.cpp
      gtests/integration/httpoperation_test.cpp
      gtests/integration/httprequest_test.cpp
      gtests/integration/httprequestqueue_test.cpp
      gtests/integration/httpstatus_test.cpp
      gtests/integration/refcounted_test.cpp
    LIBRARIES ${llcorehttp_test_LIBRARIES}
    INCLUDE_DIRS ${llcorehttp_test_INCLUDE_DIRS}
    WRAPPER
      -Dhttp_proxy
      ${PYTHON_EXECUTABLE}
      ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_llcorehttp_peer.py
    )

  # The WebSocket server (LLWebsocketMgr), talking to a real client.
  ll_add_gtest(llcorehttp_wsserver
    TYPE INTEGRATION
    SOURCES
      gtests/support/testwsclient.h
      gtests/integration/websocketmgr_test.cpp
      gtests/integration/wsserver_test.cpp
    LIBRARIES ${llcorehttp_test_LIBRARIES}
    INCLUDE_DIRS ${llcorehttp_test_INCLUDE_DIRS}
    )

  # JSON-RPC over WebSocket (lljsonrpcws).
  ll_add_gtest(llcorehttp_jsonrpcws
    TYPE INTEGRATION
    SOURCES
      gtests/integration/jsonrpcws_basic_test.cpp
      gtests/integration/jsonrpcws_test.cpp
    LIBRARIES ${llcorehttp_test_LIBRARIES}
    INCLUDE_DIRS ${llcorehttp_test_INCLUDE_DIRS}
    )

  #
  # Example Programs
  #
  SET(llcorehttp_EXAMPLE_SOURCE_FILES
      examples/http_texture_load.cpp
      )

  set(example_libs
          llcorehttp
          llmessage
          llcommon
      )

  add_executable(http_texture_load
                 ${llcorehttp_EXAMPLE_SOURCE_FILES}
                 )
  set_target_properties(http_texture_load
                        PROPERTIES
                        RUNTIME_OUTPUT_DIRECTORY "${EXE_STAGING_DIR}"
                        FOLDER "Tests"
                        )

  if (WINDOWS)
    # The following come from LLAddBuildTest.cmake's INTEGRATION_TEST_xxxx target.
    set_target_properties(http_texture_load
                          PROPERTIES
                          LINK_FLAGS "/debug /NODEFAULTLIB:LIBCMT /SUBSYSTEM:CONSOLE"
                          LINK_FLAGS_DEBUG "/NODEFAULTLIB:\"LIBCMT;LIBCMTD;MSVCRT\" /INCREMENTAL:NO"
                          LINK_FLAGS_RELEASE ""
                          )
  endif (WINDOWS)

  if(DARWIN)
    set_target_properties(http_texture_load
                        PROPERTIES
                        OSX_ARCHITECTURES ${LL_MACOS_TEST_ARCHITECTURE}
                        )
  endif()

  target_link_libraries(http_texture_load ${example_libs})

endif (LL_TESTS AND LLCOREHTTP_TESTS)
