/* Scenarios for the remote server's commands (make-remote-harness.py): ./remote ptt */

static client_t *open_client(int i, uint8_t role, bool tx) {
    client_t *c = &clients[i];
    memset(c, 0, sizeof(*c));
    pthread_mutex_init(&c->lock, NULL);
    c->fd = 10 + i, c->up = true, c->panel = true, c->sess = 0, c->role = role, c->tx_ok = tx;
    said[i][0] = 0;
    return c;
}

static void say(client_t *c, const char *text) {
    char b[512];
    snprintf(b, sizeof(b), "%s", text);
    printf("%7.3f  page %d -> %s\n", (fake_ms - 1000000) / 1000.0, (int)(c - clients), text);
    handle_text(c, b);
}

/* Review of C02: the pong carries the ping's number, so the page tells which ping it answers when the radio dropped
 * one (its queue for the page full); a ping without one, from a page before this, gets the bare pong */
static int run_ping(void) {
    client_t *c = open_client(0, ROLE_VIEW, false);

    say(c, "ping");
    say(c, "ping 7");
    say(c, "ping 9007199254740991");
    for (char *t = said[0]; *t; t++)
        if (*t == '\n') *t = '|';
    printf("pongs: %s\n", said[0]);
    return 0;
}

/* What the page sent, as the radio received it; the server loop checks the lease every 100 ms */
static uint64_t tick;
static void at(client_t *c, uint64_t ms, const char *text) {
    for (; tick <= 1000000 + ms; tick += 100) { fake_ms = tick; ptt_lease(c, fake_ms); }
    fake_ms = 1000000 + ms;
    if (text) say(c, text);
}

/* Audit C02: a hold on a link that stops delivering for 13 s. The radio lets go after 3 s without renewal; the
 * renewals the page sent meanwhile arrive together when the link delivers again, the operator's thumb still on
 * the button. Then a press on purpose. */
static int run_ptt(void) {
    client_t *c = open_client(0, ROLE_OPERATE, true);
    int downs;

    tick = fake_ms;
    at(c, 0, "key PTT 1 1");
    at(c, 1000, "key PTT 1 1");
    at(c, 2000, "key PTT 1 1");
    at(c, 15000, NULL);
    puts("        -- the link delivers again: what the page sent before it saw the stall, then its release");
    downs = key_downs;
    at(c, 15000, "key PTT 1 1");
    at(c, 15000, "key PTT 1 1");
    at(c, 15000, "key PTT 1 1");
    at(c, 15000, "key PTT 0");
    printf("late renewals of the ended hold keyed the radio: %d\n", key_downs - downs);
    downs = key_downs;
    at(c, 17000, "key PTT 1 2");
    at(c, 18000, "key PTT 1 2");
    printf("a new press keyed the radio: %d, still keyed at its renewal: %d\n", key_downs - downs, keyed);
    at(c, 18500, "key PTT 0");

    puts("        -- a press refused (control at the radio), renewed after control came free");
    ctl_claim(CTL_LOCAL, 0, "", true);
    downs = key_downs;
    at(c, 20000, "key PTT 1 3");
    ctl_release(CTL_LOCAL, 0);
    at(c, 21000, "key PTT 1 3");
    printf("the refused press's renewal keyed the radio: %d\n", key_downs - downs);

    puts("        -- a page from before the numbers (open since an update)");
    downs = key_downs;
    at(c, 23000, "key PTT 1");
    printf("a page without numbers keyed the radio: %d, told to reload: %d\n", key_downs - downs, strstr(said[0], "reload the page") != NULL);

    puts("        -- a press while the base sends no data (#152), then one with the data back");
    base_silent = true;
    downs = key_downs;
    at(c, 25000, "key PTT 1 4");
    printf("no data from the base: keyed the radio: %d, told why: %d\n", key_downs - downs,
           strstr(said[0], "err ptt: no data from the base") != NULL);
    base_silent = false;
    downs = key_downs;
    at(c, 26000, "key PTT 1 5");
    printf("the data back, a new press keyed the radio: %d\n", key_downs - downs);
    at(c, 26500, "key PTT 0");
    return 0;
}

/* Audit C03: two tabs of one paired browser share its session. Pages before the fix counted their QSOs from 1
 * in each tab; the fixed page picks 53 random bits. The GUI writes what it is given (gui_run) */
static int run_log(void) {
    client_t *a = open_client(0, ROLE_OPERATE, true), *b = open_client(1, ROLE_OPERATE, true);

    memset(sessions[0].hash, 7, sizeof(sessions[0].hash));
    snprintf(sessions[0].name, sizeof(sessions[0].name), "Shack PC");
    nsessions = 1;
    puts("        -- two tabs, each its QSO number 1, two different contacts");
    say(a, "logq 1 ON4AAA|59|59|Anna");
    gui_run(); log_flush();
    size_t before = strlen(said[1]);       /* tab B heard tab A's receipt: the session's */
    say(b, "logq 1 DL2BBB|57|55|Bernd");
    gui_run(); log_flush();
    say(b, "logq? 1 DL2BBB|57|55|Bernd");
    printf("one number, two contacts: writes=%d, the second told ok=%d, told conflict=%d\n", writes,
           strstr(said[1] + before, "logged 1 ok") != NULL, strstr(said[1] + before, "logged 1 conflict") != NULL);
    puts("        -- the fixed page's numbers: one each, a lost receipt sent again");
    say(a, "logq 6061235617123456 OK1CCC|59|59|Cyril");
    say(b, "logq 3101998844556677 SP3DDD|59|59|Dorota");
    gui_run(); log_flush();
    say(a, "logq 6061235617123456 OK1CCC|59|59|Cyril");
    gui_run(); log_flush();
    say(b, "logq? 3101998844556677 SP3DDD|59|59|Dorota");
    printf("two tabs, two more contacts: writes=%d, 53-bit numbers answered whole=%d\n", writes,
           strstr(said[1], "logged 3101998844556677 ok") != NULL && strstr(said[0], "logged 6061235617123456 ok") != NULL);
    return 0;
}

