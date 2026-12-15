# -*- cmake -*-

project(llmessage)

include(00-Common)
include(LLAddBuildTest)
include(LLCommon)
include(LLCoreHttp)
include(LLAddBuildTest)
include(Python)
include(Tut)
include(Python)

set(llmessage_SOURCE_FILES
    llassetstorage.cpp
    llavatarname.cpp
    llavatarnamecache.cpp
    llbuffer.cpp
    llbufferstream.cpp
    llcachename.cpp
    llchainio.cpp
    llcircuit.cpp
    llclassifiedflags.cpp
    llcoproceduremanager.cpp
    llcorehttputil.cpp
    lldatapacker.cpp
    lldecodedmessage.cpp
    lldispatcher.cpp
    llexperiencecache.cpp
    llgenericstreamingmessage.cpp
    llhost.cpp
    llhttpnode.cpp
    llhttpsdhandler.cpp
    llinstantmessage.cpp
    lliobuffer.cpp
    lliohttpserver.cpp
    lliopipe.cpp
    lliosocket.cpp
    llioutil.cpp
    llmessagebuilder.cpp
    llmessageconfig.cpp
    llmessagereader.cpp
    llmessagetemplate.cpp
    llmessagetemplateparser.cpp
    llmessagethrottle.cpp
    llnamevalue.cpp
    llnullcipher.cpp
    llpacketack.cpp
    llpacketbuffer.cpp
    llpacketring.cpp
    llpartdata.cpp
    llproxy.cpp
    llpumpio.cpp
    llsdappservices.cpp
    llsdhttpserver.cpp
    llsdmessagebuilder.cpp
    llsdmessagereader.cpp
    llservicebuilder.cpp
    llservice.cpp
    llstoredmessage.cpp
    lltemplatemessagebuilder.cpp
    lltemplatemessagedispatcher.cpp
    lltemplatemessagereader.cpp
    llthrottle.cpp
    lltransfermanager.cpp
    lltransfersourceasset.cpp
    lltransfersourcefile.cpp
    lltransfertargetfile.cpp
    lltransfertargetvfile.cpp
    lltrustedmessageservice.cpp
    lludpreceiverthread.cpp
    lluseroperation.cpp
    llxfer.cpp
    llxfer_file.cpp
    llxfermanager.cpp
    llxfer_mem.cpp
    llxfer_vfile.cpp
    llxorcipher.cpp
    machine.cpp
    message.cpp
    message_prehash.cpp
    message_string_table.cpp
    net.cpp
    patch_code.cpp
    patch_dct.cpp
    patch_idct.cpp
    sound_ids.cpp
    )

set(llmessage_HEADER_FILES
    CMakeLists.txt

    llassetstorage.h
    llavatarname.h
    llavatarnamecache.h
    llbuffer.h
    llbufferstream.h
    llcachename.h
    llchainio.h
    llcipher.h
    llcircuit.h
    llclassifiedflags.h
    llcoproceduremanager.h
    llcorehttputil.h
    lldatapacker.h
    lldbstrings.h
    lldecodedmessage.h
    lldispatcher.h
    lleventflags.h
    llexperiencecache.h
    llextendedstatus.h
    llfollowcamparams.h
    llgenericstreamingmessage.h
    llhost.h
    llhttpnode.h
    llhttpnodeadapter.h
    llhttpsdhandler.h
    llinstantmessage.h
    llinvite.h
    lliobuffer.h
    lliohttpserver.h
    lliopipe.h
    lliosocket.h
    llioutil.h
    llloginflags.h
    llmessagebuilder.h
    llmessageconfig.h
    llmessagereader.h
    llmessagetemplate.h
    llmessagetemplateparser.h
    llmessagethrottle.h
    llmsgvariabletype.h
    llnamevalue.h
    llnullcipher.h
    llpacketack.h
    llpacketbuffer.h
    llpacketring.h
    llpartdata.h
    llpumpio.h
    llproxy.h
    llqueryflags.h
    llregionflags.h
    llregionhandle.h
    llsdappservices.h
    llsdhttpserver.h
    llsdmessagebuilder.h
    llsdmessagereader.h
    llservice.h
    llservicebuilder.h
    llstoredmessage.h
    lltaskname.h
    llteleportflags.h
    lltemplatemessagebuilder.h
    lltemplatemessagedispatcher.h
    lltemplatemessagereader.h
    llthrottle.h
    lltransfermanager.h
    lltransfersourceasset.h
    lltransfersourcefile.h
    lltransfertargetfile.h
    lltransfertargetvfile.h
    lltrustedmessageservice.h
    lludpreceiverthread.h
    lluseroperation.h
    llvehicleparams.h
    llxfer.h
    llxfermanager.h
    llxfer_file.h
    llxfer_mem.h
    llxfer_vfile.h
    llxorcipher.h
    llzerocode.h
    machine.h
    mean_collision_data.h
    message.h
    message_prehash.h
    net.h
    patch_code.h
    patch_dct.h
    sound_ids.h
    )

