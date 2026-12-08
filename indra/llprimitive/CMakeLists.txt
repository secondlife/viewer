# -*- cmake -*-

project(llprimitive)

include(00-Common)
include(LLCommon)
include(LLCoreHttp)
include(LLPhysicsExtensions)
include(LLPrimitive)
include(GLM)
include(TinyGLTF)

set(llprimitive_SOURCE_FILES
    lldaeloader.cpp
    llgltfmaterial.cpp
    llmaterialid.cpp
    llmaterial.cpp
    llmaterialtable.cpp
    llmediaentry.cpp
    llmodel.cpp
    llmodelloader.cpp
    llprimitive.cpp
    llprimtexturelist.cpp
    lltextureanim.cpp
    lltextureentry.cpp
    lltreeparams.cpp
    llvolumemessage.cpp
    material_codes.cpp
    )

set(llprimitive_HEADER_FILES
    CMakeLists.txt
    lldaeloader.h
    llgltfmaterial.h
    llgltfmaterial_templates.h
    legacy_object_types.h
    llmaterial.h
    llmaterialid.h
    llmaterialtable.h
    llmediaentry.h
    llmodel.h
    llmodelloader.h
    llprimitive.h
    llprimtexturelist.h
    lllslconstants.h
    lltextureanim.h
    lltextureentry.h
    lltreeparams.h
    lltree_common.h
    llvolumemessage.h
    material_codes.h
    object_flags.h
    )

list(APPEND llprimitive_SOURCE_FILES ${llprimitive_HEADER_FILES})

add_library (llprimitive ${llprimitive_SOURCE_FILES})
target_include_directories( llprimitive  INTERFACE   ${CMAKE_CURRENT_SOURCE_DIR})

target_link_libraries(llprimitive
        llcommon
        llmath
        llmessage
        llcorehttp
        llxml
        llcharacter
        llrender
        ll::colladadom
        ll::glm
        )

if (HAVOK OR HAVOK_TPV)
    target_link_libraries(llprimitive
        llphysicsextensions_impl
        )
else()
    target_link_libraries(llprimitive
        llphysicsextensionsos
        )
endif ()

if (USE_PRECOMPILED_HEADERS)
    target_precompile_headers(llprimitive REUSE_FROM llprecompiled)
endif ()

#add unit tests
if (LL_TESTS)
  include(LLAddGTest)

  # UNIT TESTS
  #
  # Each module gets its own executable, UNIT_TEST_llprimitive_<module>,
  # built from the module's source alone: llprimitive itself is not linked.
  # The rest of llprimitive that the module calls is replaced by the failing
  # stubs in gtests/stubs (STUBS), so a unit test that wanders into another
  # module fails and says so: such tests belong in the integration tests below.
  function(llprimitive_unit_test module)
    cmake_parse_arguments(ARG "" "" "TESTS;SOURCES;STUBS;LIBRARIES" ${ARGN})
    set(stub_sources)
    foreach (stub ${ARG_STUBS})
      list(APPEND stub_sources gtests/stubs/${stub}_stub.cpp)
    endforeach ()
    ll_add_gtest(llprimitive_${module}
      TYPE UNIT
      MODULE llprimitive
      SOURCES
        ${ARG_TESTS}
        ${ARG_SOURCES}
        ${stub_sources}
        gtests/stubs/llprimitive_stub.h
      LIBRARIES
        ${ARG_LIBRARIES}
        llmath
        llcommon
      INCLUDE_DIRS
        ${CMAKE_CURRENT_SOURCE_DIR}
        ${CMAKE_CURRENT_SOURCE_DIR}/gtests/stubs
      )
  endfunction ()

  llprimitive_unit_test(llgltfmaterial
    TESTS   gtests/unit/llgltfmaterial_test.cpp
    SOURCES llgltfmaterial.cpp gtests/tinygltf_impl.cpp
    LIBRARIES ll::glm)
  llprimitive_unit_test(llmediaentry
    TESTS   gtests/unit/llmediaentry_test.cpp
    SOURCES llmediaentry.cpp)
  llprimitive_unit_test(llprimitive
    TESTS   gtests/unit/llprimitive_test.cpp
    SOURCES llprimitive.cpp
    STUBS   llmaterialid llprimtexturelist
    LIBRARIES llmessage)

  # INTEGRATION TESTS
  #
  # Tests that need several llprimitive modules working together, against the
  # real llprimitive library.
  ll_add_gtest(llprimitive
    TYPE INTEGRATION
    SOURCES
      gtests/integration/llprimitive_test.cpp
      gtests/tinygltf_impl.cpp
    LIBRARIES
      llprimitive
      llmath
      llcommon
    )
endif (LL_TESTS)