/* Audit C13: a "set" the radio refuses is answered in words and the whole state goes out to that page again
 * ("state_due", which the panel thread sends changed or not), so a page that showed what it asked for shows the
 * radio's; one the GUI thread would have dropped without a word (a lock, a frequency out of range, a full queue)
 * is refused the same way */
static void set_case(client_t *c, const char *what, const char *cmd) {
    said[c - clients][0] = 0;
    atomic_store(&c->state_due, false);
    say(c, cmd);
    int queued = njobs;
    njobs = 0;
    printf("%s queued=%d err=%d state again=%d\n", what, queued, !strncmp(said[c - clients], "err", 3),
           atomic_load(&c->state_due));
}

static int run_set(void) {
    client_t *viewer = open_client(0, ROLE_VIEW, false), *op = open_client(1, ROLE_OPERATE, true);

    viewer->sess = -1;
    snprintf(sessions[0].name, sizeof(sessions[0].name), "Kitchen phone");
    nsessions = 1;
    set_case(viewer, "view only:", "set freq 14075000");
    ctl_claim(CTL_LOCAL, 0, "", true);
    set_case(op, "control at the radio:", "set freq 14075000");
    ctl_claim(CTL_BROWSER, 1, "Kitchen phone", true);
    freq_locked = true;
    set_case(op, "frequency locked:", "set freq 14075000");
    freq_locked = false;
    set_case(op, "out of range:", "set freq 99000000");
    set_case(op, "a mode this radio has not:", "set mode 9");
    queue_full = true;
    set_case(op, "GUI queue full:", "set vol 20");
    queue_full = false;
    /* not "busy...": a page takes that for its PTT's refusal and stops renewing a press that may have keyed */
    printf("the queue-full refusal: %s", said[1]);
    set_case(op, "no such setting:", "set bogus 1");
    set_case(op, "accepted:", "set freq 14075000");
    return 0;
}

/* Issue #58: the pairing code had no limit. A burned code (three wrong tries) made room for the next at once:
 * three guesses a round, a round a second, the code found within the hour, and the first browser paired is the
 * admin. A browser now gets a new code at most every 30 s, and after each burned code the wait doubles, up to an
 * hour; a code asked on the radio itself (Settings, Pair code) comes at once and starts the waits over */
static void wrong_code(client_t *c) {
    char cmd[64];
    snprintf(cmd, sizeof(cmd), "pair %06d Eve", (atoi(pair_code) + 1) % 1000000);
    say(c, cmd);
}

static int run_pair(void) {
    client_t *a = open_client(0, ROLE_VIEW, false);
    char      waits[128] = "", code[8];
    int       k = 0;

    a->sess = -1;
    say(a, "pair?");
    snprintf(code, sizeof(code), "%s", pair_code);
    fake_ms += 10000;
    say(a, "pair?");                                  /* the code still good: shown again, the same one */
    printf("a code: shown=%d, the same code asked again 10 s later=%d\n", codes_shown, !strcmp(code, pair_code));
    for (int round = 0; round < 8; round++) {
        uint64_t burned;
        say(a, "pair?");
        if (!pair_code[0]) {
            printf("no code for round %d: %s", round, said[0]);
            return 1;
        }
        wrong_code(a); wrong_code(a); wrong_code(a);
        gui_run();
        burned = fake_ms;
        said[0][0] = 0;
        say(a, "pair?");                              /* at once: paused */
        if (round == 0)
            printf("asked at once after a burned code: %s", said[0]);
        while (1) {                                   /* how long until a browser has a code again: asked every second */
            char ask[] = "pair?";
            fake_ms += 1000;
            said[0][0] = 0;
            quiet = 1;
            handle_text(a, ask);
            quiet = 0;
            if (!strncmp(said[0], "pairing code shown", 18))
                break;
        }
        k += snprintf(waits + k, sizeof(waits) - k, " %llu", (unsigned long long)((fake_ms - burned) / 1000));
    }
    printf("burned codes, then the wait for a new one in s:%s\n", waits);
    printf("the radio's screen said: %s\n", shown);
    wrong_code(a); wrong_code(a); wrong_code(a);     /* the 9th code burned: paused an hour */
    gui_run();
    said[0][0] = 0;
    say(a, "pair?");
    printf("a browser after the 9th: %s", said[0]);
    char at_radio[8];
    int  at_once = pair_show(at_radio, sizeof(at_radio), true) == 0 && at_radio[0];   /* Settings, Pair code */
    wrong_code(a); wrong_code(a); wrong_code(a);
    gui_run();
    fake_ms += 59000;
    said[0][0] = 0;
    say(a, "pair?");
    int one_min = !strncmp(said[0], "err pairing paused: a new code in", 33) && strstr(said[0], " s,") != NULL;
    printf("asked at the radio: a code at once=%d, burned again: paused 1 min, not an hour=%d\n", at_once, one_min);
    fake_ms += 2000;
    say(a, "pair?");
    char cmd[64];
    snprintf(cmd, sizeof(cmd), "pair %s Kitchen phone", pair_code);
    int before = nsessions;
    say(a, cmd);
    int paired = nsessions == before + 1;
    say(a, "pair 123456 Eve");                        /* no code shown: refused, nothing counted */
    printf("the right code: paired=%d; a guess with no code shown counted=%d\n", paired, pair_tries != 0);
    return 0;
}

