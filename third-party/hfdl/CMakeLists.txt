# SPDX-License-Identifier: GPL-3.0-or-later
# The same single-channel, file-input dumphfdl on the PC and in both images.
# Build the two missing libraries privately so a GUI update is self-contained.
cmake_minimum_required(VERSION 3.23)
project(hfdl_decoder C)
set(CMAKE_C_STANDARD 11)
if(POLICY CMP0135)
    cmake_policy(SET CMP0135 NEW)
endif()
include(FetchContent)
find_package(PkgConfig REQUIRED)
pkg_check_modules(DSP REQUIRED IMPORTED_TARGET glib-2.0>=2.46 fftw3f)
find_path(LIQUID_INCLUDE liquid/liquid.h HINTS ${HOST_DEPS}/include REQUIRED)
find_library(LIQUID_LIB liquid HINTS ${HOST_DEPS}/lib REQUIRED)

# Populate only. Upstream's top level probes the build machine with try_run
# and expects already installed .pc files for libacars and libconfig++.
FetchContent_Declare(dh SOURCE_SUBDIR unused
    URL https://codeload.github.com/szpajder/dumphfdl/tar.gz/refs/tags/v1.7.0
    URL_HASH SHA256=56b091e5e3f8c3b87c91f63cbd3a15fc6c318b297e30f89b77dbaae5991f2d7a)
FetchContent_Declare(la SOURCE_SUBDIR unused
    URL https://codeload.github.com/szpajder/libacars/tar.gz/refs/tags/v2.2.3
    URL_HASH SHA256=8539cc9570e43b1a9257bf33c724cb9b2825c034d43e81f2cfef21bb96a52a86)
FetchContent_Declare(lc SOURCE_SUBDIR unused
    URL https://github.com/hyperrealm/libconfig/releases/download/v1.7.3/libconfig-1.7.3.tar.gz
    URL_HASH SHA256=545166d6cac037744381d1e9cc5a5405094e7bfad16a411699bcff40bbb31ee7)
FetchContent_MakeAvailable(dh la lc)

set(CMAKE_POLICY_DEFAULT_CMP0077 NEW)
set(BUILD_SHARED_LIBS OFF)
set(ZLIB OFF)
set(LIBXML2 OFF)
set(JANSSON OFF)
add_subdirectory(${la_SOURCE_DIR} ${la_BINARY_DIR} EXCLUDE_FROM_ALL)

# systable.c uses only the C API. Use the generated parser from the release.
set(config_sources grammar.c scanner.c scanctx.c libconfig.c strbuf.c strvec.c util.c wincompat.c)
list(TRANSFORM config_sources PREPEND "${lc_SOURCE_DIR}/lib/")
add_library(hfdl_config STATIC ${config_sources})
target_include_directories(hfdl_config PUBLIC ${lc_SOURCE_DIR}/lib)
target_compile_definitions(hfdl_config PRIVATE HAVE_NEWLOCALE HAVE_USELOCALE HAVE_FREELOCALE)

set(src ${dh_SOURCE_DIR}/src)
set(HAVE_PTHREAD_BARRIERS ON)
configure_file(${src}/config.h.in config.h @ONLY)
file(GENERATE OUTPUT version.c CONTENT "char const * const DUMPHFDL_VERSION = \"1.7.0\";\n")
set(sources ac_cache.c ac_data.c acars.c block.c cache.c crc.c fastddc.c fft.c fft_fftw.c
    fmtr-basestation.c fmtr-json.c fmtr-text.c globals.c hfdl.c hfnpdu.c input-common.c
    input-file.c input-helpers.c kvargs.c libcsdr.c libcsdr_gpl.c libfec/viterbi27_port.c
    lpdu.c main.c metadata.c mpdu.c options.c output-common.c output-file.c output-tcp.c
    output-udp.c pdu.c position.c spdu.c systable.c util.c)
list(TRANSFORM sources PREPEND "${src}/")
add_executable(dumphfdl ${sources} ${CMAKE_CURRENT_BINARY_DIR}/version.c)
target_compile_definitions(dumphfdl PRIVATE _DEFAULT_SOURCE _XOPEN_SOURCE=600 _FILE_OFFSET_BITS=64)
target_compile_options(dumphfdl PRIVATE -ffast-math)
target_include_directories(dumphfdl PRIVATE ${CMAKE_CURRENT_BINARY_DIR} ${src} ${la_SOURCE_DIR} ${LIQUID_INCLUDE})
target_link_libraries(dumphfdl PRIVATE acars_static hfdl_config ${LIQUID_LIB} PkgConfig::DSP m pthread)
install(TARGETS dumphfdl DESTINATION bin)
# Include the bundled asn1c and csdr notices as well as the top-level licences.
file(READ "${src}/fastddc.c" csdr)
string(FIND "${csdr}" "*/" end)
math(EXPR length "${end} - 2")
string(SUBSTRING "${csdr}" 2 ${length} notice)
file(WRITE "${CMAKE_CURRENT_BINARY_DIR}/csdr.txt" "${notice}\n")
install(FILES ${la_SOURCE_DIR}/README.md DESTINATION share/x6100/licenses/dumphfdl RENAME libacars.md)
install(FILES ${dh_SOURCE_DIR}/README.md ${CMAKE_CURRENT_BINARY_DIR}/csdr.txt ${lc_SOURCE_DIR}/AUTHORS
        ${dh_SOURCE_DIR}/LICENSE ${la_SOURCE_DIR}/LICENSE.md ${lc_SOURCE_DIR}/COPYING.LIB
        DESTINATION share/x6100/licenses/dumphfdl)
