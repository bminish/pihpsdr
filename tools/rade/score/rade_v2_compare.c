/*
 * rade_v2_compare: one two-antenna recording through every RADE V2 decoder.
 *
 *   rade_v2_compare IN.f32 RATE OUTSTEM [--conj] [--offset HZ] [--level equal|linked] [--tau S]
 *                   [--comb COMB.f32] [--single NAME=WEIGHTS.so ...] [--dual NAME=WEIGHTS.so ...]
 *
 * IN is interleaved float32: antenna 1 I, Q, antenna 2 I, Q, at RATE (a multiple of 8000). It goes through src/rade_pair.c,
 * as in piHPSDR (--level linked, the default: the levels are used as recorded; equal: each antenna to the same level, with the
 * time constant --tau, as two slow AGCs would; for raw recordings), and is decoded as
 *   ant1.old ant1.pr50 ant2.old ant2.pr50     one antenna, the weights rade_c ships and those of the pull request
 *   comb.old comb.pr50                        COMB, the combined signal, float32 I Q at 8 kHz as librade takes it
 *   dual.built                                both antennas, the weights built into librade
 *   ant1.NAME ant2.NAME, dual.NAME            the same with the weights of a training run (see score_v2.py)
 * For each: OUTSTEM.<decoder>.f32 (features), .s16 (16 kHz speech) and .sym (float32 pairs: input time in s, data
 * symbol), and a line on stdout: decoder, seconds in sync, seconds of input, frames decoded, mean SNR estimate in sync,
 * callsign ("-" if none).
 */
#include <dlfcn.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "rade_api.h"
#include "celt/kiss_fft.h"
#include "fargan.h"
#include "lpcnet.h"
#include "rade_pair.h"
#include "rade_v2_text.h"

static RADE_COMP *A, *B, *COMB;
static long N, NCOMB;

typedef struct {
  FARGANState f;
  float cont[5 * NB_TOTAL_FEATURES];
  int n, ready;
  FILE *feat, *pcm;
} out_t;

static void put_features(out_t *o, float *feat, int nout) {
  fwrite(feat, sizeof(float), nout, o->feat);
  for (int i = 0; i < nout / NB_TOTAL_FEATURES; i++) {
    float *f = &feat[i * NB_TOTAL_FEATURES];
    float pcm[LPCNET_FRAME_SIZE] = {0};
    if (!o->ready) {
      memcpy(&o->cont[o->n * NB_TOTAL_FEATURES], f, sizeof(float) * NB_TOTAL_FEATURES);
      if (++o->n == 5) {
        float packed[5 * NB_FEATURES], zeros[FARGAN_CONT_SAMPLES] = {0};
        for (int k = 0; k < 5; k++) { memcpy(&packed[k * NB_FEATURES], &o->cont[k * NB_TOTAL_FEATURES], sizeof(float) * NB_FEATURES); }
        fargan_cont(&o->f, zeros, packed);
        o->ready = 1;
      }
    } else {
      fargan_synthesize(&o->f, pcm, f);
    }
    short s[LPCNET_FRAME_SIZE];
    for (int k = 0; k < LPCNET_FRAME_SIZE; k++) { s[k] = (short)fmaxf(-32767.0f, fminf(32767.0f, 32768.0f * pcm[k])); }
    fwrite(s, sizeof(short), LPCNET_FRAME_SIZE, o->pcm);
  }
}

static FILE *out_file(const char *stem, const char *name, const char *ext) {
  char path[1200];
  snprintf(path, sizeof path, "%s.%s.%s", stem, name, ext);
  FILE *f = fopen(path, "wb");
  if (!f) { perror(path); exit(1); }
  return f;
}

