# -*- cmake -*-

project(login)

include(00-Common)
include(LLCommon)
include(LLCoreHttp)

set(login_SOURCE_FILES
    lllogin.cpp
    )

set(login_HEADER_FILES
    lllogin.h
    )

list(APPEND 
    login_SOURCE_FILES 
    ${login_HEADER_FILES} 
    )

add_library(lllogin 
            ${login_SOURCE_FILES}
            )
target_include_directories( lllogin  INTERFACE   ${CMAKE_CURRENT_SOURCE_DIR})

target_link_libraries(lllogin
        llmessage
        llcorehttp
        llcommon
        llmath
        llxml
    )

if (LL_TESTS)
  include(LLAddGTest)

  # Builds lllogin.cpp into the test rather than linking lllogin, which only
  # needs llcommon.
  ll_add_gtest(lllogin
    TYPE UNIT
    MODULE lllogin
    SOURCES
      gtests/unit/lllogin_test.cpp
      lllogin.cpp
    LIBRARIES llcommon
    INCLUDE_DIRS ${CMAKE_CURRENT_SOURCE_DIR}
    )
endif ()