/* Issue #58: the tokens of the paired browsers were kept as they are in REMOTE_SESSIONS (/mnt), which the web
 * configurator's Files page hands out: a token copied from there was that browser's access, from the internet too
 * with Tailscale Funnel. The radio keeps their SHA-256 now. A file from before is read, its tokens hashed, and
 * written anew: the browsers paired before stay paired */
static void file_text(char *buf, size_t n) {
    FILE  *f = fopen(sessions_path, "r");
    size_t k = f ? fread(buf, 1, n - 1, f) : 0;
    buf[k] = 0;
    if (f) fclose(f);
}

static int run_tokens(void) {
    const char *t1 = "0123456789abcdef0123456789abcdef", *t2 = "fedcba9876543210fedcba9876543210";
    char        text[2048], cmd[128];
    client_t   *c = open_client(0, ROLE_VIEW, false);
    FILE       *f = fopen(sessions_path, "w");

    if (!f) return 2;
    fprintf(f, "%s\tShack PC\t2\t1\t1761000000\t1761500000\t192.168.1.20\n", t1);
    fprintf(f, "%s\tKitchen phone\t1\t1\t1761100000\t1761600000\t192.168.1.31\n", t2);
    fprintf(f, "zz23456789abcdef0123456789abcdef0123456789abcdef0123456789abcdef\tbroken\t1\t1\t0\t0\t-\n");
    fclose(f);
    sess_load();
    file_text(text, sizeof(text));
    printf("a file from before: %d sessions loaded, the tokens in the file now=%d\n", nsessions,
           strstr(text, t1) != NULL || strstr(text, t2) != NULL);
    printf("the file now:\n%s", text);
    c->sess = -1;
    snprintf(cmd, sizeof(cmd), "auth %s", t2);
    say(c, cmd);
    printf("the phone paired before the update: %s", strstr(said[0], "role operate 1 Kitchen phone") ? "operates" : said[0]);
    printf("\n");
    snprintf(cmd, sizeof(cmd), "auth %.31sf", t2);
    said[0][0] = 0;
    say(c, cmd);
    printf("its token with the last digit changed: %s", said[0]);
    nsessions = 0;
    sess_load();                                      /* read back as now written */
    c->sess = -1;
    snprintf(cmd, sizeof(cmd), "auth %s", t1);
    said[0][0] = 0;
    say(c, cmd);
    printf("read again: %d sessions, the PC paired before: %s\n", nsessions,
           strstr(said[0], "role admin 1 Shack PC") ? "admin" : said[0]);
    c->sess = -1;
    c->role = ROLE_VIEW;
    pair_code[0] = 0;
    pair_next_ms = 0;
    say(c, "pair?");
    snprintf(cmd, sizeof(cmd), "pair %s Laptop", pair_code);
    said[0][0] = 0;
    say(c, cmd);
    char token[TOKEN_LEN + 1] = "";
    sscanf(said[0], "paired %32s", token);
    file_text(text, sizeof(text));
    uint8_t h[32];
    char    hex[65];
    ws_sha256((const uint8_t *)token, strlen(token), h);
    for (int k = 0; k < 32; k++) snprintf(hex + k * 2, 3, "%02x", h[k]);
    printf("a new pairing: token handed out=%d, in the file=%d, its hash in the file=%d\n", (int)strlen(token) == TOKEN_LEN,
           token[0] && strstr(text, token) != NULL, strstr(text, hex) != NULL);
    return 0;
}

/* Issue #58: a browser at work over Tailscale Funnel (its token was good) may not pair from there: the code is
 * neither shown nor burned. A wrong token after a good one closes it and counts towards Funnel's pause, where a
 * LAN client only falls back to watching */
static int run_funnel(void) {
    client_t *f = open_client(0, ROLE_OPERATE, true), *l = open_client(1, ROLE_VIEW, false);
    char      cmd[64];

    f->funnel = true;
    l->sess   = -1;
    pair_code[0] = 0;
    pair_next_ms = 0;
    int shown_before = codes_shown;
    say(f, "pair?");
    snprintf(cmd, sizeof(cmd), "pair %06d Eve", 123456);
    say(f, cmd);
    printf("over Funnel: pair? and pair refused=%d, a code shown=%d, tries counted=%d\n",
           strstr(said[0], "err pairing refused over the internet") != NULL, codes_shown - shown_before, pair_tries);
    say(f, "auth 0123456789abcdef0123456789abcdee");
    int f_closed = f->fd < 0, counted = funnel_refused;
    say(l, "auth 0123456789abcdef0123456789abcdee");
    printf("over Funnel, a wrong key: closed=%d, counted=%d; on the LAN: closed=%d, watching=%d\n", f_closed, counted,
           l->fd < 0, l->role == ROLE_VIEW && l->fd >= 0);
    return 0;
}

