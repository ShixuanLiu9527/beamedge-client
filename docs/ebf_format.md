# BeamEdge BF Recording File `.ebf` Format

[← Back to home](../README.md)

<b>English</b> &nbsp;|&nbsp; <a href="./ebf_format_cn.md">简体中文</a>

This document describes the structure, data types, field meanings and read rules of `.ebf` files byte by byte. The client implementation is located in `record/ebf_format.h`, `record/ebf_format.cpp`, `record/ebf_reader.h`, `record/ebf_reader.cpp` and `record/ebf_csv.cpp`. For ready-to-run Python and MATLAB readers, see [read_recordings.md](read_recordings.md). For usage, see [usage.md](usage.md).

## 1. Conventions

- All multi-byte integers are little-endian (LE), least significant byte first, unless explicitly stated otherwise.
- Signed integers use two's complement. For example, `int32` `-1` is encoded as `FF FF FF FF`.
- Structures in the file are contiguous, with no alignment padding, no NUL terminators and no checksums.
- Offsets in the tables below are measured from the first byte of the containing structure, in bytes.
- `reserved` fields are filled with 0 by the writer and must be ignored by the reader.
- Timestamps are Unix time: `timestamp_ns` is nanoseconds and `arrival_ms` is milliseconds.
- The sample rate field `sample_rate_millihz` is in units of `Hz * 1000`, and the elevation field `alt_min_mdeg` is in units of `deg * 1000`.

Basic data types:

| Type | Bytes | Description |
| :--- | ---: | :--- |
| `uint8` | 1 | Unsigned 8-bit integer |
| `uint16` | 2 | Unsigned 16-bit integer, LE |
| `uint32` | 4 | Unsigned 32-bit integer, LE |
| `uint64` | 8 | Unsigned 64-bit integer, LE |
| `int16` | 2 | Signed 16-bit integer, two's complement, LE |
| `int32` | 4 | Signed 32-bit integer, two's complement, LE |
| `float32` | 4 | IEEE 754 binary32, LE |
| `char[8]` | 8 | 8 ASCII bytes |
| `bytes[N]` | N | Raw byte sequence |
| `JSON` | N | UTF-8 encoded JSON text, no BOM, no trailing NUL |

## 2. File Layout

A normally stopped recording file consists of three parts:

```text
+--------------------------------------+
| File header (16 + N bytes)           |
+--------------------------------------+
| BF record 0 (64 + B0 * C0 bytes)     |
+--------------------------------------+
| BF record 1 (64 + B1 * C1 bytes)     |
+--------------------------------------+
| ...                                  |
+--------------------------------------+
| Footer (48 bytes)                    |
+--------------------------------------+
```

- `N` is the number of bytes of the header JSON.
- `Ck` is the number of samples in BF record `k`; `Bk` is 2 for 16-bit samples and 4 for 32-bit samples.
- BF records may appear zero or more times.
- The footer is written on normal stop. A `.ebf.part` left by an abnormal exit or forced termination may have no footer, but the preceding complete BF records remain valid.

## 3. File Header

The file header is a fixed 16 bytes, followed by `header_json_bytes` bytes of UTF-8 JSON:

| Offset | Size | Type | Field | Value or meaning |
| ---: | ---: | :--- | :--- | :--- |
| 0 | 8 | `char[8]` | `magic` | ASCII `BEAMBF01`, i.e. the bytes `42 45 41 4D 42 46 30 31` |
| 8 | 2 | `uint16` | `version` | File format version, currently fixed to `1` |
| 10 | 2 | `uint16` | `flags` | Reserved, currently `0`, ignored by readers |
| 12 | 4 | `uint32` | `header_json_bytes` | Number of bytes `N` of the following JSON |
| 16 | N | `JSON` | `header_json` | UTF-8 JSON object, immediately after byte 16 |

Example of the first 16 bytes of the file header:

```text
56 55 50 52 53 42 46 31  01 00  00 00  NN NN NN NN
|--------- magic -------| version flags  json bytes
```

Notes:

- `magic` must exactly match the 8 ASCII bytes, case-sensitive.
- The current reader only accepts `version == 1`.
- The JSON length is a byte count, not a character count or UTF-16 code unit count. Multi-byte characters such as Chinese are counted as UTF-8 bytes.
- The JSON has no trailing NUL and no padding. After reading `N` bytes, the next BF record or the footer begins immediately.
- Readers are advised to limit `N`. The current client limit is 4 MiB, and `N` must not be 0.

