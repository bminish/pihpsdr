/*
 * Offline test of the receive engine in src/rade_native.c: plays a file of
 * complex baseband as WDSP's receive chain would deliver it (interleaved
 * float32 I,Q at 48 kHz, panel in binaural mode, WDSP's sign convention)
 * through rade_native_rx_block() in 1024-sample blocks, at SPEED times real
 * time, and writes the speech that comes back as a 48 kHz mono WAV, or stereo
 * with --dec, which picks the V2 decoder (both: old left, new right).
 *
 *   test_rx_engine [--v2] [--invert] [--speed N] [--capture DIR] [--dec old|new|both] in.rxout48.f32|capture_rx48.wav out.wav
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <math.h>
#include <unistd.h>
#include "rade_native.h"

static int chans = 1;

static void wav_header(FILE *f, int rate, uint32_t bytes) {
  uint32_t v; uint16_t h;
  fwrite("RIFF", 1, 4, f); v = 36 + bytes; fwrite(&v, 4, 1, f);
  fwrite("WAVEfmt ", 1, 8, f); v = 16; fwrite(&v, 4, 1, f);
  h = 1; fwrite(&h, 2, 1, f); h = chans; fwrite(&h, 2, 1, f);
  v = rate; fwrite(&v, 4, 1, f); v = rate * 2 * chans; fwrite(&v, 4, 1, f);
  h = 2 * chans; fwrite(&h, 2, 1, f); h = 16; fwrite(&h, 2, 1, f);
  fwrite("data", 1, 4, f); fwrite(&bytes, 4, 1, f);
}

int main(int argc, char **argv) {
  int wf = RADE_NATIVE_V1, invert = 0, i = 1;
  double speed = 8.0;
  const char *capdir = NULL;
  for (; i < argc && argv[i][0] == '-'; i++) {
    if (!strcmp(argv[i], "--v2")) wf = RADE_NATIVE_V2;
    else if (!strcmp(argv[i], "--invert")) invert = 1;
    else if (!strcmp(argv[i], "--speed")) speed = atof(argv[++i]);
    else if (!strcmp(argv[i], "--capture")) capdir = argv[++i];
    else if (!strcmp(argv[i], "--dec")) {
      const char *d = argv[++i];
      int want = !strcmp(d, "old") ? RADE_DEC_OLD : !strcmp(d, "both") ? RADE_DEC_BOTH : RADE_DEC_NEW;
      rade_native_set_dec(want);
      if (rade_native_get_dec() != want) { fprintf(stderr, "this librade has one V2 decoder\n"); return 1; }
      chans = 2;
    }
  }
  if (argc - i != 2) { fprintf(stderr, "usage: test_rx_engine [opts] in.f32 out.wav\n"); return 1; }
  FILE *fi = fopen(argv[i], "rb"), *fo = fopen(argv[i + 1], "wb");
  if (!fi || !fo) { perror("open"); return 1; }
  // a capture's _rx48.wav is float32 stereo with a 44-byte header
  size_t len = strlen(argv[i]);
  long skip = (len > 4 && !strcmp(argv[i] + len - 4, ".wav")) ? 44 : 0;
  fseek(fi, 0, SEEK_END); long n = (ftell(fi) - skip) / 8; fseek(fi, skip, SEEK_SET);
  float *in = malloc(n * 8);
  if (fread(in, 8, n, fi) != (size_t)n) return 1;
  rade_native_configure(wf, 0);
  if (capdir && rade_native_capture_start(capdir, "test", "test capture\n") != 0) { fprintf(stderr, "capture start failed\n"); return 1; }
  if (capdir) rade_native_capture_event("test event");
  wav_header(fo, 48000, 0);
  long bytes = 0; double peak = 0, sum = 0; long cnt = 0;
#define PUT() do { \
    int16_t pcm[2048]; \
    for (int k = 0; k < 1024; k++) { \
      for (int c = 0; c < chans; c++) { \
        double v = buf[2 * k + c]; \
        peak = fmax(peak, fabs(v)); if (c == 0) { sum += v * v; cnt++; } \
        pcm[chans * k + c] = (int16_t)fmax(-32767, fmin(32767, v * 32768.0)); \
      } \
    } \
    fwrite(pcm, 2, 1024 * chans, fo); bytes += 2048 * chans; \
  } while (0)
  for (long p = 0; p + 1024 <= n; p += 1024) {
    double buf[2048];
    for (int k = 0; k < 2048; k++) buf[k] = in[2 * p + k];
    rade_native_rx_block(buf, 1024, invert, 1.0);
    PUT();
    usleep((useconds_t)(1024.0 / 48000.0 * 1e6 / speed));
  }
  // let the worker finish what is queued, then drain with silence in
  for (int k = 0; k < 100; k++) {
    double buf[2048] = {0};
    rade_native_rx_block(buf, 1024, invert, 1.0);
    PUT();
    usleep(20000);
  }
  fseek(fo, 0, SEEK_SET); wav_header(fo, 48000, bytes); fclose(fo);
  rade_native_status_t st; rade_native_get_status(&st);
  printf("blocks %lu  sync %d  snr %.1f  foff %.1f  underruns %lu  overruns %lu\n",
         st.blocks, st.sync, st.snr_db, st.foff_hz, st.underruns, st.overruns);
  { rade_native_call_t c; while (rade_native_call_pop(&c)) printf("call: %s  snr %.1f  foff %.1f\n", c.call, c.snr_db, c.foff_hz); }
  printf("speech peak %.3f rms %.4f over %.1f s\n", peak, sqrt(sum / cnt), cnt / 48000.0);
  if (capdir) { char info[200]; rade_native_capture_info(info, sizeof info); printf("%s\n", info); rade_native_capture_stop("end\n"); }
  rade_native_configure(0, 0);
  return 0;
}
