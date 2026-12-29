# x6100-svxnode: the repeater's node on a SvxLink reflector (main.c), started by the GUI (src/node.c). It links the
# image's own OpenSSL and Opus, which buildroot/local-build.sh has built before the GUI, as SVXConnect does. Not the
# Opus of RADE, which is inside the GUI
find_path(SVXNODE_SSL_H openssl/ssl.h)
find_path(SVXNODE_OPUS_H opus/opus.h)
find_library(SVXNODE_SSL ssl)
find_library(SVXNODE_CRYPTO crypto)
find_library(SVXNODE_OPUS opus)
foreach(v SVXNODE_SSL_H SVXNODE_OPUS_H SVXNODE_SSL SVXNODE_CRYPTO SVXNODE_OPUS)
        if(NOT ${v})
                message(FATAL_ERROR "x6100-svxnode needs OpenSSL and Opus in the toolchain's sysroot (${v}): "
                                    "make libopenssl opus in the buildroot tree")
        endif()
endforeach()
add_executable(x6100-svxnode main.c link.c pki.c udpcrypt.c wire.c ../src/node_conf.c)
target_include_directories(x6100-svxnode PRIVATE ${SVXNODE_SSL_H} ${SVXNODE_OPUS_H})
target_link_libraries(x6100-svxnode PRIVATE ${SVXNODE_SSL} ${SVXNODE_CRYPTO} ${SVXNODE_OPUS} resolv)
install(TARGETS x6100-svxnode DESTINATION sbin)
