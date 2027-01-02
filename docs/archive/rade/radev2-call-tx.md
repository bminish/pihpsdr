# How RADE V2 transmits the callsign, and how to do it with `rade_c`

Written 2026-10-16. Based on reading source only (nothing was built or run for this report).

Sources examined:

| Label | What | Revision |
|---|---|---|
| `GUI/` | `/home/bminish/sdr/freedv-gui3/src/` (`freedv-gui`, branch `ms-rade-v2`) | `afd36a96` |
| `BE/` | `/home/bminish/sdr/freedv-gui3/build_linux/_deps/freedv_backend-src/src/` (`tmiw/freedv-backend`) | tag `ms-radev2-build-fix`, `2a55f03` |
| `RC/` | `/home/bminish/sdr/freedv-gui3/build_linux/_deps/freedv_backend-build/rade_src/` (`freedv/rade_c`, the copy the build actually uses) | `b3e3748` (branch `dr-macos-ci`) |
| upstream `rade_c` | <https://github.com/freedv/rade_c> `main` (shallow clone) | `c8a3dc1` (merge of PR #25 `dr-macos-ci`) |

I diffed `rade_api.h`, `rade_api.c`, `rade_tx_v2.c`, `rade_rx_v2.c`, `rade_v2_ofdm.c` and
`RadeAPIUse.md` between the pinned `b3e3748` and upstream `main`: **no differences**, so
everything about `rade_c` below applies to both.

Related report: [rade3_reporting.md](rade3_reporting.md) (how the callsign then gets reported).

---

## 1. Short answer

RADE V2 has **no callsign field in the modem**. `rade_c` offers one thing: a single
**BPSK "data symbol" (+1.0 / -1.0) per modem frame, ~25 bits/s**, carried inside the neural-net
codec path. Everything that makes it a callsign (character set, packing, error correction, CRC,
framing, repeat cycle, receiver sync and reassembly) lives in **`freedv-backend`'s `rade_text`**
module, not in `rade_c`. The GUI drives it like this:

```
setReliableText("K1ABC")  -> rade_text_generate_tx_string()   (once, at modem start)
every TX modem frame      -> rade_tx_set_data_symbol(dv, rade_text_tx_next_symbol(txt))
                             rade_tx(dv, out, features)
```

