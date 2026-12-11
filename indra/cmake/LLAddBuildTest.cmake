# -*- cmake -*-
#
# Helpers shared by the test declarations in LLAddGTest.cmake.

include_guard()

if( NOT LL_TESTS )
  return()
endif()

include(00-Common)
include(LLTestCommand)
include(bugsplat)

#*****************************************************************************
#   LL_TEST_MODULE_NAME
#*****************************************************************************
# The module a test belongs to, as shown in IDE folders (Tests/Unit Tests/<module>
# and Tests/Integration Tests/<module>):
# the project name, except that the viewer's own tests -- whose project is
# "viewer", or the viewer binary name -- belong to newview.
FUNCTION(LL_TEST_MODULE_NAME out_var project)
  if ("${project}" STREQUAL "viewer" OR "${project}" STREQUAL "${VIEWER_BINARY_NAME}")
    set(${out_var} newview PARENT_SCOPE)
  else ()
    set(${out_var} "${project}" PARENT_SCOPE)
  endif ()
ENDFUNCTION(LL_TEST_MODULE_NAME)

#*****************************************************************************
#   SET_TEST_PATH
#*****************************************************************************
MACRO(SET_TEST_PATH LISTVAR)
  IF(WINDOWS)
    # We typically build/package only Release variants of third-party
    # libraries, so append the Release staging dir in case the library being
    # sought doesn't have a debug variant.
    set(${LISTVAR} ${SHARED_LIB_STAGING_DIR} ${SHARED_LIB_STAGING_DIR}/Release)
  ELSEIF(DARWIN)
    # We typically build/package only Release variants of third-party
    # libraries, so append the Release staging dir in case the library being
    # sought doesn't have a debug variant.
    set(${LISTVAR} ${SHARED_LIB_STAGING_DIR} ${SHARED_LIB_STAGING_DIR}/Release/Resources /usr/lib)
  ELSE(WINDOWS)
    # Linux uses a single staging directory anyway.
    set(${LISTVAR} ${SHARED_LIB_STAGING_DIR} /usr/lib)
  ENDIF(WINDOWS)
ENDMACRO(SET_TEST_PATH)
