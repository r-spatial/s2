# Build the committed vcpkg source snapshots using their upstream install and
# export rules. The private prefix keeps system and bundled Abseil headers and
# archives together. Nothing is downloaded during package installation.
# R's CPPFLAGS may add another Abseil with -I. Keep imported headers from
# the private prefix on the ordinary include path, ahead of those flags.
set(CMAKE_NO_SYSTEM_FROM_IMPORTED ON)
set(R_S2_VENDOR_PREFIX "${CMAKE_BINARY_DIR}/vendor/dist")
set(R_S2_VENDOR_ARGS
    --no-warn-unused-cli
    -G "${CMAKE_GENERATOR}"
    "-DCMAKE_MAKE_PROGRAM=${CMAKE_MAKE_PROGRAM}"
    -DCMAKE_BUILD_TYPE=Release
    -DBUILD_SHARED_LIBS=OFF
    -DCMAKE_POSITION_INDEPENDENT_CODE=ON
    "-DCMAKE_INSTALL_PREFIX=${R_S2_VENDOR_PREFIX}"
    "-DCMAKE_INSTALL_LIBDIR=lib")
string(REPLACE ";" "\\;" R_S2_VENDOR_PREFIX_PATH
       "${R_S2_VENDOR_PREFIX};${CMAKE_PREFIX_PATH}")
list(APPEND R_S2_VENDOR_ARGS "-DCMAKE_PREFIX_PATH=${R_S2_VENDOR_PREFIX_PATH}")

# Keep R's compiler, flags, C++ standard, and macOS deployment settings in every
# dependency build. Compiler commands can contain arguments (e.g. -std=gnu++17).
foreach(var IN ITEMS
    CMAKE_C_COMPILER CMAKE_C_COMPILER_ARG1 CMAKE_C_FLAGS CMAKE_C_FLAGS_RELEASE
    CMAKE_CXX_COMPILER CMAKE_CXX_COMPILER_ARG1 CMAKE_CXX_FLAGS CMAKE_CXX_FLAGS_RELEASE
    CMAKE_CXX_STANDARD CMAKE_CXX_STANDARD_REQUIRED CMAKE_CXX_EXTENSIONS
    CMAKE_EXE_LINKER_FLAGS CMAKE_SHARED_LINKER_FLAGS
    CMAKE_OSX_ARCHITECTURES CMAKE_OSX_DEPLOYMENT_TARGET CMAKE_OSX_SYSROOT
    CMAKE_TOOLCHAIN_FILE CMAKE_DISABLE_FIND_PACKAGE_OpenSSL)
  if(DEFINED ${var})
    string(REPLACE ";" "\\;" value "${${var}}")
    list(APPEND R_S2_VENDOR_ARGS "-D${var}=${value}")
  endif()
endforeach()

function(r_s2_build_vendor name)
  execute_process(
    COMMAND "${CMAKE_COMMAND}" -S "${CMAKE_CURRENT_SOURCE_DIR}/vendor/${name}"
            -B "${CMAKE_BINARY_DIR}/vendor/${name}" ${R_S2_VENDOR_ARGS} ${ARGN}
    RESULT_VARIABLE status)
  if(NOT status EQUAL 0)
    message(FATAL_ERROR "Failed to configure bundled ${name}")
  endif()
  execute_process(
    COMMAND "${CMAKE_COMMAND}" --build "${CMAKE_BINARY_DIR}/vendor/${name}"
            --config Release --target install
    RESULT_VARIABLE status)
  if(NOT status EQUAL 0)
    message(FATAL_ERROR "Failed to build bundled ${name}")
  endif()
endfunction()

# Match the static MinGW options in vcpkg's Abseil port.
if(MINGW)
  list(APPEND R_S2_VENDOR_ARGS -DLIBRT=LIBRT-NOTFOUND
       "-DCMAKE_CXX_FLAGS=${CMAKE_CXX_FLAGS} -D____FIReference_1_boolean_INTERFACE_DEFINED__ -D_USE_MATH_DEFINES")
endif()

r_s2_build_vendor(abseil -DABSL_ENABLE_INSTALL=ON -DABSL_PROPAGATE_CXX_STD=ON
                  -DABSL_BUILD_TESTING=OFF -DABSL_BUILD_TEST_HELPERS=OFF)
# Package roots from the environment take precedence over CMAKE_PREFIX_PATH.
# Select the config directories installed by the bundled projects explicitly.
set(absl_DIR "${R_S2_VENDOR_PREFIX}/lib/cmake/absl")
set(s2_DIR "${R_S2_VENDOR_PREFIX}/share/s2")
r_s2_build_vendor(s2geometry -DCMAKE_NO_SYSTEM_FROM_IMPORTED=ON
                  "-Dabsl_DIR=${absl_DIR}" -DBUILD_TESTS=OFF -DBUILD_EXAMPLES=OFF
                  -DWITH_PYTHON=OFF -DFETCH_ABSEIL=OFF -DS2_ENABLE_INSTALL=ON)
list(PREPEND CMAKE_PREFIX_PATH "${R_S2_VENDOR_PREFIX}")
