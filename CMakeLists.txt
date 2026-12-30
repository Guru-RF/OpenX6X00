# Xiegu X6100 LVGL GUI - top level build
#
# Copyright (c) 2026 Giovanni Ricciardi IU1WXY
#
# Two ways in: the radio build (buildroot toolchain, Cortex-A7 with NEON) and
# the PC test build (cmake -DENABLE_TESTING=YES, see run_tests.sh).

cmake_minimum_required(VERSION 3.23)

# The GUI on this PC: an SDL window for the panel, the stub radio behind hw.h, the data in a
# directory. host/build.sh configures, builds and runs it; see host/README.md
option(HOST_BUILD "Build the GUI for this PC (SDL window, stub radio)" OFF)
set(HOST_DATA_DIR "${CMAKE_BINARY_DIR}/data" CACHE PATH "The host build's data directory (the radio's /mnt)")

# All C code is C11
set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)

project(x6100_gui)

# Headers are included from the top: lv_conf.h, lvgl/, src/...
include_directories(.)

# The GUI's languages (src/i18n.h): the files po/LINGUAS names go to share/x6100/i18n; the others in po/ are
# beginnings for a speaker of the language (po/README.md). A changed list or file configures again
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS po/LINGUAS)
file(STRINGS po/LINGUAS OX_LINGUAS REGEX "^[^#]")
string(REGEX REPLACE "[ \t]+" ";" OX_LINGUAS "${OX_LINGUAS}")
set(OX_PO_FILES)
foreach(lang ${OX_LINGUAS})
        if(lang)
                list(APPEND OX_PO_FILES ${CMAKE_SOURCE_DIR}/po/${lang}.po)
        endif()
endforeach()

if(ENABLE_TESTING)
        # Tests run on the PC: Catch2 and the radio control library are
        # fetched. Everything from here on, the control library included,
        # is built with LVGL drawing without NEON.
        include(FetchContent)
        FetchContent_Declare(Catch2
                GIT_REPOSITORY https://github.com/catchorg/Catch2.git
                GIT_TAG        v3.4.0)
        FetchContent_MakeAvailable(Catch2)
        add_compile_definitions(LV_DRAW_NEON=0)
        FetchContent_Declare(aether_x6100_control
                GIT_REPOSITORY https://github.com/gdyuldin/X6100Control.git
                GIT_TAG        v0.16.1)
        FetchContent_MakeAvailable(aether_x6100_control)
elseif(HOST_BUILD)
        # This PC: no NEON, the SDL window driver, the host board (board.h), the data and share
        # directories under the build directory; liquid-dsp and ft8_lib from HOST_DEPS, build-host/deps
        # by default (host/build.sh puts them in its build folder's deps/ and passes that)
        add_compile_definitions(LV_DRAW_NEON=0 HOST_BUILD=1 USE_SDL=1 USE_DRM=0 USE_FBDEV=0)
        add_compile_definitions(BOARD_DATA="${HOST_DATA_DIR}" BOARD_SHARE="${CMAKE_BINARY_DIR}/share")
        add_compile_definitions(X6100_SBIN="${CMAKE_SOURCE_DIR}/rootfs/usr/sbin")    # the helpers, from the tree
        set(LV_DRIVERS_SDL ON)
        set(HW_BACKEND "stub" CACHE STRING "The radio backend: x6100 or stub")
        set(HOST_DEPS "${CMAKE_SOURCE_DIR}/build-host/deps" CACHE PATH "The host build's liquid-dsp, ft8_lib and boost")
        include_directories(${HOST_DEPS}/include)
        link_directories(${HOST_DEPS}/lib)
        add_link_options(-Wl,-rpath,${HOST_DEPS}/lib)
        # What the image ships read-only, staged as the host's share directory
        file(COPY rootfs/usr/share/x6100/ DESTINATION ${CMAKE_BINARY_DIR}/share)
        file(COPY images DESTINATION ${CMAKE_BINARY_DIR}/share)
        file(COPY third-party/cty/cty.dat DESTINATION ${CMAKE_BINARY_DIR}/share)
        foreach(po ${OX_PO_FILES})   # copied again when one changes
                get_filename_component(po_name ${po} NAME)
                configure_file(${po} ${CMAKE_BINARY_DIR}/share/i18n/${po_name} COPYONLY)
        endforeach()
