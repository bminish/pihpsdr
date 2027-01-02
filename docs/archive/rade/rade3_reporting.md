# FreeDV Reporting: how it works today (RADEV2 branch and v1 / `master`)

Purpose: reference for the agent rewriting reporting. Describes what the code does now,
for **v2** (`ms-rade-v2` branch of `freedv-gui`, backend tag `ms-radev2-build-fix`) and
**v1** (`master` of `freedv-gui`, backend `main`), with limits, options, wire formats, and
defects/oddities found while reading. Written 2026-10-16.

Paths: `GUI/` = `/home/bminish/sdr/freedv-gui3/src/`.
`BE/` = `/home/bminish/sdr/freedv-gui3/build_linux/_deps/freedv_backend-src/src/`
(a FetchContent checkout of <https://github.com/tmiw/freedv-backend>, pinned by
`cmake/BuildFreeDVBackend.cmake`). Line numbers are for the v2 build unless marked (master).

The backend repo ships its own protocol write-up: `BE/../docs/reporting-protocol.md`
(on the v2 tag). It is accurate for v2 and good for Socket.IO details; this document
adds the GUI wiring, v1/v2 differences and the problems.

---

## 1. Summary of v1 vs v2

| Aspect | v1 (`master` + backend `main`) | v2 (`ms-rade-v2` + backend `ms-radev2-build-fix`) |
|---|---|---|
| FreeDV Reporter host | Config `Reporting/FreeDV/Hostname`, default `qso.freedv.org` | **Hardcoded `reporter-radev2.k6aq.net`** (`GUI/main.cpp:3798`); config hostname ignored |
| TLS | Config `Reporting/FreeDV/UseTls` (default true) | Same config, still honoured |
| Mode string sent | `700D`, `700E`, `1600`, `RADEV1`, else `unk` (`freedv_interface.cpp` (master) ~L52-66) | Always `RADEV2` (`GUI/freedv_interface.cpp:49-52`) |
| Modes supported | 700D/700E/1600/RADEV1, multi-mode RX | RADEV2 only |
| Callsign on air | 700D/E/1600: `reliable_text` (varicode-style); RADEV1: `rade_text` inside End-Of-Over (EOO) bits, **max 8 chars** | `rade_text` RADE V2: LDPC(112,56) blocks streamed continuously during TX, **up to 32 chars**, 38-char alphabet |
| TX callsign set | `setReliableText()` also sets EOO bits via `rade_tx_set_eoo_bits` (master `freedv_interface.cpp` ~L697-715) | `setReliableText()` calls `rade_text_generate_tx_string(ptr, str, len)` only (`GUI/freedv_interface.cpp:290-297`); symbols pulled per frame by `RADETransmitStep` |
| RX callsign | Single string, overwritten by callback (master) | Callback writes into a FIFO (`RELIABLE_TEXT_FIFO_SIZE`), `getReliableText()` drains it (`GUI/freedv_interface.cpp:72-114`) |
| Backend hardening | Tests (`BE/reporting/test/*`), CSV quoting, PSK thread join, `freeaddrinfo` fixes, null-safe `last_tx` | **Lacks all of those** (tag is 60 commits ahead / 5 behind `main`, but reporting files are older) |

Reporter objects, the IReporter interface, the callsign extraction/dedupe code in the
GUI timer, and the Socket.IO protocol are otherwise identical between v1 and v2.

---

## 2. Architecture

```
MainFrame (GUI/main.cpp)
  wxGetApp().m_sharedReporterObject : shared_ptr<FreeDVReporter>   (created at startup, lives across Start/Stop)
  wxGetApp().m_reporters            : vector<shared_ptr<IReporter>> (rebuilt each time the modem is started)
        CsvReporter | PskReporter | FreeDVReporter(shared) | UdpReporter
```

`IReporter` (`BE/reporting/IReporter.h`):

