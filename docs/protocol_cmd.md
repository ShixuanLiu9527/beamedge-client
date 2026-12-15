# BeamEdge Network Communication Protocol

[← Back to home](../README.md)

<b>English</b> &nbsp;|&nbsp; <a href="./protocol_cmd_cn.md">简体中文</a>

- Protocol version: 1
- Transport: TCP, single port, little-endian
- Implementation: server `server/net/` (Asio), client `net/control_client`
- Note: The old `[HEADER]/[TAILER]` polling protocol has been removed; this document is the only protocol.

## 1. Transport Model

- TCP single port, default `8080`.
- Only one client is maintained at a time; a new connection replaces the old one.
- Each frame = 40-byte fixed header + `payload_bytes` bytes of payload.
- The client sends control requests; the server returns control responses and actively pushes BF/scan/inference data.
- There is no longer `get_bf/get_scan` polling.
- Control responses are sent before data frames; there is only one writer at a time, so frames are not interleaved.

## 2. Frame Format

| Offset | Size | Field | Description |
| ---: | ---: | :--- | :--- |
| 0 | 4 | `magic` | Bytes `"BEAM"` |
| 4 | 2 | `version` | `1` |
| 6 | 2 | `type` | Message type |
| 8 | 4 | `flags` | Reserved, currently 0 |
| 12 | 4 | `payload_bytes` | Payload length, maximum 8 MB, configurable |
| 16 | 4 | `request_id` | Control request/response pairing; 0 for data frames |
| 20 | 4 | `reserved` | 0 |
| 24 | 8 | `sequence` | Data frame sequence number; 0 for control frames |
| 32 | 8 | `timestamp_ns` | Server send time, UTC nanoseconds |

Both the server and client read a full 40 bytes first, then read the payload according to `payload_bytes`; they do not search for a tail marker.

## 3. Message Types

| Value | Type | Direction | Payload |
| ---: | :--- | :--- | :--- |
| `0x0001` | `CONTROL_REQUEST` | Client -> Server | JSON |
| `0x0002` | `CONTROL_RESPONSE` | Server -> Client | JSON |
| `0x0003` | `BF_DATA` | Server -> Client | Binary |
| `0x0004` | `SCAN_DATA` | Server -> Client | Binary |
| `0x0005` | `INFERENCE_DATA` | Server -> Client | Binary |

The connection is closed on magic/version errors, unknown types, wrong direction or payload overrun.

## 4. Control Protocol

Request:

```json
{"cmd":"start","params":{}}
```

Response:

```json
{"ok":true,"cmd":"start","error":0,"info":"","params":{}}
```

Error codes:

| code | Meaning |
| ---: | :--- |
| 0 | Success |
| 1 | JSON format error |
| 2 | Unknown command |
| 3 | Invalid parameters |
| 4 | Device/algorithm not ready |
| 5 | Busy, control queue full |
| 6 | Internal error |

Commands:

| Command | params | Description |
| :--- | :--- | :--- |
| `ack` | `{}` | Protocol version, server version, capabilities, server limits, inference tensor length |
| `ping` | `{}` | Heartbeat; returns `server_time_ns` |
| `start` | `{}` | Start the beamformer |
| `stop` | `{}` | Stop the beamformer |
| `reset` | `{}` | Stop and then restart with the current configuration |
| `change_beamformer` | `{"beamformer":"mvdr"}` | `mvdr`, `cbf` or `dcrcb` |
| `redirect` | `{"alt":"44.32","az":"-121.34"}` | Modify the pointing direction |
| `validate_config` | Partial fields | Validate parameters only; do not restart the beamformer |
| `change_algorithm_parameters` | Partial fields | Modify and restart |
| `read_algorithm_parameters` | `{}` | Read parameters |
| `enable_scan` | `{"points":"70","alt_min":"15.0","algorithm":"mvdr_dl"}` | Enable scanning and push scan frames |
| `disable_scan` | `{}` | Disable scanning |
| `get_status` | `{}` | Running/connection/inference/scan status, inference tensor length |

All numeric parameters still use JSON strings.

