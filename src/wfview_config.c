/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "wfview.h"

#include <fcntl.h>
#include <stdio.h>
#include <string.h>
#include <sys/file.h>
#include <unistd.h>

static bool valid(const char *v, size_t min) {
    if (strlen(v) < min || strlen(v) > WF_MAX)
        return false;
    for (; *v; v++)
        if (*v < '!' || *v > '~')
            return false;
    return true;
}

wf_conf_t wfview_read(void) {
    wf_conf_t c = {0};
    FILE     *f = fopen(WF_CONF, "r");
    if (!f)
        return c;
    char line[64];
    while (fgets(line, sizeof(line), f)) {
        line[strcspn(line, "\r\n")] = 0;
        if (!strcmp(line, "enabled=0") || !strcmp(line, "enabled=1"))
            c.enabled = line[8] == '1';
        else if (!strncmp(line, "user=", 5) && (!line[5] || valid(line + 5, 1)))
            strcpy(c.user, line + 5);
        else if (!strncmp(line, "password=", 9) && (!line[9] || valid(line + 9, 8)))
            strcpy(c.password, line + 9);
        else {
            c.enabled = false;
            break;
        }
    }
    if (ferror(f) || !*c.user || !*c.password)
        c.enabled = false;
    fclose(f);
    return c;
}

/* Both writers lock before reading and replace the whole file. Readers see
 * either version, including on FAT where the timestamps are coarse. */
static const char *save(bool enabled, bool password, const char *value) {
    const char *err  = "Cannot save wfview settings";
    int         lock = open(WF_CONF ".lock", O_CREAT | O_RDWR | O_CLOEXEC, 0600);
    if (lock < 0)
        return err;
    if (flock(lock, LOCK_EX | LOCK_NB) == 0) {
        wf_conf_t c = wfview_read();
        if (value)
            strcpy(password ? c.password : c.user, value);
        else
            c.enabled = enabled;
        if (c.enabled && (!*c.user || !*c.password)) {
            err = "Set wfview user and password first";
        } else {
            int fd = open(WF_CONF ".tmp", O_WRONLY | O_TRUNC | O_CREAT | O_CLOEXEC | O_NOFOLLOW, 0600);
            if (fd >= 0) {
                int n = dprintf(fd, "enabled=%d\nuser=%s\npassword=%s\n", c.enabled, c.user, c.password);
                if (!close(fd) && n > 0 && !rename(WF_CONF ".tmp", WF_CONF))
                    err = NULL;
                else
                    unlink(WF_CONF ".tmp");
            }
        }
    }
    close(lock);
    return err;
}

const char *wfview_set_enabled(bool enabled) {
    return save(enabled, false, NULL);
}

const char *wfview_set_login(bool password, const char *value) {
    if (!valid(value, password ? 8 : 1))
        return password ? "Use 8-16 ASCII characters, no spaces" : "Use 1-16 ASCII characters, no spaces";
    return save(false, password, value);
}
