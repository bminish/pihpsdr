# Documentation

**RADE**
- [rade/](rade/README.md) - native RADE V1/V2 in piHPSDR: what it is, what it touches, why. Start here.
- [diversity-rade.md](diversity-rade.md) - the RADE V1 diversity reference: design record.
- [diversity-radeV2-cp.md](diversity-radeV2-cp.md) - RADE V2 diversity: the cyclic-prefix tracker, its evidence, the engine hook, and how to evaluate it on air.
- [diversity-rade-auto.md](diversity-rade-auto.md) - a combined RADE V1/V2 correlator: the plan, and Stage 0 (which detector locks on what, over 171 captures).

**WDSP 2.20, binaural, CW**
- [wdsp220-summary.md](wdsp220-summary.md) - since WDSP 2.20: what was done, this build, and the operator's tests in order. Then the [plan](wdsp220-plan.md) and the [benchmark](wdsp220-bench.md) of its null estimator against our engine.
- [binaural/](binaural/README.md) - the ear split, Link AGC and Balance ATT.
- [cw.md](cw.md) - CW keying and side tone: index of the CW documents. [synth-sidetone/](synth-sidetone/README.md) is the patch series' own page.

**Our changes to piHPSDR**
- [branches.md](branches.md) - what each branch is for, and where old work goes.
- [changes.md](changes.md) - the master register of local changes (LC), with [open items](changes/open-items.md), [settled decisions](changes/settled-decisions.md), [tooling](changes/tooling.md) and [history](changes/history.md).
- [test-findings.md](test-findings.md) - what each capture taken on the radio showed.
- `archive-recordings/` in the tree root (symlink, not in git) - the recordings from before 2026-12-30 and the RADE captures up to 2027-01-02, shared with `~/sdr/bm-pihpsdr`: see its `README.md` and `CATALOGUE.csv`.
- [menu-notes-dl1ycf.md](menu-notes-dl1ycf.md) - what is still to discuss with dl1ycf.

**Reference**
- [WDSP_Guide_Rev_2_2_0.md](WDSP_Guide_Rev_2_2_0.md) - WDSP 2.2.0 condensed: every call, its ranges and defaults, with the manual's section numbers.
- [TCI_PROTOCOL.md](TCI_PROTOCOL.md) - the TCI server and how it compares with the published protocol.
- [archive/](archive/README.md) - finished work: auto diversity (TEST branch), the RADE plan and progress log.