```cpp
freqChange(uint64_t hz);
transmit(std::string mode, bool tx);
inAnalogMode(bool);
addReceiveRecord(std::string callsign, std::string mode, uint64_t freqHz, signed char snr);
send();   // flush; called every 5 min by timer
```

Lifecycle:

1. **App/frame init**: `CallAfter(&MainFrame::initializeFreeDVReporter_)` (`GUI/main.cpp:1248`).
   Creates the `FreeDVReporter`, wires it to the Reporter dialog and QSY handler,
   pushes mode/frequency if the modem is already running, then `connect()`
   (`GUI/main.cpp:3791-3844`). The reporter connects even if the modem is stopped
   (it is then in "view" role if callsign/grid are empty, else it calls `hideFromView()`
   when the modem is not running).
2. **Modem start** (`GUI/main.cpp:2585-2715`): `m_reporters.clear()`, then if
   `reportingEnabled`:
   - If callsign or grid is empty -> modal error "Reporting requires a valid callsign and
     grid square" and **no reporters are added** (including CSV).
   - Else push, in order: `CsvReporter` (always), `PskReporter` (if
     `pskReporterEnabled`), the shared `FreeDVReporter` (if `freedvReporterEnabled`; also
     `showOurselves()` unless the user "hid" it), `UdpReporter` (if `udpBroadcastEnabled`).
   - Start a 5-minute `wxTimer` (`ID_TIMER_PSKREPORTER`, `GUI/main.cpp:2690`) that calls `send()` on every
     reporter (`GUI/main.cpp:1891-1896`). Only `PskReporter` does anything on `send()`.
   - Immediately push `transmit(mode, g_tx)` + `freqChange(reportingFrequency)` to all.
3. **TX state change** (`GUI/ongui.cpp:1590-1593`): `transmit(txModeStr, newTx)` to all reporters.
4. **Frequency change** from combo box or rig control (`GUI/ongui.cpp:457`, `2048`):
   `freqChange(reportingFrequency)` to all reporters.
5. **Analog toggle** (`GUI/ongui.cpp:1766-1771`): `inAnalogMode(bool)` -> FreeDV Reporter hides/shows
   self (skipped for the shared object if user manually hid it).
6. **Modem stop** (`GUI/main.cpp:2841-2844`): `m_reporters.clear()`; shared object `hideFromView()`.
7. **RX report generation**: in the periodic GUI refresh handler, `GUI/main.cpp:2090-2235`
   (details in section 3).

Config class: `GUI/config/ReportingConfiguration.{h,cpp}` (wxConfig keys listed in section 8).

---

## 3. Receive-report generation (GUI side; same in v1 and v2)

`GUI/main.cpp:2090-2235` (master: ~2094-2215). Runs on the UI refresh timer, not in the audio thread.

Conditions: `m_reporters.size() > 0 && reportingEnabled`.

1. `text = freedvInterface.getReliableText()` (heap string; caller deletes).
2. If non-empty:
   - `freedvInterface.resetReliableText()` (consume it).
   - Match against `CALLSIGN_FORMAT_RGX` (`GUI/main.cpp:1290`):
     `(([A-Za-z0-9]+/)?[A-Za-z0-9]{1,3}[0-9][A-Za-z0-9]*[A-Za-z](/[A-Za-z0-9]+)?)`.
     Group 1 becomes the reported callsign. No match -> silently ignored.
     Note the regex is case-insensitive in the character classes but the rade_text alphabet
     is uppercase only, so effectively uppercase.
   - Dedupe for the "Stations heard" list and for reporting: report only if
     `addedCallsign` is true: callsign differs from the combo-box "last reported", or the
     top list row has a different callsign/frequency string, or the top row is greyed
     (RGB 160,160,160 = stale marker).
   - SNR = `(int)(g_snr + 0.5)` (rounded, **not clamped**) then narrowed to `signed char`
     by `addReceiveRecord`.
   - Frequency = `reportingFrequency` (Hz int64). **If `freq <= 0`, nothing is reported**
     (user must pick a frequency; "manual frequency" mode exists).
   - If hamlib PTT/rig control is on: `requestCurrentFrequencyMode()` before reporting.
   - Dispatch:
     - `!g_playFileFromRadio && addedCallsign` -> `addReceiveRecord(callsign, modeStr, freq, snr)`
       to **every** reporter in `m_reporters`.
     - `else if addedCallsign && m_sharedReporterObject` -> to the FreeDV Reporter **only**
       (comment says "toggle highlight ... already reported earlier" but this branch is
       actually reached when a file is being played from the radio path, so other services
       are skipped; the comment is misleading).