The `params` of `ack` and `get_status` return `inference_tensor_length` (number of elements, `0` when not ready) and `inference_format` (`"q31"`). The client should query this length before receiving inference data.

`ping` is answered immediately by the server's network thread, so it is not delayed by `start/stop` or other control work. The client sends it periodically (2 s by default) and treats a missing reply after `heartbeat_timeout_ms` (8 s by default) as a broken connection, then closes the socket and reconnects. The response contains `server_time_ns` (UTC nanoseconds as a string).

The `alt_min` of `enable_scan` must be strictly greater than 10 degrees and no more than 90 degrees; otherwise invalid parameters are returned. `algorithm` is optional: `"mvdr_dl"` (server default, with per-bin CBF fallback) or `"cbf"`. The client defaults to `"cbf"` and always sends the field explicitly. `get_status` reports the active value as `scan_algorithm`.

### 4.1 Server Limits

The `params.limits` of `ack` returns the server capabilities; the client uses it to set parameter ranges and compute derived metrics:

| Key | Description |
| :--- | :--- |
| `min_fs` | Minimum sample rate, Hz |
| `max_fs` | Maximum sample rate, Hz |
| `min_frequency` | Minimum value for the passband lower/upper limit, Hz |
| `max_frequency` | Absolute upper limit for passband frequencies, Hz |
| `fft_points` | Number of FFT points used for beamforming |
| `dma_buffer_points` | Number of samples per DMA data block |
| `dma_buffer_count` | Number of DMA descriptors |
| `fir_length` | Number of FIR filter taps |
| `inference_frame_time_ms` | Inference frame duration, milliseconds |
| `inference_enabled` | `1` means the inference model is available |
| `max_scan_points` | Upper limit of scan `points (half)` |
| `max_wave_velocity` | Upper limit of the speed of sound, m/s |

All values are JSON strings. When `limits` is not provided, the client uses built-in defaults.

### 4.2 validate_config

`validate_config` accepts the same partial fields as `change_algorithm_parameters` and only performs checks; it does not stop or restart the beamformer. Example successful response:

```json
{"ok":true,"cmd":"validate_config","error":0,"info":"","params":{
  "frequency_resolution_hz":"195.312500",
  "band_bins":"13",
  "inference_frame_samples":"1500",
  "dma_buffer_points":"8192",
  "fir_length":"256",
  "snapshot_time_seconds":"1.024000",
  "block_period_seconds":"0.081920",
  "warnings":"band covers only 13 FFT bins at df=195.312500 Hz; "
}}
```

An empty `warnings` means no obvious problems were found. If the parameters themselves are invalid, `ok = false` is returned. Current checks include:

- Basic ranges: fs, passband, speed of sound, snapshot window, covariance coefficient.
- Whether fs is supported by the ADC controller's SCI mapping.
- Number of FFT bins in the passband; a warning is given when fewer than 16.
- Whether the DMA buffer can hold at least one inference frame.

## 5. BF_DATA

The first 32 bytes of the payload are the data header, followed by `sample_count` little-endian `int32` Q16.16 samples:

| Offset | Size | Field |
| ---: | ---: | :--- |
| 0 | 4 | `sample_rate_millihz`, i.e. Hz * 1000 |
| 4 | 4 | `sample_count` |
| 8 | 4 | `sample_format`, `1 = int32 Q16.16` |
| 12 | 20 | reserved |

- `sequence` increments for each BF frame; the client uses it to detect dropped frames.
- Inference results are no longer placed in the BF header; they are pushed separately via `INFERENCE_DATA`.
- The server pushes while the beamformer is running and a data client is present.

## 6. SCAN_DATA

The first 32 bytes of the payload are the data header, followed by `data_points` little-endian `uint16` energy values:

| Offset | Size | Field |
| ---: | ---: | :--- |
| 0 | 4 | `points_half`, half-count of Fibonacci points |
| 4 | 4 | `data_points`, actual number of points |
| 8 | 4 | `sample_rate_millihz` |
| 12 | 4 | `alt_min_mdeg`, i.e. deg * 1000 |
| 16 | 4 | `min_power_mdb`, i.e. dB * 1000 |
| 20 | 4 | `max_power_mdb`, i.e. dB * 1000 |
| 24 | 4 | `scan_format`, `1 = uint16 min-max normalized` |
| 28 | 4 | reserved |

