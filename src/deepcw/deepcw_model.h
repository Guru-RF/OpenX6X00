/*
 *  SPDX-License-Identifier: LGPL-2.1-or-later
 *
 *  OpenX6X00 - DeepCW's narrow model run in plain C (deepcw_model.c)
 *
 *  The model and its weights are e04's DeepCW (MIT, https://github.com/e04/deepcw-engine, model_narrow.onnx; the same
 *  file web-deep-cw-decoder ships as en_narrow). This is our own code for running it without ONNX Runtime; the
 *  weights come unchanged from tools/deepcw/export_weights.py.
 *
 *  Copyright (c) 2026 Joeri Van Dooren ON6URE / Guru-RF
 */

#pragma once

#ifdef __cplusplus
extern "C" {
#endif

#define DEEPCW_BINS     3       /* the bins around the tone it reads */
#define DEEPCW_CLASSES  42      /* 41 characters and the CTC blank */
#define DEEPCW_BLANK    41
#define DEEPCW_SPACE    40
#define DEEPCW_FRAMES   800     /* the most spectrogram frames a run takes: 12 s */

/* The characters of classes 0 to 40 */
extern const char deepcw_chars[DEEPCW_CLASSES];

typedef struct deepcw_model deepcw_model_t;

/* The weight file read and checked: NULL when it is not there, cut short or not this model's */
deepcw_model_t *deepcw_model_load(const char *path);
void            deepcw_model_free(deepcw_model_t *m);

/* The frames a run of n spectrogram frames gives: one for every two */
static inline int deepcw_model_out(int n) {
    return n > 0 ? (n - 1) / 2 + 1 : 0;
}

/* spec: n frames (2 to DEEPCW_FRAMES) of DEEPCW_BINS magnitudes, normalised as the model wants them
 * (deepcw_stream.c). out: deepcw_model_out(n) rows of DEEPCW_CLASSES log probabilities. Returns the rows, 0 when n is
 * out of range. Not for two threads at once on one model */
int deepcw_model_run(deepcw_model_t *m, const float *spec, int n, float *out);

#ifdef __cplusplus
}
#endif
