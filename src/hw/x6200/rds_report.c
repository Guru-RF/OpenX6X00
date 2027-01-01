/*
 *  SPDX-License-Identifier: LGPL-2.1-or-later
 *
 *  X6200-Baseband, docs/host-protocol.md, RDS report layout 1.
 */
#include "../../rds_report.h"

static uint16_t le16(const uint8_t *p) {
    return p[0] | p[1] << 8;
}

static uint32_t le32(const uint8_t *p) {
    return le16(p) | (uint32_t)le16(p + 2) << 16;
}

/* Already UTC. The station's local offset at 0x4212 plays no part. */
static time_t minute_utc(const uint8_t *p) {
    int year = le16(p);
    if (year < 2026 || year > 2099 || p[2] < 1 || p[2] > 12 || p[4] > 23 || p[5] > 59)
        return 0;
    struct tm tm = {.tm_year = year - 1900, .tm_mon = p[2] - 1, .tm_mday = p[3], .tm_hour = p[4], .tm_min = p[5]};
    time_t utc = timegm(&tm);

    /* Reject dates timegm normalised, such as 29 February in a common year. */
    return utc > 0 && tm.tm_mday == p[3] ? utc : 0;
}

bool rds_report_read(int fd, rds_read_fn read_reg, rds_report_t *r) {
    uint8_t b[28] = {0};

    *r = (rds_report_t){0};
    /* rfg10 and older supply just one zero byte. Asking for more hangs the bus.
     * Probe every time, then take all variable fields in one snapshot. */
    if (!read_reg(fd, 0x4200, b, 1) || b[0] != 1 || !read_reg(fd, 0x4201, b + 1, sizeof(b) - 1))
        return false;

    r->pi       = le16(b + 2);
    r->groups   = le32(b + 4);
    r->age_ms   = le32(b + 8);
    r->received = b[19];
    if ((b[1] & 1) && r->received && r->groups >= r->received && r->age_ms < 86400000) {
        time_t utc = minute_utc(b + 12);
        /* The radio can have a 32-bit time_t. The projected time must fit too. */
        if (sizeof(time_t) > 4 || (int64_t)utc + r->age_ms / 1000 <= INT32_MAX)
            r->utc = utc;
    }
    if (b[1] & 2) {
        /* RDS is not UTF-8. Keep printable ASCII safe for LVGL. */
        for (int i = 0; i < 8; i++) {
            uint8_t c = b[20 + i];
            r->name[i] = c >= 32 && c <= 126 ? c : '?';
        }
        for (int i = 7; i >= 0 && r->name[i] == ' '; i--)
            r->name[i] = 0;
    }
    return true;
}