3. If no callsign but modem has sync (`syncState`) and a shared reporter exists
   (the "Special case for RADE" block, `GUI/main.cpp:2209-2234`): every 10th pass
   (`m_reportCounter`), unless playing a file, send
   `addReceiveRecord(lastReportedCallsign, mode, freq, snr)` to the FreeDV Reporter only.
   **Defect/oddity**: the comment says it reports `"--"` but the code passes
   `lastReportedCallsign` which can be the empty string (or a stale previous callsign).
   An empty callsign goes on the wire as `"callsign": ""`.
4. On sync regain after loss longer than `statsResetTimeSecs`: clears RX text, `m_callsign`,
   `g_sync_time`, `resetReliableText()` (`GUI/main.cpp:2053-2070`).

Because the callsign must be decoded before a spot is generated, a **v1 RADE** listener
only gets the callsign at the end of an over (EOO), while a **v2** listener can decode it
mid-transmission (rotation sweep ~560 ms after first fill; then one decode per full block cycle).

---

## 4. FreeDV Reporter (the central service)

Code: `BE/reporting/FreeDVReporter.{h,cpp}` on `BE/util/SocketIoClient`, `TcpConnectionHandler`.
Full wire-level detail is in the backend doc (sections 2.1-2.5). Condensed:

### Transport / connection
- Socket.IO v4 / Engine.IO v4 over a WebSocket opened directly (no HTTP polling upgrade):
  `ws://host:port/socket.io/?EIO=4&transport=websocket`; TLS applied at the TCP layer.
- Hostname string may be `host` or `host:port`. Default port 80, or 443 if TLS enabled
  (`FreeDVReporter.cpp:347-357`). Parsing uses `getline(..., ':')` so **IPv6 literals do
  not work**. `atoi` on port, no validation.
- Empty hostname -> `qso.freedv.org` (`FreeDVReporter.h:51`).
- Auto-reconnect always on, 5 s interval. Watchdog = server `pingInterval + pingTimeout`.
- The object is "fully connected" only after the server's `connection_successful` event;
  until then nothing but cached state is sent.

### Auth payload (sent in Socket.IO CONNECT)
```json
{"role":"report","callsign":"K1ABC","grid_square":"FN42","version":"FreeDV 2.x",
 "rx_only":false,"os":"Linux ...","protocol_version":2}
```
- `role` = `"view"` (no callsign **or** no grid; only `protocol_version` is also sent),
  `"report"`, or `"report_wo"` (`writeOnly` ctor arg; **the GUI always passes `false`**).
- `rx_only` from `isReceiveOnly()` (`GUI/main.cpp:3793`): derived from config
  `freedvReporterForceReceiveOnly` and sound-card count.
- **Auth is fixed at `connect()` time.** Changing callsign/grid/rx_only requires a new
  `FreeDVReporter` (the GUI recreates it via `initializeFreeDVReporter_`). Hostname and
  TLS likewise.
- `protocol_version` = 2 (`FREEDV_REPORTER_PROTOCOL_VERSION`). No negotiation. This is
  **protocol** version 2, unrelated to RADEV2.

