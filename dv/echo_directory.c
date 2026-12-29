// SPDX-License-Identifier: GPL-3.0-or-later
// Foreground helper only. Resolve just the requested node after the first PTT.
// The directory password never appears in the GUI, argv, or a status message.
#include "echo_directory.h"
#include "../src/board.h"

#include <netdb.h>
#include <poll.h>
#include <string.h>
#include <sys/time.h>
#include <time.h>
#include <unistd.h>

static int directory_socket(const echo_directory_t *dir) {
    int fd = socket(AF_INET, SOCK_STREAM, 0);
    if (fd < 0) return -1;
    struct timeval limit = {.tv_sec = 5};
    if (setsockopt(fd, SOL_SOCKET, SO_SNDTIMEO, &limit, sizeof(limit)) ||
        setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &limit, sizeof(limit)) ||
        connect(fd, (const struct sockaddr *)&dir->server, sizeof(dir->server))) {
        close(fd);
        return -1;
    }
    return fd;
}

bool echo_login(const echo_directory_t *dir, const char *call, bool online) {
    int fd = directory_socket(dir);
    if (fd < 0) return false;
    char status[32] = "OFF-V3.40", request[160], reply[2];
    if (online) {
        time_t now = time(NULL);
        struct tm local;
        localtime_r(&now, &local);
        strftime(status, sizeof(status), "ONLINE3.38(%H:%M)", &local);
    }
    int n = snprintf(request, sizeof(request), "l%s\xac\xac%s\r%s\rOpenX6X00\r", call, dir->password, status);
    bool ok = n > 0 && n < (int)sizeof(request) && send(fd, request, n, MSG_NOSIGNAL) == n &&
              (!online || (recv(fd, reply, 2, MSG_WAITALL) == 2 && !memcmp(reply, "OK", 2)));
    close(fd);
    return ok;
}

const char *echo_sign_in(echo_directory_t *dir, const char *call) {
    dir->password[0] = 0;
    FILE *f = fopen(BOARD_DATA "/echolink/password", "r");
    if (f) {
        size_t n = fread(dir->password, 1, sizeof(dir->password), f);
        if (n == sizeof(dir->password) || ferror(f)) n = 0;
        fclose(f);
        dir->password[n] = 0;
        dir->password[strcspn(dir->password, "\r\n")] = 0;
    }
    if (!dir->password[0]) return "error Check /mnt/echolink/password";

    struct addrinfo hints = {.ai_family = AF_INET, .ai_socktype = SOCK_STREAM}, *servers;
    if (getaddrinfo("servers.echolink.org", "5200", &hints, &servers))
        return "error Cannot resolve EchoLink directory";
    dir->server = *(struct sockaddr_in *)servers->ai_addr;
    freeaddrinfo(servers);
    // The operator may have left while the directory address was resolving.
    struct pollfd gui = {.fd = STDIN_FILENO, .events = POLLIN};
    if (poll(&gui, 1, 0) != 0) return "error EchoLink cancelled";
    return echo_login(dir, call, true) ? NULL : "error EchoLink directory login failed";
}

bool echo_lookup(const echo_directory_t *dir, dv_peer_t *peer) {
    int fd = directory_socket(dir);
    if (fd < 0) return false;
    FILE *list = fdopen(fd, "r");
    if (!list) {
        close(fd);
        return false;
    }
    bool found = send(fd, "s", 1, MSG_NOSIGNAL) == 1 && echo_find_node(list, peer);
    fclose(list);
    return found;
}
