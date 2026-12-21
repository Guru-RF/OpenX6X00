# x6100-bootanim: the boot logo composes itself while the radio boots (see bootanim.c). The boot sound's text and its
# codes are the GUI's (src/boot_cw.c, src/cw_decoder/morse_code.c)
find_package(PNG REQUIRED)
add_executable(x6100-bootanim bootanim.c boot_call.c boot_ver.c ${CMAKE_SOURCE_DIR}/src/boot_cw.c
               ${CMAKE_SOURCE_DIR}/src/cw_decoder/morse_code.c)
# The software's version on the logo: the GUI's (src/main.h), what follows its last space, as Settings > Info shows it.
# Read when configured: a changed main.h configures again
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS ${CMAKE_SOURCE_DIR}/src/main.h)
file(STRINGS ${CMAKE_SOURCE_DIR}/src/main.h BOOT_SOFTWARE REGEX "^#define VERSION ")
string(REGEX REPLACE "^.* ([^ ]+)\".*$" "\\1" BOOT_SOFTWARE "${BOOT_SOFTWARE}")
if(NOT BOOT_SOFTWARE MATCHES "^v[0-9]")
    message(FATAL_ERROR "no version for the boot logo in src/main.h's VERSION: '${BOOT_SOFTWARE}'")
endif()
target_compile_definitions(x6100-bootanim PRIVATE BOOT_SOFTWARE="${BOOT_SOFTWARE}")
if(HW_BACKEND STREQUAL "x6200")
    set(BOOT_CONTROL aether_x6200_control)
else()
    set(BOOT_CONTROL aether_x6100_control)
endif()
target_link_libraries(x6100-bootanim PRIVATE PNG::PNG ${BOOT_CONTROL} gpiod asound sqlite3 pthread m)
install(TARGETS x6100-bootanim DESTINATION sbin)
install(FILES ${CMAKE_SOURCE_DIR}/boot/logo.png DESTINATION share/x6100 RENAME bootlogo.png)