### Client -> server events (all `42[...]`)
| Event | Payload | Notes |
|---|---|---|
| `freq_change` | `{"freq":<uint64 Hz>}` | cached, replayed on reconnect |
| `tx_report` | `{"mode":"RADEV2","transmitting":bool}` | cached, replayed |
| `rx_report` | `{"callsign":s,"mode":s,"snr":int}` | **No cache; dropped if not fully connected.** Frequency argument is accepted but **not sent** (`FreeDVReporter.cpp:188-204`); server uses the last `freq_change` |
| `message_update` | `{"message":s}` | status text; cached, replayed |
| `qsy_request` | `{"dest_sid":s,"message":s,"frequency":uint64}` | not gated on connection; lost if socket not open |
| `hide_self` / `show_self` | none | `show_self` then re-sends cached freq/tx/message |

Every outbound method is a no-op unless callsign **and** grid are non-empty
(`isValidForReporting`).

### Server -> client events (consumed by the Reporter dialog)
`connection_successful`, `new_connection`, `remove_connection`, `tx_report`, `rx_report`
(`receiver_callsign`, `receiver_grid_square`, `callsign`, `snr` int or float, `mode`),
`freq_change`, `message_update`, `qsy_request`, `bulk_update` (array of events replayed
through the same handlers; this is how the roster arrives). Every field type is
validated; a message with any wrong type is dropped silently.

GUI consumer: `GUI/gui/dialogs/freedv_reporter.{h,cpp}` (`FreeDVReporterDataModel`, ~3.4k lines)
binds all `setOn*Fn` callbacks to build the roster, handles filters, band tracking,
QSY, status message, and highlight colors.

### Limits and issues (FreeDVReporter)
- **Hardcoded host in v2** bypasses `freedvReporterHostname`; the Options UI still shows
  and saves a hostname that has no effect (`GUI/main.cpp:3798`).
- **Null deref risk (v2 tag only)**: `onFreeDVReporterTransmitReport_` uses
  `yyjson_is_null(lastTxJson) ? "" : yyjson_get_str(lastTxJson)`. If `last_tx` is *absent*
  (not null), `yyjson_get_str(NULL)` returns NULL and constructing `std::string` from it
  is UB. Fixed on backend `main` (`yyjson_is_str(...)`).
- `rx_report` has no length/charset check on callsign; JSON escaping is by yyjson (OK).
- `snr` sent as int; server may send floats. Receiving side converts to `float`.
- `QSY` request ignores the `frequency` param in `FreeDVReporterDataModel::requestQSY`
  (`GUI/gui/dialogs/freedv_reporter.cpp:3359`, uses `reportingFrequency` instead).
- Thread model: all public calls take `objMutex_`; callbacks are invoked **while holding
  `objMutex_`**, so a callback that calls back into the reporter will deadlock.
- `isConnecting_` is written but never read.
- `connect_()` registers handlers *after* `sioClient_->connect()`; messages that arrive
  before registration would be missed (race window is tiny but real).
- `onReporterConnectFn_` is invoked right after starting the async connect, not on actual
  connection.
- Reconnect re-sends cached state, but a dropped `rx_report` while disconnected is lost.
- One `FreeDVReporter` doubles as the roster viewer and the spot sender; a rewrite
  should probably separate those roles.

---

## 5. PSK Reporter

Code: `BE/reporting/pskreporter.{h,cpp}`. IPFIX over UDP to `report.pskreporter.info:4739`
(live; a test server define at port 14739 is commented out, `pskreporter.cpp:66-74`).
Used identically by v1 and v2.

- Created at modem start with `(callsign, grid, "FreeDV " + version)` (`GUI/main.cpp:2660-2664`).
- `addReceiveRecord` queues a `SenderRecord` (callsign, frequency, snr). **The `mode`
  argument is ignored and every record is labelled `"FREEDV"`** (`pskreporter.cpp:108`),
  so RADEV1, RADEV2, 700D etc. are indistinguishable on PSK Reporter.
