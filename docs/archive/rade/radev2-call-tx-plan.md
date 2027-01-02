# Plan: standalone, wire-compatible RADE V2 callsign TX (no changes to `rade_c`)

Written 2026-10-16. Follows [radev2-call-tx.md](radev2-call-tx.md) (how it works today) and
[rade3_reporting.md](rade3_reporting.md) (reporting). Based on source reading only; nothing here has been
built or run.

Requirements from the brief:
- Do **not** modify `rade_c`; stay current with it.
- Use another `rade_c` branch only if it is more current **and** has better text support.
- The callsign never changes.
- A standalone and compatible implementation is needed now.

Labels: `GUI/` = `/home/bminish/sdr/freedv-gui3/src/`;
`BE/` = `/home/bminish/sdr/freedv-gui3/build_linux/_deps/freedv_backend-src/src/`
(`tmiw/freedv-backend`, tag `ms-radev2-build-fix`, `2a55f03`);
`RC/` = the `rade_c` checkout used by the build (`b3e3748`).

---

## 1. Is there a better `rade_c` branch? No.

I fetched all 15 branches of <https://github.com/freedv/rade_c> and compared them.

| Finding | Detail |
|---|---|
| Newest | `main` = `c8a3dc1` (2026-10-07), a merge of PR #25 (`dr-macos-ci`). The build pins `dr-macos-ci` at `b3e3748`. |
| API identical | `rade_api.h/.c`, `rade_tx_v2.c`, `rade_rx_v2.c` are byte-identical between pinned, `main` and `dr-tx-bpf`/`dr-win-dll`/`dr-ci-radae-main-v2`. The other branches (`dr-v2-agc-fix`, `dr-loss-delay`, `dr-v2-rx-gain`, `fix-v2-rx-timing-adj`, `dr-v2-status`, ...) differ in those four files, and all are older than `main`. I did not review those diffs line by line, but none adds text or callsign code (see next row). |
| Text support | The only text-related files in any branch are `rade_v1_text_test.c` and `rade_v2_text_test.c`. No branch has a callsign/text codec, FEC, CRC or framing. |
| Newer-and-better? | None. There is nothing to switch to. |

Conclusion: stay on `main`/the pinned commit; the V2 data channel in `rade_c` is exactly three
calls, and the text layer must come from outside the library regardless.

What we depend on from `rade_c` (the whole contract):

```c
rade_open(model, RADE_MODE_V2 | ...)        // select V2
rade_tx_set_data_symbol(r, +1.0f | -1.0f)   // before every rade_tx()
rade_rx_get_data_symbol(r)                  // after every rade_rx() that returns > 0
// implicit: one modem frame = rade_n_tx_out(r) = 320 samples @ 8 kHz = 40 ms  -> 25 sym/s
```

---

## 2. What the callsign being constant buys us

The existing `rade_text` codec is built for a mutable string (`rade_text_generate_tx_string`
can be called any time, shares `tx_text`/cursor with the audio thread, no lock). If the callsign
never changes we can drop all of that:

- **Compute the whole transmit bitstream once at construction** into an immutable table of
  `numBlocks x 112` bits (max `4 x 112 = 448` bytes).
- **No mutex, no atomics for the text itself.** The audio thread only reads the table and owns
  the cursor. The data race I flagged (UI thread `generate` vs audio thread `next_symbol`)
  disappears by construction.
- **No setter.** A changed callsign means constructing a new object (or restarting the modem,
  which is already what the GUI requires).
