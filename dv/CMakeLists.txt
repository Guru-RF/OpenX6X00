cmake_minimum_required(VERSION 3.23)
if(CMAKE_SOURCE_DIR STREQUAL CMAKE_CURRENT_SOURCE_DIR)
    project(digital_voice C)
endif()

# A separate process from the LGPL GUI. Use the same software vocoder revisions
# as SmartSPOT, directly from upstream. No plugin ABI or second DMR decoder in the GUI.
include(FetchContent)
if(POLICY CMP0135)
    cmake_policy(SET CMP0135 NEW)
endif()
FetchContent_Declare(dv_mbe
    URL https://codeload.github.com/arancormonk/mbelib-neo/tar.gz/ee5c8c3434079a4d8c892751b6ac18758df09eb5
    URL_HASH SHA256=228f876d5c8e48765961968c482154710426147a05d536f215024905f8fafc07
    TLS_VERIFY TRUE SOURCE_SUBDIR include)
FetchContent_Declare(dv_fft
    URL https://codeload.github.com/arancormonk/pffft-neo/tar.gz/fd97fd6368c3fbf392b27671140aee0c95d9f587
    URL_HASH SHA256=1bc556eba591b0d69c177e502c94eed0a9604c21fe5702d21e6c93726a6e4221
    TLS_VERIFY TRUE SOURCE_SUBDIR include)
FetchContent_Declare(dv_gsm
    URL https://www.quut.com/gsm/gsm-1.0.24.tar.gz
    URL_HASH SHA256=a3c40c6471928383f4abfcb2e8f24012a1f562be2f17b8d672145d5986681a92
    TLS_VERIFY TRUE)
FetchContent_MakeAvailable(dv_mbe dv_fft dv_gsm)

# EchoLink uses standard 33-byte GSM 06.10 frames. Leave out the toast programs.
file(GLOB gsm_sources ${dv_gsm_SOURCE_DIR}/src/*.c)
list(FILTER gsm_sources EXCLUDE REGEX "/toast[^/]*[.]c$")
add_library(dv_gsm_codec STATIC ${gsm_sources})
target_include_directories(dv_gsm_codec PUBLIC ${dv_gsm_SOURCE_DIR}/inc)
target_compile_definitions(dv_gsm_codec PRIVATE SASR)
set_target_properties(dv_gsm_codec PROPERTIES C_STANDARD 11)

# Only the speech library and its dependencies (core also references IMBE).
# Leave out the unrelated TETRA codec and tables.
set(neo ${dv_mbe_SOURCE_DIR})
set(fft ${dv_fft_SOURCE_DIR})
set(PROJECT_VERSION 2.6.15)
configure_file(${neo}/include/mbelib-neo/version.h.in mbelib-neo/version.h @ONLY)
file(GLOB speech ${neo}/src/ambe/*.c ${neo}/src/core/*.c ${neo}/src/ecc/*.c ${neo}/src/imbe/*.c)
add_library(dv_speech STATIC ${speech} ${fft}/src/pffft.c ${fft}/src/pffft_common.c)
target_compile_definitions(dv_speech PRIVATE PFFFT_STATIC_DEFINE MBE_STATIC)
target_include_directories(dv_speech PUBLIC ${neo}/include PRIVATE ${neo} ${neo}/src/internal
                           ${fft}/include/pffft ${CMAKE_CURRENT_BINARY_DIR})
target_compile_options(dv_speech PRIVATE -O3 -fexcess-precision=fast)
target_link_libraries(dv_speech PUBLIC m)

add_executable(x6100-dv main.c echo_directory.c echo_list.c protocol.c ysf.c speech.c ../src/dv_config.c ../src/wf_proto.c)
target_link_libraries(x6100-dv PRIVATE dv_speech dv_gsm_codec pthread)
install(TARGETS x6100-dv DESTINATION sbin)
set(notices share/x6100/licenses/dv)
install(FILES ${dv_gsm_SOURCE_DIR}/COPYRIGHT DESTINATION ${notices}/gsm)
install(FILES ${neo}/LICENSE ${neo}/LICENSES/ISC.txt ${neo}/LICENSES/GPL-3.0-or-later.txt
        ${neo}/legal/patents.md ${neo}/docs/upstream-mbelib-attribution.md DESTINATION ${notices}/mbelib-neo)
install(FILES ${fft}/LICENSE ${fft}/third_party/pffft/LICENSE.txt
        ${fft}/third_party/pffft/LicenseRef-PFFFT.txt DESTINATION ${notices}/pffft-neo)