The client generates the same Fibonacci grid using `points_half/alt_min_mdeg`, validates the length with `data_points`, and restores dB using `min/max_power_mdb`:

```text
power_dB = min_power_mdb/1000 + (raw / 65535.0) * (max_power_mdb - min_power_mdb)/1000
```

Scan frames are pushed only after `enable_scan` and stop after `disable_scan`.

## 7. INFERENCE_DATA

The first 32 bytes of the payload are the data header, followed by `tensor_length` little-endian `int32` Q31 elements:

| Offset | Size | Field |
| ---: | ---: | :--- |
| 0 | 4 | `tensor_length`, number of elements |
| 4 | 4 | `data_format`, `1 = int32 Q31` |
| 8 | 24 | reserved |

- The raw Q31 inference tensor values are decoded as `int32 / 2^31`, with a range of approximately `[-1.0, 1.0)`.
- The server first normalizes the model output by `max(abs(tensor))` and then converts it to Q31; the client bar chart then min-max normalizes the current tensor to `0..100%`.
- The `tensor_length` of each inference frame should equal the `inference_tensor_length` returned by `ack` / `get_status`.
- `sequence` increments for each inference frame; the client uses it to detect dropped frames.
- The server pushes when inference is available, the beamformer is running and a data client is present, at a rate not exceeding `INFERENCE_MAX_RATE_HZ` (currently 10 Hz).
- Inference data is independent of the spatial scan; inference frames may still be pushed even when scanning is not enabled.

## 8. Sending and Backpressure

- Single connection, single writer; control responses have priority, followed by data frames.
- The data queue defaults to 64 frames; when full, the oldest frame is dropped, and the client detects it through `sequence` gaps.
- The control response queue defaults to 16; when full, the connection is closed.
- A new client connection replaces the old client.
- `get_status` returns the running state, connection state, inference availability, etc.; queue depth/dropped-frame statistics can be extended as needed.
- Control commands are executed serially on a separate worker thread, so `start/stop` do not block network reads and writes. `ping` is answered directly on the network thread and bypasses this queue.

## 9. Client Implementation Locations

```text
core/frame_protocol.h/.cpp     Fixed frame header, control response, BF/scan/inference frame parsing
core/inference_utils.h/.cpp    Inference tensor normalization and argmax
core/fibonacci.h/.cpp          Hemisphere Fibonacci grid consistent with the server
core/waveform_buffer.h/.cpp    Waveform ring buffer
net/control_client.h/.cpp      QTcpSocket, command queue, data reception
core/app_config.h/.cpp         AppData configuration read/save
record/vbf_format.h/.cpp       .ebf file header/record/footer
record/vbf_reader.h/.cpp       .ebf sequential reading, playback and CSV export
record/vbf_csv.h/.cpp          .ebf to CSV
record/scan_format.h/.cpp      .escn scan power header/record/footer
record/scan_reader.h/.cpp      .escn sequential reading
record/scan_csv.h/.cpp         scan frame to alt/az/power CSV
record/scan_recording_writer.h/.cpp Scan recording thread
record/recording_naming.h/.cpp Task ID and recording file naming
record/recording_writer.h/.cpp Recording thread
ui/settings_dialog.h/.cpp      Settings dialog
ui/waveform_widget.h/.cpp      Waveform widget
ui/hemisphere_widget.h/.cpp    Hemisphere heat map widget
ui/inference_bar_widget.h/.cpp Inference result bar chart
main.cpp                       Program entry point
tests/client_tests.cpp         Unit tests
```

## 10. Build and Debugging

```bash
./build.sh
```

See [README.md](../README.md) in the repository root for environment dependencies and script arguments; see [usage.md](usage.md) for usage.

Without a board, use `beamedge_mock_server` from the server repository (default `18080`) for debugging; click `Local Mock` in the client to connect automatically.

---

_Shixuan Liu 2025_
