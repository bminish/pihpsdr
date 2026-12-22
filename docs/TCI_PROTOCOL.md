# TCI Support in pihpsdr / deskHPSDR

This document describes the TCI (Transceiver Control Interface) server implemented
in this repository, and compares it command-by-command against the published
reference at:

> https://pure-editions.com/on7off/TCI-Remote/TCI_Protocol_Reference.html

It exists so that an agent (or developer) working on TCI in this codebase has a
single accurate reference for what is implemented, where, and how it diverges
from "standard" TCI as used by clients such as Expert Electronics SunSDR
software, MLDX, WSJT-X, logbook programs, etc.

Checked against upstream TEST at 4e63ad25 (2026-12-07), after dl1ycf's TCI
rework (cb48ab94 "catch delayed state change problems" and the small
follow-ups 0bfa4c56, ac406e30, 553fbf35). Code is referred to by function
name, not line number: `tci.c` moves too much for line numbers to stay right.
The block comment at the top of `src/tci.c` is upstream's own statement of
what the implementation does and does not try to do; read it first.

Source files:
- [`src/tci.c`](../src/tci.c) — LWS WebSocket server, command dispatch, periodic state reporter, CW macro engine.
- [`src/tci.h`](../src/tci.h) — public globals (`tci_enable`, `tci_port`, `tci_audio_rx_active[]`, `tci_audio_tx_active`) and the entry points `launch_tci()`, `shutdown_tci()`, `tci_send_chrono_frame()`, `tci_audio_wakeup()`. There are no per-event notification hooks (no `tci_vfo_changed` etc.); state changes reach clients through the periodic reporter (§2).
- [`src/tci_audio.c`](../src/tci_audio.c) / [`src/tci_audio.h`](../src/tci_audio.h) — binary stream format, RX/TX ring buffers, RX frame building, TX chrono pacing.
- [`src/rigctl_menu.c`](../src/rigctl_menu.c) — GUI checkbox/spinbutton for enabling TCI and setting the port.
- [`src/radio.c`](../src/radio.c) — `tci_enable` / `tci_port` persisted to/from the props file; launches TCI at start-up and shuts it down in `radio_stop_program()`.
- Audio taps: `receiver.c` (`tci_audio_rx_sample()`), `transmitter.c` (`tci_get_next_mic_sample()`), and on a client/server client `client_thread.c` (both).

---

## 1. Overview

| | This implementation | Published spec |
|---|---|---|
| Transport | WebSocket via libwebsockets | WebSocket (RFC 6455) |
| Default port | `tci_port = 40001` | 50001 |
| Subprotocols advertised | `"chat"`, `"superchat"`, `"tci"` | not specified |
| Max simultaneous clients | `TCI_MAX_CLIENTS = 8` | unspecified, "multiple clients supported" |
| Device identity sent | `protocol:ExpertSDR3,2.0;` / `device:SunSDR2QRP;` | `protocol:2;` / implementation-chosen name |
| IQ streaming | Not implemented (no `iq_start`/`iq_stop` in the dispatch table) | Required (`iq_start`/`iq_stop`, ≥96 kHz) |
| Audio streaming | RX and TX audio, 48 kHz float32 only; RX may be mono or stereo with a client-chosen frame size (default 1024) | Fully specified, 48 kHz fixed |
| State broadcast | Only a fixed set of states, polled every 200 ms (§2) | All state changes broadcast to all clients |

Enable/configure TCI via the CAT/TCI GUI menu (`rigctl_menu.c`), which toggles
`tci_enable` and sets `tci_port`, then calls `launch_tci()` / `shutdown_tci()`.
`launch_tci()` refuses to start unless `sizeof(TCI_STREAM_HEADER) == 64` and
`sizeof(TCI_STREAM) == 16448`, which keeps the audio payload float-aligned.

---

## 2. Architecture

- **`CLIENT` struct** — one slot per connection (array
  `tciclient[TCI_MAX_CLIENTS]`), holding last-reported VFO-A/B frequency and
  mode, TX frequency, split and MOX (used to report only changes), the TX
  ownership flag and last `trx` request, sensor opt-ins, the client's audio
  settings (`audio_sample_rate`, `audio_channels`, `audio_sample_type`,
  `audio_samples`), per-receiver RX-audio flags, the remembered NR model per
  receiver (`rx_last_nr[]`, §4), the TX-audio flag, the outgoing LWS queue,
  and a reassembly buffer for fragmented binary frames.
- **Command dispatch** — text commands are parsed into a `TCI_CMD`
  (lower-cased command name + up to `TCI_MAX_ARGS=16` comma-separated args) and
  looked up in the static `tci_dispatch[]` table, which enforces min/max arg
  counts before calling the handler. Unknown commands are ignored (logged only
  with `rigctl_debug`), which matches the spec's "silently ignore unknown
  commands". Text commands are handed from the LWS thread to the GTK main loop
  (`g_idle_add(tci_process_ws_payload, …)`), so handlers run on the GTK thread.
  **Only the first command in a WebSocket text message is run:**
  `tci_parse_text()` cuts the message at the first `;`, so in
  `vfo:0,0,7074000;modulation:0,usb;` the `modulation` is dropped without
  a log line. Clients that send one command per message are unaffected.
- **Replies go to the asking client only.** A command's answer is sent to the
  client that sent it. Changes made by one TCI client, or from the GUI/MIDI,
  are **not** broadcast, except for the states the reporter polls. Upstream
  chose this deliberately (comment at the top of `tci.c`): broadcasting every
  change would mean calling TCI from all over the program.