/* Issue #58, "Use away from home": a paired browser at home asks for its own key for away; the radio makes a
 * session "NAME (away)" with its role and TX and answers with the token (to that browser alone). Asked again, the
 * one before is revoked: one away key per browser. Not from the internet, not unpaired, not from an away key. The
 * one before is that browser's, also when another's name begins with the same 24 characters (the away session's
 * name is cut to fit); one from a file before the home column, or whose browser paired again, by its name */
static int run_away(void) {
    client_t *a = open_client(0, ROLE_ADMIN, true), *b = open_client(1, ROLE_OPERATE, true);
    char      first[TOKEN_LEN + 1] = "", second[TOKEN_LEN + 1] = "", cmd[64];

    nsessions = 0;
    a->sess = sess_new("Shack PC", "192.168.1.20", first);          /* the first: admin */
    b->sess = sess_new("Kitchen phone", "192.168.1.31", first);
    a->role = sessions[a->sess].role;
    b->role = sessions[b->sess].role;
    said[1][0] = 0;
    say(b, "away");
    sscanf(said[1], "away %32s", first);
    int i = sess_find(first);
    printf("away: answered with a key=%d, its session \"%s\" %s tx=%d\n", (int)strlen(first) == TOKEN_LEN,
           i >= 0 ? sessions[i].name : "?", i >= 0 ? role_name(sessions[i].role) : "?", i >= 0 && sessions[i].tx);
    int before = nsessions;
    said[1][0] = 0;
    say(b, "away");
    sscanf(said[1], "away %32s", second);
    printf("away again: a new key=%d, the one before gone=%d, sessions %d -> %d\n", strcmp(first, second) != 0 &&
           sess_find(second) >= 0, sess_find(first) < 0, before, nsessions);
    said[0][0] = 0;
    say(a, "away");
    sscanf(said[0], "away %32s", cmd);
    i = sess_find(cmd);
    printf("the admin's away key: %s\n", i >= 0 ? role_name(sessions[i].role) : said[0]);
    client_t *f = open_client(2, ROLE_OPERATE, true);
    f->funnel = true;
    f->sess = sess_find(second);
    say(f, "away");
    printf("from the internet: %s", said[2]);
    client_t *v = open_client(3, ROLE_VIEW, false);
    v->sess = -1;
    say(v, "away");
    printf("unpaired: %s", said[3]);
    v->sess = sess_find(second);
    v->role = ROLE_OPERATE;
    said[3][0] = 0;
    say(v, "away");
    printf("with its away key at home: %s", said[3]);

    char      kp[TOKEN_LEN + 1] = "", kq[TOKEN_LEN + 1] = "", t[TOKEN_LEN + 1] = "", text[2048], line[160];
    client_t *p = open_client(0, ROLE_OPERATE, true), *q = open_client(1, ROLE_OPERATE, true);
    p->sess = sess_new("Club station field laptop A", "192.168.1.40", t);
    q->sess = sess_new("Club station field laptop B", "192.168.1.41", t);
    say(p, "away");
    sscanf(said[0], "away %32s", kp);
    say(q, "away");
    sscanf(said[1], "away %32s", kq);
    printf("two browsers named alike for 24 characters: \"%s\", both away keys good=%d\n", sessions[sess_find(kq)].name,
           sess_find(kp) >= 0 && sess_find(kq) >= 0);
    said[0][0] = 0;
    say(p, "away");
    sscanf(said[0], "away %32s", t);
    printf("the first one asks again: its own replaced=%d, the other's kept=%d\n", sess_find(kp) < 0 && sess_find(t) >= 0,
           sess_find(kq) >= 0);

    const char *home = "0123456789abcdef0123456789abcdef", *old = "fedcba9876543210fedcba9876543210";
    char        hh[65], ho[65];
    uint8_t     h[32];
    token_hash(home, h);
    for (int k = 0; k < 32; k++) snprintf(hh + k * 2, 3, "%02x", h[k]);
    token_hash(old, h);
    for (int k = 0; k < 32; k++) snprintf(ho + k * 2, 3, "%02x", h[k]);
    FILE *fl = fopen(sessions_path, "w");
    if (!fl) return 2;
    fprintf(fl, "%s\tKitchen phone\t1\t1\t1761100000\t1761600000\t192.168.1.31\t0\n", hh);
    fprintf(fl, "%s\tKitchen phone (away)\t1\t1\t1761200000\t1761700000\t203.0.113.7\t1\n", ho);
    fclose(fl);
    sess_load();
    client_t *k = open_client(0, ROLE_OPERATE, true);
    k->sess = sess_find(home);
    said[0][0] = 0;
    say(k, "away");
    sscanf(said[0], "away %32s", t);
    file_text(text, sizeof(text));
    int legacy_gone = sess_find(old) < 0 && !strstr(text, "203.0.113.7");
    snprintf(line, sizeof(line), "\tKitchen phone (away)\t1\t1\t");
    char *row = strstr(text, line), *end = row ? strchr(row, '\n') : NULL;
    printf("a file from before the home column: %d sessions, its away key replaced=%d, the new one knows its "
           "browser=%d\n", nsessions, legacy_gone && sess_find(t) >= 0,
           end && end - row > 64 && !strncmp(end - 64, hh, 64));
    say(k, "unpair");
    client_t *k2 = open_client(0, ROLE_OPERATE, true);
    char      t2[TOKEN_LEN + 1] = "", t3[TOKEN_LEN + 1] = "";
    k2->sess = sess_new("Kitchen phone", "192.168.1.31", t2);
    said[0][0] = 0;
    say(k2, "away");
    sscanf(said[0], "away %32s", t3);
    printf("revoked at home and paired again: its away key from before replaced=%d, sessions %d\n",
           sess_find(t) < 0 && sess_find(t3) >= 0, nsessions);
    return 0;
}