## 4. Header JSON

The JSON is an object describing the recording context. The client parses it as playback metadata. Field order does not matter; readers must look up fields by name.

| Key | JSON type | Written value or meaning |
| :--- | :--- | :--- |
| `format` | string | Fixed to `BeamEdge-BF` |
| `version` | number | Format version, currently `1` |
| `sample_format` | string | `int16_symmetric` for 16-bit recordings (default) or `int32_q16.16` for 32-bit recordings |
| `bits_per_sample` | number | `16` or `32`; determines the record payload element size |
| `quantization` | string | `symmetric_per_record` for 16-bit recordings, `none` for 32-bit recordings |
| `protocol_version` | number | Server control protocol version, currently `1` |
| `client_version` | string | Client version, e.g. `0.1.0` |
| `sample_rate_millihz` | number | Actual hardware sample rate (`hardware_fs`) at recording time, `Hz * 1000` |
| `server` | string | Server address and port, in the form `host:port` |
| `start_utc` | string | Recording start time, ISO 8601 UTC with milliseconds, e.g. `2023-11-14T22:13:20.000Z` |
| `task_id` | string | Task ID, 4 decimal digits, left-padded with zeros |
| `recording_index` | number | Recording index within this task, starting from `1` |
| `beamformer` | string | Beamformer name bound at recording time: `dcrcb`, `mvdr`, `cbf` or `no_bf`; the beamformer is locked while recording and switching it stops recording. Older files may omit this field and show `Unknown` during playback |
| `no_bf_channel` | string | Optional; when `beamformer` is `no_bf`, records the bypass channel name (`A1`-`A8`, `B1`-`B8`) |
| `op_amp_gain` | number | Microphone-to-ADC linear voltage gain at recording time, V/V; used by playback audio to convert BF sample voltage to sound pressure. Older files may omit this field |
| `sensitivity_at_1khz_db` | number | 1 kHz microphone sensitivity at recording time, dB re 1 V/Pa RMS; used by playback audio. Older files may omit this field |
| `target_alt_deg` | number | Target elevation angle at recording time, in degrees |
| `target_az_deg` | number | Target azimuth angle at recording time, in degrees |
| `algorithm` | object | Algorithm parameters at recording time, see the table below |

All fields of the `algorithm` object are decimal strings, consistent with the network control protocol:

| Key | JSON type | Meaning |
| :--- | :--- | :--- |
| `fs` | string | Sample rate, Hz |
| `wave_velocity` | string | Speed of sound, m/s |
| `lower_frequency` | string | Passband lower limit, Hz |
| `upper_frequency` | string | Passband upper limit, Hz |
| `snapshot_window_size` | string | Snapshot window size |
| `covariance_average_index` | string | Covariance averaging coefficient |

Example:

```json
{
  "format": "BeamEdge-BF",
  "version": 1,
  "sample_format": "int16_symmetric",
  "bits_per_sample": 16,
  "quantization": "symmetric_per_record",
  "protocol_version": 1,
  "client_version": "0.1.0",
  "sample_rate_millihz": 10000000,
  "server": "192.168.50.10:8080",
  "start_utc": "2023-11-14T22:13:20.000Z",
  "task_id": "0000",
  "recording_index": 1,
  "beamformer": "dcrcb",
  "target_alt_deg": 90,
  "target_az_deg": 0,
  "algorithm": {
    "fs": "10000.000000",
    "wave_velocity": "346.000000",
    "lower_frequency": "500.000000",
    "upper_frequency": "3000.000000",
    "snapshot_window_size": "200.000000",
    "covariance_average_index": "0.800000"
  }
}
```

Write rules:

- The client always overrides `format`, `version`, `sample_format`, `bits_per_sample` and `quantization` with values for the selected recording bit depth, even if the caller passes other values.
- The client preserves other keys provided by the caller. Readers should ignore unknown keys; older files without `beamformer` remain valid and show `Unknown` in the playback UI.
- Compact JSON is used when writing; indentation and key order are not guaranteed.
- The JSON text must parse as an object. If parsing fails or the result is not an object, the entire file is invalid.

## 5. BF Record

Each BF record consists of a 64-byte fixed header followed immediately by the sample data:

