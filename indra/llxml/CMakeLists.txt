# -*- cmake -*-

project(llxml)

include(00-Common)
include(LLCommon)

set(llxml_SOURCE_FILES
    llcontrol.cpp
    llxmlnode.cpp
    llxmlparser.cpp
    llxmltree.cpp
    )

set(llxml_HEADER_FILES
    CMakeLists.txt

    llcontrol.h
    llxmlnode.h
    llxmlparser.h
    llxmltree.h
    )

list(APPEND llxml_SOURCE_FILES ${llxml_HEADER_FILES})

add_library (llxml ${llxml_SOURCE_FILES})
# Libraries on which this library depends, needed for Linux builds
# Sort by high-level to low-level
target_link_libraries( llxml
        llfilesystem
        llmath
        llcommon
        ll::expat
    )
target_include_directories( llxml  INTERFACE   ${CMAKE_CURRENT_SOURCE_DIR})

if (USE_PRECOMPILED_HEADERS)
  target_precompile_headers(llxml REUSE_FROM llprecompiled)
endif ()

# tests

if (LL_TESTS)
    include(LLAddGTest)

    # INTEGRATION TESTS
    #
    # Against the real llxml library.  They link llcommon_gtest_support (see
    # indra/llcommon/CMakeLists.txt), which sets llcommon up as the old tut
    # harness did.
    ll_add_gtest(llxml
      TYPE INTEGRATION
      SOURCES
        gtests/integration/llcontrol_test.cpp
        gtests/integration/llxmlnode_test.cpp
      LIBRARIES
        llcommon_gtest_support
        llxml
        llmath
        llcommon
      )
endif (LL_TESTS)
