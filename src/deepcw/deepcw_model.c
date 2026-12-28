/*
 *  SPDX-License-Identifier: LGPL-2.1-or-later
 *
 *  OpenX6X00 - DeepCW's narrow model run in plain C, without ONNX Runtime
 *
 *  The model is e04's (MIT): a small Conformer that reads three 12.5 Hz bins around one CW tone, every 15 ms, and
 *  gives a character's log probability every 30 ms (CTC). As the ONNX graph has it:
 *
 *    - two 3x3 convolutions (12 and 24 channels; the first halves the time), each on its input rounded to 8 bits,
 *      with a group norm and a ReLU; a linear layer to 64; a layer norm; the sine and cosine of the frame's number;
 *    - three blocks: half a feed-forward (64-128-64, SiLU), self-attention over the whole run (4 heads of 16), a
 *      convolution part (to 128, gated to 64, 15 taps each channel on its own, SiLU, 64), half a feed-forward, a
 *      layer norm; each part on a layer norm of what it is added to;
 *    - a layer norm and a linear layer to the 42 classes, log softmax.
 *
 *  tools/deepcw checks it against ONNX Runtime running the model file itself: the same log probabilities to a few
 *  1e-4. The weights are read from the file tools/deepcw/export_weights.py makes, in the graph's order, every shape
 *  checked. This file is compiled with -O3 -ffast-math (src/CMakeLists.txt): the loops are dot products.
 *
 *  Copyright (c) 2026 Joeri Van Dooren ON6URE / Guru-RF
 */

#include "deepcw_model.h"

#include <math.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define D        64     /* the blocks' width */
#define FF       128
#define HEADS    4
#define HD       (D / HEADS)
#define TAPS     15
#define BLOCKS   3
#define C0       12     /* the convolutions' channels */
#define C1       24
#define G0       6      /* and their norms' groups */
#define G1       8
#define F0       2      /* the bins left after the first convolution */
#define EPS      1e-5f

const char deepcw_chars[DEEPCW_CLASSES] = ",./0123456789?ABCDEFGHIJKLMNOPQRSTUVWXYZ ";

typedef struct {
    float g[D], b[D];
} norm_t;

typedef struct {
    float w1[FF][D], b1[FF], w2[D][FF], b2[D];
} ff_t;

typedef struct {
    norm_t ln_a, ln_b, ln_c, ln_d, ln_e;
    ff_t   ff_a, ff_b;
    float  qkv_w[3 * D][D], qkv_b[3 * D], out_w[D][D], out_b[D];
    float  pw1_w[2 * D][D], pw1_b[2 * D], dw_w[D][TAPS], dw_b[D], pw2_w[D][D], pw2_b[D];
} block_t;

struct deepcw_model {
    float   q0, q1;                     /* the 8 bit steps of the convolutions' inputs */
    float   conv0[C0][3][3], gn0_g[C0], gn0_b[C0];
    float   conv1[C1][C0][3][3], gn1_g[C1], gn1_b[C1];
    float   lin_w[D][C1], lin_b[D];
    norm_t  ln_in;
    float   pe[D / 2];
    block_t blk[BLOCKS];
    norm_t  ln_out;
    float   out_w[DEEPCW_CLASSES][D], out_b[DEEPCW_CLASSES];

    /* A run's work, for DEEPCW_FRAMES in */
    float *a0, *a1;                     /* the convolutions' outputs */
    float *x, *t, *u, *row;
};

/* ---- The weight file ---- */

typedef struct {
    FILE *f;
    bool  ok;
} reader_t;

/* The next tensor, which has to have these dimensions (0 ends them), into dst as it is */
static void take(reader_t *r, float *dst, uint32_t d0, uint32_t d1, uint32_t d2, uint32_t d3) {
    uint32_t want[4] = {d0, d1, d2, d3}, nd = 0, got[4], n = 1;

    while (nd < 4 && want[nd]) {
        n *= want[nd++];
    }
    if (!r->ok) {
        return;
    }
    uint32_t have;

    r->ok = fread(&have, 4, 1, r->f) == 1 && have == nd && fread(got, 4, nd, r->f) == nd &&
            !memcmp(got, want, 4 * nd) && fread(dst, sizeof(float), n, r->f) == n;
}

/* A MatMul's weight, [in][out] in the file, as [out][in]: a row for each output, a dot product each */
static void take_t(reader_t *r, float *dst, uint32_t in, uint32_t out) {
    float *tmp = malloc(sizeof(float) * in * out);

    if (!tmp) {
        r->ok = false;
        return;
    }
    take(r, tmp, in, out, 0, 0);
    for (uint32_t i = 0; r->ok && i < in; i++) {
        for (uint32_t o = 0; o < out; o++) {
            dst[o * in + i] = tmp[i * out + o];
        }
    }
    free(tmp);
}

