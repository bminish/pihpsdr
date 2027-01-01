/*
 * rade_v2_reencode: what the station sent, as far as the two-antenna RADE V2 decoder can tell. For rade_paths.py.
 *
 *   rade_v2_reencode IN.f32 RATE OUTSTEM [--conj]
 *
 * IN is interleaved float32: antenna 1 I, Q, antenna 2 I, Q, at RATE (a multiple of 8000), through src/rade_pair.c as in piHPSDR. Every frame
 * decoded is encoded and modulated again, without the transmit filter. OUTSTEM.tx: 320 complex float32 samples at 8 kHz a frame; OUTSTEM.sym:
 * float32 pairs, the input time in s at which the frame came out and its data symbol (soft, near +-1 when decoding is good).
 */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "rade_api.h"
#include "rade_pair.h"

#define BLK 960

int main(int argc, char **argv) {
  if (argc < 4) { fprintf(stderr, "usage: rade_v2_reencode IN.f32 RATE OUTSTEM [--conj]\n"); return 1; }
  const int rate = atoi(argv[2]), conj = argc > 4 && !strcmp(argv[4], "--conj");
  char name[2][1100];
  snprintf(name[0], sizeof name[0], "%s.tx", argv[3]);
  snprintf(name[1], sizeof name[1], "%s.sym", argv[3]);
  FILE *in = fopen(argv[1], "rb"), *ft = fopen(name[0], "wb"), *fs = fopen(name[1], "wb");
  rade_pair_t *pair = rade_pair_open(rate, RADE_PAIR_LINKED, RADE_PAIR_TAU_LINKED);
  const int flags = RADE_USE_C_ENCODER | RADE_USE_C_DECODER | RADE_VERBOSE_0 | RADE_MODE_V2;
  struct rade *rx = rade_open("", flags | RADE_RX_DIVERSITY), *tx = rade_open("", flags | RADE_NO_TX_BPF);
  if (!in || !ft || !fs || !pair || !rx || !tx) { fprintf(stderr, "rade_v2_reencode: cannot open\n"); return 1; }
  const int nt = rade_n_tx_out(tx), cap = rade_nin_max(rx) + BLK;
  float raw[4 * BLK], *feat = malloc(sizeof(float) * rade_n_features_in_out(rx));
  double a[2 * BLK], b[2 * BLK];
  RADE_COMP *qa = malloc(sizeof *qa * cap), *qb = malloc(sizeof *qb * cap), *out = malloc(sizeof *out * nt);
  int have = 0;
  long used = 0, frames = 0;
  for (size_t n; (n = fread(raw, 4 * sizeof(float), BLK, in)) > 0;) {
    for (size_t i = 0; i < n; i++) {
      a[2 * i] = raw[4 * i]; a[2 * i + 1] = raw[4 * i + 1];
      b[2 * i] = raw[4 * i + 2]; b[2 * i + 1] = raw[4 * i + 3];
    }
    have += rade_pair_process(pair, a, b, (int)n, 0.0, conj, (rade_pair_c *)(qa + have), (rade_pair_c *)(qb + have));
    for (int nin; have >= (nin = rade_nin(rx));) {
      int eoo = 0;
      const int nout = rade_rx_diversity(rx, feat, &eoo, NULL, qa, qb);
      have -= nin;
      used += nin;
      memmove(qa, qa + nin, sizeof *qa * have);
      memmove(qb, qb + nin, sizeof *qb * have);
      if (nout <= 0) { continue; }
      const float s[2] = { (float)(used / 8000.0), rade_rx_get_data_symbol(rx) };
      rade_tx_set_data_symbol(tx, s[1] > 0.0f ? 1.0f : -1.0f);
      rade_tx(tx, out, feat);
      fwrite(out, sizeof *out, nt, ft);
      fwrite(s, sizeof s, 1, fs);
      frames++;
    }
  }
  const int bad = fclose(ft) | fclose(fs);
  printf("%ld frames\n", frames);
  rade_close(rx); rade_close(tx); rade_pair_close(pair);
  return bad ? 1 : 0;
}
