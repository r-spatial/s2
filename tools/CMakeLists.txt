cmake_minimum_required(VERSION 3.18)

project(r_s2geography LANGUAGES C CXX)

if(NOT DEFINED CMAKE_CXX_STANDARD)
  set(CMAKE_CXX_STANDARD 17)
endif()
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_POSITION_INDEPENDENT_CODE ON)
option(R_S2_BUNDLED_DEPS "Build committed Abseil and s2geometry sources" OFF)
if(R_S2_BUNDLED_DEPS)
  include(build-vendor.cmake)
endif()

find_package(s2 CONFIG REQUIRED)
# Import OpenSSL here so its headers are available when generating R's flags.
# Targets found only in the s2geography subdirectory are not visible here.
find_package(OpenSSL REQUIRED)

# Use the package-owned bundles for both s2geography and the R/C++ sources.
# Their generated headers contain the package-specific C symbol namespaces.
add_library(nanoarrow OBJECT vendor/nanoarrow/nanoarrow.c)
add_library(nanoarrow::nanoarrow ALIAS nanoarrow)
target_include_directories(nanoarrow PUBLIC
  $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/vendor>)

add_library(geoarrow OBJECT vendor/geoarrow/geoarrow.c)
add_library(geoarrow::geoarrow ALIAS geoarrow)
target_link_libraries(geoarrow PUBLIC nanoarrow::nanoarrow)
set_target_properties(nanoarrow geoarrow PROPERTIES
  POSITION_INDEPENDENT_CODE ON C_VISIBILITY_PRESET hidden)
# Upstream exports s2geography, which links this target. Export its usage
# requirements too; both objects are already included in the static archive.
install(TARGETS nanoarrow geoarrow EXPORT s2geography-targets)

set(BUILD_SHARED_LIBS OFF CACHE BOOL "Build static libraries" FORCE)
set(S2GEOGRAPHY_S2_SOURCE SYSTEM CACHE STRING "Use the package's S2 dependency" FORCE)
add_subdirectory(vendor/s2geography s2geography EXCLUDE_FROM_ALL)

# Keep configure's archive path stable when building upstream as a subdirectory.
set_target_properties(s2geography PROPERTIES
                      ARCHIVE_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}")
# Link nanoarrow directly so its objects are included in libs2geography.a even
# when upstream reaches it through the GeoArrow target's usage requirements.
target_link_libraries(s2geography PRIVATE nanoarrow::nanoarrow)
if(WIN32 AND R_S2_BUNDLED_DEPS)
  # Rtools ships static OpenSSL. Its pkg-config metadata records the complete
  # dependency list, including zlib and Windows system libraries that older
  # FindOpenSSL modules do not attach to the imported targets.
  find_package(PkgConfig REQUIRED)
  pkg_check_modules(R_S2_OPENSSL REQUIRED openssl)
  target_link_directories(s2geography PUBLIC ${R_S2_OPENSSL_STATIC_LIBRARY_DIRS})
  target_link_libraries(s2geography PUBLIC ${R_S2_OPENSSL_STATIC_LIBRARIES}
                        ${R_S2_OPENSSL_STATIC_LDFLAGS_OTHER})
endif()
# Share the package-owned GeoArrow ABI definitions with upstream's standalone
# ABI header, regardless of the include order within upstream sources.
target_compile_options(s2geography PRIVATE
  -include "${CMAKE_CURRENT_SOURCE_DIR}/../src/s2-geoarrow-compat.h")

# The R sources must use the same S2 headers as this library. Generate a shell-
# and Make-compatible include fragment from the imported CMake target.
get_target_property(R_S2_INCLUDE_DIRS s2::s2 INTERFACE_INCLUDE_DIRECTORIES)
get_target_property(R_S2_ABSL_INCLUDE_DIRS absl::base INTERFACE_INCLUDE_DIRECTORIES)
list(APPEND R_S2_INCLUDE_DIRS ${R_S2_ABSL_INCLUDE_DIRS})
if(TARGET OpenSSL::SSL)
  get_target_property(R_S2_SSL_INCLUDE_DIRS OpenSSL::SSL INTERFACE_INCLUDE_DIRECTORIES)
  list(APPEND R_S2_INCLUDE_DIRS ${R_S2_SSL_INCLUDE_DIRS})
endif()
# Explicitly adding an implicit system directory can change GCC's include_next
# ordering and hide the C standard library headers from the C++ wrappers.
list(REMOVE_ITEM R_S2_INCLUDE_DIRS ${CMAKE_CXX_IMPLICIT_INCLUDE_DIRECTORIES})
list(REMOVE_DUPLICATES R_S2_INCLUDE_DIRS)
file(
  GENERATE
  OUTPUT "${CMAKE_BINARY_DIR}/s2_include_flags.txt"
  CONTENT "-I../tools/vendor -I../tools/vendor/s2geography/src -include ../src/s2-geoarrow-compat.h -D$<JOIN:$<TARGET_PROPERTY:s2geography,INTERFACE_COMPILE_DEFINITIONS>, -D> -isystem $<JOIN:${R_S2_INCLUDE_DIRS}, -isystem >\n")

# Abseil is split into many interdependent libraries whose names change between
# releases. Record the link interface resolved by CMake instead of duplicating
# that dependency list in configure. This is the non-MSVC form of the approach
# used by Apache Sedona's sedona-s2geography crate.
set(CMAKE_ECHO_LINK_EXECUTABLE
    "sh -c \"echo <LINK_LIBRARIES> > <TARGET>\"")

if(WIN32)
  # The target below is a synthetic text file rather than an executable, and
  # the overlay triplets build static libraries only.
  set(VCPKG_APPLOCAL_DEPS OFF)
endif()

add_executable(linker_flags CMakeLists.txt)
add_dependencies(linker_flags s2geography)
target_link_libraries(linker_flags PRIVATE s2geography)
set_target_properties(linker_flags PROPERTIES LINKER_LANGUAGE ECHO SUFFIX ".txt")
