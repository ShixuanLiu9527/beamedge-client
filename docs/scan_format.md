# BeamEdge Scan Recording `.escn`

Self-describing binary recording of spatial-scan **power** data. All integers are little-endian. For ready-to-run Python and MATLAB readers, see [read_recordings.md](read_recordings.md).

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

Typical `header_json` fields include `format: "BeamEdge-SCAN"`, `sample_format: "int32_millidb"`, `task_id`, `recording_index`, `server`, `start_utc`, `points_half`, `alt_min_deg` and `scan_algorithm`.

## Scan Record (repeated)

Fixed 56-byte record header, followed by `data_points` `int32` values in milli-dB:

| Offset | Size | Field |
| ---: | ---: | :--- |
| 0 | 1 | `type = 1` |
| 1 | 1 | flags |
| 2 | 2 | reserved |
| 4 | 4 | `points_half` |
| 8 | 4 | `data_points` |
| 12 | 4 | `sample_rate_millihz` |
| 16 | 4 | `alt_min_mdeg` (signed) |
| 20 | 4 | `min_power_mdb` (signed) |
| 24 | 4 | `max_power_mdb` (signed) |
| 28 | 4 | `data_format = 1` (`int32_millidb`) |
| 32 | 8 | `sequence` |
| 40 | 8 | `timestamp_ns` |
| 48 | 8 | `arrival_ms` |
| 56 | N | `int32` power samples, milli-dB |

The grid `alt`/`az` positions are reconstructed from `points_half` and `alt_min_deg` using the same Fibonacci grid as the server. Only power is stored; linear display values are derived as `10^(dB/10)` and are not written.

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
alt,az,power_db
```

`alt` and `az` are in degrees. `power_db` is the server power value (`10*log10(power)`). Linear mode is only a display conversion; CSV and `.escn` always contain power in dB.

## Playback

- Use `Scan playback...` in the `Spatial scan` group or `--scan-playback file.escn`.
- The scan playback bar shows the file name, play/pause, frame index, relative time and a frame slider.
- While scan playback is active, live scan frames continue to be received and recorded but do not replace the displayed playback frame.
- Switch between `Power (dB)` and `Linear (a.u.)` display modes at any time.