/* SHA-256 against the standard's examples and lengths at the padding's edges (55, 56, 64 bytes) */
static int run_sha(void) {
    static char mil[1000001];
    const char *in[] = {"", "abc", "abcdbcdecdefdefgefghfghighijhijkijkljklmklmnlmnomnopnopq",
                        "0123456789abcdef0123456789abcdef0123456789abcdef0123456", /* 55 */
                        "0123456789abcdef0123456789abcdef0123456789abcdef01234567", /* 56 */
                        "0123456789abcdef0123456789abcdef0123456789abcdef0123456789abcdef", /* 64 */
                        mil};
    memset(mil, 'a', 1000000);
    for (size_t i = 0; i < sizeof(in) / sizeof(in[0]); i++) {
        uint8_t h[32];
        ws_sha256((const uint8_t *)in[i], strlen(in[i]), h);
        printf("sha256(%zu bytes) = ", strlen(in[i]));
        for (int k = 0; k < 32; k++) printf("%02x", h[k]);
        printf("\n");
    }
    printf("same=%d, differs in the last byte=%d\n", ws_same("abcd", "abcd", 4), ws_same("abcd", "abce", 4));
    return 0;
}

/* Issue #85: TUNE for an external tuner from the Panel is a lease, as a held PTT is. While the tune is on the page
 * renews it every second; the radio stops it three seconds after the last renewal (a link that stops delivering),
 * a renewal of a tune that ended starts nothing, and a new press comes with a new number. A viewer, a session
 * without TX, control elsewhere and a radio that would not tune are refused with an err; one the radio refuses on
 * the GUI thread tells the page too; "tune 0" stops the tune, one started at the radio too */
static void at_t(client_t *c, uint64_t ms, const char *text) {
    for (; tick <= 1000000 + ms; tick += 100) { fake_ms = tick; tune_lease(c, fake_ms); }
    fake_ms = 1000000 + ms;
    if (text) { say(c, text); gui_run(); }
}

static int run_tune(void) {
    client_t *c = open_client(0, ROLE_OPERATE, true);
    int       starts;

    snprintf(sessions[0].name, sizeof(sessions[0].name), "Shack PC");
    nsessions = 1;
    tick = fake_ms;
    at_t(c, 0, "tune 1 1");
    at_t(c, 1000, "tune 1 1");
    at_t(c, 2000, "tune 1 1");
    puts("        -- the link stops delivering");
    at_t(c, 9000, NULL);
    printf("the stalled page's tune stopped by the radio: %d, the page told: %d, as the page gone: %d\n",
           tune_who < 0 && tune_stops == 1, strstr(said[0], "err tune stopped: no renewal from the page") != NULL,
           tune_gone == 1);
    puts("        -- the link delivers again: the renewals the page sent before it saw the stall");
    starts = tune_starts;
    at_t(c, 9000, "tune 1 1");
    at_t(c, 9000, "tune 1 1");
    printf("late renewals of the ended tune started one: %d\n", tune_starts - starts);
    starts = tune_starts;
    at_t(c, 10000, "tune 1 2");
    at_t(c, 11000, "tune 1 2");
    at_t(c, 12000, "tune 1 2");
    printf("a new press started one: %d, still on after its renewals: %d\n", tune_starts - starts, tune_who == TUNE_BY_PANEL);
    tune_gone = -1;
    at_t(c, 12500, "tune 0");
    printf("tune 0 stopped it: %d, as asked, not as the page gone: %d\n", tune_who < 0, tune_gone == 0);

    puts("        -- refused");
    ctl_release(CTL_BROWSER, 0);
    client_t *v = open_client(1, ROLE_VIEW, false), *n = open_client(2, ROLE_OPERATE, false);
    v->sess = -1;
    starts = tune_starts;
    say(v, "tune 1 1");
    say(n, "tune 1 1");
    gui_run();
    ctl_claim(CTL_LOCAL, 0, "", true);
    say(c, "tune 1 3");
    gui_run();
    ctl_release(CTL_LOCAL, 0);
    tune_no = "on the air";
    say(c, "tune 1 4");
    int queued = njobs;
    gui_run();
    tune_no = NULL;
    printf("a viewer: %s; no TX: %s; control at the radio: %d; the radio on the air: %d, queued=%d; tunes started=%d\n",
           strstr(said[1], "err view only") ? "err view only" : "?",
           strstr(said[2], "err this session may not transmit") ? "err this session may not transmit" : "?",
           strstr(said[0], "err controlled by the radio's operator") != NULL,
           strstr(said[0], "err tune: on the air") != NULL, queued, tune_starts - starts);
    puts("        -- the radio refuses it on the GUI thread, after the page's look");
    say(c, "tune 1 5");
    tune_no = "no TX on 7.300 MHz";
    gui_run();
    tune_no = NULL;
    printf("the page told: %d\n", strstr(said[0], "err tune: no TX on 7.300 MHz") != NULL);
    puts("        -- let go before the GUI thread got to it");
    starts = tune_starts;
    say(c, "tune 1 6");
    say(c, "tune 0");
    gui_run();
    printf("a tune started after the page let go: %d\n", tune_starts - starts);
    puts("        -- one started at the radio: the page's lease does not end it, a viewer's tune 0 neither, its own does");
    tune_who = TUNE_BY_RADIO;
    c->tune_on = false;
    at_t(c, 30000, NULL);
    int kept = tune_who == TUNE_BY_RADIO;
    say(v, "tune 0");
    int kept_viewer = tune_who == TUNE_BY_RADIO;
    say(c, "tune 0");
    printf("the radio's tune kept by the leases: %d, by a viewer's tune 0: %d, stopped by the page's tune 0: %d\n", kept,
           kept_viewer, tune_who < 0);
    return 0;
}

