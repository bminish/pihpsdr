/*
 * Offline test of the receive engine in src/rade_native.c: plays a file of
 * complex baseband as WDSP's receive chain would deliver it (interleaved
 * float32 I,Q at 48 kHz, panel in binaural mode, WDSP's sign convention)
 * through rade_native_rx_block() in 1024-sample blocks, at SPEED times real
 * time, and writes the speech that comes back as a 48 kHz mono WAV, or stereo
 * with --listen or --pair.
 *
 *   test_rx_engine [--v2] [--invert] [--speed N] [--capture DIR] [--single old|pr50] [--listen single|dual|both] [--pair] [--log]
 *                  in.rxout48.f32|capture_rx48.wav out.wav
 *
 * --pair: the input has both antennas (float32 I Q I Q, a capture's _ears48.wav) and goes in as with an antenna per ear, the
 * single decoder getting the two added together. Out: left ear, right ear.
 * --single-at T: with --pair, at T s the operator goes to Single and the ear split comes down: the two antennas' sum from there on, by
 * rade_native_rx_block(). --lose N: N samples (48 kHz) are lost doing it; 960 is one OFDM symbol, half a V2 frame.
 * --log: writes the parameter log, as the program does, to rade-logs/ in the current directory (rows carry the clock: use --speed 1).
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <math.h>
#include <unistd.h>
#include "rade_native.h"
#include "rade_native_log.h"
#include "rade_v2_text.h"

static int chans = 1, pair = 0, logging = 0;

// what the menu does with the calls, four times a second
static void calls(void) {
  rade_native_call_t c;
  for (int q = 0; q < 2; q++) {
    while (q ? rade_native_call2_pop(&c) : rade_native_call_pop(&c)) {
      printf("%scall: %s  snr %.1f  foff %.1f\n", q ? "single " : "", c.call, c.snr_db, c.foff_hz);
      if (!logging) { continue; }
      rade_log_event("%scall %s snr=%.1f", q ? "single_" : "", c.call, c.snr_db);
      rade_v2_text_t t; char hex[120] = ""; int n = rade_v2_text_init(&t, c.call) * 28;
      for (int i = 0; i < n; i++) { int v = 0; for (int k = 0; k < 4; k++) { v = 2 * v + (rade_v2_text_next(&t) < 0); } sprintf(hex + i, "%x", v); }
      rade_log_event("call_bits %s %s", c.call, hex);
    }
  }
}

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
  double single_at = -1.0;
  long lose = 0;
  for (; i < argc && argv[i][0] == '-'; i++) {
    if (!strcmp(argv[i], "--v2")) wf = RADE_NATIVE_V2;
    else if (!strcmp(argv[i], "--invert")) invert = 1;
    else if (!strcmp(argv[i], "--speed")) speed = atof(argv[++i]);
    else if (!strcmp(argv[i], "--capture")) capdir = argv[++i];
    else if (!strcmp(argv[i], "--single")) {
      int want = !strcmp(argv[++i], "old") ? RADE_SINGLE_OLD : RADE_SINGLE_NEW;
      rade_native_set_single(want);
      if (rade_native_get_single() != want) { fprintf(stderr, "this librade has one set of V2 weights\n"); return 1; }
    } else if (!strcmp(argv[i], "--listen")) {
      const char *d = argv[++i];
      int want = !strcmp(d, "dual") ? RADE_LISTEN_DUAL : !strcmp(d, "both") ? RADE_LISTEN_BOTH : RADE_LISTEN_SINGLE;
      rade_native_set_listen(want);
      if (rade_native_get_listen() != want) { fprintf(stderr, "this librade has no two-antenna decoder\n"); return 1; }
      chans = 2;
    } else if (!strcmp(argv[i], "--log")) { logging = 1; }
    else if (!strcmp(argv[i], "--single-at")) { single_at = atof(argv[++i]); }
    else if (!strcmp(argv[i], "--lose")) { lose = atol(argv[++i]); }
    else if (!strcmp(argv[i], "--pair")) { pair = 1; chans = 2; }
  }
  if (argc - i != 2) { fprintf(stderr, "usage: test_rx_engine [opts] in.f32 out.wav\n"); return 1; }
  FILE *fi = fopen(argv[i], "rb"), *fo = fopen(argv[i + 1], "wb");
  if (!fi || !fo) { perror("open"); return 1; }
  // a capture's _rx48.wav is float32 stereo with a 44-byte header
  size_t len = strlen(argv[i]);
  long skip = (len > 4 && !strcmp(argv[i] + len - 4, ".wav")) ? 44 : 0;
  fseek(fi, 0, SEEK_END); const int fr = pair ? 16 : 8; long n = (ftell(fi) - skip) / fr; fseek(fi, skip, SEEK_SET);
  float *in = malloc(n * fr);
  if (fread(in, fr, n, fi) != (size_t)n) return 1;
  rade_native_configure(wf, 0);
  if (logging) {
    rade_log_ctx_t lc = { .dial_hz = 14236000, .mode = "DIGU", .wave = wf, .invert = invert, .agc_db = { NAN, NAN } };
    rade_log_context(&lc);
    if (rade_log_start("program: test_rx_engine\nwaveform: V2") != 0) { fprintf(stderr, "log start failed\n"); return 1; }
    rade_log_event("wave %d", wf);
  }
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
  for (long p = 0; pair && p + 1024 <= n; p += 1024) {
    double buf[2048], e[2][2048], comb[2048];
    for (int k = 0; k < 1024; k++) {
      for (int c = 0; c < 4; c++) { e[c / 2][2 * k + c % 2] = in[4 * (p + k) + c]; }
      for (int c = 0; c < 2; c++) { comb[2 * k + c] = e[0][2 * k + c] + e[1][2 * k + c]; }
    }
    if (single_at >= 0.0 && p >= single_at * 48000.0) {
      if (rade_native_get_listen() != RADE_LISTEN_SINGLE) {
        rade_native_set_listen(RADE_LISTEN_SINGLE);
        printf("single from %.2f s, %ld samples lost\n", p / 48000.0, lose);
        p += lose - 1024;                                // the loop adds 1024
        continue;
      }
      memcpy(buf, comb, sizeof buf);
      rade_native_rx_block(buf, 1024, invert, 1.0);
    } else {
      rade_native_rx_combined(comb, 1024, 48000, 0.0, invert);
      for (int c = 0; c < 2; c++) { rade_native_rx_ear(c, e[c], 1024, invert, 1.0); }
      for (int k = 0; k < 1024; k++) { buf[2 * k] = e[0][2 * k]; buf[2 * k + 1] = e[1][2 * k]; }
    }
    PUT();
    if (p % (1024 * 12) == 0) { calls(); }
    usleep((useconds_t)(1024.0 / 48000.0 * 1e6 / speed));
  }
  if (pair) { rade_native_status_t q; rade_native_get_status(&q); printf("dual %d ears %d lined_up %d  single: sync %d snr %.1f\n", q.dual, q.ears, q.lined_up, q.single_sync, q.single_snr_db); }
  for (long p = 0; !pair && p + 1024 <= n; p += 1024) {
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
  calls();
  if (logging) { rade_log_stop(); printf("log=%s\n", rade_log_path()); }
  printf("speech peak %.3f rms %.4f over %.1f s\n", peak, sqrt(sum / cnt), cnt / 48000.0);
  if (capdir) { char info[200]; rade_native_capture_info(info, sizeof info); printf("%s\n", info); rade_native_capture_stop("end\n"); }
  rade_native_configure(0, 0);
  return 0;
}
