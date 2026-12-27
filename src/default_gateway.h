/* SPDX-License-Identifier: LGPL-2.1-or-later */
#pragma once

#include <arpa/inet.h>
#include <limits.h>
#include <stdbool.h>
#include <stdio.h>

#ifndef ROUTE_FILE
#define ROUTE_FILE "/proc/net/route"
#endif

/* On a phone hotspot the default gateway is the phone. Prefer the lowest metric
 * when WiFi and Ethernet both have routes. /proc gives the address in network order. */
static inline bool default_gateway(struct in_addr *out) {
    FILE *f = fopen(ROUTE_FILE, "r");
    if (!f)
        return false;

    char line[256];
    unsigned best = UINT_MAX;
    while (fgets(line, sizeof(line), f)) {
        unsigned dst, gw, flags, metric, mask;

        if (sscanf(line, "%*s %x %x %x %*u %*u %u %x", &dst, &gw, &flags, &metric, &mask) == 5 &&
            !dst && !mask && gw && (flags & 3) == 3 && metric < best) {  /* UP, GATEWAY */
            best = metric;
            out->s_addr = gw;
        }
    }
    fclose(f);
    return best != UINT_MAX;
}