- **Zero allocation / zero logging in the RT path** (`ulog` calls in
  `BE/pipeline/rade_text.cpp:1003` run inside `generate`, not `next_symbol`, but the module still
  links `ulog`; the new core won't).
- **Optional: the table can be a `constexpr` for a build-time callsign** (not needed, listed
  as a possibility).

---

## 3. Phases

### Phase 0 - quick wins on the code we already have (no new module)

Small, safe, independent of everything else. These fix real behaviour gaps even if Phase 1 never happens.

| # | Change | Where |
|---|---|---|
| 0.1 | **Decouple "send my callsign" from "reporting enabled"**: pass `usingReliableText` as `callsign != ""` for TX (RX can stay tied to reporting). Today a station with reporting off transmits a constant `-1.0` and is anonymous. | `GUI/main.cpp:2519-2525`, `GUI/freedv_interface.cpp:116-172` |
| 0.2 | **Validate the callsign at entry** against the on-air alphabet (`0-9 A-Z /`, <= 32 chars) instead of silently dropping characters in `convert_string_to_ota_chars_`. Offer upper-casing. | Options dialog / setup wizard (`GUI/gui/dialogs/dlg_options.cpp:384`, `dlg_setup_wizard.cpp:435`) |
| 0.3 | **Log what is actually sent** (the normalised OTA string and block count) at modem start. | `GUI/freedv_interface.cpp:290` |
| 0.4 | Fix the "reset cursor at PTT-down" behaviour (see 4.5). Needs a backend hook; do in Phase 1 if no backend change is wanted now. | |

### Phase 1 - standalone TX module `radetext_tx` (this plan's core)

A new, dependency-free C++17 module that produces **bit-for-bit the same stream** as
`rade_text_tx_next_symbol()`, plus a 30-line adapter to `rade_c`. Details in sections 4-6.

### Phase 2 - RX (separate decision)

The RX half is ~600 of the 1044 lines in `rade_text.cpp` (sliding window, rotation sweep,
combining, confirm logic) and is where decode quality lives. Recommendation: **keep the backend's
RX unchanged for now**; revisit only if you want to own it (section 8).

---

## 4. Phase 1 design: `radetext_tx`

### 4.1 Layers

```
 +-----------------------------+   no rade_c, no ulog, no threads, std C++ only
 | radetext_core               |   alphabet, base-38 pack, CRC-8, payload layout,
 |  (pure functions)           |   LDPC(112,56) encode, interleave, bit/symbol mapping
 +--------------+--------------+
                |
 +--------------v--------------+   immutable after construction
 | RadeTextTx                  |   builds table[blocks][112]; owns cursor;
 |  float nextSymbol()         |   RT-safe: no alloc, no locks, no logs
 +--------------+--------------+
                |
 +--------------v--------------+   only file that includes rade_api.h
 | rade_c adapter              |   rade_tx_set_data_symbol(r, tx.nextSymbol())
 +-----------------------------+   + version/cadence guards
```

The core never includes `rade_api.h`, so it builds and tests without the neural-net library.
The adapter is the only coupling to `rade_c`, and it only uses the public API.

### 4.2 Public API (sketch)

```cpp
namespace radetext {

struct Normalised {            // result of canonicalising a callsign
    std::string text;          // what will actually go on air (<= 32 chars, uppercase, 0-9A-Z/)
    bool        modified;      // true if anything was dropped/uppercased/truncated
};
Normalised normalise(std::string_view callsign);       // same rules as convert_string_to_ota_chars_

class Tx {
public:
    explicit Tx(std::string_view callsign);            // normalises + builds the table once
    float   nextSymbol() noexcept;                     // +1.0f / -1.0f, one per modem frame
    void    restart() noexcept;                        // cursor -> block 0, bit 0 (see 4.5)
    int     numBlocks() const noexcept;
    std::string_view text() const noexcept;            // normalised string on air
    // test hooks
    const std::array<uint8_t,112>& block(int i) const; // interleaved bits as transmitted
private:
    std::array<std::array<uint8_t,112>,4> table_;
    int blocks_, blk_ = 0, sym_ = 0;
};

} // namespace radetext
```

Single-threaded ownership: the audio thread owns `Tx`. `restart()` is called from the same
thread (the TX step) - e.g. on the first frame after PTT-down, derived from the existing TX
state, not from the UI thread.

### 4.3 Algorithm (must match `BE/pipeline/rade_text.cpp` exactly)

Per block `b` of `N = clamp(ceil(len/8), 1, 4)` (an empty string still yields 1 block of 8 nulls):

1. **Chars**: map `0-9 -> 1-10`, `A-Z/a-z -> 11-36`, `/ -> 37`, drop everything else, stop at 32.
   Block `b` takes chars `8b..8b+7`, zero-padded.
   (`rade_text.cpp:337-364`)
2. **Pack**: `acc = 0; for i in 0..7: acc = acc*38 + c[i]` (first char most significant), 42 bits.
   (`rade_text.cpp:402-410`)
3. **CRC-8**: poly `0x1D`, init `0x00`, MSB-first, no reflect, no xorout, over the 9 bytes
   `[ b | (last ? 4 : 0), c0..c7 ]`. (`rade_text.cpp:456-486`)
4. **Payload** (56 bits, every field LSB-first, bit array indices):
   CRC `[0..7]`, last-block flag `[8]`, block index `[9..10]`, packed chars `[11..52]`, reserved `[53..55] = 0`.
5. **LDPC(112,56)**, systematic `[s | p]`: `p[i] = parity(H_a[i] & s) XOR p[i-1]` (`p[-1] = 0`),
   `H_a` = left 56 columns of `HRA_56_56` (`BE/pipeline/HRA_56_56.h`), right half is
   lower-bidiagonal. (`BE/pipeline/ldpc_code.h:94-121`)
6. **Interleave**: `out[(37*i) mod 112] = codeword[i]`. (`rade_text.cpp:494-501`)
7. **Stream**: symbol = `bit ? -1.0f : +1.0f`; per call advance bit; after bit 111 go to block
   `(b+1) mod N`, bit 0. Endless. (`rade_text.cpp:1012-1030`)

For TX only, `H_a` fits in 56 `uint64_t` bitmasks (one per parity row), so the encoder is ~15 lines and the
module does not need `LDPCCode<>` or the 112-column matrix. A generator script derives the masks
from `HRA_56_56.h`, and a unit test asserts `H_a` and the bidiagonal right half equal the
original matrix, so a future matrix change cannot slip by.

### 4.4 `rade_c` adapter and guards

```cpp
// radetext_rade_adapter.cpp  (only file including rade_api.h)
inline void feedTxFrame(struct rade* r, radetext::Tx& tx) {
    rade_tx_set_data_symbol(r, tx.nextSymbol());   // then the caller does rade_tx(...)
}
```

Startup guards (log + disable text, never crash; do not patch `rade_c`):

| Guard | Why |
|---|---|
| `flags & RADE_MODE_V2` | `rade_tx_set_data_symbol` is a silent no-op on V1; text must not be assumed |
| `rade_n_tx_out(r) == 320` and `RADE_MODEM_SAMPLE_RATE == 8000` | the 25 sym/s cadence the receiver sweep assumes |
| `rade_version()` major in an allow-list | `rade_c` bumps major on breaking API changes |
| Never call `rade_tx_set_eoo_bits` on V2 | no V2 guard in `rade_c` (`RC/src/rade_api.c:188-192`) |

### 4.5 Behaviours to decide (all compatible with existing receivers)

| Topic | Current | Proposal |
|---|---|---|
| Cursor at PTT-down | free-running across overs | `restart()` on the first TX frame of each over. Receivers already tolerate arbitrary phase (they sweep), and `rade_text_rx_reset()` runs on sync loss, so a restart cannot confuse them. Expected benefit is **small and only for multi-block callsigns (> 8 chars)**: for a single block the receiver decodes any rotation of the cycle, so phase does not matter (time to first decode is about window fill 4.5 s + sweep ~0.6 s either way). For 2-4 blocks the receiver needs block 0 to start reassembly, so a deterministic start at block 0 can shorten the wait if the receiver syncs early in the over, but it cannot know where the transmitter is in its cycle, so the gain depends on acquisition delay. (An earlier draft of this plan claimed "up to 4.5 s saved"; that was overstated.) **Needs RX test** (6.3) before enabling. Default off until measured. |
| Empty callsign | block of null chars with valid CRC (decodes to empty string) when `generate` is called with `""`; constant `-1.0` if never called | Send constant `-1.0` and do not construct `Tx`; log a warning once. Matches today's "reporting off" behaviour. |
| Invalid chars | silently dropped | Reject in UI (Phase 0.2). The module still normalises identically for compatibility; `Normalised::modified` lets the caller warn. |
| Callsign > 32 chars | truncated | Same; UI max length already 32. |
| Lowercase | uppercased | Same. |
| Idle / tune / voice keyer | whatever feeds `rade_tx` | Text is sent whenever frames are sent. Confirm Tune also feeds the step. |

### 4.6 Where it lives and the one integration seam

`RADETransmitStep` is **backend** code (`BE/pipeline/RADETransmitStep.{h,cpp}`), constructed with a
`rade_text_t` and calling `rade_text_tx_next_symbol(textPtr_)` directly (line ~190). So Phase 1 needs
a small backend change but **no `rade_c` change**:

- Option A (recommended): add `radetext_tx` to the backend (e.g. `src/pipeline/radetext/`) and give
  `RADETransmitStep` a tiny source abstraction, e.g. a `std::function<float()>` or an
  `ITextSymbolSource` it calls instead of `rade_text_tx_next_symbol`. The old `rade_text_t`
  path becomes one implementation, the new immutable `Tx` another. Keeps RX untouched.
- Option B: keep the C API (`rade_text_create`, `rade_text_generate_tx_string`,
  `rade_text_tx_next_symbol`, ...) and re-implement it on the new core. Zero call-site change, but
  the old file would be replaced rather than coexist.
- Option C: GUI-only. Make the GUI pass its own object through `FreeDVInterface::start`. Not
  possible today without touching `RADETransmitStep`, since it takes `rade_text_t` only.

---

## 5. Staying current with `rade_c`

1. **Pin a commit, not a branch**: `BuildRADE.cmake` uses `GIT_TAG dr-macos-ci` (moving). Change to
   `c8a3dc1` (upstream `main` today) or `b3e3748` and bump deliberately.
2. **Contract test in CI** on every bump, built only from the public header: for a V2 context,
   `rade_n_tx_out == 320`, `rade_nin_max`, and an end-to-end loopback (7.3) that must decode the
   golden callsign. If `rade_c` changes frame size, the data-symbol semantics or removes the calls, this fails
   loudly.
3. **Scheduled job** (weekly) that builds against `rade_c` `main` and runs the contract test; failure
   opens an issue instead of blocking builds.
4. **No source patches, no vendored copy** of `rade_c`; link the built `librade`.
5. Watch for upstream adding a text API. If `rade_c` ever ships one, compare wire formats against the
   golden vectors; migrate only if bit-identical or if the maintainers define a new version marker.

---

## 6. Compatibility verification plan

Goal: prove that the new TX is indistinguishable from the old on the wire, and that existing receivers
decode it.

### 6.1 Oracle

Treat `BE/pipeline/rade_text.cpp` at the pinned backend commit as the reference. Build a tiny tool
(`radetext_dump`) that links the **old** `rade_text` and dumps, for each test callsign, the full
cycle: `numBlocks` x 112 symbols as `+1/-1`. Check the resulting files into the new module's
`test/golden/`.

Test callsigns: `K1ABC`, `VK3XYZ`, `W1AW/P`, `VE3/KG6AOV/MM` (13 chars, 2 blocks), an exactly-8-char
call, an exactly-16, a 32-char string, a 33-char string (truncation), lowercase `k1abc`, a string
with invalid chars (`K1-ABC.`), and `""`.

### 6.2 Unit tests (core, no `rade_c`)

| Test | Check |
|---|---|
| alphabet | mapping table, case, drop rules, truncate at 32 |
| base-38 pack/unpack | round trip over random 8-tuples and the extremes (`/` x8) |
| CRC-8 | known vectors from the oracle plus single-bit error detection |
| payload layout | bit positions LSB-first, reserved bits zero |
| LDPC | encoded word satisfies `H c = 0` for all rows of the original `HRA_56_56`; equals oracle encode |
| interleave | permutation property + equals oracle |
| stream | `nextSymbol()` sequence equals golden for >= 3 full cycles per callsign, including block wrap |
| `restart()` | cursor reset |
| `H_a` masks | equal to the matrix in `HRA_56_56.h` |

### 6.3 Cross-compatibility (new TX -> old RX)

Reuse `BE/pipeline/test/RadeTextSim.cpp` (461 lines, compiles `rade_text.cpp` directly) and
`RadeTextOtaSim.cpp`: feed new-TX symbols through the AWGN/fading models into the **old** RX
(`rade_text_rx_symbol`), and require the callback string to equal the normalised callsign. Run at
several SNRs and compare time-to-decode and decode rate against old-TX -> old-RX. Pass criteria:
statistically indistinguishable (same RX, same bits, so it should be identical; the test is a
safety net for the table construction). Repeat with `restart()` enabled mid-stream to justify 4.5.

### 6.4 End-to-end with the real modem

Extend the structure of `RC/src/rade_v2_text_test.c` (as a test in our tree, not in `rade_c`):
`rade_open(RADE_MODE_V2)`, silence features, per frame
`rade_tx_set_data_symbol(tx.nextSymbol())`, `rade_tx`, then `rade_nin`/`rade_rx`, feed
`rade_rx_get_data_symbol` into the old `rade_text_rx_symbol`, require the callsign. Then repeat
through a channel simulator (`rade_c` ships AWGN/MPP/MPG/MPD tools) to confirm the neural-net path
does not alter the result relative to the old TX. The GUI-level script `test/test_rade_reporting.sh` is
the existing hook for a full app test.

### 6.5 Drift guard

CI job that rebuilds the oracle from the pinned backend commit and compares against the checked-in
golden files, so any change to the old format is noticed.

---

## 7. Work breakdown (deliver the first step first)

| Step | Output | Depends on |
|---|---|---|
| 1 | `radetext_dump` oracle tool + golden vectors | pinned backend build |
| 2 | `radetext_core` + unit tests (6.2) green against golden | 1 |
| 3 | `RadeTextTx` + adapter + guards; cross-compat sim (6.3) | 2 |
| 4 | Seam in `RADETransmitStep` (Option A) behind a build/config flag, old path as default | 3 |
| 5 | End-to-end test (6.4); enable by default | 4 |
| 6 | Phase 0 UI/config work (callsign validation, decouple from reporting) | independent |
| 7 | `restart()` at PTT-down evaluated and enabled if 6.3 shows no regression | 5 |
| 8 | Pin `rade_c` to a commit; add contract + weekly job (section 5) | independent |

Step 1-2 are the first deliverable: they need nothing from the GUI and produce the golden data that every
later step is checked against.

Rough sizes (my estimates): core ~250 lines, `Tx` ~80, adapter ~40, tests ~500, oracle tool ~60.

---

## 8. RX (Phase 2) options, for later

| Option | Notes |
|---|---|
| Keep backend `rade_text` RX as is (recommended) | Already tested (backend `main` has `RadeTextUnitTest`, `RadeTextSim`, ldpc tests; the pinned tag has the same files under `src/pipeline/test`). Only shares the *format* with the new TX, not code. |
| Vendor RX into the same standalone module | Needs `ldpc_decode` + `LDPCCode` (287 lines) + the 600-line RX state machine. Gains single ownership; costs a large port plus re-validation of decode performance. |
| Redesign the RX | Only worthwhile with new requirements (confidence output, faster ID, extra fields). Not part of this plan. |

Because TX is table-driven and RX is untouched, Phase 1 does not change what receivers need to do.

---

## 9. Risks

| Risk | Mitigation |
|---|---|
| Subtle format divergence (bit order, padding of short blocks, empty-string case) | Oracle golden vectors from the real implementation; exhaustive unit tests; drift guard |
| `rade_c` changes frame cadence or semantics | Startup guards, contract test, pinned commit, weekly main build |
| Backend seam conflicts with maintainers' direction | Option A is additive (old path stays the default until step 5) |
| `restart()` hurts RX combining | Gate behind a flag until 6.3 and 6.4 prove no regression |
| Licence | `HRA_56_56.h` and `ldpc_code.h` carry a BSD-style header from the backend author; keep the headers and attribution in any copied file |
| Callsign "never changes" assumption broken later | Construct a new `Tx` at modem restart (already how the GUI behaves); no live setter is offered on purpose |
| Not validated on air | Everything above is source analysis. Real-radio decode rates are untested here |

---

## 10. Decision needed from you

1. Integration seam: Option A (additive abstraction in `RADETransmitStep`), B (re-implement the C API),
   or leave `RADETransmitStep` alone and do Phase 0 only?
2. Should Phase 0.1 (send callsign even when reporting is off) ship now?
3. Enable `restart()` at PTT-down, if tests support it?