- **Periodic reporter** — `tci_reporter()` runs on a 200 ms GTK timer per
  client (`g_timeout_add(200, …)`) and sends, when changed since last sent:
  TX frequency (`tx_frequency:`), split, MOX (`trx:`), VFO-A/B frequency
  (`vfo:` and `dds:`) and VFO-A/B mode (`modulation:` plus `rx_filter_band:`).
  Every 5th tick (1 s), if the client opted in, it sends RX sensors
  (`rx_channel_sensors:` and `rx_sensors:`) and TX sensors (`tx_sensors:`).
  Every 75th tick (15 s) it sends a WebSocket PING.
- **Output backpressure** — `tci_queue_frame` (text) and
  `tci_queue_binary_frame` (binary) drop new frames once a client's
  `idle_queued` counter reaches 100, so a stalled client cannot grow memory
  without bound. Control frames (PING/PONG) are not subject to the text limit.
- **Binary reassembly** — incoming binary messages are collected in
  `client->binary_rx_buf` (starts at 8256 bytes, grows in 8192-byte steps) up
  to `TCI_BINARY_REASSEMBLY_MAX = 65536` bytes, after which the partial message
  is discarded (`tci_handle_binary_lws`). Every message is copied into this
  heap buffer, so the frame handed to `tci_handle_binary()` is always suitably
  aligned for float access.
- **Event loop** — a dedicated `GThread` (`tci_lws_server`) loops on
  `lws_service()`, polls RX audio for every client that has it enabled
  (`tci_service_rx_audio()`), and arms writable callbacks for clients with
  queued output. `lws_cancel_service()` wakes the loop whenever a frame is
  queued or enough RX audio has arrived (`tci_audio_wakeup()`).
- **Client/server "delayed" state changes** — on a piHPSDR *client* of a
  piHPSDR server (`radio_is_remote`), some setters only send a request to the
  server and the local state changes later. For these the handler waits up to
  500 ms (50 × 10 ms, running `g_main_context_iteration()` so the server's
  answer can be processed) before replying, so the client is not told the old
  state. WSJT-X drops the connection if `trx:0,true,tci` is answered with
  `trx:0,false`. Affected: `trx` (both directions), `tune`, `vfo`, `dds`,
  `modulation`. If the state never changes (e.g. TX inhibited) the old state is
  reported after the wait.

---

## 3. Connection lifecycle / handshake

On `LWS_CALLBACK_ESTABLISHED` a free `CLIENT` slot is initialized
(`tci_init_client`), `cat_control` is incremented (the CAT indicator in the
VFO bar), the 200 ms reporter is started and a writable callback is armed. On
the first writable callback `tci_send_initial_state()` sends the init block,
in this order:

```
protocol:ExpertSDR3,2.0;
device:SunSDR2QRP;
receive_only:<bool>;            (true if there is no transmitter)
trx_count:1;
channels_count:2;
vfo_limits:<min>,<max>;         (radio->frequency_min/max)
if_limits:<-sr/2>,<sr/2>;       (RX1 sample rate)
modulations_list:LSB,USB,DSB,CW,FMN,AM,DIGU,SPEC,DIGL,SAM,DRM;
dds:0,<freq>;
if:0,0,0;  if:0,1,0;
vfo:0,0,<freq>;  vfo:0,1,<freq>;
modulation:0,<mode>;
rx_filter_band:0,<lo>,<hi>;
[dds/if/vfo/modulation/rx_filter_band repeated for receiver 1 if receivers > 1]
rx_enable:0,true;  [rx_enable:1,true; if receivers > 1]
lock:0,<bool>;  vfo_lock:0,0,<bool>;  vfo_lock:0,1,<bool>;
sql_enable:0,<bool>;  sql_level:0,<dB>;
rx_anf_enable:0,<bool>;  rx_apf_enable:0,<bool>;
rx_nb_enable:0,<bool>;   rx_nf_enable:0,true;
rx_bin_enable:0,<bool>;  rx_nr_enable:0,<bool>;
rit_enable:0,<bool>;     rit_offset:0,<hz>;
xit_enable:0,<bool>;     xit_offset:0,<hz>;
tune_drive:0,<pct>;
tx_enable:0,<bool>;
split_enable:0,<bool>;
trx:0,<bool>;                    (MOX state)
tune:0,<bool>;
mute:<bool>;
rx_mute:0,<bool>;
volume:<dB>;
rx_volume:0,0,<dB>;  rx_volume:0,1,<dB>;
agc_gain:0,<dB>;
agc_mode:0,<off|fast|normal>;
[sql_enable..agc_mode, minus the TX-wide items, repeated for receiver 1 if receivers > 1]
cw_macros_speed:<wpm>;
cw_macros_delay:<ms>;
cw_keyer_speed:<wpm>;
audio_stream_sample_type: float32;
audio_stream_channels: 2         (sic: leading space, no ';')
audio_stream_samples: 1024       (sic: leading space, no ';')
audio_samplerate:48000;
tx_stream_audio_buffering:50;
ready;
start;
```

**Differences from the spec's init block:**
- No `iq_samplerate:` line is sent (spec requires it, ≥96000).
- No `tx_profiles_ex:` line is sent — this implementation has no TX-profile concept.
- An extra trailing `start;` is sent after `ready;` (spec only documents `ready` as the terminator).
- The three `audio_stream_*` default lines have a space after the colon, and
  two of them lack the terminating `;`. That looks like an upstream typo; a
  strict parser may merge `audio_stream_channels: 2audio_stream_samples: 1024`
  into one malformed command if both arrive in one buffer (each is sent as its
  own WebSocket message, so most clients see them separately).
