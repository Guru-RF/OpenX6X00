/* Included first in src/winlink.c's host build (-include): its socket path and rigctld port from the environment
 * (WL_SOCK, WL_RIG_PORT), so two of it run side by side. The radio file beside the copied sources, a literal
 * (winlink.c takes its size), from the folder the host runs in (tools/winlink): winlink_proto_test.py reads it, one
 * host at a time (those of WL_MODE_BACK's steps run beside it, in folders of their own); the two stations of
 * winlink_modems_test.py write the same one, nobody reads it there. So too the listen file of APP > Mail's Listen
 * (#357), which only WL_LISTEN's and WL_MODE_BACK's steps write. The session lock from the environment too (WL_LOCK):
 * on a tmpfs, as /run is on the radio, or /proc/locks names another device for it */
#pragma once
const char *stub_sock(void);
int         stub_rig_port(void);
int         stub_kiss_port(void);
const char *stub_lock(void);
#define WINLINK_ARDOP_SOCK stub_sock()
#define WINLINK_RIG_PORT   stub_rig_port()
#define WINLINK_RADIO_FILE "build/radio"
#define WINLINK_LISTEN_FILE "build/listen"
#define WINLINK_MAIL_MODEM getenv("WL_MAIL_PAGE")
#define WINLINK_SESSION_LOCK stub_lock()
#define MERCURY_KISS_PORT stub_kiss_port()
