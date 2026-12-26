// SPDX-License-Identifier: LGPL-2.1-or-later
#include "remote_server.c"

/* Enter after the panel's control lease check. The real scheduler still delivers the command. */
bool fixture_command(const char *command, const char *arg) {
    return app_ft8_cmd(command, arg);
}

uint32_t fixture_last_id(void) {
    return ft8_ids;
}