- `protocol:ExpertSDR3,2.0;` / `device:SunSDR2QRP;` impersonate a specific
  Expert Electronics radio/software combo rather than emitting a
  generic/implementation-specific identity — done deliberately so unmodified
  TCI clients recognize the server.

On close (`LWS_CALLBACK_CLOSED`) the reporter is stopped, the queue and
reassembly buffer are freed, `cat_control` is decremented, and TX ownership is
released. If the client's last `trx` request was "TX on", the radio is put back
to RX (`ext_radio_set_mox(0)` via `g_idle_add`).

**That clean-up only runs for a client that is still marked running.** The
callback returns early if `running == 0`, and two paths clear `running`
before the socket closes:
- `stop` (§4 Misc). `stop` itself releases TX and drops MOX, so the radio
  side is fine. But the `stop;` it queues is probably never written, because
  the next writable callback sees `running == 0` and returns -1, which closes
  the connection.
- A failed `lws_write()` in `tci_lws_write_queued()`. This releases TX
  ownership but does **not** drop MOX. If the client had keyed up, nothing
  in TCI takes the radio out of TX.

In both cases `cat_control` is not decremented, so the CAT indicator stays
up. The outgoing queue and reassembly buffer are not freed either. When the
slot is reused, `tci_init_client()` sets `lws_tx_queue` to NULL and a new
queue is created, so the old one leaks. All of this comes from reading the
code; none of it has been seen on air.

---

## 4. Full command reference (as implemented)

Command names are matched case-insensitively. Booleans: `true` (any case) or a
value starting with `1` is true, anything else false. Function names refer to
handlers in `src/tci.c`. Unless stated otherwise, the reply goes only to the
client that sent the command (§2).

### VFO / frequency

| Command | Args (min,max) | Handler | Notes |
|---|---|---|---|
| `vfo` | 2,3 | `tci_cmd_vfo` → `tci_set_vfo` / `tci_send_vfo` | `vfo:<rx>,<channel>,<freq_hz>;` Get if freq omitted. **rx 0 / channel 0 is VFO-A; every other combination is VFO-B**, so a logbook sees both frequencies whether it uses RX0 ch0/ch1 or RX0/RX1. In CTUN mode the CTUN frequency is reported. Delayed on a pihpsdr client (§2). |
| `dds` | 1,2 | `tci_cmd_dds` → `tci_set_dds` / `tci_send_dds` | `dds:<rx>,<freq>;` Reports the VFO (or CTUN) frequency, not a DDC centre. Setting it sets the VFO frequency, since piHPSDR cannot move the DDC alone in CTUN mode. |
| `lock` | 1,2 | `tci_cmd_lock` | `lock:<rx>,<bool>;` Maps to the global `locked` flag. |
| `vfo_lock` | 1,3 | `tci_cmd_vfo_lock` | `vfo_lock:<rx>,<channel>,<bool>;` Same global `locked` flag; always answers for both channels. |
| `split_enable` | 1,2 | `tci_cmd_split_enable` | `split_enable:0,<bool>;` Calls `radio_set_split()`. Reported true when the TX VFO is VFO-B. |
| `trx_count` | 0,0 | `tci_cmd_trx_count` | Always reports `1` (single TRX). |
| `tx_frequency` | (S→C only) | `tci_send_txfreq` | Sent by the reporter when the TX frequency changes. |

### Modulation / filters

| Command | Args | Handler | Notes |
|---|---|---|---|
| `modulation` | 1,2 | `tci_cmd_modulation` | Accepts `lsb,usb,dsb,cw,cwl,cwu,fmn,fm,am,digu,spec,digl,sam,drm` (`cw` → CWU). Reports one of `LSB,USB,DSB,CW,FM,AM,DIGU,SPEC,DIGL,SAM,DRM`: CWL/CWU both report as `CW`, and FMN reports as `FM` although `modulations_list` says `FMN`. Calls `vfo_id_mode_changed()`; delayed on a pihpsdr client (§2). |
| `rx_filter_band` | 1,3 | `tci_cmd_rx_filter_band` | `rx_filter_band:<rx>,<lo>,<hi>;` Get reports the receiver's current filter edges; in CWU/CWL the sidetone offset is removed so the edges are relative to the carrier. Set (3 args) calls `filter_edges_changed()`. The answer goes to the asking client; the reporter sends it to every client after a mode change. `tci_rx_filter_band_changed()` (broadcast to all clients) exists but nothing calls it and it is not in `tci.h`. |
| `digl_offset` / `digu_offset` | 0,1 / 0,1 | stub handlers | Always reply `digl_offset:0;` / `digu_offset:0;`. |

### RIT / XIT

| Command | Args | Handler | Notes |
|---|---|---|---|
| `rit_enable` | 1,2 | `tci_cmd_rit_enable` | Per-receiver, `vfo_id_rit_onoff()`. |
| `rit_offset` | 1,2 | `tci_cmd_rit_offset` | Hz, per-receiver, `vfo_id_rit_value()`. Reported as `0` while RIT is off. |
| `xit_enable` | 1,2 | `tci_cmd_xit_enable` | TRX index must be `0`; applies to whichever VFO is the TX VFO. |
| `xit_offset` | 1,2 | `tci_cmd_xit_offset` | Same TX-VFO semantics; reported as `0` while XIT is off. |

### DSP toggles (per receiver, receiver_id must be 0 or 1)