list(APPEND llmessage_SOURCE_FILES ${llmessage_HEADER_FILES})

add_library (llmessage ${llmessage_SOURCE_FILES})

target_link_libraries(
        llmessage
        llcommon
        llfilesystem
        llmath
        llcorehttp
)
target_include_directories( llmessage  INTERFACE   ${CMAKE_CURRENT_SOURCE_DIR})

if (USE_PRECOMPILED_HEADERS)
  target_precompile_headers(llmessage REUSE_FROM llprecompiled)
endif ()

# tests
if (LL_TESTS)
  include(LLAddGTest)

  # UNIT TESTS
  #
  # Each module gets its own executable, UNIT_TEST_llmessage_<module>, built
  # from the module's source alone: llmessage itself is not linked.  The rest
  # of llmessage that the module calls is replaced by the failing stubs in
  # gtests/stubs (STUBS), or by test doubles in the test itself, so a unit
  # test that wanders into another module fails and says so.
  function(llmessage_unit_test module)
    cmake_parse_arguments(ARG "" "" "TESTS;SOURCES;STUBS" ${ARGN})
    set(stub_sources)
    foreach (stub ${ARG_STUBS})
      list(APPEND stub_sources gtests/stubs/${stub}_stub.cpp)
    endforeach ()
    ll_add_gtest(llmessage_${module}
      TYPE UNIT
      MODULE llmessage
      SOURCES
        ${ARG_TESTS}
        ${ARG_SOURCES}
        ${stub_sources}
        gtests/stubs/llmessage_stub.h
      LIBRARIES
        llcorehttp
        llmath
        llcommon
      INCLUDE_DIRS
        ${CMAKE_CURRENT_SOURCE_DIR}
        ${CMAKE_CURRENT_SOURCE_DIR}/gtests/stubs
      )
  endfunction ()

  llmessage_unit_test(llcoproceduremanager
    TESTS   gtests/unit/llcoproceduremanager_test.cpp
    SOURCES llcoproceduremanager.cpp
    STUBS   llcorehttputil)
  llmessage_unit_test(llnamevalue
    TESTS   gtests/unit/llnamevalue_test.cpp
    SOURCES llnamevalue.cpp)
  # LLHost (llhost.cpp, net.cpp) is built in as a value type.
  llmessage_unit_test(lltemplatemessagedispatcher
    TESTS   gtests/unit/lltemplatemessagedispatcher_test.cpp
    SOURCES lltemplatemessagedispatcher.cpp llhost.cpp net.cpp
    STUBS   lltemplatemessagereader)
  llmessage_unit_test(lltrustedmessageservice
    TESTS   gtests/unit/lltrustedmessageservice_test.cpp
    SOURCES lltrustedmessageservice.cpp llhost.cpp net.cpp
    STUBS   llhttpnode lliosocket)

  # INTEGRATION TESTS (tut)
  #    set(TEST_DEBUG on)

  set(test_libs
          llfilesystem
          llmath
          llcorehttp
          llmessage
          llcommon
          )

  LL_ADD_INTEGRATION_TEST(io "tests/llpipeutil.cpp" "${test_libs}")
  LL_ADD_INTEGRATION_TEST(llavatarnamecache "" "${test_libs}")
  LL_ADD_INTEGRATION_TEST(llbuffer "" "${test_libs}")
  LL_ADD_INTEGRATION_TEST(lldatapacker "" "${test_libs}")
  LL_ADD_INTEGRATION_TEST(llhost "" "${test_libs}")
  LL_ADD_INTEGRATION_TEST(llhttpnode "" "${test_libs}")
  LL_ADD_INTEGRATION_TEST(lliohttpserver "tests/llpipeutil.cpp" "${test_libs}")
  LL_ADD_INTEGRATION_TEST(llsdmessagebuilder "" "${test_libs}")
  LL_ADD_INTEGRATION_TEST(llsdmessagereader "" "${test_libs}")
  LL_ADD_INTEGRATION_TEST(llmessageconfig "" "${test_libs}")
  LL_ADD_INTEGRATION_TEST(llmessagetemplate "" "${test_libs}")
  LL_ADD_INTEGRATION_TEST(llmessagetemplateparser "" "${test_libs}")
  LL_ADD_INTEGRATION_TEST(llpartdata "" "${test_libs}")
  LL_ADD_INTEGRATION_TEST(llservicebuilder "" "${test_libs}")
  LL_ADD_INTEGRATION_TEST(lltemplatemessagebuilder "" "${test_libs}")
  LL_ADD_INTEGRATION_TEST(llxfer_file "" "${test_libs}")
  LL_ADD_INTEGRATION_TEST(llzerocode "" "${test_libs}")
  LL_ADD_INTEGRATION_TEST(llxorcipher "" "${test_libs}")
  LL_ADD_INTEGRATION_TEST(message "" "${test_libs}")
endif (LL_TESTS)