static void take_norm(reader_t *r, norm_t *n) {
    take(r, n->g, D, 0, 0, 0);
    take(r, n->b, D, 0, 0, 0);
}

static void take_ff(reader_t *r, ff_t *f) {
    take_t(r, &f->w1[0][0], D, FF);
    take(r, f->b1, FF, 0, 0, 0);
    take_t(r, &f->w2[0][0], FF, D);
    take(r, f->b2, D, 0, 0, 0);
}

deepcw_model_t *deepcw_model_load(const char *path) {
    reader_t        r = {fopen(path, "rb"), true};
    deepcw_model_t *m = calloc(1, sizeof(*m));
    char            magic[8];
    uint32_t        count;
    const int       t1 = deepcw_model_out(DEEPCW_FRAMES);

    if (!r.f || !m) {
        goto fail;
    }
    /* stored little endian, read as it is: the radios and the PC are */
    r.ok = fread(magic, 8, 1, r.f) == 1 && !memcmp(magic, "DEEPCWN1", 8) && fread(&count, 4, 1, r.f) == 1 &&
           count == 101;

    take(&r, &m->q0, 1, 0, 0, 0);
    take(&r, &m->conv0[0][0][0], C0, 1, 3, 3);
    take(&r, m->gn0_g, C0, 1, 1, 0);
    take(&r, m->gn0_b, C0, 1, 1, 0);
    take(&r, &m->q1, 1, 0, 0, 0);
    take(&r, &m->conv1[0][0][0][0], C1, C0, 3, 3);
    take(&r, m->gn1_g, C1, 1, 1, 0);
    take(&r, m->gn1_b, C1, 1, 1, 0);
    take_t(&r, &m->lin_w[0][0], C1, D);
    take(&r, m->lin_b, D, 0, 0, 0);
    take_norm(&r, &m->ln_in);
    take(&r, m->pe, D / 2, 0, 0, 0);
    for (int k = 0; k < BLOCKS; k++) {
        block_t *b = &m->blk[k];

        take_norm(&r, &b->ln_a);
        take_ff(&r, &b->ff_a);
        take_norm(&r, &b->ln_b);
        take_t(&r, &b->qkv_w[0][0], D, 3 * D);
        take(&r, b->qkv_b, 3 * D, 0, 0, 0);
        take(&r, &b->out_w[0][0], D, D, 0, 0);      /* a Gemm's: [out][in] already */
        take(&r, b->out_b, D, 0, 0, 0);
        take_norm(&r, &b->ln_c);
        take(&r, &b->pw1_w[0][0], 2 * D, D, 1, 0);
        take(&r, b->pw1_b, 2 * D, 0, 0, 0);
        take(&r, &b->dw_w[0][0], D, 1, TAPS, 0);
        take(&r, b->dw_b, D, 0, 0, 0);
        take(&r, &b->pw2_w[0][0], D, D, 1, 0);
        take(&r, b->pw2_b, D, 0, 0, 0);
        take_norm(&r, &b->ln_d);
        take_ff(&r, &b->ff_b);
        take_norm(&r, &b->ln_e);
    }
    take_norm(&r, &m->ln_out);
    take_t(&r, &m->out_w[0][0], D, DEEPCW_CLASSES);
    take(&r, m->out_b, DEEPCW_CLASSES, 0, 0, 0);
    if (!r.ok || fgetc(r.f) != EOF || !(m->q0 > 0) || !(m->q1 > 0)) {
        goto fail;
    }
    fclose(r.f);

    m->a0  = malloc(sizeof(float) * C0 * t1 * F0);
    m->a1  = malloc(sizeof(float) * C1 * t1);
    m->x   = malloc(sizeof(float) * t1 * D);
    m->t   = malloc(sizeof(float) * t1 * 3 * D);
    m->u   = malloc(sizeof(float) * t1 * 2 * D);
    m->row = malloc(sizeof(float) * t1);
    if (!m->a0 || !m->a1 || !m->x || !m->t || !m->u || !m->row) {
        deepcw_model_free(m);
        return NULL;
    }
    return m;

fail:
    if (r.f) {
        fclose(r.f);
    }
    free(m);
    return NULL;
}

void deepcw_model_free(deepcw_model_t *m) {
    if (m) {
        free(m->a0);
        free(m->a1);
        free(m->x);
        free(m->t);
        free(m->u);
        free(m->row);
        free(m);
    }
}

/* ---- The layers ---- */

static inline float dot(const float *a, const float *b, int n) {
    float s = 0.0f;

    for (int i = 0; i < n; i++) {
        s += a[i] * b[i];
    }
    return s;
}

/* y = W x + b for each of n rows; w is [out][in] */
static void dense(const float *w, const float *b, int in, int out, const float *x, float *y, int n) {
    for (int t = 0; t < n; t++, x += in, y += out) {
        for (int o = 0; o < out; o++) {
            y[o] = dot(w + o * in, x, in) + b[o];
        }
    }
}

