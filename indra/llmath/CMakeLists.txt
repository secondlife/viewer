# -*- cmake -*-

project(llmath)

include(00-Common)
include(LLCommon)
include(bugsplat)
include(Boost)
include(SSE2NEON)

set(llmath_SOURCE_FILES
    llbbox.cpp
    llbboxlocal.cpp
    llcalc.cpp
    llcalcparser.cpp
    llcamera.cpp
    llcoordframe.cpp
    llline.cpp
    llmatrix3a.cpp
    llmatrix4a.cpp
    llmodularmath.cpp
    lloctree.cpp
    llperlin.cpp
    llquaternion.cpp
    llrigginginfo.cpp
    llrect.cpp
    llvector4a.cpp
    llvolume.cpp
    llvolumemgr.cpp
    llvolumeoctree.cpp
    llsdutil_math.cpp
    m3math.cpp
    m4math.cpp
    raytrace.cpp
    v2math.cpp
    v3color.cpp
    v3dmath.cpp
    v3math.cpp
    v4color.cpp
    v4coloru.cpp
    v4math.cpp
    xform.cpp
    )

set(llmath_HEADER_FILES
    CMakeLists.txt

    llbbox.h
    llbboxlocal.h
    llcalc.h
    llcalcparser.h
    llcamera.h
    llcoord.h
    llcoordframe.h
    llinterp.h
    llline.h
    llmath.h
    llmatrix3a.h
    llmatrix3a.inl
    llmatrix4a.h
    llmodularmath.h
    lloctree.h
    llperlin.h
    llplane.h
    llquantize.h
    llquaternion.h
    llquaternion2.h
    llquaternion2.inl
    llrect.h
    llrigginginfo.h
    llsimdmath.h
    llsimdtypes.h
    llsimdtypes.inl
    lltreenode.h
    llvector4a.h
    llvector4a.inl
    llvector4logical.h
    llvolume.h
    llvolumemgr.h
    llvolumeoctree.h
    llsdutil_math.h
    m3math.h
    m4math.h
    raytrace.h
    v2math.h
    v3color.h
    v3colorutil.h
    v3dmath.h
    v3math.h
    v4color.h
    v4coloru.h
    v4math.h
    xform.h
    )

list(APPEND llmath_SOURCE_FILES ${llmath_HEADER_FILES})

add_library(llmath ${llmath_SOURCE_FILES})

target_link_libraries(llmath llcommon llmeshoptimizer ll::sse2neon)
target_include_directories(llmath  INTERFACE   ${CMAKE_CURRENT_SOURCE_DIR})

if (USE_PRECOMPILED_HEADERS)
  target_precompile_headers(llmath REUSE_FROM llprecompiled)
endif ()

# Add tests
if (LL_TESTS)
  include(LLAddGTest)

  # UNIT TESTS
  #
  # Each module gets its own executable, UNIT_TEST_llmath_<module>, built from
  # the module's source alone: llmath itself is not linked.  The rest of
  # llmath that the module calls is replaced by the failing stubs in
  # gtests/stubs (STUBS), so a unit test that wanders into another module
  # fails and says so: such tests belong in the integration tests below.
  function(llmath_unit_test module)
    cmake_parse_arguments(ARG "" "" "TESTS;SOURCES;STUBS" ${ARGN})
    set(stub_sources)
    foreach (stub ${ARG_STUBS})
      list(APPEND stub_sources gtests/stubs/${stub}_stub.cpp)
    endforeach ()
    ll_add_gtest(llmath_${module}
      TYPE UNIT
      SOURCES
        ${ARG_TESTS}
        ${ARG_SOURCES}
        ${stub_sources}
        gtests/stubs/llmath_stub.h
      LIBRARIES
        llcommon
        ll::sse2neon
      INCLUDE_DIRS
        ${CMAKE_CURRENT_SOURCE_DIR}
        ${CMAKE_CURRENT_SOURCE_DIR}/gtests/stubs
      )
  endfunction ()

  # alignment compiles no llmath source: it checks that llcommon's (inline)
  # aligned allocators give llmath's SIMD types the alignment they rely on.
  # A failure here points at llcommon's llmemory.h, not at llmath.
  llmath_unit_test(alignment     TESTS gtests/unit/alignment_test.cpp)
  llmath_unit_test(llbbox        TESTS gtests/unit/llbbox_test.cpp         SOURCES llbbox.cpp        STUBS llquaternion m4math v3math)
  llmath_unit_test(llbboxlocal   TESTS gtests/unit/llbboxlocal_test.cpp    SOURCES llbboxlocal.cpp)
  llmath_unit_test(llmodularmath TESTS gtests/unit/llmodularmath_test.cpp  SOURCES llmodularmath.cpp)
  llmath_unit_test(llquaternion  TESTS gtests/unit/llquaternion_test.cpp   SOURCES llquaternion.cpp  STUBS m3math m4math)
  llmath_unit_test(llrect        TESTS gtests/unit/llrect_test.cpp         SOURCES llrect.cpp)
  llmath_unit_test(m3math        TESTS gtests/unit/m3math_test.cpp         SOURCES m3math.cpp        STUBS llquaternion v3math)
  llmath_unit_test(m4math        TESTS gtests/unit/m4math_test.cpp         SOURCES m4math.cpp        STUBS llquaternion m3math)
  llmath_unit_test(mathmisc      TESTS gtests/unit/mathmisc_test.cpp       SOURCES llline.cpp)
  llmath_unit_test(v2math        TESTS gtests/unit/v2math_test.cpp         SOURCES v2math.cpp)
  llmath_unit_test(v3color       TESTS gtests/unit/v3color_test.cpp        SOURCES v3color.cpp)
  llmath_unit_test(v3dmath       TESTS gtests/unit/v3dmath_test.cpp        SOURCES v3dmath.cpp       STUBS llquaternion m3math)
  llmath_unit_test(v3math        TESTS gtests/unit/v3math_test.cpp         SOURCES v3math.cpp        STUBS llquaternion m3math)
  llmath_unit_test(v4color       TESTS gtests/unit/v4color_test.cpp        SOURCES v4color.cpp)
  llmath_unit_test(v4coloru      TESTS gtests/unit/v4coloru_test.cpp       SOURCES v4coloru.cpp)
  llmath_unit_test(v4math        TESTS gtests/unit/v4math_test.cpp         SOURCES v4math.cpp        STUBS llquaternion m4math v3math)
  llmath_unit_test(xform         TESTS gtests/unit/xform_test.cpp          SOURCES xform.cpp         STUBS llquaternion m4math v3math)

  # INTEGRATION TESTS
  #
  # Tests that need several llmath modules working together, against the real
  # llmath library.
  ll_add_gtest(llmath
    TYPE INTEGRATION
    SOURCES
      gtests/integration/llbbox_test.cpp
      gtests/integration/llquaternion_test.cpp
      gtests/integration/v3math_test.cpp
      gtests/integration/v4math_test.cpp
      gtests/integration/xform_test.cpp
    LIBRARIES
      llmath
      llcommon
    )
endif (LL_TESTS)