// ant: 1 or 2, one antenna; 3, the combined signal; 0, both. so: a run's weights, NULL for those built in; name2: also write the old decoder's output
static void decode(const char *stem, const char *name, const char *name2, int ant, const char *so) {
  struct rade *r = rade_open("", RADE_USE_C_ENCODER | RADE_USE_C_DECODER | RADE_VERBOSE_0 | RADE_MODE_V2 |
                             (ant == 0 ? RADE_RX_DIVERSITY : 0));
  if (!r) { fprintf(stderr, "rade_open failed\n"); exit(1); }
  if (so) {
    void *h = dlopen(so, RTLD_LAZY | RTLD_LOCAL);   // its init function, unused, calls into opus
    if (!h) { fprintf(stderr, "%s\n", dlerror()); exit(1); }
    const void *w = dlsym(h, ant == 0 ? "radedecv2div_arrays" : "radedecv2_arrays");
    if (!w || rade_rx_set_v2_weights(r, ant == 0 ? RADE_V2_WEIGHTS_DUAL : RADE_V2_WEIGHTS_SINGLE, w) != 0) {
      fprintf(stderr, "%s: not weights for this decoder\n", so);
      exit(1);
    }
  }
  const int outs = name2 ? 2 : 1;
  const char *names[2] = { name, name2 };
  static out_t o[2];
  static rade_v2_text_rx_t text[2];
  FILE *sym[2];
  char call[2][RADE_V2_TEXT_MAXCHARS + 1] = { "", "" };
  memset(o, 0, sizeof o);
  for (int k = 0; k < outs; k++) {
    fargan_init(&o[k].f);
    o[k].feat = out_file(stem, names[k], "f32");
    o[k].pcm = out_file(stem, names[k], "s16");
    sym[k] = out_file(stem, names[k], "sym");
    rade_v2_text_rx_init(&text[k]);
  }
  float feat[2][512];
  RADE_COMP *in = ant == 3 ? COMB : ant == 2 ? B : A;
  const long total = ant == 3 ? NCOMB : N;
  long pos = 0, synced = 0, frames = 0, last = -1, ns = 0;
  double snr = 0.0;
  for (;;) {
    const int nin = rade_nin(r);
    if (pos + nin > total) { break; }
    int eoo = 0;
    const int nout = ant == 0 ? rade_rx_diversity(r, feat[0], &eoo, NULL, A + pos, B + pos)
                              : rade_rx(r, feat[0], &eoo, NULL, in + pos);
    pos += nin;
    if (rade_sync(r)) { synced += nin; snr += rade_snrdB_3k_est(r); ns++; }
    if (nout <= 0) { continue; }
    frames++;
    float d[2] = { rade_rx_get_data_symbol(r), 0.0f };
    if (outs == 2) { rade_rx_get_v2_old(r, feat[1], &d[1]); }
    const long gap = last >= 0 ? lround((double)(pos - last) / 320.0) - 1 : 0;
    last = pos;
    for (int k = 0; k < outs; k++) {
      const float row[2] = { (float)pos / RADE_PAIR_FS, d[k] };
      char msg[RADE_V2_TEXT_MAXCHARS + 1];
      fwrite(row, sizeof row, 1, sym[k]);
      put_features(&o[k], feat[k], nout);
      if (rade_v2_text_rx_feed(&text[k], d[k], gap > 0 ? (int)gap : 0, msg)) { strcpy(call[k], msg); }
    }
  }
  for (int k = 0; k < outs; k++) {
    fclose(o[k].feat); fclose(o[k].pcm); fclose(sym[k]);
    printf("%s %.2f %.2f %ld %.1f %s\n", names[k], (double)synced / RADE_PAIR_FS, (double)total / RADE_PAIR_FS, frames,
           ns ? snr / ns : 0.0, call[k][0] ? call[k] : "-");
  }
  fflush(stdout);
  rade_close(r);
}