| Offset | Size | Type | Field | Meaning |
| ---: | ---: | :--- | :--- | :--- |
| 0 | 1 | `uint8` | `type` | Record type; fixed to `0x01` for BF records |
| 1 | 1 | `uint8` | `flags` | Flags, see the table below |
| 2 | 2 | `uint16` | `reserved` | Reserved, written as 0, ignored by readers |
| 4 | 4 | `uint32` | `sample_count` | Number of samples `C` |
| 8 | 4 | `int32` | `inference_identity` | Inference result ID; `-1` when there is no valid result |
| 12 | 4 | `uint32` | `payload_bytes` | Sample data byte count: `C * 2` (16-bit) or `C * 4` (32-bit) |
| 16 | 8 | `uint64` | `sequence` | Server BF frame sequence number |
| 24 | 8 | `uint64` | `timestamp_ns` | Server send time, Unix nanoseconds |
| 32 | 4 | `uint32` | `sample_rate_millihz` | Sample rate of this frame, `Hz * 1000` |
| 36 | 4 | `uint32` | `reserved` | Reserved, written as 0, ignored by readers |
| 40 | 8 | `uint64` | `arrival_ms` | Client receive time, Unix milliseconds |
| 48 | 4 | `int32` | `min_sample` | Minimum original Q16.16 raw sample in this record |
| 52 | 4 | `int32` | `max_sample` | Maximum original Q16.16 raw sample in this record |
| 56 | 4 | `float32` | `scale` | Original Q16.16 raw units per int16 LSB; `0` for 32-bit records or all-zero records |
| 60 | 4 | `uint32` | `reserved` | Reserved, written as 0, ignored by readers |
| 64 | `2 * C` or `4 * C` | `int16[C]` / `int32[C]` | `samples` | Stored sample data, little-endian |

`bits_per_sample` determines whether the payload is `int16[C]` or `int32[C]`. The record header size is fixed regardless of the bit depth.

`flags` bit definitions:

| Bit | Meaning |
| ---: | :--- |
| 0 | `inference_valid`: `1` means the inference result is valid, `0` means invalid |
| 1 to 7 | Reserved, written as 0, ignored by readers |

Field notes:

- `sample_count` may be 0. In this case `payload_bytes` must be 0, and the total record length is still 64 bytes. Empty frames are skipped during playback.
- `inference_identity` is a signed 32-bit integer. It is conventionally `-1` when inference is invalid, but validity should be determined by bit 0 of `flags`.
- Inference results are delivered separately via `INFERENCE_DATA` and are not written to `.ebf`. Real-time frames from the client write `flags=0` and `inference_identity=-1`; the two fields are reserved for format compatibility, and files containing them are read according to the rules above.
- `payload_bytes` is the sample data byte count and does not include the record header. Readers must verify `payload_bytes == sample_count * (bits_per_sample / 8)`.
- `min_sample`, `max_sample` and `scale` describe the original int32 Q16.16 values of the record. They are present in every record, including 32-bit records, where `scale` is `0`.
- `sequence` is incremented by the server for each BF frame. Dropped frames in the recording queue or on the network cause gaps, which can be used to detect dropped frames.
- `timestamp_ns` is the server send time, not the file write time.
- `sample_rate_millihz` is the sample rate of this frame. During normal recording all frames are consistent; frames that differ are skipped during playback.
- `arrival_ms` is the local Unix millisecond time when the client received the frame.

Sample data encoding:

32-bit mode (`sample_format = int32_q16.16`, `bits_per_sample = 32`):

- Each sample is a 4-byte little-endian two's complement `int32`.
- Values use the Q16.16 fixed-point format: `real = raw / 65536`.
- The resolution is `1 / 65536 = 0.0000152587890625`.
- The representable range is `-32768.0` to `32767.9999847412`.

16-bit mode (`sample_format = int16_symmetric`, `bits_per_sample = 16`, default):

- Every record is quantized independently. First compute the original raw minimum `min_sample` and maximum `max_sample` over the record, then:
  - `max_abs = max(abs(min_sample), abs(max_sample))`
  - `scale = max_abs / 32767` as a `float32` (`0` when `max_abs == 0`)
  - `q[i] = clamp(round(raw[i] / scale), -32767, 32767)`
- `q[i]` is stored as a 2-byte little-endian two's complement `int16`.
- `scale` is stored in the record header at offset 56. `min_sample` and `max_sample` are stored at offsets 48 and 52.
- To reconstruct: `raw'[i] = round(q[i] * scale)`; `real = raw' / 65536`.
- Symmetric quantization reserves the value `-32768`, so the quantized range is `[-32767, 32767]`.
- The quantization error per sample is at most `scale / 2` in original Q16.16 raw units.
- Playback and CSV export use the stored scale, so the reconstructed waveform preserves each record's amplitude.