- Flush: `send()` from the 5-minute timer, or immediately when 50 records are queued
  (`pskreporter.cpp:190`). `send()` spawns a **detached thread** (`pskreporter.cpp:199-201`)
  running `reportCommon_`. v2 tag has no join in the destructor -> the thread can run
  against a destroyed object. Fixed on backend `main` (joinable thread + destructor join).
- `reportCommon_` always sends a datagram on each `send()`, including with zero records
  (receiver info only), acting as a keepalive.
- v2 tag leaks the `addrinfo` result on success and on the send-failure path
  (`freeaddrinfo` missing); fixed on `main`.
- Encoding (hand-rolled IPFIX, big-endian): packet header + RX format template + TX format
  template (omitted when no records) + RX record (callsign, grid, software) + TX records
  (callsign, 5-byte freq, 1-byte SNR, mode string, 1-byte info source=1, 4-byte flow-start
  time). 4-byte padded.
- Limits/issues:
  - Length prefixes are 1 byte and cast from `size()`; no check for >255 chars (not
    reachable today: RADE text max is 32, receiver fields come from config).
  - Datagram length is a `uint16` via `htons`; 50 records of ~40 bytes is fine.
  - SNR is a single signed byte, so values outside -128..127 wrap.
  - Unaligned type-punned writes via `*((unsigned int*)p) = htonl(...)` (UB on strict
    platforms; fine on x86/ARM64 in practice).
  - `time(0)` truncated to `unsigned int` (2038 issue in the PSK format itself).
  - No retry, no response handling, no rate limiting beyond the timer.
  - Hostname resolved on every send (DNS hit each time, in a detached thread).

---

## 6. UDP broadcast reporter ("fdv_callsign")

Code: `BE/reporting/UdpReporter.{h,cpp}`, `BE/util/UdpHandler`. One JSON datagram per RX
record, send-only, intended for loggers:

```json
{"type":"fdv_callsign","version":1,"timestamp":"2026-08-16T20:31:07Z",
 "callsign":"W1ABC","mode":"RADEV2","snr":-2,"frequency_hz":14236000}
```

- Config: `Reporting/UDPBroadcast/{Enable=false, Address=224.0.0.1, Port=7177}`.
- Address must be a **numeric** IP (v4/v6); multicast addresses are joined automatically.
  No hostnames.
- `JSON_MESSAGE_VERSION = 1`. The `mode` field carries `RADEV2` in v2, `RADEV1`/`700D`...
  in v1.
- `UdpHandler::send(...).wait()` is called on the UI thread during the refresh handler,
  so a stalled socket would stall the GUI.
- `freqChange`, `transmit`, `inAnalogMode`, `send` are no-ops.

There is a **separate, older** logger: `UDP/Enable`, `UDP/Hostname=127.0.0.1`,
`UDP/Port=2237` -> `WSJTXNetworkLogger` (`GUI/main.cpp:2527-2532`) used for QSO logging
in WSJT-X protocol format; independent of the reporters above.

---

## 7. CSV reporter

Code: `BE/reporting/CsvReporter.{h,cpp}`. Header
`date,time,callsign,mode,frequency_hz,snr_db`; one row per RX record, UTC date/time,
flushed after each row. Path from `Reporting/CSV/LogFilePath` (default is built in
`ReportingConfiguration.cpp:240-265`). Always added to `m_reporters` when reporting is on.

- v2 tag: **no CSV escaping**. Callsigns can contain `/` (fine) but the rade_text
  alphabet and the GUI regex never produce commas, so risk is low; `main` adds RFC 4180
  quoting anyway.
- v2 tag: header is written when `tellp()==0` right after an append-mode open. On some
  platforms (Windows) this reports 0 for a non-empty file, producing repeated headers; fixed on
  `main` by `seekp(0, end)` first.
- Uses `malloc` for a `struct tm`; harmless but silly.

---