/* Issue #46: a browser as it is paired, its session's key its own (sess_key) */
static void paired(int i, const char *name) {
    memset(sessions[i].hash, 7 + i, sizeof(sessions[i].hash));
    snprintf(sessions[i].name, sizeof(sessions[i].name), "%s", name);
    nsessions = i + 1;
}

static bool told(int page, const char *all) { return !strcmp(said[page], all); }
static void forget(void) { for (int i = 0; i < MAX_CLIENTS; i++) said[i][0] = 0; }
static int  times(int page, const char *what) {
    int n = 0;
    for (const char *p = said[page]; (p = strstr(p, what)); p++) n++;
    return n;
}

/* Issue #46: a page goes (closed, its link gone) with its commands still in the GUI thread's queue. The start of its
 * TUNE starts nothing, nor for the page that takes its place on the radio before it runs. A tune on the air stops, as
 * the page gone, its PTT is let go, once, and control is free. Its QSO is written all the same, once: the browser's
 * other tab hears of it, and the page opened again neither writes it twice nor is left without its answer */
static int run_close(void) {
    client_t  *a = open_client(0, ROLE_OPERATE, true), *b = open_client(1, ROLE_OPERATE, true);
    ctl_info_t o;

    paired(0, "Shack PC");
    say(a, "tune 1 1");
    int queued = njobs;
    client_close(a);
    gui_run();
    printf("its TUNE queued as the page goes: queued=%d, started=%d\n", queued, tune_starts);
    a = open_client(0, ROLE_OPERATE, true);
    say(a, "tune 1 1");
    client_close(a);
    a = open_client(0, ROLE_OPERATE, true);
    gui_run();
    printf("another page in its place before the GUI thread got to it: started=%d\n", tune_starts);
    say(a, "tune 1 1");
    gui_run();
    int on = tune_who == TUNE_BY_PANEL;
    client_close(a);
    ctl_get(&o);
    printf("a tune on the air: on=%d, stopped=%d, as the page gone=%d, control free=%d\n", on, tune_who < 0, tune_gone == 1,
           o.kind == CTL_NONE);

    a = open_client(0, ROLE_OPERATE, true);
    say(a, "key PTT 1 1");
    on = keyed;
    client_close(a);
    int off = !keyed;
    ptt_lease(a, fake_ms + 10000);
    ctl_get(&o);
    printf("its PTT held: keyed=%d, let go at once=%d, times=%d, control free=%d\n", on, off, key_ups, o.kind == CTL_NONE);

    a = open_client(0, ROLE_OPERATE, true);
    forget();
    say(a, "logq 11 ON4AAA|59|59|Anna");
    client_close(a);
    say(b, "logq? 11 ON4AAA|59|59|Anna");
    int pending = told(1, "logged 11 pending\n");
    gui_run(); log_flush();
    printf("its QSO queued: the other tab told pending=%d, then ok=%d, the page gone told nothing=%d, writes=%d\n", pending,
           told(1, "logged 11 pending\nlogged 11 ok\n"), told(0, ""), writes);
    a = open_client(0, ROLE_OPERATE, true);
    say(a, "logq? 11 ON4AAA|59|59|Anna");
    say(a, "logq 11 ON4AAA|59|59|Anna");
    gui_run(); log_flush();
    printf("the page opened again, it asks and sends it again: ok=%d, writes=%d\n", told(0, "logged 11 ok\nlogged 11 ok\n"),
           writes);
    return 0;
}

/* Issue #46: two browsers with two tabs each, the radio's four places taken. A receipt goes to the tabs of the browser
 * that sent the QSO, not to the other's, though both number theirs 1. Control, the PTT and the TUNE lease are a tab's
 * own: neither the browser's other tab nor another browser changes a thing, keys, lets go or stops, nor by closing */
