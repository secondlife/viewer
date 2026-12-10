# -*- cmake -*-

project(llfilesystem)

include(00-Common)
include(LLCommon)

set(llfilesystem_SOURCE_FILES
    lldir.cpp
    lldiriterator.cpp
    lllfsthread.cpp
    lldiskcache.cpp
    llfilesystem.cpp
    )

set(llfilesystem_HEADER_FILES
    CMakeLists.txt
    lldir.h
    lldirguard.h
    lldiriterator.h
    lllfsthread.h
    lldiskcache.h
    llfilesystem.h
    )

# Per-platform source/header lists, kept separate so that files belonging to
# platforms other than the one currently being built can still be listed in
# the project (for IDE visibility) while being excluded from compilation.
set(macosx_SOURCE_FILES
    lldir_utils_objc.mm
    lldir_mac.cpp
    )
set(macosx_HEADER_FILES
    lldir_utils_objc.h
    lldir_mac.h
    )

set(linux_SOURCE_FILES
    lldir_linux.cpp
    )
set(linux_HEADER_FILES
    lldir_linux.h
    )

set(windows_SOURCE_FILES
    lldir_win32.cpp
    )
set(windows_HEADER_FILES
    lldir_win32.h
    )

if (DARWIN)
  LIST(APPEND llfilesystem_SOURCE_FILES ${macosx_SOURCE_FILES})
  LIST(APPEND llfilesystem_HEADER_FILES ${macosx_HEADER_FILES})

  set_source_files_properties(
    lldir_utils_objc.mm
    PROPERTIES
    SKIP_PRECOMPILE_HEADERS TRUE
  )
endif (DARWIN)

if (LINUX)
  LIST(APPEND llfilesystem_SOURCE_FILES ${linux_SOURCE_FILES})
  LIST(APPEND llfilesystem_HEADER_FILES ${linux_HEADER_FILES})

  if (INSTALL)
    set_source_files_properties(lldir_linux.cpp
                                PROPERTIES COMPILE_FLAGS
                                "-DAPP_RO_DATA_DIR=\\\"${APP_SHARE_DIR}\\\""
                                )
  endif (INSTALL)
endif (LINUX)

if (WINDOWS)
  LIST(APPEND llfilesystem_SOURCE_FILES ${windows_SOURCE_FILES})
  LIST(APPEND llfilesystem_HEADER_FILES ${windows_HEADER_FILES})
endif (WINDOWS)

list(APPEND llfilesystem_SOURCE_FILES ${llfilesystem_HEADER_FILES})

# Collect all platform files for IDE visibility, excluding the files already
# added above for the platform actually being built.
set(ide_visibility_files "")
if (NOT DARWIN)
  list(APPEND ide_visibility_files ${macosx_SOURCE_FILES} ${macosx_HEADER_FILES})
endif()
if (NOT LINUX)
  list(APPEND ide_visibility_files ${linux_SOURCE_FILES} ${linux_HEADER_FILES})
endif()
if (NOT WINDOWS)
  list(APPEND ide_visibility_files ${windows_SOURCE_FILES} ${windows_HEADER_FILES})
endif()

add_library (llfilesystem
    ${llfilesystem_SOURCE_FILES}
    # Add non-platform files for IDE visibility only
    ${ide_visibility_files}
    )

# Mark non-platform files as excluded from build
if (WINDOWS)
  set_source_files_properties(
    ${macosx_SOURCE_FILES}
    ${macosx_HEADER_FILES}
    ${linux_SOURCE_FILES}
    ${linux_HEADER_FILES}
    PROPERTIES
    HEADER_FILE_ONLY TRUE
    )
elseif (DARWIN)
  set_source_files_properties(
    ${windows_SOURCE_FILES}
    ${windows_HEADER_FILES}
    ${linux_SOURCE_FILES}
    ${linux_HEADER_FILES}
    PROPERTIES
    HEADER_FILE_ONLY TRUE
    )
elseif (LINUX)
  set_source_files_properties(
    ${macosx_SOURCE_FILES}
    ${macosx_HEADER_FILES}
    ${windows_SOURCE_FILES}
    ${windows_HEADER_FILES}
    PROPERTIES
    HEADER_FILE_ONLY TRUE
    )
endif()

target_link_libraries(llfilesystem
        llmath
        llcommon
    )
target_include_directories( llfilesystem  INTERFACE   ${CMAKE_CURRENT_SOURCE_DIR})

# Portable-install detection (".portable" marker) only needs the
# LL_VELOPACK compile definition, not the actual Velopack library/headers.
if (TARGET ll::velopack)
    target_compile_definitions(llfilesystem PRIVATE LL_VELOPACK=1)
endif ()


if (USE_PRECOMPILED_HEADERS)
    target_precompile_headers(llfilesystem REUSE_FROM llprecompiled)
endif ()

if (LL_TESTS)
  include(LLAddGTest)

  # UNIT TESTS
  #
  # Each module gets its own executable, UNIT_TEST_llfilesystem_<module>,
  # built from the module's source alone: llfilesystem itself is not linked.
  # The rest of llfilesystem that the module calls is replaced by the failing
  # stubs in gtests/stubs (STUBS), so a unit test that wanders into another
  # module fails and says so: such tests belong in the integration tests below.
  function(llfilesystem_unit_test module)
    cmake_parse_arguments(ARG "" "" "TESTS;SOURCES;STUBS" ${ARGN})
    set(stub_sources)
    foreach (stub ${ARG_STUBS})
      list(APPEND stub_sources gtests/stubs/${stub}_stub.cpp)
    endforeach ()
    ll_add_gtest(llfilesystem_${module}
      TYPE UNIT
      SOURCES
        ${ARG_TESTS}
        ${ARG_SOURCES}
        ${stub_sources}
        gtests/stubs/llfilesystem_stub.h
      LIBRARIES
        llcommon
      INCLUDE_DIRS
        ${CMAKE_CURRENT_SOURCE_DIR}
        ${CMAKE_CURRENT_SOURCE_DIR}/gtests/stubs
      )
  endfunction ()

  # lldir.cpp defines gDirUtil as the platform's LLDir subclass, so it needs
  # a stub of that class (lldir_platform) as well as of LLDirIterator.
  llfilesystem_unit_test(lldir         TESTS gtests/unit/lldir_test.cpp          SOURCES lldir.cpp          STUBS lldir_platform lldiriterator)
  llfilesystem_unit_test(lldiriterator TESTS gtests/unit/lldiriterator_test.cpp  SOURCES lldiriterator.cpp)

  # INTEGRATION TESTS
  #
  # Tests of the platform's LLDir, against the real llfilesystem library.
  ll_add_gtest(llfilesystem
    TYPE INTEGRATION
    SOURCES
      gtests/integration/lldir_test.cpp
    LIBRARIES
      llfilesystem
      llcommon
    )
endif (LL_TESTS)