| Command | Handler | Notes |
|---|---|---|
| `rx_anf_enable` | `tci_cmd_rx_anf_enable` | `receiver->anf`, then `rx_set_noise()`. |
| `rx_apf_enable` | `tci_cmd_rx_apf_enable` | Writes `vfo[].cwAudioPeakFilter` directly (true → `1`, i.e. Double Pole). Reported true for any non-zero filter type. Does not call `rx_set_cw_peak()`, so the change may not reach WDSP until something else reapplies the filter. |
| `rx_nb_enable` | `tci_cmd_rx_nb_enable` | `receiver->nb` (true → `1`, NB1), then `rx_set_noise()`. Reported true for any NB mode. |
| `rx_nf_enable` | `tci_cmd_rx_nf_enable` | Dummy: ignores the value and always reports `true`. |
| `rx_bin_enable` | `tci_cmd_rx_bin_enable` | Writes `receiver->binaural` directly, without calling the WDSP setter. |
| `rx_nr_enable` | `tci_cmd_rx_nr_enable` | On/off for `receiver->nr`, keeping the NR model: switching off remembers the current model in `client->rx_last_nr[]`, switching on restores it (NR4 if this client never saw one). Then `rx_set_noise()`. The memory is per client. |

### AGC / squelch

| Command | Handler | Notes |
|---|---|---|
| `agc_gain` | `tci_cmd_agc_gain` | dB, clamped to **[-20, 120]**, via `radio_set_agc_gain()`. |
| `agc_mode` | `tci_cmd_agc_mode` | `off`/`fast`/`normal` ↔ `AGC_OFF`/`AGC_FAST`/`AGC_MEDIUM`; any other piHPSDR AGC setting (LONG, SLOW) reports as `normal`. No auto/manual gain concept — see `agc_auto_ex` in §7. |
| `sql_enable` | `tci_cmd_sql_enable` | Per-receiver, `radio_set_squelch_enable()`. |
| `sql_level` | `tci_cmd_sql_level` | TCI dB ↔ piHPSDR 0–100 squelch: `dB = pi × 1.4 − 140` (`conv_sql_pi_to_tci`), inverse `conv_sql_tci_to_pi`; clamped to **[-140, 0]**. |

### PTT / TX control

