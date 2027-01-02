# piHPSDR - `feature/rade-native`

This branch of piHPSDR adds **FreeDV RADE V1 and V2** (digital voice over HF SSB) inside the program: receive and
transmit, a RADE window for waveform, callsign and levels, a separate Reporter, and diversity reception for RADE V2.
It is experimental and **not a standard piHPSDR build**. RADE V2 is a development waveform, and librade itself says
on-air use is premature.

RADE needs David Rowe's **librade** ([freedv/rade_c](https://github.com/freedv/rade_c)). It is not part of this
repository; a script fetches and builds it.

**Get and compile** (Linux; not tried on MacOS)

1. Install piHPSDR's usual dependencies (see the Manual), plus `git`, `cmake` (3.16 or newer) and a C compiler. The script
   clones rade_c and CMake downloads the Opus source it embeds, so it needs network access.
2. Build librade (several minutes):
   ```
   tools/rade/build_rade.sh
   ```
3. Build piHPSDR. RADE is on by default on this branch:
   ```
   make
   ```
   `make RADE_NATIVE=OFF` builds without RADE. If librade has not been built, `make` stops and tells you to run step 2.

**Update**

```
git pull
tools/rade/build_rade.sh      # fetches rade_c's latest and rebuilds librade
make clean
make
```

The script follows rade_c's latest commit and prints the one it built (also in `third_party/rade_c-build/librade.rev`).
`RADE_REV=<commit|tag|branch> tools/rade/build_rade.sh` builds a particular revision instead.

It puts one fix of ours on top that rade_c does not have yet (2027-01-02): RADE V2 no longer loses lock on echoes of more than 4 ms
(`tools/rade/patches/rade_c-long-echo-sync.patch`). The revision then reads, for example, `9728c28+long-echo`. Once rade_c has the fix the
script leaves the patch out. The price: another station that starts on the same frequency at once, without an end-of-over frame from the
first, is picked up after about 1.8 s in place of 0.5 s. `RADE_PATCHES=0` builds rade_c as it is, and is needed for
revisions too old for the patch (`28d4483` and later take it).

This branch is built and tested against rade_c **`28d4483`** (2026-12-14; librade API 2.5, Opus 1.6.1; V1 and V2 checked on air
2026-12-15), so `RADE_REV=28d4483` gives the same build. rade_c from that revision on needs `72874135` (Opus's own `kiss_fft.h` in
`src/rade_native.c`); with it the previous pin `23c3746` (2026-11-21, the oldest with `rade_mistune()` for the V2 tuning indicator) still builds.
rade_c's latest, **`5f4b682`** (2026-12-28; aligned network weights, block-wise band-pass filter), builds and decodes bit-identically
to `aae32b9` and `9d7a950` on all 98 RADE captures (offline, `librade_ab.py`; see `docs/rade/signal-paths.md` §9) but has
**not been on air**; `28d4483` is the last one recorded as checked there.

**Comparing V2 decoders by ear.** `tools/rade/build_rade_div.sh` builds librade from our experimental two-antenna branch
(`diversity-v2-rx` in `../rade_c`, or `RADE_DIV_REPO` / `RADE_DIV_REV`) with pull request 50 (V2 decoder retrained for longer echoes) on
top, and keeps the weights that replaces beside it. After `make clean; make` the RADE window has a **V2 decoder** row:

- *Single*, with a list for its weights (*Old* or *PR #50*): one signal, as any other mode gets it: one antenna, or the two
  combined by the Diversity controls.
- *Dual*: both antennas, uncombined, into the decoder trained for two. Needs Diversity on and RX2 closed. It uses the ear split's two
  receivers, so it switches the Diversity menu's Audio to *Antenna per ear*; without them it gets one antenna twice, and the row says so.
- *Both*: Single in the left ear, Dual in the right, lined up in time.

**Levels.** Since rade_c `35461ec` (Run 2B weights) librade levels each antenna itself, over +-20 dB, and weighs them by what they receive, so a dead
or noisy antenna no longer costs Dual its lock. Matching the antennas matters much less than it did; leave Link AGC on. The first version
(Run 1, rade_c `bb8078a`) needs its own receiver as well as its weights: to go back, check out commit `815be3ca` here and run
`RADE_DIV_REV=bb8078a tools/rade/build_rade_div.sh`.

The test harness takes `set dec=single|dual|both` and `set single=old|pr50`. A Capture with an antenna per ear also writes `_ears48.wav`
(both antennas as Dual got them) and `_comb8.wav` (the combined signal as Single got it). `tools/rade/build_rade.sh` goes back to
plain rade_c.

**What the log says about it.** With Dual or Both on, the log keeps both receivers, each antenna's level and SNR, and the settings. *Logview* overlays them, and
`python3 tools/rade-logview/chains.py rade-logs` lists them over by over: how many frames each got right (checked against the callsign, once one is decoded), time in
lock, where to listen, and what may explain a poor Dual. See [docs/rade/logging.md](docs/rade/logging.md) section 10.

**Scoring V2 decoders.** `tools/rade/score/score_v2.py` puts the same signals through the old weights, PR #50, the two-antenna decoder in
librade and any training run's checkpoint (needs rade_c's training environment, which it only reads). A checkpoint must be trained for the receiver librade was built with: Run 1's and 2A's are not:

```
tools/rade/score/score_v2.py sim --dual NAME=CHECKPOINT.pth                           # simulated channel: WER, ESTOI, feature loss
tools/rade/score/score_v2.py sim --gain2 -12 [--level equal]                          # antenna gains nobody matched [or two slow AGCs]
tools/rade/score/score_v2.py sim --paths tools/rade/score/paths/hf-20270101.npz       # through paths measured off the air (docs/rade/paths.md)
tools/rade/score/score_v2.py air rade-captures/*_ears48.wav                           # off the air: sync, callsign, Whisper's confidence
tools/rade/score/score_v2.py air --level equal captures/*.divc                        # raw recordings, which had no AGC
tools/rade/score/agc_compare.py sim                                                  # linked or separate AGCs, unmatched gains (docs/rade/agc-link.md)
```

To try a new rade_c before switching to it, build it beside the one in use and compare decodes on the captures:

```
RADE_SRC_DIR=$PWD/third_party/rade_c-next-src RADE_BLD_DIR=$PWD/third_party/rade_c-next-build tools/rade/build_rade.sh
make -B -C test/rade_native rade_decode_iq && cp test/rade_native/rade_decode_iq /some/where/dec_old
make -B -C test/rade_native rade_decode_iq RADE_SRC_DIR=$PWD/third_party/rade_c-next-src RADE_BLD_DIR=$PWD/third_party/rade_c-next-build
test/rade_native/librade_ab.py /some/where/dec_old test/rade_native/rade_decode_iq
```

`make`, `test/rade_native/Makefile` and `loss_check.sh` take the same two variables.

**Reporter (optional)**: opened from the RADE window, a separate program (`tools/rade-reporter/rade_reporter.py`) that
needs PyGObject (GTK 3) and `websocket-client`.

More: [docs/rade/README.md](docs/rade/README.md).

***

**SDR host program**,
supporting both the old (P1) and new (P2) HPSDR protocols, as well as the SoapySDR framework.
It runs on Linux (Raspberry Pi but also Desktop or Laptop computers running LINUX) and MacOS (Intel or AppleSilicon CPUs, using  "Homebrew" or "MacPorts").

**piHPSDR Manual (PDF file, about 300 pages) for release versions:**

**v2.5:** https://github.com/dl1ycf/pihpsdr/releases/download/v2.5/piHPSDR-Manual-v2.5.pdf

**v2.6:** https://github.com/dl1ycf/pihpsdr/releases/download/v2.5/piHPSDR-Manual-v2.6.pdf

**v3.0:** https://github.com/dl1ycf/pihpsdr/releases/download/v2.5/piHPSDR-Manual-v3.0.pdf

**A manual for the current master branch is updated from time to time here:**

https://github.com/dl1ycf/pihpsdr/releases/download/v2.5/piHPSDR-Manual.pdf

***
piHPSDR should be compiled from the sources, consult the Manual (**link given above**) on how to compile/install piHPSDR on your machine
***

Latest features:

- new PipeWire audio module for LINUX (now the default)
- Selectable color themes
- more complete TCI implementation including TCI-Audio
- DX cluster support
- Reduced client/server bandwidth due to data compression
- different selectable CW audio peak filters
- storing/restoring RX and TX profiles in individual (user-selectable) slots
- manual multi notch filter (in the FILTER menu)
- NR3/NR4 noise reduction models (RNNnoise and libspecbleach) fully integrated
- client/server model for remote operation (including transmitting in phone and CW)
- fully configurable Slider and Toolbar area
- added continuous frequency compressor (**CFC**) and downward expander (**DEXP**) to the TX chain
- audio recording (RX capture) and playback (TX)



