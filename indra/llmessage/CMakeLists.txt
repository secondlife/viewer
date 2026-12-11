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

  # INTEGRATION TESTS
  #
  # Against the real llmessage library and what it uses.  Each gets its own
  # executable, INTEGRATION_TEST_llmessage_<name>, built from
  # gtests/integration/<name>_test.cpp (plus SOURCES), so that tests of
  # process-wide state (the message system, HTTP node registrations,
  # singletons) can't affect one another.  They link llcommon_gtest_support
  # (see indra/llcommon/CMakeLists.txt), which sets llcommon up as the old
  # tut harness did.  gtests/support has helpers shared by these tests.
  function(llmessage_integration_test name)
    cmake_parse_arguments(ARG "" "" "SOURCES" ${ARGN})
    ll_add_gtest(llmessage_${name}
      TYPE INTEGRATION
      SOURCES
        gtests/integration/${name}_test.cpp
        ${ARG_SOURCES}
      LIBRARIES
        llcommon_gtest_support
        llfilesystem
        llmath
        llcorehttp
        llmessage
        llcommon
      INCLUDE_DIRS
        ${CMAKE_CURRENT_SOURCE_DIR}
        ${CMAKE_CURRENT_SOURCE_DIR}/gtests
      )
  endfunction ()

  llmessage_integration_test(io                SOURCES gtests/support/llpipeutil.cpp gtests/support/llpipeutil.h)
  llmessage_integration_test(llavatarnamecache)
  llmessage_integration_test(llbuffer)
  llmessage_integration_test(lldatapacker)
  llmessage_integration_test(llhost)
  llmessage_integration_test(llhttpnode)
  llmessage_integration_test(lliohttpserver    SOURCES gtests/support/llpipeutil.cpp gtests/support/llpipeutil.h)
  llmessage_integration_test(llmessageconfig)
  llmessage_integration_test(llmessagetemplate)
  llmessage_integration_test(llmessagetemplateparser)
  llmessage_integration_test(llpartdata)
  llmessage_integration_test(llsdmessagebuilder)
  llmessage_integration_test(llsdmessagereader)
  llmessage_integration_test(llservicebuilder)
  llmessage_integration_test(lltemplatemessagebuilder)
  llmessage_integration_test(llxfer_file)
  llmessage_integration_test(llxorcipher)
  llmessage_integration_test(llzerocode)
  llmessage_integration_test(message)
endif (LL_TESTS)

