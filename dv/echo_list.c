// SPDX-License-Identifier: GPL-3.0-or-later
#include "echo_directory.h"
#include <arpa/inet.h>
#include <stdlib.h>
#include <string.h>

static bool line(FILE *list, char *out, int space) {
    if (!fgets(out, space, list) || !strchr(out, '\n')) return false;
    out[strcspn(out, "\r\n")] = 0;
    return true;
}

// The uncompressed station list has four lines per record. Keep the callsign
// with the IPv4 address so a different station cannot complete the handshake.
bool echo_find_node(FILE *list, dv_peer_t *peer) {
    char text[256], call[256];
    if (!line(list, text, sizeof(text)) || strncmp(text, "@@@", 3) ||
        !line(list, text, sizeof(text)) || !*text || strspn(text, "0123456789") != strlen(text)) return false;
    unsigned long count = strtoul(text, NULL, 10);
    if (count > 65536) return false;
    for (unsigned i = 0; count && i < 65536 && line(list, call, sizeof(call)); i++) {
        if (!strcmp(call, "+++") || !line(list, text, sizeof(text)) || !line(list, text, sizeof(text))) break;
        bool selected = !strcmp(text, peer->remote);
        if (!line(list, text, sizeof(text))) break;
        if (!strcmp(call, ".")) continue; // directory separators do not count as stations
        count--;
        if (!selected) continue;
        struct in_addr addr;
        if (!*call || strlen(call) >= sizeof(peer->echo_call) || *call == ' ' ||
            inet_pton(AF_INET, text, &addr) != 1 || !addr.s_addr || ntohl(addr.s_addr) >= 0xe0000000) return false;
        strcpy(peer->echo_call, call);
        strcpy(peer->host, text);
        return true;
    }
    return false;
}
