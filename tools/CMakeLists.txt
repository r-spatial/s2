cmake_minimum_required(VERSION 3.14)

project(r_s2geography LANGUAGES C CXX)

find_package(s2 CONFIG REQUIRED)

# Supply GeoArrow without upstream's optional text-conversion backends. An
# object library keeps its objects in libs2geography.a, alongside nanoarrow.
add_library(geoarrow OBJECT vendor/s2geography/src/vendored/geoarrow/geoarrow.c)
add_library(geoarrow::geoarrow ALIAS geoarrow)
set_target_properties(geoarrow PROPERTIES POSITION_INDEPENDENT_CODE ON)
target_include_directories(geoarrow PUBLIC
  $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/vendor/s2geography/src/vendored>)
target_compile_definitions(geoarrow PUBLIC GEOARROW_NAMESPACE=S2Geography
                                          NANOARROW_NAMESPACE=RS2)
# Upstream exports s2geography, which links this target. Export its usage
# requirements too; the object itself is already included in the static archive.
install(TARGETS geoarrow EXPORT s2geography-targets)

set(BUILD_SHARED_LIBS OFF CACHE BOOL "Build static libraries" FORCE)
set(S2GEOGRAPHY_S2_SOURCE SYSTEM CACHE STRING "Use the package's S2 dependency" FORCE)
add_subdirectory(vendor/s2geography s2geography EXCLUDE_FROM_ALL)

# Keep configure's archive path stable when building upstream as a subdirectory.
set_target_properties(s2geography PROPERTIES
                      ARCHIVE_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}")
# Namespace nanoarrow consistently in both its C sources and C++ callers.
target_compile_definitions(s2geography PRIVATE NANOARROW_NAMESPACE=RS2)

# The R sources must use the same S2 headers as this library. Generate a shell-
# and Make-compatible include fragment from the imported CMake target.
file(
  GENERATE
  OUTPUT "${CMAKE_BINARY_DIR}/s2_include_flags.txt"
  CONTENT "-I../tools/vendor/s2geography/src -D$<JOIN:$<TARGET_PROPERTY:s2geography,INTERFACE_COMPILE_DEFINITIONS>, -D> -isystem $<JOIN:$<REMOVE_DUPLICATES:$<TARGET_PROPERTY:s2::s2,INTERFACE_INCLUDE_DIRECTORIES>>, -isystem >\n")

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