The callsign bits are sent continuously for the whole transmission, in a repeating cycle, not
only at the end of an over (V1 did it only in the End-of-Over frame, V2's EOO carries nothing).

---

## 2. TX path in this version, step by step

### 2.1 Setup (once per modem start)

1. `FreeDVInterface::start(..., usingReliableText = reportingEnabled, ...)`
   (`GUI/main.cpp:2519`, `GUI/freedv_interface.cpp:116-172`). If reporting is on:
   `radeTextPtr_ = rade_text_create()` and `rade_text_set_rx_callback(...)`.
   If reporting is **off**, `radeTextPtr_` stays null and no text is ever sent.
2. The RADE context is opened with `RADE_MODE_V2` (V2 selected by flag in `rade_open`).
3. `radeTxStep_ = new RADETransmitStep(rade_, lpcnetEncState_, radeTextPtr_)`
   (`GUI/freedv_interface.cpp:316`).
4. Right after `start()`, `GUI/main.cpp:2519-2525` copies the configured callsign
   (`reportingCallsign`, max `REPORTING_CALLSIGN_MAX_LENGTH = 32` chars) and calls
   `freedvInterface.setReliableText(temp)`. In V2 that is only
   `rade_text_generate_tx_string(radeTextPtr_, callsign, strlen(callsign))`
   (`GUI/freedv_interface.cpp:290-297`). (V1 additionally computed EOO bits and called
   `rade_tx_set_eoo_bits`; V2 does not.)

`rade_text_generate_tx_string` (`BE/pipeline/rade_text.cpp:761-835`): uppercases, drops any
character not in `0-9 A-Z /`, splits into 1-4 blocks of 8 chars, builds a 56-bit payload per
block (CRC-8, last-block flag, 2-bit block index, 42 bits base-38 packed chars, 3 reserved),
LDPC(112,56) encodes, bit-interleaves (stride 37) and stores `tx_text[block][112]`.
Resets the cursor to block 0 / bit 0. Detail: backend `docs/reporting-protocol.md` section 1.

### 2.2 Per-frame streaming

`RADETransmitStep::execute()` (`BE/pipeline/RADETransmitStep.cpp:~150-215`):

1. 16 kHz mic samples are buffered, `lpcnet_compute_single_frame_features` produces 36
   floats per 10 ms frame.
2. Once `rade_n_features_in_out()` floats are collected (4 vocoder frames x 36 = 144):
   ```cpp
   if (textPtr_ != nullptr)
       rade_tx_set_data_symbol(dv_, rade_text_tx_next_symbol(textPtr_));
   numOut = rade_tx(dv_, radeOut_, &featureList_[0]);
   ```
3. Real part x `RADE_INT16_SCALE` (16384) -> int16 output.

`rade_text_tx_next_symbol` (`BE/pipeline/rade_text.cpp:837-852`, `1012-1030`) returns
`bit ? -1.0f : +1.0f` for `tx_text[block][bit]`, advances the bit, and at 112 bits moves to the
next block (mod `tx_num_blocks`). It **never stops and never resynchronises**: the cursor keeps
running across PTT on/off. It is only reset by calling `rade_text_generate_tx_string` again.

### 2.3 End of over

`restartVocoder()` (`BE/pipeline/RADETransmitStep.cpp:~220-245`) calls `rade_tx_eoo()` and appends
200 ms of zeros (`NUM_SAMPLES_SILENCE`). In V2 the EOO is **six pilot-only OFDM symbols
(960 samples = 120 ms), no data** (`RC/src/rade_v2_ofdm.h:60-61`, `rade_v2_ofdm.c:84-109`).
The receiver uses it only as an end-of-over marker (`detect_eoo`, `rade_rx_v2.c:323`).
`rade_n_eoo_bits()` returns 0 for V2 (`rade_api.c:178-181`).

### 2.4 RX (for completeness)

`RADEReceiveStep` (`BE/pipeline/RADEReceiveStep.cpp:230-238, 291-295`): after each
`rade_rx()` that returns `> 0`, `rade_rx_get_data_symbol()` (soft value) -> `rade_text_rx_symbol`.
On loss of sync, `rade_text_rx_reset`. A completed message fires `OnRadeTextRx_`
(`GUI/freedv_interface.cpp:72-83`) into a FIFO; the GUI timer drains it
(`GUI/main.cpp:2090+`, see the reporting report).

---

## 3. How the data symbol rides in the RF signal (`rade_c`)

`RC/src/rade_tx_v2.c:73-102`:

- The V2 encoder takes `RADE_V2_FRAMES_PER_STEP = 4` feature frames of
  `RADE_V2_NUM_FEATURES = 21` floats: 20 speech features + **1 "auxdata" value**.
- `rade_tx_v2_process()` strips the 36-float padded vocoder features to 20 and writes
  `dst[20] = tx->data_symbol` into **each of the 4 frames** (same value 4 times).
- All 84 floats go through the neural encoder to a 56-dim latent `z`, which is OFDM-modulated
  (14 carriers, 2 symbols per modem frame, M=128, Ncp=32, `RADE_V2_NMF = 320` samples @ 8 kHz
  = **40 ms/frame**) and band-pass filtered (300-2700 Hz) unless `RADE_NO_TX_BPF`.
  There are no pilots in the data frames.
- `tx->data_symbol` is initialised to `-1.0f` (`rade_tx_v2_init`), and the value **persists**
  until changed: if you never call `rade_tx_set_data_symbol`, a constant `-1.0` is sent.
- RX (`RC/src/rade_rx_v2.c:285-312`): the decoder outputs 4 frames x 21 values; only frame 0's
  21st value is kept as `rx->data_symbol`, a soft float (sign = bit, magnitude = confidence).
  It is valid only after a `rade_rx()` that returns `> 0`.

Consequences:
- Rate = 1 bit per 40 ms = **25 bit/s**, fixed by the modem frame, not tunable.
- It is not a separate sub-carrier or side channel; it is an extra input dimension of the
  speech autoencoder, so the receiver's soft value has no calibrated SNR/LLR scale
  (`rade_text` treats it as a BPSK amplitude with a fixed noise variance guess).
- Its quality depends on the neural net, the channel, and AGC (`rade_rx_set_agc`).
- Because the data symbol is injected with the speech features, it is sent only while the
  TX chain is producing frames (voice, voice keyer, tune-with-features), at the cadence of
  the audio feed.
- Not changed by anything in the GUI: no per-over callsign refresh; there is no way to change
  the callsign mid-over except calling `setReliableText` again, which restarts the cycle at block 0.

### Time to first callsign (my arithmetic from 25 bit/s, not measured)

| Message | Blocks | One full cycle | Notes |
|---|---|---|---|
| up to 8 chars (e.g. `K1ABC`) | 1 | 112 bits = 4.5 s | receiver needs a full 112-symbol window, then the rotation sweep (~14 calls) |
| 9-16 chars (e.g. `VE3/KG6AOV/MM` = 13) | 2 | 9.0 s | block 0 required to start reassembly |
| 25-32 chars | 4 | 17.9 s | |

So the callsign is not available until roughly 5-10 s of continuous good-sync reception, even
though it is "continuous". V1 delivered it only after the over ended.

---

## 4. What `rade_c` itself provides

From `RC/src/rade_api.h` / `RC/RadeAPIUse.md` (identical on upstream `main`):

| API | Role for text |
|---|---|
| `rade_open(model, flags)` with `RADE_MODE_V2` (0x10) | selects V2 |
| `void rade_tx_set_data_symbol(r, float +/-1.0)` | **V2 TX text channel.** Set before each `rade_tx()`; no-op on V1 |
| `float rade_rx_get_data_symbol(r)` | **V2 RX text channel.** Soft value after `rade_rx()` returns > 0; returns `0.0f` on V1 |
| `rade_tx_eoo(r, out)` / `rade_n_tx_eoo_out(r)` | EOO; works for V1 and V2, V2 EOO has no data (960 samples) |
| `rade_n_eoo_bits(r)` | 0 on V2 |
| `rade_tx_set_eoo_bits(r, bits)` | V1 only; **no V2 guard** (writes the V1 `tx` state, `rade_api.c:188-192`). Do not call on a V2 context |
| `rade_rx_set_agc` | V2 input AGC (default on) |

What `rade_c` does **not** have: any text/callsign/packet/CRC/FEC code. Its own test
`RC/src/rade_v2_text_test.c` demonstrates the raw channel: it repeats `"hello world"` as 88 raw
MSB-first bits (`+1`=1, `-1`=0) via `rade_tx_set_data_symbol`, runs TX->RX in memory, and does a
sliding search for the string after skipping 60 acquisition symbols, with **no FEC or CRC and
no framing**. It passes on a clean channel only, as a smoke test. Its sibling
`rade_v1_text_test.c` covers the V1 EOO path.

---

## 5. Limits of the current implementation

1. **Alphabet**: `0-9`, `A-Z`, `/` only. Everything else is silently dropped (`-`, `.`, `_`, spaces,
   lowercase is uppercased). No portable/`P` suffix punctuation.
2. **Length**: 32 characters max (4 blocks x 8). GUI also caps at 32.
3. **Throughput**: 25 bit/s raw. LDPC(112,56) is rate 1/2, so about 12.5 bit/s of payload, and one
   8-character block needs 112 symbols = 4.5 s on air.
4. **Set once at start**: callsign is read only at modem start. Changing it in Settings while
   running has no effect until Stop/Start.
5. **Reporting off => no text** (`usingReliableText = reportingEnabled`). A station with reporting
   disabled transmits a constant `-1.0` data symbol and cannot be identified by receivers.
6. **No identification in the EOO**: if you stop talking, the callsign stops too; receivers who
   joined in the last few seconds may never decode it.
7. **Free-running cursor**: block phase is not aligned to PTT; each new over means the receiver
   must re-sweep. Not harmful, just slower.
8. **No other fields**: no grid, no software version, no mode flags on air. All of that comes
   from the Reporter server (auth payload) instead.
9. **Fixed error-correction margin**: single LDPC rate, CRC-8, "unique winner" rule and a
   10-iteration convergence limit. Tuned for HF SNRs where RADE itself syncs; no test in this
   tree measures callsign decode rate vs SNR (`test/test_rade_reporting.sh` exists; I did not run it).
10. **Concurrency**: `rade_text_tx_next_symbol` and `rade_text_generate_tx_string` share
    `tx_text`/cursor with no lock. `generate` is called from the UI thread while the audio thread
    may be inside `next_symbol` on a running TX. Today this is only called at modem start (before
    TX), so it is latent, but changing the callsign live would make it a race.
11. **Mode mismatch is silent**: a V1 receiver ignores V2 data symbols and vice versa; nothing
    announces which text scheme is in use.

---

## 6. Assessment: implementing callsign TX directly on `rade_c`

### 6.1 What is the minimum that works

```c
#include "rade_api.h"

rade_initialize();
struct rade *r = rade_open("", RADE_MODE_V2);

// per modem frame, before every rade_tx():
rade_tx_set_data_symbol(r, next_bit_as_plus_minus_one());
int n = rade_tx(r, tx_iq, features_144_floats);

// end of over:
int ne = rade_tx_eoo(r, eoo_iq);          // 960 samples, no data

// RX:
n_out = rade_rx(r, feat_out, &has_eoo, NULL, rx_in);
if (n_out > 0) sym = rade_rx_get_data_symbol(r);   // soft +/-
```

`rade_c` cannot do more than that. A consumer needs a **text layer on top** that turns a callsign
into a stream of +/-1.0 bits and the received soft stream back into a callsign. Options:

| Option | Effort | Pros | Cons |
|---|---|---|---|
| A. **Keep `rade_text` from freedv-backend** (current design) | none | Already LDPC+CRC+interleave, multi-block, rotation sweep, tests in backend `main` | Lives in `freedv-backend`, tied to its `ldpc_*` and `ulog` code; a standalone app using only `rade_c` must vendor it |
| B. **Raw ASCII/Varicode like `rade_v2_text_test.c`** | tiny | Trivial, fits the library's own test | No FEC/CRC/sync: unusable on real channels, no framing, false decodes |
| C. **Vendor a small subset**: `rade_text.{h,cpp}` + `ldpc_encode/decode` (+ HRA_56_56 matrix) | small-medium | Keeps wire compatibility with current V2 stations, self-contained | Must preserve bit-exact format (see 6.2) |
| D. **New text scheme in `rade_c` itself** (e.g. `rade_text_*` API in the library) | medium-large, needs upstream agreement | One implementation for all clients; could be versioned and tested next to the NN; could carry grid/version | Breaks compatibility unless the format is kept; upstream decision |
| E. **Repeat the callsign more often / use multi-field blocks** | medium | Faster ID, extra fields | Format change, reduces compatible receivers |

Recommendation: **C now (compatible), D as a follow-up if the maintainers want the text layer in
the library.** Option B only for bring-up tests.

### 6.2 Wire-compatibility checklist (what any TX implementation must reproduce)

From `BE/pipeline/rade_text.cpp` (and documented in backend `docs/reporting-protocol.md` section 1):

- Alphabet mapping: null=0, `0`-`9`=1-10, `A`-`Z`=11-36, `/`=37.
- 8 chars/block, base-38, `acc = acc*38 + c`, 42 bits.
- 56-bit payload LSB-first fields: CRC8 @0 (8), last_block @8 (1), block_index @9 (2),
  chars @11 (42), reserved @53 (3).
- CRC-8: poly 0x1D, init 0, MSB-first, no reflection, no xorout, over 9 bytes
  `[block_index | last_block<<2, c0..c7]`.
- LDPC(112,56), `HRA_56_56`, systematic `[s|p]`, parity via bidiagonal forward substitution.
- Interleaver: `out[(37*i) % 112] = in[i]`.
- Mapping: bit 1 -> -1.0, bit 0 -> +1.0, one bit per `rade_tx()` call, blocks cycled
  0..N-1 forever.
- TX call order every frame: `rade_tx_set_data_symbol()` then `rade_tx()`.

### 6.3 Integration points and pitfalls

1. **Call order and cadence**: exactly one `rade_tx_set_data_symbol` per `rade_tx`. The GUI
   does it inside the 144-float accumulation branch of `RADETransmitStep::execute`. A different
   frontend must do the same or the bit rate (and receiver timing) will be wrong.
2. **Thread safety**: add a lock-free hand-off (e.g. double buffer or atomic pointer swap) if the
   callsign can change while transmitting.
3. **Don't touch V1 APIs on V2**: `rade_tx_set_eoo_bits` has no guard.
4. **Reset policy**: decide whether to reset the cursor at PTT-down so the receiver sees block 0
   immediately (faster first decode, ~0 to 4.5 s saved on average). The current code does not.
5. **Keep text on when reporting is off?** Current coupling `usingReliableText = reportingEnabled`
   means non-reporting stations are anonymous. Decouple "send my callsign" from "send reports".
6. **Silence/idle frames**: confirm the data symbol is still sent when the mic is silent (it is,
   because features of silence still go through `rade_tx`; I did not verify receiver behaviour).
7. **Testing**: reuse the structure of `rade_v2_text_test.c` but run the real text layer end to
   end (AWGN/MPP via the ctest channel tools in `rade_c`) and record decode time/probability vs SNR.
   The backend's tests for `rade_text` only exist on `freedv-backend` `main` (not on the tag in
   this build), so confirm they are included when pinning.
