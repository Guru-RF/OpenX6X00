/* Audit C04 (26 October audit), issue #46: the FT8 decoder's thread started and let go before its first instruction,
 * as by a band key or a close just after the window opened. The production src/ft8/audio_worker.c, included whole;
 * the decoder and liquid-dsp are stand-ins. A thread it creates is held until the one that joins it waits for it. One
 * nobody joins runs once the case has freed everything: AddressSanitizer reports it on the freed worker. ./ft8-worker */
#include <errno.h>
#include <pthread.h>
#include <semaphore.h>
#include <stdatomic.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

/* liquid-dsp's objects, as src/ft8/audio_worker.c uses them: no audio, only counted */
typedef char *cbufferf, *spgramf;
#define LIQUID_WINDOW_HANN 0
static int objects;     /* created, not destroyed yet */
static char *object(void) { objects++; return calloc(1, 1); }
static void  object_gone(char *o) { objects--; free(o); }
static cbufferf cbufferf_create(unsigned n) { (void)n; return object(); }
static void     cbufferf_destroy(cbufferf b) { object_gone(b); }
static void     cbufferf_reset(cbufferf b) { *b = 0; }
static unsigned cbufferf_size(cbufferf b) { return *b; }
static unsigned cbufferf_space_available(cbufferf b) { return *b; }
static void     cbufferf_read(cbufferf b, unsigned n, float **v, unsigned *got) { (void)b; (void)n; *v = NULL; *got = 0; }
static void     cbufferf_release(cbufferf b, unsigned n) { (void)b; (void)n; }
static void     cbufferf_write(cbufferf b, float *v, unsigned n) { (void)b; (void)v; (void)n; }
static spgramf  spgramf_create(unsigned n, int w, unsigned len, unsigned d) { (void)n; (void)w; (void)len; (void)d; return object(); }
static void     spgramf_destroy(spgramf s) { object_gone(s); }
static void     spgramf_reset(spgramf s) { *s = 0; }
static void     spgramf_write(spgramf s, float *v, unsigned n) { (void)s; (void)v; (void)n; }
static void     spgramf_get_psd(spgramf s, float *psd) { (void)s; (void)psd; }
static void     liquid_vectorf_addscalar(float *v, unsigned n, float x, float *out) { (void)v; (void)n; (void)x; (void)out; }

/* The threads made, each held at its first instruction by a gate of its own */
static struct {
    pthread_t id;
    sem_t     gate;
    void   *(*body)(void *);
    void     *arg;
    bool      open, joined;
} threads[4];
static int  made, joined;
static bool none_left;      /* the system has no thread to give */

static void *held(void *arg) {
    int i = (int)(intptr_t)arg;

    sem_wait(&threads[i].gate);
    return threads[i].body(threads[i].arg);
}

static void let_run(int i) {
    if (!threads[i].open) sem_post(&threads[i].gate);
    threads[i].open = true;
}

static int create_held(pthread_t *t, const pthread_attr_t *attr, void *(*fn)(void *), void *arg) {
    if (none_left) return EAGAIN;
    threads[made].body = fn, threads[made].arg = arg, threads[made].open = threads[made].joined = false;
    sem_init(&threads[made].gate, 0, 0);
    int no = pthread_create(t, attr, held, (void *)(intptr_t)made);
    threads[made++].id = *t;
    return no;
}

static int join_held(pthread_t t, void **r) {
    for (int i = 0; i < made; i++)
        if (!threads[i].joined && pthread_equal(threads[i].id, t)) {
            let_run(i);
            threads[i].joined = true;
        }
    joined++;
    return pthread_join(t, r);
}

#define pthread_create create_held
#define pthread_join   join_held
#include "src/ft8/audio_worker.c"
#undef pthread_create
#undef pthread_join

/* The decoder (src/ft8/worker.h), and util.h's clock */
void     ftx_worker_init(int rate, ftx_protocol_t proto) { (void)rate; (void)proto; }
void     ftx_worker_free(void) {}
void     ftx_worker_reset(void) {}
void     ftx_worker_put_rx_samples(float *s, uint32_t n) { (void)s; (void)n; }
void     ftx_worker_decode(decoded_msg_cb cb, bool last, void *ctx) { (void)cb; (void)last; (void)ctx; }
int      ftx_worker_get_block_size(void) { return 1; }
bool     ftx_worker_is_full(void) { return false; }
void     ftx_worker_take_stats(ftx_worker_stats_t *out) { memset(out, 0, sizeof(*out)); }
uint64_t get_time(void) { return 0; }

static sem_t      ticked;
static atomic_int ticks;
static void on_tick(const slot_info_t *slot, bool new_slot, float sec, void *ctx) {
    (void)slot; (void)new_slot; (void)sec; (void)ctx;
    if (!atomic_fetch_add(&ticks, 1)) sem_post(&ticked);
}

static audio_worker_t *worker(void) {
    audio_worker_cb_t cb = {.on_tick = on_tick};

    made = joined = 0;
    return audio_worker_create(11025, FTX_PROTOCOL_FT8, 200, 3000, &cb);
}

/* The case is over, its memory freed: a thread nobody joined comes to its first instruction now */
static void case_end(void) {
    for (int i = 0; i < made; i++)
        if (!threads[i].joined) {
            let_run(i);
            pthread_join(threads[i].id, NULL);
        }
}

int main(void) {
    setvbuf(stdout, NULL, _IOLBF, 0);
    sem_init(&ticked, 0, 0);

    audio_worker_t *w = worker();
    audio_worker_start(w);
    audio_worker_destroy(w);
    printf("let go before its first instruction: made=%d joined=%d, left behind=%d\n", made, joined, objects);
    case_end();

    w = worker();
    int first = audio_worker_start(w), second = audio_worker_start(w);
    audio_worker_destroy(w);
    printf("started twice: %d then %d, made=%d joined=%d\n", first, second, made, joined);
    case_end();

    w = worker();
    audio_worker_start(w);
    audio_worker_stop(w);
    audio_worker_stop(w);
    int again = audio_worker_start(w);
    audio_worker_stop(w);
    audio_worker_destroy(w);
    printf("stopped twice and started again: %d, made=%d joined=%d\n", again, made, joined);
    case_end();

    w         = worker();
    none_left = true;
    first     = audio_worker_start(w);
    audio_worker_stop(w);
    printf("no thread to be had: %d, joined=%d", first, joined);
    none_left = false;
    second    = audio_worker_start(w);
    audio_worker_destroy(w);
    printf("; tried again: %d, made=%d joined=%d\n", second, made, joined);
    case_end();

    w = worker();
    audio_worker_start(w);
    let_run(0);
    sem_wait(&ticked);          /* it runs, and has called the window */
    audio_worker_destroy(w);
    int then = atomic_load(&ticks);
    case_end();
    printf("running: made=%d joined=%d, called the window after its join=%d, left behind=%d\n", made, joined,
           atomic_load(&ticks) - then, objects);
    return 0;
}
