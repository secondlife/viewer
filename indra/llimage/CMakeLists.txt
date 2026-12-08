# -*- cmake -*-

project(llimage)

include(00-Common)
include(LLCommon)
include(LLImage)
include(JPEG)
include(LLKDU)
include(ZLIBNG)
include(LLAddBuildTest)
include(bugsplat)
include(Tut)

set(llimage_SOURCE_FILES
    llimagebmp.cpp
    llimage.cpp
    llimagedimensionsinfo.cpp
    llimagedxt.cpp
    llimagefilter.cpp
    llimagej2c.cpp
    llimagejpeg.cpp
    llimagepng.cpp
    llimagetga.cpp
    llimageworker.cpp
    llpngwrapper.cpp
    )

set(llimage_HEADER_FILES
    CMakeLists.txt

    llimage.h
    llimagebmp.h
    llimagedimensionsinfo.h
    llimagedxt.h
    llimagefilter.h
    llimagej2c.h
    llimagejpeg.h
    llimagepng.h
    llimagetga.h
    llimageworker.h
    llmapimagetype.h
    llpngwrapper.h
    )

list(APPEND llimage_SOURCE_FILES ${llimage_HEADER_FILES})

add_library (llimage ${llimage_SOURCE_FILES})
target_include_directories( llimage  INTERFACE   ${CMAKE_CURRENT_SOURCE_DIR})
# Libraries on which this library depends, needed for Linux builds
# Sort by high-level to low-level
if (USE_KDU)
    target_link_libraries(llimage llkdu)
else (USE_KDU)
    target_link_libraries(llimage llimagej2coj)
endif (USE_KDU)

target_link_libraries(llimage
        llfilesystem
        llmath
        llcommon
        ll::libpng
        ll::libjpeg
    )

if (USE_PRECOMPILED_HEADERS)
  target_precompile_headers(llimage REUSE_FROM llprecompiled)
endif ()

if (LL_TESTS)
  include(LLAddGTest)

  # UNIT TESTS
  #
  # UNIT_TEST_llimage_llimageworker is built from llimageworker.cpp alone:
  # llimage itself is not linked.  The rest of llimage it calls is replaced by
  # the failing stubs in gtests/stubs, so a unit test that wanders into
  # another module fails and says so.
  ll_add_gtest(llimage_llimageworker
    TYPE UNIT
    MODULE llimage
    SOURCES
      gtests/unit/llimageworker_test.cpp
      llimageworker.cpp
      gtests/stubs/llimage_stub.cpp
      gtests/stubs/llimage_stub.h
    LIBRARIES
      llcommon
    INCLUDE_DIRS
      ${CMAKE_CURRENT_SOURCE_DIR}
      ${CMAKE_CURRENT_SOURCE_DIR}/gtests/stubs
    )
endif (LL_TESTS)
