# -*- cmake -*-

project(llkdu)

# Visual Studio 2005 has a dumb bug that causes it to fail compilation
# of KDU if building with both optimisation and /WS (treat warnings as
# errors), even when the specific warnings that make it croak are
# disabled.

#set(VS_DISABLE_FATAL_WARNINGS ON)

include(00-Common)
include(LLCommon)
include(LLImage)
include(LLKDU)

set(llkdu_SOURCE_FILES
    llimagej2ckdu.cpp
    llkdumem.cpp
    )

set(llkdu_HEADER_FILES
    CMakeLists.txt
    llimagej2ckdu.h
    llkdumem.h
    )

list(APPEND llkdu_SOURCE_FILES ${llkdu_HEADER_FILES})

if (USE_KDU)
  add_library (llkdu ${llkdu_SOURCE_FILES})

  target_link_libraries(llkdu ll::kdu llimage llcommon)
  target_include_directories( llkdu  INTERFACE   ${CMAKE_CURRENT_SOURCE_DIR})

  # Add tests
  if (LL_TESTS)
    include(LLAddGTest)

    # UNIT_TEST_llkdu_llimagej2ckdu is built from llimagej2ckdu.cpp alone:
    # llkdu and llimage are not linked.  The llimage classes and the Kakadu
    # calls it makes are stubbed in the test itself.
    get_property( llimage_include_dir TARGET llimage PROPERTY INTERFACE_INCLUDE_DIRECTORIES )
    ll_add_gtest(llkdu_llimagej2ckdu
      TYPE UNIT
      SOURCES
        gtests/unit/llimagej2ckdu_test.cpp
        llimagej2ckdu.cpp
        llimagej2ckdu.h
        llkdumem.h
      LIBRARIES
        ll::kdu
        llmath
        llcommon
      INCLUDE_DIRS
        ${CMAKE_CURRENT_SOURCE_DIR}
        ${llimage_include_dir}
      )
  endif (LL_TESTS)

endif (USE_KDU)