| raw (decimal) | raw (uint32 hex) | Bytes (LE) | Actual value |
| ---: | :--- | :--- | ---: |
| 0 | `0x00000000` | `00 00 00 00` | 0.0 |
| 1 | `0x00000001` | `01 00 00 00` | 0.0000152587890625 |
| -1 | `0xFFFFFFFF` | `FF FF FF FF` | -0.0000152587890625 |
| 32768 | `0x00008000` | `00 80 00 00` | 0.5 |
| -32768 | `0xFFFF8000` | `00 80 FF FF` | -0.5 |
| 65536 | `0x00010000` | `00 00 01 00` | 1.0 |
| -65536 | `0xFFFF0000` | `00 00 FF FF` | -1.0 |
| 2147483647 | `0x7FFFFFFF` | `FF FF FF 7F` | 32767.9999847412 |
| -2147483648 | `0x80000000` | `00 00 00 80` | -32768.0 |

### 5.1 Complete 32-bit Record Example

Assume a 32-bit BF record contains 2 samples, inference is valid with inference ID 7, the sequence number is 42, the server timestamp is `1700000000000000000` ns, the sample rate is `10000000` mHz (10 kHz), the client receive time is `1700000000123` ms, and the two samples are `1.0` and `-0.5`:

| Offset | Field | Value | Encoded bytes (hex) |
| ---: | :--- | ---: | :--- |
| 0 | `type` | 1 | `01` |
| 1 | `flags` | 1 | `01` |
| 2 | `reserved` | 0 | `00 00` |
| 4 | `sample_count` | 2 | `02 00 00 00` |
| 8 | `inference_identity` | 7 | `07 00 00 00` |
| 12 | `payload_bytes` | 8 | `08 00 00 00` |
| 16 | `sequence` | 42 | `2A 00 00 00 00 00 00 00` |
| 24 | `timestamp_ns` | 1700000000000000000 | `00 00 2A 36 FE 9C 97 17` |
| 32 | `sample_rate_millihz` | 10000000 | `80 96 98 00` |
| 36 | `reserved` | 0 | `00 00 00 00` |
| 40 | `arrival_ms` | 1700000000123 | `7B 68 E5 CF 8B 01 00 00` |
| 48 | `min_sample` | -32768 | `00 80 FF FF` |
| 52 | `max_sample` | 65536 | `00 00 01 00` |
| 56 | `scale` | 0.0 | `00 00 00 00` |
| 60 | `reserved` | 0 | `00 00 00 00` |
| 64 | `samples[0]` | 1.0, raw 65536 | `00 00 01 00` |
| 68 | `samples[1]` | -0.5, raw -32768 | `00 80 FF FF` |

The entire record is 72 bytes:

```text
01 01 00 00 02 00 00 00 07 00 00 00 08 00 00 00
2A 00 00 00 00 00 00 00 00 00 2A 36 FE 9C 97 17
80 96 98 00 00 00 00 00 7B 68 E5 CF 8B 01 00 00
00 80 FF FF 00 00 01 00 00 00 00 00 00 00 00 00
00 00 01 00 00 80 FF FF
```

## 6. File Footer

A 48-byte footer is written when recording stops normally:

| Offset | Size | Type | Field | Meaning |
| ---: | ---: | :--- | :--- | :--- |
| 0 | 1 | `uint8` | `type` | End marker, fixed to `0xFF` |
| 1 | 7 | `uint8[7]` | `reserved` | Reserved, written as 0, ignored by readers |
| 8 | 8 | `uint64` | `frame_count` | Total number of BF records |
| 16 | 8 | `uint64` | `payload_bytes` | Sum of the stored sample data byte counts of all BF records, excluding record headers |
| 24 | 8 | `uint64` | `end_timestamp_ns` | `timestamp_ns` of the last BF record |
| 32 | 4 | `int32` | `min_sample` | Global minimum original Q16.16 raw sample in the recording |
| 36 | 4 | `int32` | `max_sample` | Global maximum original Q16.16 raw sample in the recording |
| 40 | 4 | `float32` | `scale` | Global symmetric quantization scale (`global max_abs / 32767`); `0` for 32-bit recordings or empty recordings |
| 44 | 4 | `uint32` | `reserved` | Reserved, written as 0, ignored by readers |

Notes:

