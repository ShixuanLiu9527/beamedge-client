# BeamEdge Scan Recording `.escn`

Self-describing binary recording of spatial-scan **dB SPL** data. All integers are little-endian. For ready-to-run Python and MATLAB readers, see [read_recordings.md](read_recordings.md).

## File Naming

- The client creates one task ID per launch: the last four decimal digits of the Unix timestamp, left-padded with zeros (for example `task0427`).
- Scan recordings are written to the configured recording directory as `task<task ID>_scan<index>.escn`, with the index starting at 1.
- Existing files for the same task ID (including `.part`) are scanned before recording starts; the maximum index plus one is used.

## File Header

```text
"BEAMSC01"                 8 bytes
uint16 version = 1
uint16 flags = 0
uint32 header_json_bytes
header_json                UTF-8 JSON
```

Typical `header_json` fields include `format: "BeamEdge-SCAN"`, `sample_format: "int32_millidb"`, `data_mode: "spl_db"`, `scan_weighting`, `task_id`, `recording_index`, `server`, `start_utc`, `points_half`, `alt_min_deg`, `scan_algorithm`, and the calibration values `sensitivity_at_1khz_db` and `op_amp_gain` when available. New recordings also include `beamformer` (the bound beamformer name: `dcrcb`, `mvdr`, `cbf` or `no_bf`), optionally `no_bf_channel` when `beamformer` is `no_bf`, plus `sample_rate_millihz` (actual hardware sample rate) and passband `lower_frequency` / `upper_frequency` (Hz). The beamformer is locked while recording, and recording stops automatically if the server beamformer changes. Older files without `beamformer` remain compatible and show `Unknown` in the playback UI.

## Scan Record (repeated)

Fixed 56-byte record header, followed by `data_points` `int32` values in milli-dB SPL:

| Offset | Size | Field |
| ---: | ---: | :--- |
| 0 | 1 | `type = 1` |
| 1 | 1 | flags |
| 2 | 2 | reserved |
| 4 | 4 | `points_half` |
| 8 | 4 | `data_points` |
| 12 | 4 | `sample_rate_millihz` |
| 16 | 4 | `alt_min_mdeg` (signed) |
| 20 | 4 | `min_power_mdb` (signed, dB SPL) |
| 24 | 4 | `max_power_mdb` (signed, dB SPL) |
| 28 | 4 | `data_format = 1` (`int32_millidb`) |
| 32 | 8 | `sequence` |
| 40 | 8 | `timestamp_ns` |
| 48 | 8 | `arrival_ms` |
| 56 | N | `int32` SPL samples, milli-dB SPL |

The grid `alt`/`az` positions are reconstructed from `points_half` and `alt_min_deg` using the same Fibonacci grid as the server. Only dB SPL is stored; sound pressure display values are derived as `p = 20e-6 * 10^(spl_dB/20)` Pa and are not written. Record header field names `min_power_mdb` and `max_power_mdb`, and the `int32_millidb` sample format, are kept for binary compatibility; `data_mode: "spl_db"` identifies the SPL unit (older recordings used `power_db`).

## Footer

```text
uint8  type = 0xFF
uint8[7] reserved
uint64 frame_count
uint64 payload_bytes
uint64 end_timestamp_ns
```

During recording the file is written as `.escn.part`; it is renamed to `.escn` when recording stops normally. Incomplete `.part` files can still be played back up to the last complete record.

## CSV Export

The scan CSV function exports the **currently displayed frame** as exactly three columns:

```text
alt,az,spl_db
```

`alt` and `az` are in degrees. `spl_db` is the server band-limited dB SPL value. Sound pressure mode is only a display conversion; CSV and `.escn` always contain dB SPL.

## Playback

- Use `Scan playback...` in the `Spatial scan` group or `--scan-playback file.escn`.
- The scan playback top info bar shows the file name, beamformer (or `Unknown` for old files), sample rate (from the scan record header or metadata) and bandwidth (or `-` when an older file lacks passband fields); the playback bar shows play/pause, frame index, relative time and a frame slider.
- While scan playback is active, live scan frames continue to be received and recorded but do not replace the displayed playback frame.
- Switch between `SPL` and `Sound pressure` display modes at any time.