int main(int argc, char **argv) {
  if (argc < 4) { fprintf(stderr, "usage: see the top of rade_v2_compare.c\n"); return 1; }
  const int rate = atoi(argv[2]);
  const char *stem = argv[3];
  double offset = 0.0, tau = 0.0;
  int conj = 0;
  rade_pair_level_t level = RADE_PAIR_LINKED;
  const char *comb = NULL;
  for (int i = 4; i < argc; i++) {
    if (!strcmp(argv[i], "--conj")) { conj = 1; }
    else if (i + 1 >= argc) { fprintf(stderr, "%s?\n", argv[i]); return 1; }
    else if (!strcmp(argv[i], "--offset")) { offset = atof(argv[++i]); }
    else if (!strcmp(argv[i], "--comb")) { comb = argv[++i]; }
    else if (!strcmp(argv[i], "--tau")) { tau = atof(argv[++i]); }
    else if (!strcmp(argv[i], "--level")) { level = !strcmp(argv[++i], "linked") ? RADE_PAIR_LINKED : RADE_PAIR_EQUAL; }
    else if (!strcmp(argv[i], "--single") || !strcmp(argv[i], "--dual")) { i++; }
    else { fprintf(stderr, "%s?\n", argv[i]); return 1; }
  }
  if (tau <= 0.0) { tau = level == RADE_PAIR_EQUAL ? 4.0 : RADE_PAIR_TAU_LINKED; }
  FILE *f = fopen(argv[1], "rb");
  rade_pair_t *p = rade_pair_open(rate, level, tau);
  if (!f || !p) { fprintf(stderr, "cannot read %s at %d Hz\n", argv[1], rate); return 1; }
  fseek(f, 0, SEEK_END);
  const long total = ftell(f) / (4 * (long)sizeof(float));
  fseek(f, 0, SEEK_SET);
  A = malloc(sizeof *A * (total / (rate / RADE_PAIR_FS) + 2));
  B = malloc(sizeof *B * (total / (rate / RADE_PAIR_FS) + 2));
  float raw[4 * 1024];
  double a[2 * 1024], b[2 * 1024];
  size_t got;
  while ((got = fread(raw, 4 * sizeof(float), 1024, f)) > 0) {
    for (size_t k = 0; k < got; k++) {
      a[2 * k] = raw[4 * k]; a[2 * k + 1] = raw[4 * k + 1];
      b[2 * k] = raw[4 * k + 2]; b[2 * k + 1] = raw[4 * k + 3];
    }
    N += rade_pair_process(p, a, b, (int)got, offset, conj, (rade_pair_c *)(A + N), (rade_pair_c *)(B + N));
  }
  fclose(f);
  if (comb) {
    if (!(f = fopen(comb, "rb"))) { perror(comb); return 1; }
    fseek(f, 0, SEEK_END);
    NCOMB = ftell(f) / (long)sizeof *COMB;
    fseek(f, 0, SEEK_SET);
    COMB = malloc(sizeof *COMB * (NCOMB + 1));
    if (fread(COMB, sizeof *COMB, NCOMB, f) != (size_t)NCOMB) { perror(comb); return 1; }
    fclose(f);
  }
  rade_initialize();
  decode(stem, "ant1.pr50", "ant1.old", 1, NULL);
  decode(stem, "ant2.pr50", "ant2.old", 2, NULL);
  if (comb) { decode(stem, "comb.pr50", "comb.old", 3, NULL); }
  decode(stem, "dual.built", NULL, 0, NULL);
  for (int i = 4; i < argc; i++) {
    const int dual = !strcmp(argv[i], "--dual");
    if (!dual && strcmp(argv[i], "--single")) { continue; }
    char spec[1024], name[128];
    snprintf(spec, sizeof spec, "%s", argv[++i]);
    char *eq = strchr(spec, '=');
    if (!eq) { fprintf(stderr, "%s: want NAME=WEIGHTS.so\n", spec); return 1; }
    *eq = 0;
    for (int ant = dual ? 0 : 1; ant <= (dual ? 0 : comb ? 3 : 2); ant++) {
      if (dual) { snprintf(name, sizeof name, "dual.%.100s", spec); }
      else if (ant == 3) { snprintf(name, sizeof name, "comb.%.100s", spec); }
      else { snprintf(name, sizeof name, "ant%d.%.100s", ant, spec); }
      decode(stem, name, NULL, ant, eq + 1);
    }
  }
  return 0;
}