8. **Version coupling**: `rade_c` is pinned by branch name `dr-macos-ci` in
   `BE/../cmake/BuildRADE.cmake` (a moving branch); pin a commit hash.

### 6.4 If the aim is a bigger redesign

Things `rade_c` would need or that the text layer should add, ranked by value:

1. Move or duplicate `rade_text` into a library with a stable, versioned API and unit tests (D).
2. Add a `rade_text` header/version bit in the 3 reserved bits per block so future formats can be
   distinguished.
3. Optional fields: grid square (4-6 chars) and a mode/software tag, sent as extra blocks.
4. Faster ID at start of over: reset cursor at PTT-down; optionally send block 0 twice.
5. Expose a receive confidence (LDPC iterations, number of agreeing cycles) so the GUI can gate
   reports.
6. Export `rade_n_data_bits_per_second()` or similar from `rade_c` so frontends do not hardcode
   25 bit/s.

---

## 7. File index

| Topic | Location |
|---|---|
| TX streaming call | `BE/pipeline/RADETransmitStep.cpp` (data-symbol call inside `execute`) |
| EOO | same file, `restartVocoder()`, `eooLengthInSamples()` |
| RX data-symbol call, reset on sync loss | `BE/pipeline/RADEReceiveStep.cpp:230-238, 291-295` |
| Text codec | `BE/pipeline/rade_text.{h,cpp}` |
| GUI set callsign, max length | `GUI/main.cpp:2519-2525`, `GUI/defines.h:134` |
| `usingReliableText` plumbing | `GUI/freedv_interface.cpp:116-172, 290-297` |
| `rade_c` data-symbol API | `RC/src/rade_api.h`, `rade_api.c:275-284` |
| `rade_c` TX/RX internals | `RC/src/rade_tx_v2.c:73-106`, `rade_rx_v2.c:285-316` |
| V2 frame/EOO constants | `RC/src/rade_v2_ofdm.h:55-65` |
| `rade_c` raw text test | `RC/src/rade_v2_text_test.c` |
| `rade_c` API doc | `RC/RadeAPIUse.md` (sections "V2: BPSK data symbol") |
| Pin | `build_linux/_deps/freedv_backend-src/cmake/BuildRADE.cmake` (`GIT_TAG dr-macos-ci`) |