else()
        # Allwinner A33: Cortex-A7, hard float, NEON
        add_compile_options(-mtune=cortex-a7 -mcpu=cortex-a7 -mfloat-abi=hard -mfpu=neon-vfpv4)
        # Unused functions and data are not linked
        add_compile_options(-ffunction-sections -fdata-sections)
        add_link_options(-Wl,--gc-sections)
endif()

# The radio behind src/hw/hw.h: the X6100 or the X6200 through its control library, or the
# stub (a radio made of nothing, for the GUI on a desktop and as the template for a new radio's
# backend). The host build above chose the stub already
set(HW_BACKEND "x6100" CACHE STRING "The radio backend: x6100, x6200 or stub")
if(HW_BACKEND STREQUAL "x6200")
        add_compile_definitions(BOARD_X6200=1)
endif()

add_subdirectory(lvgl)

if(ENABLE_TESTING AND EXISTS ${CMAKE_CURRENT_SOURCE_DIR}/tests)
        # tests/ lives in the private dev repository
        enable_testing()
        add_subdirectory(tests)
else()
        add_subdirectory(third-party/js8core)     # JS8Call's modem, for src/js8
        add_subdirectory(third-party/wsprd)
        add_subdirectory(third-party/mbelib)     # the DMR app's voice decoder (src/dmr_ambe.c)
        add_subdirectory(src)
        add_subdirectory(lv_drivers)
        add_subdirectory(sql)
        add_subdirectory(tilemix)     # x6100-maps' pictures (the MAPS tile)
        if(NOT HOST_BUILD)
                add_subdirectory(btcat)       # the radio's own programs
                add_subdirectory(dv)          # Digital voice network and speech helper
                add_subdirectory(svxnode)     # the SvxLink repeater's node on a reflector (src/node.c)
                add_subdirectory(bootanim)
                # The base firmware writer (tools/base_update/base_flash.c): on the X6200 Settings > Info > Base
                # firmware runs it, on the X6100 it is run over SSH (tools/base_update/flash.sh). It finds the radio
                # in its device tree and takes only that radio's files
                add_executable(x6x00-base-flash tools/base_update/base_flash.c)
                install(TARGETS x6x00-base-flash DESTINATION sbin)
        endif()
        # Always in the radio images. The host can use a system installation instead.
        option(BUILD_HFDL "Build the pinned dumphfdl for the host GUI and offline test" OFF)
        if(NOT HOST_BUILD OR BUILD_HFDL)
                add_subdirectory(third-party/hfdl)
                if(HOST_BUILD)
                        target_compile_definitions(x6100_gui PRIVATE DUMPHFDL="$<TARGET_FILE:dumphfdl>")
                        add_dependencies(x6100_gui dumphfdl)
                endif()
        endif()
        # The Winlink modems for Pat: ardopcf, and Mercury (experimental). On the PC too, where they are
        # built only when asked for by name, for the Winlink tests (tools/winlink)
        add_subdirectory(third-party/ardopcf)
        add_subdirectory(third-party/mercury)
# Mercury Current (#432): upstream's pinned 1.9.27 beside it, from the tree third-party/mercury-current/source.py
# prints (buildroot/local-build.sh passes it). Without one, Mercury Legacy alone, as before
set(MERCURY_CURRENT_SOURCE "" CACHE PATH "Mercury Current's source tree, from third-party/mercury-current/source.py")
if(MERCURY_CURRENT_SOURCE)
    add_subdirectory(third-party/mercury-current)