- `frame_count` is the number of BF records successfully written to the file, not the number of received frames. Frames dropped in the recording queue are not counted.
- `payload_bytes` accumulates only sample data and does not include record headers or the footer. It uses the stored element size (2 or 4 bytes), not always 4 bytes.
- If there are no BF records during recording, the client writes `frame_count = 0`, `payload_bytes = 0`, `min_sample = 0`, `max_sample = 0`, `scale = 0`, and sets `end_timestamp_ns` to the current Unix millisecond time multiplied by `1e6`.
- The footer `min_sample`, `max_sample` and `scale` are global statistics. They are informational; decoding each 16-bit record still uses the per-record `scale` stored in the record header.
- The footer is the last structure in the file; no data should follow it.
- When reading the footer, the current client does not cross-check it against the actual record count.

A footer example corresponding to Section 5.1:

```text
offset 0:  FF 00 00 00 00 00 00 00
offset 8:  01 00 00 00 00 00 00 00   frame_count = 1
offset 16: 08 00 00 00 00 00 00 00   payload_bytes = 8
offset 24: 00 00 2A 36 FE 9C 97 17   end_timestamp_ns
offset 32: 00 80 FF FF               min_sample = -32768
offset 36: 00 00 01 00               max_sample = 65536
offset 40: 00 00 00 00               scale = 0.0 (32-bit record)
offset 44: 00 00 00 00               reserved
```

## 7. Recording Process and File Naming

- The client generates a task ID on each startup: the Unix seconds timestamp modulo 10000, left-padded to 4 digits. For example, seconds `...0427` corresponds to task ID `0427`.
- File name format: `task<task_id>_id<index>.ebf`, e.g. `task0427_id1.ebf`.
- `index` starts at 1. Before starting recording, the client scans the recording directory for files with the prefix `task<task_id>_id`, including `.part` files, and takes the maximum index plus 1. This prevents overwriting old files after a client restart or when task IDs repeat.
- If the target `.ebf` already exists, recording fails to start.
- Write process:
  1. Create `<final file name>.ebf.part` and open it in truncate mode.
  2. Write the file header and JSON.
  3. Write one BF record for each received BF data frame.
  4. On normal stop, write the footer, flush and close the file.
  5. Rename `.ebf.part` to `.ebf`.
- On abnormal exit or write failure, keep `.ebf.part`. This file has no footer, but complete BF records already written remain valid.
- When the recording thread queue is full, the oldest frames are dropped and counted. This causes `sequence` gaps, but the file structure is unaffected.
- Only BF data is recorded. Spatial scan data is not written to `.ebf`.
- Do not read `.ebf.part` as a stable file while recording is still in progress. Read it after recording stops or the program exits abnormally.

## 8. Read Rules

The following rules describe the behavior of the current client `EbfReader` and are also compatibility rules that external readers should follow.

### 8.1 Header Validation

1. Read 16 bytes. If fewer than 16 bytes are available, the file is invalid.
2. Check whether `magic` equals `BEAMBF01`.
3. Check whether `version` is 1; other versions are not supported.
4. Read `header_json_bytes`. If the value is 0 or greater than 4 MiB, the file is invalid.
5. Read exactly `N` bytes of JSON. If fewer are available, the file is invalid.
6. The JSON must parse as an object, otherwise the file is invalid.
7. Determine the sample width from `bits_per_sample` (`16` or `32`); if it is absent, use `sample_format` (`int16_symmetric` means 16-bit, otherwise 32-bit).

### 8.2 Record Loop

Start the loop after the file header:

1. Read 1 byte `type`. If the end of file has been reached, end normally; a missing footer also counts as an end.
2. If `type == 0xFF`, the footer has been reached. Read the remaining 47 bytes.
   - Fewer than 47 bytes: mark as truncated, end normally.
   - Complete footer: mark the footer as present, parse the global `min_sample`, `max_sample` and `scale`, then end normally.
3. If `type == 0x01`, read the remaining 63 bytes of the record header.
   - Incomplete header: mark as truncated, end normally.
   - Parse `sample_count` and `payload_bytes`.
   - If `sample_count > 16777216` or `payload_bytes != sample_count * bytes_per_sample`, the file is corrupted; return an error.
   - Read `payload_bytes` bytes of sample data.
   - If fewer are available, mark as truncated, end normally.
   - For 16-bit records, decode each int16 using the per-record `scale` at offset 56: `raw = round(q * scale)`.
   - Otherwise decode as a complete BF record and continue the loop.