## 8. Configuration keys (`ReportingConfiguration.cpp:34-104`)

| Key | Default | Used by |
|---|---|---|
| `/Reporting/Enable` | false | master switch; also enables reliable-text RX/TX in `freedvInterface.start` |
| `/Reporting/Callsign`, `/GridSquare` | "" | required (non-empty) |
| `/Reporting/Frequency` | 0 | Hz; **0 disables all RX spots** |
| `/Reporting/ManualFrequencyReporting` | false | |
| `/Reporting/PSKReporter/Enable` | true | |
| `/Reporting/FreeDV/Enable` | true | |
| `/Reporting/FreeDV/ForcedOff` | false | the "Turn On/Off" hide button |
| `/Reporting/FreeDV/Hostname` | `qso.freedv.org` | **ignored in v2** |
| `/Reporting/FreeDV/UseTls` | true | |
| `/Reporting/FreeDV/ForceReceiveOnly` | false | `rx_only` in auth; disables TX buttons |
| `/Reporting/FreeDV/StatusText`, `RecentStatusTexts` | "" | `message_update` |
| `/Reporting/FreeDV/CurrentBandFilter`, `BandFilterTracks*`, column order/visibility/filters, idle filter, colors, metric distances | various | GUI roster view only |
| `/Reporting/UDPBroadcast/Enable,Address,Port` | false, 224.0.0.1, 7177 | `UdpReporter` |
| `/Reporting/UDP/Enable,Hostname,Port` | false, 127.0.0.1, 2237 | WSJT-X logger (not an IReporter) |
| `/Reporting/CSV/LogFilePath` | generated | `CsvReporter` |
| `/Reporting/FrequencyList` | 18 preset MHz values | combo box; stored in US-format MHz strings, converted with locale processing |
| `/Reporting/FrequencyAsKHz`, `DirectionAsCardinal` | false | display only |
| `/CallsignList/UseUTCTime` | false | display time in "stations heard" list |

Callsign: `REPORTING_CALLSIGN_MAX_LENGTH = 32` (`GUI/defines.h:134`), enforced as
`SetMaxLength` on the entry boxes and by `strncpy` in `main.cpp:2523`.
(v1 RADE can carry only 8 chars; longer callsigns are truncated/rejected by the
v1 rade_text encoder, v2 carries 32.)

---

## 9. On-air callsign encoding (what feeds reporting)

Full spec: backend `docs/reporting-protocol.md` section 1. Key points for v2
(`BE/pipeline/rade_text.cpp`):

- Alphabet: `0-9`, `A-Z`, `/` (38 symbols, 0 = null). Anything else is **silently dropped**
  (so e.g. `-`, `.`, `_` or lowercase-to-uppercase conversions happen without warning).
- 8 chars -> 42 bits (base-38) per block; payload 56 bits = CRC8 + last_block + 2-bit block
  index + 42 + 3 reserved; LDPC(112,56); interleaver stride 37; one BPSK symbol per RADE
  modem frame, continuous cycle, max 4 blocks = **32 chars**.
- RX: sliding 112-symbol window, rotation sweep, CRC-8 (poly 0x1D) **and** LDPC
  convergence in <=10 iterations; unique winner required in the sweep. Callback fires once
  per completed block cycle -> `OnRadeTextRx_` -> FIFO.

v1 (`BE/pipeline/rade_text.cpp` on `main`): `RADE_TEXT_MAX_LENGTH 8`, text is encoded to
`float* syms` and loaded into the modem's EOO bits (`rade_tx_set_eoo_bits`); it is only
available to the receiver after the EOO at the end of an over. 700D/700E/1600 use the
`reliable_text` module attached to the freedv API handle.

Limits shared by both: no guarantee the string is a valid callsign (regex filter is
the only validation), no confidence value passed to the GUI, no per-station ID of
mid-over drops, no way to carry grid square or software version on air.

---

## 10. Things the rewrite should decide / fix