static int run_tabs(void) {
    client_t *a = open_client(0, ROLE_OPERATE, true), *a2 = open_client(1, ROLE_OPERATE, true);
    client_t *b = open_client(2, ROLE_OPERATE, true), *b2 = open_client(3, ROLE_OPERATE, true);

    paired(0, "Shack PC");
    paired(1, "Kitchen phone");
    b->sess = b2->sess = 1;
    say(a, "logq 1 ON4AAA|59|59|Anna");
    say(b, "logq 1 |57|55|no call sign");
    gui_run(); log_flush();
    printf("each browser's QSO 1, one written, one refused: Shack PC's tabs told ok=%d %d, Kitchen phone's told no=%d %d, "
           "writes=%d\n", told(0, "logged 1 ok\n"), told(1, "logged 1 ok\n"), told(2, "logged 1 no\n"),
           told(3, "logged 1 no\n"), writes);

    puts("        -- Shack PC transmits from its first tab");
    say(a, "key PTT 1 1");
    forget();
    say(a2, "set vol 20");
    say(a2, "key PTT 1 1");
    say(a2, "tune 1 1");
    say(b, "key PTT 1 1");
    const char *why = "err controlled by Shack PC: take control first\n";
    printf("its other tab refused=%d of 3, the other browser=%d of 1: key downs=%d, queued=%d\n", times(1, why), times(2, why),
           key_downs, njobs);
    forget();
    say(a2, "key PTT 0");
    say(b, "key PTT 0");
    say(b, "control take");
    client_close(a2);
    client_close(b2);
    printf("the others let go, take control and close: still keyed=%d, in control=%d, told busy=%d\n", keyed,
           ctl_holds(CTL_BROWSER, 0), times(2, "err busy: the radio is transmitting, control stays where it is\n"));
    say(a, "key PTT 0");
    say(a, "tune 1 1");
    gui_run();
    a2 = open_client(1, ROLE_OPERATE, true);
    say(a2, "tune 0");
    say(b, "tune 0");
    client_close(a2);
    printf("a TUNE of its own, the others' tune 0 and a close: still on=%d\n", tune_who == TUNE_BY_PANEL);
    say(a, "tune 0");
    say(a, "control release");
    say(b, "key PTT 1 2");
    client_close(a);
    printf("control released, the other browser transmits, Shack PC closes: keyed=%d, in control=%d\n", keyed,
           ctl_holds(CTL_BROWSER, 2));
    return 0;
}

/* Issue #46: letters beyond ASCII in a QSO from the browser reach the log as sent, byte for byte. The number is bound
 * to those bytes: sent again it is not written twice, and a text with one such letter different is another QSO, a
 * conflict under this number and written under the next */
static int run_unicode(void) {
    const char *one = "DL1ABC|59|59|J\xc3\xbcrgen|\xc5\x81\xc3\xb3" "d\xc5\xba|JO91|\xc3\x96sterreich|73 \xe2\x9c\x93";
    const char *two = "DL1ABC|59|59|J\xc3\xbbrgen|\xc5\x81\xc3\xb3" "d\xc5\xba|JO91|\xc3\x96sterreich|73 \xe2\x9c\x93";
    client_t   *c = open_client(0, ROLE_OPERATE, true);
    char        cmd[256];

    paired(0, "Shack PC");
    snprintf(cmd, sizeof(cmd), "logq 21 %s", one);
    say(c, cmd);
    gui_run(); log_flush();
    int same = !strcmp(written, one);
    say(c, cmd);
    gui_run(); log_flush();
    snprintf(cmd, sizeof(cmd), "logq? 21 %s", one);
    say(c, cmd);
    printf("as sent=%d, sent again and asked about: ok=%d, writes=%d\n", same,
           told(0, "logged 21 ok\nlogged 21 ok\nlogged 21 ok\n"), writes);
    forget();
    snprintf(cmd, sizeof(cmd), "logq 21 %s", two);
    say(c, cmd);
    gui_run(); log_flush();
    printf("one letter different, the same number: conflict=%d, writes=%d\n", told(0, "logged 21 conflict\n"), writes);
    snprintf(cmd, sizeof(cmd), "logq 22 %s", two);
    say(c, cmd);
    gui_run(); log_flush();
    printf("under a number of its own: as sent=%d, writes=%d\n", !strcmp(written, two), writes);
    return 0;
}

/* Issue #46: a command the radio refuses changes nothing, and the page is told: from a browser that only watches, with
 * control elsewhere, with no room in the GUI thread's queue, or one that does not exist. A QSO refused for want of room
 * stays refused under its number, sent again or not: the operator's next try has a number of its own */
static int refused(client_t *c, const char *cmd, const char *why) {
    int n = (int)(c - clients), downs = key_downs, starts = tune_starts, before = writes;

    said[n][0] = 0;
    say(c, cmd);
    int queued = njobs;
    gui_run(); log_flush();
    int ok = !strncmp(said[n], why, strlen(why)) && !queued && !c->nheld && key_downs == downs && tune_starts == starts &&
             writes == before;
    if (!ok) printf("NOT REFUSED: %s: queued=%d, told: %s\n", cmd, queued, said[n]);
    return ok;
}

