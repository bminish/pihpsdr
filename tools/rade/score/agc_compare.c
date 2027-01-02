/*
 * agc_compare: one two-antenna recording through WDSP's AGC, as the ear split runs it, and then the two-antenna RADE V2 decoder.
 * Built and run by agc_compare.py.
 *
 *   agc_compare IN.f32 OUTSTEM CONJ NAME:MODE:TOP:DECAY:HANG:G1:G2:SHARED ...
 *
 * IN is interleaved float32 at 48 kHz: antenna 1 I, Q, antenna 2 I, Q. For each setting: G1, G2 dB of gain on the antennas; MODE none, link
 * (wcpAGCpair.inc) or sep; TOP dB of maximum gain; DECAY and HANG in ms; SHARED 1: librade gives both antennas one gain (not in the real librade).
 * Writes OUTSTEM.NAME.f32 (features), .s16 (speech), .sym (time in s, data symbol), and a line: name, seconds in sync, seconds of input, frames,
 * the share of blocks that ended with antenna 1's and antenna 2's AGC at maximum gain, and how much the two gains moved against each other (dB rms).
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
typedef struct _w *WCPAGC;
WCPAGC mk(double*,int,double,double,double); double volts(WCPAGC); int atmax(WCPAGC); void pairx(WCPAGC,WCPAGC); void xwcpagc(WCPAGC); void destroy_wcpagc(WCPAGC);
#include "celt/kiss_fft.h"
#include "rade_api.h"
#include "fargan.h"
#include "lpcnet.h"
#include "rade_pair.h"
extern int rade_shared_gain;
#define BS 1024
static RADE_COMP *A, *B;
int main(int c, char **v) {
  FILE *f = fopen(v[1], "rb"); if (!f) return 1;
  fseek(f, 0, SEEK_END); long n = ftell(f) / 16; rewind(f);
  float *raw = malloc(n * 16); if (fread(raw, 16, n, f) != (size_t)n) return 1; fclose(f);
  const int conj = atoi(v[3]);
  A = malloc(sizeof *A * (n / 6 + 8)); B = malloc(sizeof *B * (n / 6 + 8));
  rade_initialize();
  for (int i = 4; i < c; i++) {
    char name[64], mode[16]; double top, dec, hang, g1, g2; int sh;
    if (sscanf(v[i], "%63[^:]:%15[^:]:%lf:%lf:%lf:%lf:%lf:%d", name, mode, &top, &dec, &hang, &g1, &g2, &sh) != 8) { fprintf(stderr, "%s?\n", v[i]); return 1; }
    rade_shared_gain = sh;
    double *x[2] = { calloc(2 * BS, 8), calloc(2 * BS, 8) };
    WCPAGC g[2];
    for (int k = 0; k < 2; k++)          // as RXA.c, with receiver.c's settings on top
      g[k] = mk(x[k], BS, top, dec, hang);
    const double a1 = pow(10, g1 / 20), a2 = pow(10, g2 / 20);
    rade_pair_t *p = rade_pair_open(48000, RADE_PAIR_LINKED, RADE_PAIR_TAU_LINKED);
    long m = 0, cnt[2] = {0, 0}; double ratio2 = 0, ratio1 = 0; long nr = 0;
    for (long s = 0; s + BS <= n; s += BS) {
      for (int k = 0; k < BS; k++) {
        x[0][2*k] = a1 * raw[4*(s+k)]; x[0][2*k+1] = a1 * raw[4*(s+k)+1]; x[1][2*k] = a2 * raw[4*(s+k)+2]; x[1][2*k+1] = a2 * raw[4*(s+k)+3];
      }
      if (mode[0] == 's') { xwcpagc(g[0]); xwcpagc(g[1]); } else if (mode[0] == 'l') { pairx(g[0], g[1]); }
      if (mode[0] != 'n') { for (int k = 0; k < 2; k++) cnt[k] += atmax(g[k]);
        double d = 20 * log10(volts(g[1]) / volts(g[0])); ratio1 += d; ratio2 += d * d; nr++; }
      m += rade_pair_process(p, x[0], x[1], BS, 0.0, conj, (rade_pair_c *)(A + m), (rade_pair_c *)(B + m));
    }
    struct rade *r = rade_open("", RADE_USE_C_ENCODER | RADE_USE_C_DECODER | RADE_VERBOSE_0 | RADE_MODE_V2 | RADE_RX_DIVERSITY);
    FARGANState fg; fargan_init(&fg);
    float cont[5 * NB_TOTAL_FEATURES], feat[512]; int nc = 0, ready = 0;
    char path[1000];
    FILE *o[3]; const char *ext[3] = { "f32", "s16", "sym" };
    for (int k = 0; k < 3; k++) { snprintf(path, sizeof path, "%s.%s.%s", v[2], name, ext[k]); o[k] = fopen(path, "wb"); }
    long pos = 0, syn = 0, frames = 0;
    for (;;) {
      int nin = rade_nin(r), eoo = 0; if (pos + nin > m) break;
      int nout = rade_rx_diversity(r, feat, &eoo, NULL, A + pos, B + pos); pos += nin;
      if (rade_sync(r)) syn += nin;
      if (nout <= 0) continue;
      frames++;
      float row[2] = { (float)pos / 8000, rade_rx_get_data_symbol(r) }; fwrite(row, 8, 1, o[2]);
      fwrite(feat, 4, nout, o[0]);
      for (int q = 0; q < nout / NB_TOTAL_FEATURES; q++) {
        float *ft = feat + q * NB_TOTAL_FEATURES, pcm[LPCNET_FRAME_SIZE] = {0};
        if (!ready) { memcpy(cont + nc * NB_TOTAL_FEATURES, ft, 4 * NB_TOTAL_FEATURES);
          if (++nc == 5) { float pk[5 * NB_FEATURES], z[FARGAN_CONT_SAMPLES] = {0};
            for (int k = 0; k < 5; k++) memcpy(pk + k * NB_FEATURES, cont + k * NB_TOTAL_FEATURES, 4 * NB_FEATURES);
            fargan_cont(&fg, z, pk); ready = 1; } }
        else fargan_synthesize(&fg, pcm, ft);
        short s[LPCNET_FRAME_SIZE]; for (int k = 0; k < LPCNET_FRAME_SIZE; k++) s[k] = (short)fmaxf(-32767, fminf(32767, 32768 * pcm[k]));
        fwrite(s, 2, LPCNET_FRAME_SIZE, o[1]);
      }
    }
    for (int k = 0; k < 3; k++) fclose(o[k]);
    long nb = n / BS; double mu = nr ? ratio1 / nr : 0;
    printf("%s %.2f %.2f %ld %.3f %.3f %.2f\n", name, syn / 8000.0, m / 8000.0, frames, cnt[0] / (double)nb, cnt[1] / (double)nb, nr ? sqrt(fmax(0, ratio2 / nr - mu * mu)) : 0);
    fflush(stdout);
    rade_close(r); rade_pair_close(p); for (int k = 0; k < 2; k++) { destroy_wcpagc(g[k]); free(x[k]); }
  }
  return 0;
}
