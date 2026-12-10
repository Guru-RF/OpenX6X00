# Mercury Current (#432): upstream's release v1.9.27 beside Mercury Legacy (../mercury, 1.9.25), as the same daemon
# build: the engine without Mercury's own audio, PTT and websocket server, linked into our bridge (the same
# ../mercury/x6x00/x6x00_mercury.c as Legacy's) as /usr/bin/x6x00-mercury-current. Its source is not kept here:
# MERCURY_CURRENT_SOURCE is the tree source.py prints, upstream's pinned tarball with patches/ applied; UPSTREAM.md
# has the pin and how to move it to a later release

set(MC ${MERCURY_CURRENT_SOURCE})
if(NOT EXISTS ${MC}/.openx6x00-prepared)
    message(FATAL_ERROR "MERCURY_CURRENT_SOURCE (${MC}) is not a tree third-party/mercury-current/source.py made")
endif()
file(STRINGS ${MC}/common/mercury_version.h MERCURY_CURRENT_VERSION REGEX "^#define MERCURY_VERSION \"")
if(NOT MERCURY_CURRENT_VERSION STREQUAL "#define MERCURY_VERSION \"1.9.27\"")
    message(FATAL_ERROR "MERCURY_CURRENT_SOURCE is not Mercury 1.9.27 (${MERCURY_CURRENT_VERSION})")
endif()

# Legacy's lists, with what 1.9.27 added to upstream's daemon build: four LDPC codes, the PSK modes, the modem
# control and the RX notch, and the crypto sources (compiled to nothing without ARQ_HAVE_CRYPTO, below)
# modem/freedv/Makefile's libfreedvdata.a
set(MERCURY_CURRENT_FREEDV
    freedv_api ofdm freedv_fsk cohpsk fsk kiss_fft freedv_1600 fdmdv codec2_fft codec2 pack kiss_fftr newamp1
    quantise lsp lpc mbest phase sine varicode freedv_700 freedv_vhf_framing fmfsk filter freedv_data_channel
    ldpc_codes mpdecode_core interldpc golay23 linreg nlp codebooknewamp1 codebooknewamp1_energy codebooknewamp2
    codebooknewamp2_energy postfilter interp codebook codebookd codebookge codebookjmv ofdm_mode HRA_112_112
    HRA_56_56 HRAb_396_504 H_256_768_22 H_256_512_4 HRAa_1536_512 H_128_256_5 H_2064_516_sparse H_4096_8192_3d
    H_16200_9720 H_IRA_3072_2304 H_IRA_3072_2048 H_IRA_3072_1536 H_IRA_2048_1024 H_IRA_648_128 H_IRA_2172_1080
    H_IRA_4164_2072 H_IRA_5520_2752 H_16200_6480 H_16200_7200
    H_16200_10800 H_16200_11880 H_16200_12600 H_1024_2048_4f H_212_158 phi0 gp_interleaver modem_stats)
list(TRANSFORM MERCURY_CURRENT_FREEDV PREPEND modem/freedv/)

# The Makefile's MERCURY_CORE_OBJS for the daemon, then HOST_AUDIO_OBJS, HOST_API_OBJS, BCAST_FILE_OBJS (the
# broadcast carousel with RaptorQ) and the bridge (mercury_init, mercury_shutdown)
set(MERCURY_CURRENT_SOURCES
    common/cfg_utils
    datalink_arq/arq datalink_arq/arq_trace datalink_arq/arq_tnc datalink_arq/arith datalink_arq/arq_channels
    datalink_arq/arq_fsm datalink_arq/arq_protocol datalink_arq/arq_timing datalink_arq/arq_modem
    datalink_arq/arq_crypto common/noise_kk
    datalink_arq/carousel datalink_arq/rs_erasure
    datalink_broadcast/broadcast datalink_broadcast/kiss
    modem/modem modem/modem_freedv modem/modem_mfsk modem/mfsk/mfsk modem/mfsk/mfsk_ofdm modem/mfsk/mfsk_sync
    modem/mfsk/mfsk_ldpc modem/mfsk/mfsk_ldpc_1_16 modem/mfsk/mfsk_ldpc_2_16 modem/mfsk/mfsk_ldpc_3_16
    modem/mfsk/mfsk_ldpc_5_16 modem/mfsk/mfsk_ldpc_8_16 modem/modem_psk modem/modem_ctl modem/psk/mpsk
    modem/framer modem/channel_busy modem/monitor_frame modem/rx_notch
    common/os_interop common/crc6 common/hermes_log common/virtual_clock common/chan common/queue
    common/mercury_engine common/mercury_cli common/mercury_modes common/message_store
    data_interfaces/tcp_interfaces data_interfaces/net
    gui_interface/ui_communication gui_interface/ui_status gui_interface/ui_devices gui_interface/ui_history
    gui_interface/websocket/ws_json
    host/ui_host host/radio_host host/audio_host host/api_host
    datalink_broadcast/bcast_file datalink_broadcast/bcast_carousel datalink_broadcast/bcast_rx_host
    datalink_broadcast/bcast_aead
    datalink_broadcast/raptorq/lib/chooser datalink_broadcast/raptorq/lib/io datalink_broadcast/raptorq/lib/nanorq
    datalink_broadcast/raptorq/lib/nanorq_core datalink_broadcast/raptorq/lib/ops datalink_broadcast/raptorq/lib/params
    datalink_broadcast/raptorq/lib/partition datalink_broadcast/raptorq/lib/precode datalink_broadcast/raptorq/lib/rand
    datalink_broadcast/raptorq/lib/sopi datalink_broadcast/raptorq/lib/tuple datalink_broadcast/raptorq/lib/uvec
    datalink_broadcast/raptorq/deps/obl/oblas_common datalink_broadcast/raptorq/deps/obl/oblas_lite
    gui_interface/fyne-ui/engine/mercury_bridge
    # What the daemon build leaves to the host: the vendored iniparser (the X6200's sysroot has none) and the
    # hermes_shm rings host/audio_host.c is compiled against
    common/iniparser/iniparser common/iniparser/dictionary
    common/ring_buffer_posix common/shm_posix
    ${MERCURY_CURRENT_FREEDV})