1. **Remove the hardcoded v2 hostname** or make it a deliberate per-mode/per-build
   default; surface the real value in the UI.
2. **Send the `frequency` on `rx_report`** (parameter exists but is discarded) so spots
   are self-contained and survive `freq_change` races.
3. **PSK Reporter mode**: send the actual mode (or at least distinguish RADEV1/RADEV2).
4. **Placeholder spot for sync-without-callsign**: currently sends the last callsign
   or `""`. Define an explicit protocol value (comment says `"--"`), and confirm the server
   handles it. Consider only sending when frequency is known.
5. **Backend sync**: v2 tag should be rebased onto backend `main` to pick up the
   reporting fixes and the test suite (`BE/reporting/test/*`: CsvReporter, UdpReporter,
   PskReporter, FreeDVReporter, FreeDVReporterTraffic tests exist only on `main`).
6. **Threading**: don't call user callbacks under `objMutex_`; don't do UDP `send().wait()`
   from the UI thread; remove the detached PSK thread.
7. **Reporter selection logic lives in `MainFrame`** (~120 lines of mixed UI list updates,
   dedupe, formatting, dispatch). Extract callsign extraction + dedupe + dispatch from
   the UI refresh handler into a testable component.
8. **Dedupe policy**: spots only on callsign/frequency change or stale-grey row; the same
   station heard continuously for hours is reported once. PSK Reporter generally expects
   periodic re-reports; decide the intended policy.
9. **Auth immutability**: callsign/grid/rx_only/hostname changes need a full reconnect.
10. **Protocol versioning**: `protocol_version` is 2 for both RADE generations; decide
    whether v2 reporting needs a new field (e.g. richer rx_report: sync state, per-block
    confidence, mode string, frequency).
11. **IPv6 hostnames/ports**, `atoi` port parsing, and unchecked `host:port` splitting.
12. **SNR clamp**: clamp to int8 before casting for PSK/UDP/CSV consistency.
13. **Callsign validation**: regex is generous (matches `ABC123D/XYZ`); v2 alphabet already
    excludes lowercase and punctuation, so decide a single canonical validator.
14. **Tests**: GUI side has none for the dispatch logic; backend tests exist on `main` only.

---

## 11. Quick file index

| What | File |
|---|---|
| Reporter creation, v2 hostname hardcode | `GUI/main.cpp:3791-3844` |
| Reporter list build on start | `GUI/main.cpp:2640-2712` |
| RX spot generation | `GUI/main.cpp:2090-2235` |
| 5-min `send()` timer | `GUI/main.cpp:1891-1896`, start at `2690` |
| TX/freq/analog fan-out | `GUI/ongui.cpp:457, 1590-1593, 1766-1771, 2048` |
| Callsign regex | `GUI/main.cpp:1290` |
| Mode string (v2) | `GUI/freedv_interface.cpp:49-52` |
| Reliable-text FIFO (v2) | `GUI/freedv_interface.cpp:72-114` |
| TX callsign set | `GUI/main.cpp:2519-2525`, `GUI/freedv_interface.cpp:290` |
| Config | `GUI/config/ReportingConfiguration.{h,cpp}` |
| Roster dialog | `GUI/gui/dialogs/freedv_reporter.{h,cpp}` |
| FreeDV Reporter client | `BE/reporting/FreeDVReporter.{h,cpp}` |
| Socket.IO / transport | `BE/util/SocketIoClient.*`, `TcpConnectionHandler.*` |
| PSK / UDP / CSV | `BE/reporting/{pskreporter,UdpReporter,CsvReporter}.*` |
| RADE text codec | `BE/pipeline/rade_text.{h,cpp}` |
| Backend protocol doc | `build_linux/_deps/freedv_backend-src/docs/reporting-protocol.md` |
| Backend pin | `cmake/BuildFreeDVBackend.cmake` (v2: `ms-radev2-build-fix`; master: `main`) |
