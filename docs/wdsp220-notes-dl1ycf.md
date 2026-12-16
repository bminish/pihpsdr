# WDSP 2.20 in upstream/TEST: notes for dl1ycf (draft, NOT SENT)

**Status: draft, kept for later. Not to be sent, or turned into a PR, until the owner decides.**
We are early: nothing below has been run on air, and the estimator isn't wired into pihpsdr yet.
Before sending, re-check every statement against dl1ycf's tree as it is then, since he may already
have changed it. Each finding carries the commands that reproduce it.

Written 2026-12-16 against `upstream/TEST` `c50a2115` ("Update to WDSP version 2.20") and TAPR
`OpenHPSDR-wdsp` `92e842f` ("Release Version 2.2.0"), source in `wdsp 2.2.0/Source`.

## 1. `anull.c` is not in the tree

**What:** WDSP 2.20 adds the Adaptive Null Estimator (Guide §8.7). `wdsp/anull.h` is present, and
`comm.h` includes it. `wdsp/div.c` calls `anull_active()`, `anull_feed()` and `anull_weights()`
from `xdivEXT()`. `wdsp/anull.c`, which defines them and all of `create_anullEXT` / `SetEXTANULL*`
/ `GetEXTANULL*` (declared in `wdsp.h`), is not in the tree and not in `wdsp/Makefile`.

**Evidence:**

```sh
diff -rq --strip-trailing-cr "<TAPR>/wdsp 2.2.0/Source" wdsp      # "Only in TAPR: anull.c"
make -C wdsp && nm -u wdsp/div.o | grep anull                     # three U symbols
```

**Effect today: none.** pihpsdr links and runs, because nothing in `src/` calls the WDSP mixer
(`create_divEXT`/`xdivEXT`), so `div.o` is never pulled out of `libwdsp.a`. Checked: upstream/TEST
built with `GPIO=OFF AUDIO=PIPEWIRE`, no undefined references, no `anull` or `divEXT` symbol in the
binary.

**Effect later:** any use of `xdivEXT` or of the estimator's API fails to link. So does any other
program that links this `libwdsp.a` and calls the mixer.

**Was it deliberate?** Unknown. Don't assume an oversight: he may have left it out on purpose (size,
a worker thread, or not wanting the feature yet). The note should ask, not tell.

**The change, if he wants it:** add TAPR's `anull.c` unmodified (line endings as the rest of
`wdsp/`), plus one object line and its dependency line in `wdsp/Makefile`. Checked so far:

- it compiles on Linux (gcc, Fedora, x86-64) against his tree with `-Wall` and no warnings;
- every WDSP-internal symbol it uses (`wdsp_beginthread`, the semaphore and critical-section
  wrappers, `nnet` / `create_nnet_slot`, fftw plan wrappers, `hann`, `bessel_i0`) is already
  defined in his `libwdsp.a`;
- **not yet checked:** macOS build, Raspberry Pi (aarch64) build, run-time behaviour in pihpsdr,
  CPU on a Pi. All of these need doing before the note goes out (plan steps 2 and 6).

The estimator starts a worker thread per instance (`anull_worker`, named "Wanull"), and only in
`create_anullEXT` (`start_worker`, TAPR `anull.c:2413`; stopped in `destroy_anullEXT`, `:2426`).
Adding the file costs nothing at run time unless an instance is created.

## 2. Other differences from TAPR 2.2.0 (for the record, no action suggested)

- NR4 (`sbnr.c/h`, hooks in `RXA.c/h`, `comm.h`, the `wdsp.h` exports): his, as in earlier versions.
- Linux build files (`Makefile`, `make_calculus.c`, `make_interface.c`, `make_zetahat.c`,
  `zetaHat.bin`) are his. TAPR's `CMakeLists.txt`, `wdsp.rc`, `resource1.h`, `win/` aren't taken.
- `icfir.h`, `zetaHat.c`: whitespace and end-of-file newline only.
- The import commit's 312k-line stat is mostly line-ending/whitespace change (39k lines with
  `--ignore-cr-at-eol --ignore-all-space`). Only worth mentioning if line endings come up.

## 3. What could go with it later (only once measured)

If our evaluation (plan steps 5 to 7) shows the estimator is useful in pihpsdr, a second note could
offer the engine-side hook-up. That depends on results that don't exist yet. Leave it out of the
first note.

## Sending checklist

- [ ] Owner's go-ahead.
- [ ] Re-run the evidence commands on his current tree.
- [ ] Pi (aarch64) and, if possible, macOS build of `anull.c` checked.
- [ ] The note asks whether it was deliberate; no claims about his intent.
- [ ] Any patch is one file plus Makefile lines, on a `pr/` branch cut from `upstream/TEST`,
      pushed to `origin` only.