list(TRANSFORM MERCURY_CURRENT_SOURCES APPEND .c)
list(TRANSFORM MERCURY_CURRENT_SOURCES PREPEND ${MC}/)

add_library(mercury_current_daemon STATIC ${MERCURY_CURRENT_SOURCES})
# gnu11, as upstream's config.mk
set_target_properties(mercury_current_daemon PROPERTIES C_STANDARD 11 C_EXTENSIONS ON)
# As upstream builds it: -O2, and its asserts kept (a release build's NDEBUG would drop them)
target_compile_options(mercury_current_daemon PRIVATE -O2 -pthread -UNDEBUG)
# No ARQ_HAVE_CRYPTO: built as upstream's ARQ_CRYPTO=0, without libsodium. [crypto] stays off (upstream's default,
# and our mercury.ini sets none); a mode set there is refused at startup (arq_crypto.c)
target_compile_definitions(mercury_current_daemon PRIVATE _GNU_SOURCE GIT_HASH="2433fa0d")
# The include paths of upstream's sub-makes, in one list (no two of its headers share a name)
set(MERCURY_CURRENT_INCLUDES
    . modem/freedv modem/mfsk modem datalink_broadcast data_interfaces datalink_arq audioio common
    common/iniparser gui_interface gui_interface/websocket radio_io host
    datalink_broadcast/raptorq/include datalink_broadcast/raptorq/deps)
list(TRANSFORM MERCURY_CURRENT_INCLUDES PREPEND ${MC}/)
target_include_directories(mercury_current_daemon BEFORE PRIVATE ${MERCURY_CURRENT_INCLUDES})
# The host program sees host/mercury_host.h only
target_include_directories(mercury_current_daemon INTERFACE ${MC}/host)
target_link_libraries(mercury_current_daemon PUBLIC m pthread rt)
# 32-bit ARM has no 64-bit atomic instructions: GCC calls libatomic for Mercury's 64-bit _Atomic counters
if(CMAKE_SIZEOF_VOID_P EQUAL 4)
    target_link_libraries(mercury_current_daemon PUBLIC atomic)
endif()

add_executable(x6x00-mercury-current ${CMAKE_CURRENT_SOURCE_DIR}/../mercury/x6x00/x6x00_mercury.c)
set_target_properties(x6x00-mercury-current PROPERTIES C_STANDARD 11 C_EXTENSIONS ON)
target_compile_options(x6x00-mercury-current PRIVATE -Wall -Wextra)
target_link_libraries(x6x00-mercury-current PRIVATE mercury_current_daemon)
install(TARGETS x6x00-mercury-current DESTINATION bin)
# Its licences (Mercury's GPL-3.0-or-later, FreeDV's LGPL-2.1, the iniparser's MIT), where it came from and our
# patches, in /usr/share/x6100/licenses/mercury-current
file(GLOB MERCURY_CURRENT_PATCHES ${CMAKE_CURRENT_SOURCE_DIR}/patches/*.patch)
install(FILES ${MC}/LICENSE ${MC}/LICENSE-freedv UPSTREAM.md ${MERCURY_CURRENT_PATCHES}
        DESTINATION share/x6100/licenses/mercury-current)
install(FILES ${MC}/common/iniparser/LICENSE DESTINATION share/x6100/licenses/mercury-current
        RENAME LICENSE-iniparser)