static void layer_norm(const norm_t *ln, const float *x, float *y, int n) {
    for (int t = 0; t < n; t++, x += D, y += D) {
        float mean = 0.0f, var = 0.0f;

        for (int i = 0; i < D; i++) {
            mean += x[i];
        }
        mean /= D;
        for (int i = 0; i < D; i++) {
            var += (x[i] - mean) * (x[i] - mean);
        }
        float k = 1.0f / sqrtf(var / D + EPS);

        for (int i = 0; i < D; i++) {
            y[i] = (x[i] - mean) * k * ln->g[i] + ln->b[i];
        }
    }
}

static inline float sigmoid(float v) {
    return 1.0f / (1.0f + expf(-v));
}

/* x += scale * (W2 silu(W1 norm(x) + b1) + b2) */
static void feed_forward(deepcw_model_t *m, const norm_t *ln, const ff_t *f, int n) {
    layer_norm(ln, m->x, m->t, n);
    dense(&f->w1[0][0], f->b1, D, FF, m->t, m->u, n);
    for (int i = 0; i < n * FF; i++) {
        m->u[i] *= sigmoid(m->u[i]);
    }
    dense(&f->w2[0][0], f->b2, FF, D, m->u, m->t, n);
    for (int i = 0; i < n * D; i++) {
        m->x[i] += 0.5f * m->t[i];
    }
}

/* x += out(attention(norm(x))): every frame looks at every frame of the run */
static void attention(deepcw_model_t *m, const block_t *b, int n) {
    float *qkv = m->t, *att = m->u, *row = m->row;

    layer_norm(&b->ln_b, m->x, m->u, n);
    dense(&b->qkv_w[0][0], b->qkv_b, D, 3 * D, m->u, qkv, n);
    memset(att, 0, sizeof(float) * n * D);
    for (int h = 0; h < HEADS; h++) {
        for (int t = 0; t < n; t++) {
            const float *q   = qkv + t * 3 * D + h * HD;
            float        top = -1e30f, sum = 0.0f;

            for (int s = 0; s < n; s++) {       /* q and k each halved in the graph: a quarter, 1 / sqrt(16) */
                row[s] = 0.25f * dot(q, qkv + s * 3 * D + D + h * HD, HD);
                top    = row[s] > top ? row[s] : top;
            }
            for (int s = 0; s < n; s++) {
                row[s] = expf(row[s] - top);
                sum   += row[s];
            }
            float *o = att + t * D + h * HD;

            for (int s = 0; s < n; s++) {
                const float *v = qkv + s * 3 * D + 2 * D + h * HD;
                float        p = row[s] / sum;

                for (int i = 0; i < HD; i++) {
                    o[i] += p * v[i];
                }
            }
        }
    }
    dense(&b->out_w[0][0], b->out_b, D, D, att, m->t, n);
    for (int i = 0; i < n * D; i++) {
        m->x[i] += m->t[i];
    }
}

/* x += conv(norm(x)): to 128 and gated back to 64, 15 frames of each channel, SiLU, 64 */
static void conv_part(deepcw_model_t *m, const block_t *b, int n) {
    float *g = m->t, *d = m->u;

    layer_norm(&b->ln_c, m->x, m->u, n);
    dense(&b->pw1_w[0][0], b->pw1_b, D, 2 * D, m->u, m->t, n);
    for (int t = 0; t < n; t++) {       /* the gate: the first half times the sigmoid of the second, in place */
        float *p = m->t + t * 2 * D;

        for (int i = 0; i < D; i++) {
            g[t * D + i] = p[i] * sigmoid(p[D + i]);
        }
    }
    for (int t = 0; t < n; t++) {
        for (int c = 0; c < D; c++) {
            float s = b->dw_b[c];

            for (int k = 0; k < TAPS; k++) {
                int at = t + k - TAPS / 2;

                if (at >= 0 && at < n) {
                    s += g[at * D + c] * b->dw_w[c][k];
                }
            }
            d[t * D + c] = s * sigmoid(s);
        }
    }
    dense(&b->pw2_w[0][0], b->pw2_b, D, D, d, m->t, n);
    for (int i = 0; i < n * D; i++) {
        m->x[i] += m->t[i];
    }
}

/* Rounded to 8 bits as the graph does before a convolution: to the nearest step, halves to even, 0 to 255 */
static inline float quant(float v, float step) {
    float q = rintf(v / step);

    return (q < 0.0f ? 0.0f : q > 255.0f ? 255.0f : q) * step;
}

/* Channels in groups of per, each group over all its values of the run: mean 0, variance 1; then each channel's
 * scale and offset, and the ReLU. a is [channels][size] */