endif()

        # Installed into the buildroot target: the GUI, the rootfs overlay
        # (init scripts, tools, data) and the images
        install(TARGETS ${PROJECT_NAME} DESTINATION sbin)
        # NetworkManager's profiles root's own and 0600, or it leaves them out: git keeps 0644 (the update bundle and
        # the card image take the mode of the installed file, tools/update/mkbundle.py; both make it root's)
        # The X6200's base firmware updater (its fetcher, its list of releases, its daily check) in the X6200's image only
        set(ROOTFS_EXCLUDE)
        if(NOT HW_BACKEND STREQUAL "x6200")
                list(APPEND ROOTFS_EXCLUDE PATTERN "x6x00-base-fetch" EXCLUDE PATTERN "base_releases.txt" EXCLUDE
                     PATTERN "S99basecheck" EXCLUDE)
        endif()
        install(DIRECTORY rootfs/ DESTINATION / USE_SOURCE_PERMISSIONS ${ROOTFS_EXCLUDE}
                PATTERN "*.nmconnection" PERMISSIONS OWNER_READ OWNER_WRITE)
        install(DIRECTORY images DESTINATION share/x6100)
        # Callsign -> country for the FT8/FT4 table (AD1C, country-files.com)
        install(FILES third-party/cty/cty.dat DESTINATION share/x6100)
        # The languages (above); their fonts are in the rootfs overlay (rootfs/usr/share/x6100/fonts)
        install(FILES ${OX_PO_FILES} DESTINATION share/x6100/i18n)
        # No folder theme is installed: themes/ has them to copy to /mnt/themes (themes/README.md); themes/RS is
        # cut from a screenshot of another maker's remote-control program (themes/make_rs.py, personal use only)
        # buildroot/local-build.sh passes the Pat binary from tools/pat/build.sh with prediction
        # power (0018) and slim rmslist (0019) for both the image and the update bundle.
        set(PAT_BINARY "" CACHE FILEPATH "Pat for the radio (tools/pat/build.sh)")
        if(PAT_BINARY)
                install(PROGRAMS ${PAT_BINARY} DESTINATION bin RENAME pat)
        endif()
        # XARA, the VARA-compatible Winlink modem (experimental): built outside too, by tools/xara/build.sh with
        # its own pinned Rust, and installed as /usr/bin/xara. Its licence and the notices of what is compiled
        # into it (the doc/ beside the binary) go to /usr/share/x6100/licenses/xara: buildroot drops
        # /usr/share/doc from the image
        set(XARA_BINARY "" CACHE FILEPATH "XARA for the radio (tools/xara/build.sh)")
        if(XARA_BINARY)
                get_filename_component(XARA_DIR ${XARA_BINARY} DIRECTORY)
                install(PROGRAMS ${XARA_BINARY} DESTINATION bin RENAME xara)
                install(FILES ${XARA_DIR}/doc/LICENSE ${XARA_DIR}/doc/THIRD-PARTY
                        ${XARA_DIR}/doc/rust-std-COPYRIGHT.html.gz DESTINATION share/x6100/licenses/xara)
        endif()
        set(DATA2G_BINARY "" CACHE FILEPATH "Data2G for the radio (tools/data2g/build.sh)")
        if(DATA2G_BINARY)
                get_filename_component(DATA2G_DIR "${DATA2G_BINARY}" DIRECTORY)
                install(PROGRAMS "${DATA2G_BINARY}" DESTINATION bin RENAME x6x00-data2g)
                install(DIRECTORY "${DATA2G_DIR}/doc/" DESTINATION share/x6100/licenses/data2g)
        endif()
        # GPL-3.0-or-later, a separate process on the Winlink socket.
        set(VERITYRF_BINARY "" CACHE FILEPATH "Headless VerityRF (tools/verityrf/build.sh)")
        if(VERITYRF_BINARY)
                get_filename_component(VERITYRF_DIR ${VERITYRF_BINARY} DIRECTORY)
                install(PROGRAMS ${VERITYRF_BINARY} DESTINATION bin RENAME verityrf)
                install(DIRECTORY ${VERITYRF_DIR}/doc/ DESTINATION share/x6100/licenses/verityrf)
        endif()
        # SVXConnect, the SVXConnect app's reflector client: built outside too, by tools/svxconnect/build.sh, and
        # installed as /usr/bin/svxconnect. Its licence and notices (the doc/ beside the binary) go to
        # /usr/share/x6100/licenses/svxconnect
        set(SVXCONNECT_BINARY "" CACHE FILEPATH "SVXConnect for the radio (tools/svxconnect/build.sh)")
        if(SVXCONNECT_BINARY)
                get_filename_component(SVXCONNECT_DIR ${SVXCONNECT_BINARY} DIRECTORY)
                install(PROGRAMS ${SVXCONNECT_BINARY} DESTINATION bin RENAME svxconnect)
                install(FILES ${SVXCONNECT_DIR}/doc/LICENSE ${SVXCONNECT_DIR}/doc/THIRD-PARTY-NOTICES
                        DESTINATION share/x6100/licenses/svxconnect)
        endif()
        # RADE, the RADE app's modem: rade_c (RADE V1) and the Opus fork with FARGAN, built outside by
        # tools/rade/build.sh and linked into the GUI (src/CMakeLists.txt). Their licences, rade_c's (BSD-2-Clause),
        # Opus's and kiss_fft's in rade_c (BSD-3-Clause), from the prefix's doc/ to /usr/share/x6100/licenses/rade,
        # with freedv-backend's (BSD-2-Clause): src/freedv_text.c, built with RADE, is a port of its RADE text
        if(RADE_PREFIX)
                install(FILES ${RADE_PREFIX}/doc/rade_c-LICENSE ${RADE_PREFIX}/doc/opus-COPYING
                        ${RADE_PREFIX}/doc/kiss_fft-COPYING src/LICENSE-freedv-backend.txt
                        DESTINATION share/x6100/licenses/rade)
        endif()
        # mbelib, the DMR app's voice decoder, linked into the GUI: its ISC notice goes with the binary
        install(FILES third-party/mbelib/COPYRIGHT DESTINATION share/x6100/licenses/mbelib)
        # hfcast-predict, the prediction server for the Winlink gateway list (issue #153): built outside by
        # tools/hfcast/build.sh with the same pinned Rust as XARA, and installed as /usr/bin/hfcast-predict.
        # Install the licence and notices alongside the documentation for the CCIR maps.
        # hfcast-predict loads the operator's maps at run time.
        set(HFCAST_BINARY "" CACHE FILEPATH "hfcast-predict for the radio (tools/hfcast/build.sh)")
        if(HFCAST_BINARY)
                get_filename_component(HFCAST_DIR ${HFCAST_BINARY} DIRECTORY)
                install(PROGRAMS ${HFCAST_BINARY} DESTINATION bin RENAME hfcast-predict)
                install(FILES ${HFCAST_DIR}/doc/LICENSE ${HFCAST_DIR}/doc/NOTICE ${HFCAST_DIR}/doc/licence.md
                        ${HFCAST_DIR}/doc/rust-std-COPYRIGHT.html.gz DESTINATION share/x6100/licenses/hfcast)
        endif()
        # The apps' version, for the web configurator and the scripts. Read at configure time, so a
        # changed main.h must configure again: a plain rebuild left the old number in the file (and
        # in the update bundle, whose radios then thought they ran 0.1.0)
        set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS src/main.h)
        file(STRINGS src/main.h APP_VERSION REGEX "define VERSION ")
        string(REGEX REPLACE ".* v([0-9.]+).*" "\\1" APP_VERSION "${APP_VERSION}")
        file(WRITE ${CMAKE_BINARY_DIR}/app-version "${APP_VERSION}\n")
        install(FILES ${CMAKE_BINARY_DIR}/app-version DESTINATION share/x6100)
endif()
