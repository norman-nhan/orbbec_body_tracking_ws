#----------------------------------------------------------------
# Generated CMake target import file for configuration "Release".
#----------------------------------------------------------------

# Commands may need to know the format version.
set(CMAKE_IMPORT_FILE_VERSION 1)

# Import target "k4a::k4a" for configuration "Release"
set_property(TARGET k4a::k4a APPEND PROPERTY IMPORTED_CONFIGURATIONS RELEASE)
set_target_properties(k4a::k4a PROPERTIES
  IMPORTED_LINK_DEPENDENT_LIBRARIES_RELEASE "OrbbecSDK::OrbbecSDK"
  IMPORTED_LOCATION_RELEASE "${_IMPORT_PREFIX}/lib/libk4a.so.1.4.1"
  IMPORTED_SONAME_RELEASE "libk4a.so.1.4"
  )

list(APPEND _cmake_import_check_targets k4a::k4a )
list(APPEND _cmake_import_check_files_for_k4a::k4a "${_IMPORT_PREFIX}/lib/libk4a.so.1.4.1" )

# Commands beyond this point should not need to know the version.
set(CMAKE_IMPORT_FILE_VERSION)