static void group_norm_relu(float *a, int channels, int per, int size, const float *g, const float *b) {
    for (int c0 = 0; c0 < channels; c0 += per) {
        double sum = 0.0, sq = 0.0;
        float *p   = a + (size_t)c0 * size;
        int    n   = per * size;

        for (int i = 0; i < n; i++) {
            sum += p[i];
        }
        float mean = sum / n;

        for (int i = 0; i < n; i++) {
            sq += (double)(p[i] - mean) * (p[i] - mean);
        }
        float k = 1.0f / sqrtf((float)(sq / n) + EPS);

        for (int c = c0; c < c0 + per; c++) {
            float *q = a + (size_t)c * size;

            for (int i = 0; i < size; i++) {
                float v = (q[i] - mean) * k * g[c] + b[c];

                q[i] = v > 0.0f ? v : 0.0f;
            }
        }
    }
}

int deepcw_model_run(deepcw_model_t *m, const float *spec, int n, float *out) {
    int t1 = deepcw_model_out(n);

    if (!m || n < 2 || n > DEEPCW_FRAMES) {
        return 0;
    }

    /* The first convolution: 3x3 over time and the three bins, every second frame and bin, one frame and bin of
     * zeros around: t1 frames of 2 bins */
    for (int c = 0; c < C0; c++) {
        for (int t = 0; t < t1; t++) {
            for (int f = 0; f < F0; f++) {
                float s = 0.0f;

                for (int kt = 0; kt < 3; kt++) {
                    int st = 2 * t - 1 + kt;

                    if (st < 0 || st >= n) {
                        continue;
                    }
                    for (int kf = 0; kf < 3; kf++) {
                        int sf = 2 * f - 1 + kf;

                        if (sf >= 0 && sf < DEEPCW_BINS) {
                            s += quant(spec[st * DEEPCW_BINS + sf], m->q0) * m->conv0[c][kt][kf];
                        }
                    }
                }
                m->a0[(c * t1 + t) * F0 + f] = s;
            }
        }
    }
    group_norm_relu(m->a0, C0, C0 / G0, t1 * F0, m->gn0_g, m->gn0_b);
    for (int i = 0; i < C0 * t1 * F0; i++) {
        m->a0[i] = quant(m->a0[i], m->q1);
    }

    /* The second: every frame, the two bins to one (its 3 taps over a zero and the two) */
    for (int c = 0; c < C1; c++) {
        for (int t = 0; t < t1; t++) {
            float s = 0.0f;

            for (int ci = 0; ci < C0; ci++) {
                for (int kt = 0; kt < 3; kt++) {
                    int st = t - 1 + kt;

                    if (st >= 0 && st < t1) {
                        const float *p = &m->a0[(ci * t1 + st) * F0];

                        s += p[0] * m->conv1[c][ci][kt][1] + p[1] * m->conv1[c][ci][kt][2];
                    }
                }
            }
            m->a1[c * t1 + t] = s;
        }
    }
    group_norm_relu(m->a1, C1, C1 / G1, t1, m->gn1_g, m->gn1_b);

    /* To the blocks' width, with where the frame is in the run */
    for (int t = 0; t < t1; t++) {
        float in[C1];

        for (int c = 0; c < C1; c++) {
            in[c] = m->a1[c * t1 + t];
        }
        dense(&m->lin_w[0][0], m->lin_b, C1, D, in, m->t + t * D, 1);
    }
    layer_norm(&m->ln_in, m->t, m->x, t1);
    for (int t = 0; t < t1; t++) {
        for (int i = 0; i < D / 2; i++) {
            m->x[t * D + 2 * i]     += sinf(t * m->pe[i]);
            m->x[t * D + 2 * i + 1] += cosf(t * m->pe[i]);
        }
    }

    for (int k = 0; k < BLOCKS; k++) {
        const block_t *b = &m->blk[k];

        feed_forward(m, &b->ln_a, &b->ff_a, t1);
        attention(m, b, t1);
        conv_part(m, b, t1);
        feed_forward(m, &b->ln_d, &b->ff_b, t1);
        layer_norm(&b->ln_e, m->x, m->x, t1);
    }

    layer_norm(&m->ln_out, m->x, m->t, t1);
    dense(&m->out_w[0][0], m->out_b, D, DEEPCW_CLASSES, m->t, out, t1);
    for (int t = 0; t < t1; t++) {
        float *o = out + t * DEEPCW_CLASSES, top = o[0], sum = 0.0f;

        for (int c = 1; c < DEEPCW_CLASSES; c++) {
            top = o[c] > top ? o[c] : top;
        }
        for (int c = 0; c < DEEPCW_CLASSES; c++) {
            sum += expf(o[c] - top);
        }
        sum = top + logf(sum);
        for (int c = 0; c < DEEPCW_CLASSES; c++) {
            o[c] -= sum;
        }
    }
    return t1;
}