static int run_refused(void) {
    static const char *const air[] = {"set freq 14075000", "key PTT 1 1", "key F1 1", "knob main 1", "tune 1 1", "ft8 cq",
                                      "wefax start", "js8 cq", "js8 send CQ CQ"};
    static const char *const own[] = {"log ON4AAA|59|59|Anna", "logq 31 ON4AAA|59|59|Anna", "control take", "field ref US-1234",
                                      "conditions refresh", "pos 50.9 4.2"};
    static const char *const admin[] = {"sessions", "revoke 0", "revoke tci 192.0.2.20"};
    client_t *v = open_client(0, ROLE_VIEW, false), *c = open_client(1, ROLE_OPERATE, true);
    int       n = 0, all = 0;

    v->sess = -1;
    paired(0, "Shack PC");
    for (size_t i = 0; i < sizeof(air) / sizeof(air[0]); i++, all++) n += refused(v, air[i], "err view only: pair");
    for (size_t i = 0; i < sizeof(own) / sizeof(own[0]); i++, all++) n += refused(v, own[i], "err view only: pair");
    for (size_t i = 0; i < sizeof(admin) / sizeof(admin[0]); i++, all++) n += refused(c, admin[i], "err admin only");
    printf("a browser that only watches, an operator's admin commands: refused %d of %d\n", n, all);

    ctl_claim(CTL_LOCAL, 0, "", true);
    n = all = 0;
    for (size_t i = 0; i < sizeof(air) / sizeof(air[0]); i++, all++) {
        c->ptt_hold = c->tune_hold = 0;
        n += refused(c, air[i], "err controlled by the radio's operator: take control first");
    }
    ctl_release(CTL_LOCAL, 0);
    printf("control at the radio: refused %d of %d\n", n, all);
    printf("no such command: refused %d of 3\n", refused(c, "bogus 1", "err unknown command bogus") +
           refused(c, "key BOGUS 1", "err unknown key BOGUS") + refused(c, "logq ON4AAA|59|59|Anna", "err logq ID TEXT"));

    puts("        -- no room in the GUI thread's queue");
    queue_full = true;
    n = refused(c, "logq 32 ON4AAA|59|59|Anna", "logged 32 no") + refused(c, "log ON4AAA|59|59|Anna", "logged no") +
        refused(c, "tune 1 5", "err tune: the radio is busy, try again");
    queue_full = false;
    int again = refused(c, "logq 32 ON4AAA|59|59|Anna", "logged 32 no");
    say(c, "tune 1 5");
    gui_run();
    printf("refused %d of 3; with room again, the same QSO refused=%d, the tune's renewal starts=%d\n", n, again, tune_starts);
    forget();
    say(c, "logq 33 ON4AAA|59|59|Anna");
    say(c, "tune 1 6");
    gui_run(); log_flush();
    printf("a new try of each: logged=%d, writes=%d, tune starts=%d\n", told(1, "logged 33 ok\n"), writes, tune_starts);
    return 0;
}

/* Issue #46, not fixed yet: "Choose on the radio" of the Field Operations page is told "field sent" whether the GUI
 * thread's queue took it or not */
static int run_busy(void) {
    client_t *c = open_client(0, ROLE_OPERATE, true);

    paired(0, "Shack PC");
    queue_full = true;
    say(c, "field ref US-1234");
    queue_full = false;
    gui_run();
    bool lost = !field_refs && !strncmp(said[0], "field sent", 10);
    printf("a reference with no room for it: %s\n", lost ? "told as sent, and lost" : "the page is told");
    return lost;
}

int main(int argc, char **argv) {
    setvbuf(stdout, NULL, _IOLBF, 0);
    ctl_init();
    snprintf(sessions_path, sizeof(sessions_path), "%s/remote_sessions.conf", getenv("AUDIT_TMP") ? getenv("AUDIT_TMP") : "/tmp");
    if (argc >= 2 && !strcmp(argv[1], "tokens")) return run_tokens();
    if (argc >= 2 && !strcmp(argv[1], "sha")) return run_sha();
    if (argc >= 2 && !strcmp(argv[1], "funnel")) return run_funnel();
    if (argc >= 2 && !strcmp(argv[1], "away")) return run_away();
    if (argc >= 2 && !strcmp(argv[1], "ping")) return run_ping();
    if (argc >= 2 && !strcmp(argv[1], "ptt")) return run_ptt();
    if (argc >= 2 && !strcmp(argv[1], "log")) return run_log();
    if (argc >= 2 && !strcmp(argv[1], "set")) return run_set();
    if (argc >= 2 && !strcmp(argv[1], "pair")) return run_pair();
    if (argc >= 2 && !strcmp(argv[1], "tune")) return run_tune();
    if (argc >= 2 && !strcmp(argv[1], "close")) return run_close();
    if (argc >= 2 && !strcmp(argv[1], "tabs")) return run_tabs();
    if (argc >= 2 && !strcmp(argv[1], "unicode")) return run_unicode();
    if (argc >= 2 && !strcmp(argv[1], "refused")) return run_refused();
    if (argc >= 2 && !strcmp(argv[1], "busy")) return run_busy();
    fprintf(stderr, "remote ptt|ping|log|set|pair|tokens|sha|funnel|away|tune|close|tabs|unicode|refused|busy\n");
    return 2;
}