| Command | Handler | Notes |
|---|---|---|
| `trx` | `tci_cmd_trx` | `trx:0,<bool>[,tci];` PTT; `trx:0;` is a query. **Single-owner** — see §6. With a third argument `tci`, TX audio comes from this client: the handler resets the TX ring, sends the expected audio parameters (`audio_samplerate:48000; audio_stream_sample_type:float32; audio_stream_channels:2; audio_stream_samples:1024; tx_stream_audio_buffering:50; audio_start:0;`) and enables TX audio. TX→RX is done by a timer (`tci_radio_clear_mox`) after 50 ms if TCI audio was active, at once otherwise. Delayed on a pihpsdr client (§2). |
| `tune` | `tci_cmd_tune` | `tune:0,<bool>;` `radio_set_tune()`; same single-owner rule as `trx`. |
| `drive` | `tci_cmd_drive` | `drive:0,<0-100>;` `radio_set_drive()`. |
| `tune_drive` | `tci_cmd_tune_drive` | `tune_drive:0,<0-100>;` Sets `transmitter->tune_drive` and clears `tune_use_drive`. Reports the live drive if `tune_use_drive` is set. |
| `rx_smeter` | `tci_cmd_rx_smeter` | `rx_smeter:<rx>;` Query; the answer is `rx_sensors:<rx>,<dBm>.0;` (not `rx_smeter:`). |
| `rx_sensors_enable` | `tci_cmd_rx_sensors_enable` | Per-client opt-in (`client->rxsensor`). Pushes, once a second, `rx_channel_sensors:<rx>,0,<dBm>.0;`, the same for channel 1, and `rx_sensors:<rx>,<dBm>.0;`. The **first** argument is the on/off value and any second (interval) argument is ignored, so a client that puts something else first (for example `rx_sensors_enable:0,true;`, the form an earlier version of this doc gave as the reference's) switches sensors **off**. Values are faked as `<int>.0` so locales with a decimal comma cannot break them. |
| `tx_sensors_enable` | `tci_cmd_tx_sensors_enable` | Per-client opt-in (`client->txsensor`). Pushes `tx_sensors:0,<mic>,<rms>,<peak>,<swr>;` once a second, only while transmitting and `fwd > 0.01`. `rms` and `peak` are both the forward power, so the 4th field repeats the 3rd. An earlier version of this doc said the reference's 4th field is reverse power; that has not been re-checked. |

### Audio control

| Command | Handler | Notes |
|---|---|---|
| `mute` | `tci_cmd_mute` | Mute of the **active** receiver (`active_receiver->mute_radio`), not a global mute. |
| `rx_mute` | `tci_cmd_rx_mute` | Per-receiver mute. |
| `volume` | `tci_cmd_volume` | dB, clamped **[-40, 0]**. Sets RX1's AF gain (`radio_set_af_gain(0, …)`), but reports the active receiver's volume, so with RX2 active the reply does not show the value just set. |
| `rx_volume` | `tci_cmd_rx_volume` | `rx_volume:<rx>,<channel 0/1>,<dB>;` clamped **[-40, 0]**, `radio_set_af_gain(rx, …)`. Both channels map to the same receiver volume. |
| `mon_volume` / `mon_enable` | stub handlers | Always reply `mon_volume:-60;` / `mon_enable:false;`. No TX monitor over TCI. |
| `audio_samplerate` | `tci_cmd_audio_samplerate` | Stores the client's rate and echoes it. `audio_start` refuses to start unless it is 48000. |
| `audio_stream_sample_type` | `tci_cmd_audio_stream_sample_type` | Stores the requested type; always answers `float32`. `audio_start` refuses to start unless the stored type is float32. |
| `audio_stream_channels` | `tci_cmd_audio_stream_channels` | `1` → mono (left channel only), anything else → stereo. Echoed. Applies to RX audio; TX audio is always read as stereo. |
| `audio_stream_samples` | `tci_cmd_audio_stream_samples` | Max samples (per channel) per RX frame for this client, echoed. Not range-checked here; `TCI_STREAM` holds 4096 floats, so values above 2048 stereo / 4096 mono can never fill a frame. The value is captured per receiver at `audio_start` (`tci_rx_audio_samples[]`) and sets the wake-up pace. |
| `audio_start` / `audio_stop` | `tci_cmd_audio_start` / `tci_cmd_audio_stop` | `audio_start:<rx>;` enables RX audio for that receiver for this client and echoes the command. **Only one client per receiver**: if any client already streams that receiver, the request is silently ignored (no reply). `audio_stop` from a client that had not started that receiver is also silently ignored. |

### IQ streaming

| Command | Handler | Notes |
|---|---|---|
| `iq_start` / `iq_stop` | — | Not in the dispatch table (ignored as unknown). No IQ data path exists. |
| `iq_samplerate` | `tci_cmd_iq_samplerate` | Echoes 48000/96000/192000/384000, ignores other values. Changes nothing. |

### Spotting

| Command | Handler | Notes |
|---|---|---|
| `spot` / `spot_delete` / `spot_clear` | — | Not in the dispatch table (ignored as unknown). |

### CW macro / callsign extension (pihpsdr-specific — not in the spec)

All CW sending commands act only for the client that owns the TX (§6).

| Command | Handler | Notes |
|---|---|---|
| `cw_macros` | `tci_cmd_cw_macros` | `cw_macros:<trx>,<text…>;` Rejoins the comma-split text, decodes the `^`/`~`/`*`/`\|text\|`/`>`/`<` escapes (`tci_cw_decode_text`) and sends it to the keyer (`rigctl_queue_cw_string`). |
| `cw_macros_stop` | `tci_cmd_cw_macros_stop` | Purges the keyer queue (`rigctl_purge_cw`) and resets the `cw_msg` state. |
| `cw_msg` | `tci_cmd_cw_msg` | Two forms: (1) `cw_msg:<callsign>;` corrects the callsign mid-transmission; (2) `cw_msg:<macro_id>,<prefix>,<callsign>[$repeat],<suffix>;` queues prefix → callsign (repeated `$N` times) → suffix, sending `callsign_send:<callsign>;` to the owning client when the callsign has been sent. **Incomplete:** the sequence moves on only when `tci_cw_msg_queue_next()` is called, and only `tci_cmd_cw_msg` calls it, once, when there is no prefix. With a prefix, only the prefix is sent. Without one, only the first callsign character is sent. The rest of the callsign, the repeats, the suffix and `callsign_send` are never sent. |
| `cw_terminal` | `tci_cmd_cw_terminal` | Answers `true` only if asked for true by the TX owner, otherwise `false`. No terminal echo. |
| `cw_macros_speed` / `cw_keyer_speed` | get/set handlers | WPM, clamped 1–100. Both read and write the same `cw_keyer_speed`. |
| `cw_macros_delay` | get/set handler | 0–5000 ms (`tci_cw_macros_delay_ms`, default 10). Stored and echoed, but nothing in piHPSDR uses it. |
| `cw_macros_speed_up` / `cw_macros_speed_down` | set handlers | Relative speed step, no spec equivalent. |

### Misc

| Command | Handler | Notes |
|---|---|---|
| `stop` | `tci_cmd_stop` | Echoes `stop;`, clears both sensor flags, marks the client not running (the reporter stops on its next tick), releases TX ownership, puts the radio back to RX if this client's last `trx` was "on", and stops its RX/TX audio. The socket itself is closed by LWS. The echoed `stop;` is probably never written, and the close clean-up is skipped (§3). |

---

## 5. Binary audio streaming protocol

### Header — `TCI_STREAM_HEADER` (`src/tci_audio.h`)

64 bytes, all fields `uint32_t`. TCI is little-endian, and the code assumes a
little-endian CPU with IEEE-754 floats (stated in `tci_audio.h`).

| Offset | Field | Meaning here |
|---|---|---|
| 0 | `receiver` | Receiver index (0 or 1) |
| 4 | `sample_rate` | Always `48000` (`TCI_AUDIO_SAMPLE_RATE`) |
| 8 | `format` | Always `3` = float32 (`TCI_AUDIO_SAMPLE_TYPE`) |
| 12 | `codec` | Unused (0) |
| 16 | `crc` | Unused (0) |
| 20 | `length` | Number of float values in the payload (samples × channels); see chrono note |
| 24 | `type` | `1` = RX audio, `2` = TX audio, `3` = TX chrono (`TCI_STREAM_*`) |
| 28 | `channels` | `1` or `2` for RX audio; `2` for chrono |
| 32–63 | `reserv[8]` | Reserved/zero |

`TCI_STREAM` is this header plus `float audio[4096]` (16448 bytes).

This is positionally compatible with the spec's 64-byte header, though the
spec's generic field names are repurposed as `receiver`/`codec`/`crc`, and the
spec uses `sample_rate > 48000` to flag IQ frames — moot here since no IQ
frames are ever sent.

### RX audio frame (server → client)

- Type `1`. Built by `tci_audio_get_frame()` from a per-receiver stereo ring
  (`TCI_RX_AUDIO_RING_FRAMES = 32768`, about 0.68 s at 48 kHz). Each frame
  carries **up to** the client's `audio_stream_samples` (default 1024) samples,
  stereo interleaved or left-only for mono, so frames can be shorter than the
  requested size; empty frames are not sent.
- `tci_audio_rx_sample()` (called from the receiver, or from `client_thread.c`
  on a pihpsdr client) fills the ring and calls `tci_audio_wakeup()` every
  `tci_rx_audio_samples[rx]` samples; the LWS thread then sends what is there.
- A full ring drops new samples.

### TX audio frame (client → server)

- Type `2`. Reassembled by `tci_handle_binary_lws()`, then `tci_handle_binary()`
  passes it to `tci_audio_handle_tx_frame()` only if `client->tx_audio_enabled`
  (set by `trx:0,true,tci`).
- The payload is read as stereo float32 (`length` = float count); only the
  left channel is kept, in a mono ring (`TCI_TX_AUDIO_RING_FRAMES = 65536`,
  about 1.4 s). `tci_get_next_mic_sample()` consumes it as the microphone
  source, after prebuffering 4096 samples. A full ring drops the rest of the frame.
- WSJT-X sends 8256-byte messages (64 + 8192) in several fragments, per a
  comment in `tci_handle_binary_lws`.

### TX chrono frame (server → client)

- Type `3`, **header only**. `length` is `TCI_TX_AUDIO_CHRONO_LENGTH = 2048`
  (1024 samples × 2 channels), the amount of audio the client should send next.
- `tci_get_next_mic_sample()` calls `tci_send_chrono_frame()` every 1024 mic
  samples (about 21 ms), so the radio's audio clock paces the client.
- Sent only to the first running client that owns the TX and has TX audio enabled.

### Fragmentation / reassembly

Inbound binary messages may arrive in several WebSocket fragments.
`tci_handle_binary_lws()` collects them (first fragment resets the buffer,
dispatch when the final fragment has no remaining payload) up to
`TCI_BINARY_REASSEMBLY_MAX = 65536` bytes; a larger message is dropped.
Because every message is copied into the heap buffer, float alignment is
always satisfied; there is no separate alignment check any more.

---

## 6. TX ownership model

`tci_transmitter_owned` (global) plus `client->tx_owner` (per client) allow
only one client to key the radio.

- The first client to send `trx:0,true` or `tune:0,true` while nobody owns the TX becomes the owner.
- **Ownership is kept until that client sends `stop`, closes, or a write to it fails.** `trx:0,false` returns the radio to RX but does not give up ownership, so a second client cannot key up while the first one is still connected.
- A `trx`/`tune` request from a non-owner is ignored; it gets the current MOX/tune state back.
- `cw_macros`, `cw_macros_stop` and `cw_msg` sending, and `cw_terminal:true`, also need ownership.
- On close, if the owner's last `trx` was "on", the radio is returned to RX.
- **Gap vs spec:** no PTT watchdog. A client that goes silent without the socket closing (e.g. a network partition) leaves TX on until LWS notices the connection is dead.

---

## 7. Compliance / comparison matrix

Legend: ✅ matches spec · ⚠️ implemented but deviates · ❌ not implemented · ➕ extension (no spec equivalent)

| Spec command | Status | Notes |
|---|---|---|
| State-change broadcast to all clients | ⚠️ | Only TX frequency, split, MOX, VFO-A/B frequency and mode (with filter edges) are pushed, by 200 ms polling. Everything else is answered to the asking client only (§2). |
| `protocol` / `device` / `receive_only` / `trx_count` / `channels_count` | ✅ | Sent in init block. |
| `vfo_limits` / `if_limits` | ✅ | `tci_send_limits()`. |
| `modulations_list` | ⚠️ | `LSB,USB,DSB,CW,FMN,AM,DIGU,SPEC,DIGL,SAM,DRM`: one `CW` entry instead of `CWL`/`CWU`, and `FMN` is listed but reported back as `FM`. |
| `iq_samplerate` (init) | ❌ | Never sent; no IQ subsystem. |
| `audio_samplerate` (init) | ✅ | Sent as `48000`. |
| `tx_profiles_ex` | ❌ | No TX profile concept exists. |
| `ready` | ✅ | Sent, followed by an extra `start;`. |
| `iq_start` / `iq_stop` | ❌ | Not in the dispatch table. |
| `audio_start` / `audio_stop` | ⚠️ | Implemented per receiver, but one client per receiver; a second client's `audio_start` gets no reply. |
| `audio_samplerate` / `audio_stream_sample_type` / `audio_stream_channels` / `audio_stream_samples` | ⚠️ | Channels (1/2) and samples per frame are negotiable; rate must be 48000 and type float32, otherwise `audio_start` is refused without a reply. |
| `tx_stream_audio_buffering` | ⚠️ | Sent (`50`) in the init block and on `trx:…,tci`; a client's own value is ignored (not in the dispatch table). |
| `rx_sensors_enable` / `tx_sensors_enable` | ⚠️ | Implemented. The first argument is the on/off value and the interval argument is ignored, so readings come once a second. |
| `vfo` / `dds` / `if` | ✅ | Implemented (`if` is always `0`; `dds` reports the VFO frequency). |
| `vfo_lock` / `lock` | ⚠️ | Both use one global `locked` flag, not independent per-VFO/per-channel locks. |
| `split_enable` | ✅ | Implemented. |
| `vfo_swap_ex` | ❌ | Not implemented. |
| `modulation` | ✅ | Implemented; see `modulations_list` for naming. |
| `rx_filter_band` | ✅ | Get returns the current edges (CW corrected for the sidetone), set reshapes the filter. |
| `tx_filter_band_ex` | ❌ | Not implemented. |
| `rit_enable` / `rit_offset` / `xit_enable` / `xit_offset` | ✅ | Implemented. |
| `rx_nb_enable` | ✅ | Implemented (sets NB1). |
| `rx_nb2_enable` | ❌ | Not implemented. |
| `rx_bin_enable` / `rx_anf_enable` | ✅ | Implemented as booleans. |
| `rx_nr_enable` | ✅ | On/off, keeping the NR model chosen in piHPSDR. |
| `rx_nr_enable_ex` | ❌ | Not implemented — no NR model selection over TCI. |
| `rx_apf_enable` | ⚠️ | Sets the filter type but does not reapply the peak filter in WDSP. |
| `rx_nf_enable` | ⚠️ | Dummy: always answers `true`, changes nothing. |
| `agc_auto_ex` | ❌ | Not implemented. |
| `agc_mode` | ✅ | `off`/`fast`/`normal`. |
| `agc_gain` | ✅ | -20..120 dB. |
| `sql_enable` / `sql_level` | ✅ | `sql_level` -140..0 dB mapped onto the 0–100 squelch. |
| `trx` (PTT) | ⚠️ | Single owner, kept until disconnect (§6). |
| `tune` | ⚠️ | Same single-owner rule. |
| `drive` / `tune_drive` | ✅ | 0–100. |
| `mute` | ⚠️ | No TRX argument; mutes the active receiver only, and is answered rather than one-way. |
| `rx_mute` | ✅ | Implemented. |
| `tx_antenna` / `rx_antenna` | ❌ | Not implemented. |
| `rx_enable` | ⚠️ | Only sent during init; not settable. |
| `volume` | ⚠️ | Sets RX1, reports the active receiver. |
| `rx_volume` | ✅ | Implemented (both channels share one volume). |
| `mon_enable` / `mon_volume` | ❌ | Stubs answering `false` / `-60`. |
| `tx_profile_ex` | ❌ | No TX profile feature. |
| `rx_smeter` | ⚠️ | Query answered as `rx_sensors:`, not `rx_smeter:`. |
| `rx_channel_sensors` | ✅ | Pushed once a second when `rx_sensors_enable` is on (same level for both channels). |
| `tx_sensors` | ⚠️ | mic/RMS/peak/SWR, only while transmitting; RMS and peak are both forward power. |
| `tx_swr` / `tx_forward_power` | ❌ | Only inside `tx_sensors`. |
| `tx_frequency` | ✅ | Pushed on change. |
| `run_cat_ex` | ❌ | No CAT pass-through over TCI. |
| `spot` / `spot_delete` / `spot_clear` | ❌ | Not in the dispatch table. |
| `keepalive` | ⚠️ | Not handled as text; the server sends WebSocket PINGs every 15 s and answers client PINGs. |
| `stop` | ✅ | Implemented (§4 Misc). |
| PTT watchdog | ❌ | See §6. |

### pihpsdr-only extensions (➕, no spec equivalent)

| Command | Purpose |
|---|---|
| `cw_macros` | Send text to the CW keyer with escape decoding. |
| `cw_macros_stop` | Stop keyer transmission. |
| `cw_msg` | Callsign-aware CW message (prefix / callsign × repeat / suffix) with `callsign_send:` notification. Incomplete; see §4. |
| `cw_terminal` | Query, `true` only for the TX owner. |
| `cw_macros_speed` / `cw_keyer_speed` / `cw_macros_delay` | Keyer speed and macro delay (the delay is stored but unused). |
| `cw_macros_speed_up` / `cw_macros_speed_down` | Relative speed steps. |
| `digl_offset` / `digu_offset` | Stubs, always `0`. |
| `rx_sensors:<rx>,<dBm>` | Undocumented S-meter message that MLDX uses; sent alongside `rx_channel_sensors`. |

---

## 8. Constants reference

From `src/tci.c`:

| Constant | Value | Purpose |
|---|---|---|
| `MAXDATASIZE` | 1024 | (declared, unused) |
| `MAXMSGSIZE` | 512 | Text message / response buffer size |
| `TCI_MAX_ARGS` | 16 | Max comma-separated args per command |
| `TCI_BINARY_REASSEMBLY_MAX` | 65536 | Cap on a reassembled binary message |
| `TCI_MAX_CLIENTS` | 8 | Max simultaneous WebSocket clients |

From `src/tci_audio.h`:

| Constant | Value | Purpose |
|---|---|---|
| `TCI_RX_AUDIO_MAX_RECEIVERS` | 2 | Max receivers with RX audio |
| `TCI_AUDIO_SAMPLE_RATE` | 48000 | Fixed audio sample rate |
| `TCI_AUDIO_SAMPLES` | 1024 | Default samples per frame; chrono period |
| `TCI_AUDIO_SAMPLE_TYPE` | 3 | float32, header `format` field |
| `TCI_STREAM_RX_AUDIO` / `_TX_AUDIO` / `_TX_CHRONO` | 1 / 2 / 3 | Frame types |
| `TCI_TX_AUDIO_CHRONO_LENGTH` | 2048 (1024 × 2) | `length` in chrono frames |

From `src/tci_audio.c`:

| Constant | Value | Purpose |
|---|---|---|
| `TCI_RX_AUDIO_RING_FRAMES` | 32768 | RX ring depth per receiver (stereo frames, ~0.68 s) |
| `TCI_TX_AUDIO_RING_FRAMES` | 65536 | TX mic ring depth (mono, ~1.4 s) |
| TX prebuffer | 4096 samples | Mic samples buffered before TCI TX audio is used |

---

## 9. Summary of notable gaps (for anyone hardening this for unattended/multi-op use)

1. **Most state changes are not broadcast** — only the reporter's set (§2) reaches other clients, and changes from the GUI or MIDI to anything else (NR, squelch, volume, AGC, …) are never sent. Upstream decided this on purpose.
2. **No PTT watchdog** — a client that vanishes without closing its socket can leave TX on. (§6)
3. **TX ownership is held until disconnect** — the first client to key up keeps the TX even after `trx:0,false`, and a second client's PTT is ignored without a clear rejection. Fine for one human + one logging/digi-mode client.
4. **One RX-audio client per receiver** — a second client's `audio_start` for the same receiver gets no reply.
5. **No IQ streaming** — `iq_start`/`iq_stop` are not handled; `iq_samplerate` only echoes.
6. **Stub commands** (`mon_enable`, `mon_volume`, `rx_nf_enable`, `digl_offset`, `digu_offset`) return fixed values, so a client probing for these features may think they work.
7. **Init block typos** — `audio_stream_channels: 2` and `audio_stream_samples: 1024` have a leading space and no `;` (§3).
8. **Write-failure cleanup loop never runs** — in `tci_lws_write_queued()`, the loop that should clear `rx_audio_enabled[]` after a failed write is `for (i = 0; i > TCI_RX_AUDIO_MAX_RECEIVERS; i++)` (`>` for `<`). The client is marked not running at the same point, so the global audio flags still update correctly; the stale per-client flags are reset when the slot is reused.
9. **One command per text message** — anything after the first `;` is dropped (§2).
10. **Clean-up skipped after `stop` or a write failure** — `cat_control` stays raised, the queue leaks, and after a write failure while transmitting MOX stays on (§3).
11. **`cw_msg` stops early** — the prefix, or the first callsign character, is sent; the rest is not (§4).
12. **Small wire-format points** — `rx_sensors_enable` takes the first argument as on/off; `tx_sensors` sends forward power in both power fields; `cw_macros_delay` is unused (§4).

Items 9–12 come from reading the code at `4e63ad25`. They were first noted in an
earlier version of this doc and re-checked against the current code; none has
been tested against a client.

---

## 10. This branch (`devtest/everything`): how it differs from TEST

Everything above describes TEST, which carries dl1ycf's `tci.c` unchanged
(TEST `429229ca`, upstream `c50a2115`). This branch keeps his TCI code apart
from the items below, so his TCI updates can be taken as they come. The ear
split's lines are marked `LOCAL (LC-nnn)`; search for `LOCAL (` to find them.
The diversity commands and the TX release came from the earlier
`devtest/everything` and are not marked. Where §3, §6 and §9 describe the
TX ownership and the write-failure clean-up, they describe TEST: here the
second row below applies. The WDSP Null console (LC-083) has no TCI commands.

| What | Where | Behaviour on this branch |
|---|---|---|
| `diversity_enable`, `diversity_gain`, `diversity_phase` | `tci_cmd_div_*`, `tci_send_div_*` | `diversity_enable[:<bool>];` global, no receiver argument; set goes through `radio_set_diversity()` and is refused (current value re-sent) with one ADC. `diversity_gain[:<dB>];` (as `div_gain`, one decimal, clamped to ±27) and `diversity_phase[:<deg>];` (as `div_phase`, one decimal, wrapped to ±180). Since upstream TEST `770d2824` these are one pair: the operator's setting in Manual, and in the auto modes the weight being applied, so in Sum, Null or Best clients see it move as the engine tracks; a non-number re-sends the current value to the asker only. A set is broadcast to all clients; a change from the UI, MIDI or auto-phasing reaches clients through the reporter diff (tenths of a unit). All three are in the initial-state block. |
| TX ownership released | `tci_release_tx()`, `tci_drop_tx_owner()` | Ownership is not sticky here: it is given up when the owner's transmission ends (`trx:0,false` once the TX->RX timer fires, unless a TUNE is still on) and when its TUNE ends with no `trx` transmission going, so another client can take the TX. A client that goes away while owning the TX (close, stop, write error) drops a pending TX->RX timer, puts the radio back to RX if it had keyed it, and releases. |
| `mute` (LC-078) | `tci_cmd_mute`, `tci_send_mute` → `radio_set_mute_all()`, `radio_is_muted()` in `radio.c` | `mute:<bool>;` is the general MUTE, the same as the MUTE action: a flag over every receiver, including one that comes up later (the second ear when the split starts). Unmuting also clears the per-receiver mutes. `mute;` reports true if the general mute or the active receiver's own mute is on. As upstream, the answer goes to the asking client only. `rx_mute` is unchanged (per receiver). |
| RX audio under the ear split | `rx_process_buffer()` in `receiver.c` (not `tci.c`) | While the diversity split is active, **stream 0** carries the pair: left = RX1's ear folded to mono × left balance, right = RX2's ear × right balance, both at RX1's TCI volume. The pair follows stream 0's `audio_start`; stream 1 gets nothing in that mode. Blocks whose sizes do not match (first block after the split starts, around sample-rate changes) are skipped. No protocol change: the frames are ordinary stereo RX audio. |