4. Any other `type` value: unknown record type; return an error.

### 8.3 Incomplete Files

- `.ebf.part` or files left after a crash usually have no footer.
- An incomplete record at the end is discarded. Earlier complete records remain valid.
- Readers should treat "file end incomplete" and "missing footer" as warnings, not fatal errors.
- If the record header is complete but the declared length exceeds the remaining file length, it is also treated as incomplete.

### 8.4 Playback Handling

When the client plays back `.ebf`:

- Only BF records are accepted; scan data is not displayed.
- The sample rate is taken from the `sample_rate_millihz` of the first BF record. If that value is 0, the `sample_rate_millihz` in the header JSON is used. If neither can determine it, playback fails.
- Frames whose `sample_rate_millihz` is non-zero and differs from the first frame are skipped, and the skip count is written to the log.
- Empty frames (sample count 0) are skipped.
- The entire file is loaded into memory. If the file exceeds 512 MiB, the user is asked for confirmation first.
- For 16-bit recordings, samples are reconstructed with each record's stored `scale`; the log reports the global min/max/scale when the footer is present.
- Incomplete records at the end are ignored. A missing footer is logged, but complete records can still be played back.
- Playback and CSV export are read-only operations and do not modify the source file.

### 8.5 CSV Export

- The entire `.ebf` file is exported, not the current playback time range.
- Only complete BF records are exported.
- UTF-8 CSV is output, starting with 4 lines of `#` comments, followed by one row per sample.
- Column definitions and units are described in Section 9.4 of [usage.md](usage.md).

## 9. External Reader Pseudocode

```c
read_exact(16, header);
require(memcmp(header, "BEAMBF01", 8) == 0);
require(le_u16(header + 8) == 1);
uint32_t n = le_u32(header + 12);
require(n > 0 && n <= 4 * 1024 * 1024);
read_exact(n, json_text);
parse_json_object(json_text);

int bits = json_bits_per_sample_or_from_sample_format(json_text);
require(bits == 16 || bits == 32);
int bytes_per_sample = bits / 8;

for (;;)
{
    uint8_t type;
    if (read(&type, 1) == 0)
        break;                          /* clean end without footer */
    if (type == 0xFF)
    {
        uint8_t footer[48];
        if (read_exact_or_eof(footer, 47) != 47)
            truncated = true;           /* incomplete footer */
        break;
    }
    if (type != 0x01)
        fail("unknown record type");

    uint8_t record[64];
    record[0] = type;
    if (read_exact_or_eof(record + 1, 63) != 63)
    {
        truncated = true;               /* incomplete record header */
        break;
    }

    uint32_t count = le_u32(record + 4);
    uint32_t payload_bytes = le_u32(record + 12);
    require(count <= 16777216);
    require(payload_bytes == count * bytes_per_sample);

    uint8_t *payload = malloc(payload_bytes);
    if (read_exact_or_eof(payload, payload_bytes) != payload_bytes)
    {
        truncated = true;               /* incomplete sample data */
        break;
    }

    float record_scale = 0.0f;
    memcpy(&record_scale, record + 56, 4); /* little-endian float32 on LE hosts */

    for (uint32_t i = 0; i < count; ++i)
    {
        int32_t raw;
        if (bytes_per_sample == 2)
        {
            int16_t q = (int16_t)le_u16(payload + i * 2);
            raw = (int32_t)llround(q * record_scale);
        }
        else
        {
            raw = (int32_t)le_u32(payload + i * 4);
        }
        double value = raw / 65536.0;
        /* use value */
    }
}
```

## 10. Version and Compatibility

- The current file format version is 1. The `version` field in the file header determines the layout; the `version` in the JSON is a descriptive field and should match the header.
- The format supports 16-bit symmetric quantization (default) and 32-bit Q16.16 samples. The sample width is stored in `bits_per_sample`; each 16-bit record stores its own `min_sample`, `max_sample` and `scale`, and the footer stores global statistics.
- Readers encountering other header versions should reject the entire file rather than guessing compatibility.
- `reserved` fields and undefined `flags` bits must be ignored and must not be used for other purposes.
- The current reader reports an error on unknown record types. If new record types need to be added in the future, the format version must be incremented, or old readers must be able to skip them safely by length.
- Adding optional JSON keys is compatible; old readers should ignore unknown keys.
- All multi-byte integers and float32 values are fixed to little-endian, regardless of host byte order.

---

_Shixuan Liu 2025_
