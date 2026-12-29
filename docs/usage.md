# BeamEdge Client Usage Guide

[← Back to home](../README.md)

<b>English</b> &nbsp;|&nbsp; <a href="./usage_cn.md">简体中文</a>

This document is intended for client users and explains connection, control, display, recording, playback and settings. For compilation, environment dependencies and the build script, see [README.md](../README.md) in the repository root. For the `.ebf` file format, see [ebf_format.md](ebf_format.md); for scan recordings see [scan_format.md](scan_format.md). For the network protocol, see [protocol_cmd.md](protocol_cmd.md).

## 1. Launching the Program

After building, run:

```bash
./build/beamedge_client.exe
```

When `beamedge_client.exe` is double-clicked directly in File Explorer, the system must be able to find the Qt DLLs. You can run `windeployqt` to deploy the dependencies, or add `D:/QT6.11/6.11.0/mingw_64/bin` to the system `PATH`. For details, see [README.md](../README.md).

### 1.1 Command-Line Arguments

| Argument | Description |
| :--- | :--- |
| `--host <host>` | Used with `--connect`; specifies the server address |
| `--port <port>` | Used with `--connect`; specifies the server port |
| `--connect` | Connect automatically after startup. Uses `127.0.0.1` if `--host` is not given, and `18080` if `--port` is not given or invalid |
| `--playback <file>` | Open the specified `.ebf` or `.part` file after startup and enter BF playback |
| `--scan-playback <file>` | Open the specified `.escn` scan recording after startup and enter scan playback |
| `--tab <index>` | Switch to the specified tab after startup: `0` for output waveform, `1` for spatial scan, `2` for system status |
| `--screenshot <file>` | Wait for a period, save the main window as an image and exit; used for UI automation |
| `--screenshot-delay <ms>` | Milliseconds to wait before the screenshot, default `1500`, minimum `100` |
| `-h`, `--help` | Show help |
| `--version` | Show version |

Example:

```bash
# DHCP direct connection to the board
./build/beamedge_client.exe --connect --host 192.168.50.10 --port 8080

# Connect to the local mock
./build/beamedge_client.exe --connect --host 127.0.0.1 --port 18080

# Open a recording file for playback
./build/beamedge_client.exe --playback recordings/task1234_id1.ebf

# Capture the spatial scan tab
./build/beamedge_client.exe --tab 1 --screenshot hemi.png --screenshot-delay 2000
```

Note: when `--connect` is passed on the command line without `--host`, the mock address `127.0.0.1:18080` is used. The `Connect board` button uses the board host/port saved in Settings (default `192.168.50.10:8080`).

## 2. Interface Layout

The left side is the operation area. From top to bottom:

- `Connection & restart`: connect/disconnect toggle button, restart server, updater/main-server status icons with small status text, and connection status. Local Mock is in Settings -> `Developer`.
- `Algorithm parameters`: sampling rate `fs`, `Other algorithm parameters` and an `Apply` button. The header has a collapse/expand button on the right.
- `Beam control`: beamforming algorithm, apply algorithm, start/stop toggle button, reset, pointing angles, apply pointing, BF recording and playback. Shown only on the `Output waveform` tab; `Open...`, `?` and the collapse/expand button sit in the panel header, and the record button is right-aligned.
- `Scan control`: a scan toggle, scan recording, and scan playback. Shown only on the `Spatial scan` tab; `Open...`, `?` and the collapse/expand button sit in the panel header, and the record button is right-aligned.
- `Device management`: embedded tabs `Server update`, `Model update`, `Device configuration` and `Microphone health`; clicking a tab renders its content directly below the tab bar inside the panel (no separate window), and the content height follows the active tab. Shown on both main tabs, with a collapse/expand button in the header.
- `System status`: at the bottom of the left column, collapsed by default; click the collapse/expand button in the header to show or hide runtime status and the log.

The Connection & restart, Algorithm parameters and Device management panels are shown on both tabs. The `?` help icon in the `Beam control` and `Spatial scan` headers shows the corresponding hint when hovered. The arrow button in the header of `Algorithm parameters`, the visible Beam/Scan control panel, `Device management` and `System status` collapses or expands the panel content, leaving only the header when collapsed.

The right side contains tabs:

- `Output waveform`: real-time BF waveform or `.ebf` playback.
- `Spatial scan`: spatial scan heat map and inference result bar chart.
- `System status`: runtime status and the `Log` card with control commands, responses, connection and error logs.

The status bar at the bottom of the window shows transient operation results or error messages.

### 2.1 Menus and shortcuts

The top `File`, `Tools`, `Settings` and `Help` buttons provide common actions:

| Action | Menu | Shortcut |
| :--- | :--- | :--- |
| Open BF/scan playback | File -> Open... | `Ctrl+O` |
| Recent recordings | File -> Recent recordings | - |
| Open recording folder | File -> Open recording folder | - |
| Open log folder | File/Tools -> Open log folder | `Ctrl+L` |
| Start/stop BF recording | Tools -> Start/stop recording | `Ctrl+R` |
| Start/stop scan recording | Tools -> Start/stop scan recording | `Ctrl+Shift+R` |
| Start/stop/restart beamformer | Tools | `F5` / `Shift+F5` / `F6` |
| Expand/collapse spectrum or STFT plot | Tools | `Ctrl+E` |
| Server update / model update / device config / microphone health | Left sidebar `Device management` embedded tabs | - |
| Check for updates | Tools -> Check for updates... | `Ctrl+U` |
| Settings | Settings | `Ctrl+,` |
| Quit | File -> Quit | `Ctrl+Q` |
| User guide / licenses | Help | - |

`File -> Recent recordings` keeps the last 10 completed `.ebf`/`.escn` files and opens the matching playback when clicked. Missing paths are skipped; `Clear recent list` empties the list.

## 3. Connecting to the Server

The default connection mode is a direct DHCP connection:

- The board `eth0` is fixed at `192.168.50.10/24` and runs a dnsmasq DHCP service.
- Keep the Windows Ethernet adapter set to `Obtain an IP address automatically`; after plugging in the cable it should receive `192.168.50.100-200`.
- The board does not issue a default gateway or DNS server to the PC, so Wi-Fi is unaffected.
- The board default is `192.168.50.10:8080`; it can be changed in Settings.

Operations:

1. Confirm that the Windows Ethernet adapter uses automatic DHCP. You can use `ipconfig /all` to check whether the DHCP server is `192.168.50.10`.
2. Start the client. The board address and port are stored in `client_config.json` and edited through Settings; the default is `192.168.50.10:8080`.
3. Click `Connect board` to connect. For a board-less test, open Settings -> `Developer` and click `Local Mock`.
4. For a board connection the client first checks `get_standby_status` on the updater port (default 8081):
   - reaching 8081 is enough to consider the board online; while 8081 is offline the client does not attempt to connect to 8080 and keeps polling 8081.
   - if 8081 reports standby or a standby transition, the client does not connect to 8080 and checks standby status about once per second; it tries 8080 only after the state becomes `running` (not in standby).
   - below the connect button, two small icons represent the updater server (8081) and main server (8080). Online icons are green and offline icons are gray; the adjacent small text shows `Running`, `Standby` or `Offline` (the main-server icon is gray and shows `Standby` while the board is in standby).
5. After 8081 confirms the board is not in standby, the client connects to 8080. After the TCP connection is established, it sends `ack` first to confirm the server identity. Until the server replies successfully, all parameter controls and actions remain disabled, and no other command is sent. Once the identity is confirmed, the client sends `read_algorithm_parameters` and `get_status` to fill the algorithm and running state.
6. After connecting, the same button changes to `Disconnect`; click it again to disconnect actively. If recording is in progress when disconnecting, the client stops recording and keeps the data already written.
7. Click `Restart server` to send `restart_server`. The server replies with `state=restarting` and restarts the `beamedge-server` process; the current connection closes and the client reconnects automatically. Use this button after changing the array configuration, FIR length or model upload to apply the changes without power-cycling the board.

If the board IP has been changed, or the address was modified with `setup_all.sh --ip`, update the board address/port in Settings. The port is determined by the board's `configs/server_config.json` and defaults to `8080`.

The `Local Mock` button is in Settings -> `Developer`; it connects to `127.0.0.1:18080`. This is suitable for debugging without a board.

The server maintains only one client connection at a time. A new connection replaces the old one.

## 4. Algorithm Parameters

The sampling rate `fs` is on the main screen, in the `Algorithm parameters` card. All other algorithm parameters are on the `Algorithm & scan` tab of the Settings dialog (`Ctrl+,`).

| Location | Field | Unit | Default | Range | Description |
| :--- | :--- | :--- | ---: | ---: | :--- |
| Main screen | `Sampling rate fs` | Hz | 10000 | Server-limited, default 10 to 120000 | Configured beamformer sample rate; the small line below it shows the actual effective rate reported by the server |
| Settings | `Speed of sound` | m/s | 346 | 1 to 100000 | Used for beamforming and spatial scanning |
| Settings | `Passband lower limit` | Hz | 500 | 0.1 to 60000 | Band-pass filter lower limit |
| Settings | `Passband upper limit` | Hz | 3000 | 0.1 to 60000 | Band-pass filter upper limit |
| Settings | `Snapshot window` | Equivalent snapshots | 200 | 1 to 1000000 | Covariance estimation window |
| Settings | `Covariance averaging` | None | 0.8 | 0 to 0.9 | Covariance matrix averaging coefficient |

All floating-point input fields use 0.1 precision and a 0.1 step. Values are sent to the server with 6 decimal places.

The `Other algorithm parameters` button next to `Apply` opens Settings directly on the `Algorithm & scan` tab. The `Apply` button on the main screen sends `fs` together with the other algorithm values currently held by the client. The `Apply` button at the bottom of the Settings dialog saves all settings and sends the complete algorithm set when any value changed; it shows `Applying...` and then `✓` after the server confirms, and the dialog stays open so the result is visible. The server restarts the beamformer after a successful algorithm apply. If scan settings changed while scanning is enabled, the client automatically restarts the scan with the new parameters. Scan taper, weighting, points and minimum elevation are on the same Settings tab; see Section 10.

Parameter delivery is shown directly on the buttons: after a click the button temporarily reads `Applying...`, and once the server confirms success a `✓` is appended to its text. Editing the corresponding parameter (`fs`, beamforming algorithm or pointing angle) removes the check again until the next successful apply. A rejected or timed-out request leaves no check; the error is written to the log and status bar.

The Settings tab also provides these buttons:

- `Read`: sends `read_algorithm_parameters` and refreshes all algorithm fields, including the main `fs` field.
- `Check`: sends `validate_config` with the current fields, asking the server only to validate the parameters without restarting the beamformer. The result is shown below the buttons and written to the `Log` card.

After a successful connection, the client reads the server capabilities from `limits` in `ack` and adjusts the parameter ranges when Settings is opened. If `ack` does not provide limits, the built-in defaults are used.

`Check` returns the frequency resolution, the number of FFT bins in the passband, the inference frame length and warnings. For example, at 100 kHz with a 1024-point FFT:

```text
df = 97.65625 Hz
passband 500..3000 Hz covers about 25 bins
```

The client performs basic validation before applying:

- `fs` is within the server limits.
- `Server minimum frequency <= passband lower limit < passband upper limit < fs/2`.
- The speed of sound is greater than 0, and the snapshot window is at least 1.
- The covariance averaging coefficient must be in `[0, 1)`.

If validation fails or the server rejects the request, the client logs an error; after a failed parameter application, it automatically re-reads the server parameters to avoid a persistent mismatch between the UI and the server state.

The hardware sample rate is generated by frequency division, so the actual hardware rate can differ slightly from the configured `fs`. The server reports the actual rate in the `hardware_fs` field of the `read_algorithm_parameters` response; the client shows it as a small `Actual hardware division: ... Hz` line below the `Sampling rate fs` field on the main screen and in Settings (hover shows the configured value). Live waveform time axes, spectrum/STFT bin calculations, the recording header `sample_rate_millihz`, and disk estimates use the actual hardware sample rate; configuration delivery, server limits, and passband validation still use the configured `fs`. `.ebf` playback continues to analyze at the file's own sample rate. If an older server does not return `hardware_fs`, the client falls back to the configured `fs` (and uses the actual rate carried in BF frame headers once frames arrive).

After applying a new `fs`, the client rebuilds the waveform buffer according to the actual effective sample rate reported by the server and resets the waveform view. All numeric parameters are sent as decimal strings with 6 decimal places, as required by the server protocol.

## 5. Beam Control

### 5.1 Beamforming Algorithm

The `Beamforming algorithm` drop-down provides:

- `dcrcb`
- `mvdr`
- `cbf`
- `no_bf` (`No BF`): skips the beamforming weight solve and passes through the selected raw ADC channel (`A1`-`A8`, `B1`-`B8`) through the FIR bank. Hovering `No BF` in the drop-down shows a bypass channel selector on the right (default `A1`); after clicking `Apply algorithm`, the item shows the selected channel as `No BF (channel)`.

Click `Apply algorithm` to send `change_beamformer`. Switching algorithms restarts the beamformer.

### 5.2 Start, Stop, Reset

- `Start / Stop`: one toggle button for the main beamformer; it shows `Start` while the main beamformer is stopped and sends `start` when clicked, and shows `Stop` while running and sends `stop` when clicked. Its state follows `running` from the server `get_status` response. The main beamformer and spatial scan are controlled independently: stopping the beamformer does not disable an enabled spatial scan, and starting the beamformer does not interrupt scan.
- `Reset`: sends `reset`; stops and restarts only the beamformer with the current in-memory configuration. It does not reload configuration files or the inference model; if scan is enabled, scan resumes after the restart. Use `Restart server` in the left-side `Connection & restart` panel to reload configuration files and the model.

After a command is executed, the client sends `get_status` again to refresh the running state and button availability.

### 5.3 Pointing

- `Pointing alt`: elevation angle, range `-90` to `90` degrees in 0.1 degree steps; `90` means zenith.
- `Pointing az`: azimuth angle, range `-180` to `180` degrees in 0.1 degree steps.

Modifying these two values immediately updates the beam-pointing marker on the hemisphere heat map, but does not send anything. Only after clicking `Apply pointing` is `redirect` sent.

### 5.4 BF Recording

`Start recording` below `Apply pointing` records the BF stream to `.ebf`. A server connection is required; when recording starts the active beamformer is bound and written to the header `beamformer` field. `Open...` next to it opens a `.ebf`/`.part` file for playback. The recording directory is configured in Settings -> `Client` -> `Recording`; see Section 8 for file naming and finalization details.

## 6. Spatial Scan

Operations:

- `Enable scan` switch: independent from the main beamformer. Turning it on sends `change_scan_taper` first (`taper`, `sidelobe_level_db` 30 dB), then `enable_scan` with `points`, `alt_min` and `weighting` (the server ignores `algorithm`; scanning always uses CBF); turning it off sends `disable_scan`. Scan can be started in scan-only mode while the beamformer is stopped, and scan and the main beamformer can run simultaneously; disabling scan does not stop a running main beamformer.
- Once enabled, the server pushes scan frames up to the active power-mode limit (`performance` up to 60 Hz, `balanced` up to 30 Hz, `low_power` up to 10 Hz) and the client draws the heat map on the `Spatial scan` tab; `Scan rate` at the right of the toolbar shows the actual `SCAN_DATA` frame rate received in the latest statistics window (Hz).
- The `3D` toggle next to the display mode switches to a 3D hemisphere. Drag with the left button to rotate, drag with the right/middle button (or Shift+left) to pan, use the wheel to zoom, and double-click to reset. The full upper hemisphere (0-90 degrees) is drawn; scan data below the configured minimum elevation is shown as a neutral band. XYZ axes and a device reference box are drawn at the origin.
- The `Raw data` toggle in the toolbar uses a lighter nearest-sample inverse-distance interpolation and overlays the actual Fibonacci sample points as small circular markers, revealing the sampling grid and filling the full circle (including below the minimum elevation); turn it off to restore the smooth interpolated heat map.

Heat map notes:

- The center is near the zenith and the outer ring is at low elevation. North `N` is up, east `E` is right, south `S` is down, and west `W` is left.
- The sparse Fibonacci samples are interpolated onto a smooth regular grid before display; the header box shows `alt min`, `min SPL` and `max SPL`. BeamEdge Server v1.3.3+ uses CBF only for spatial scanning; scan taper, frequency weighting (`Z`, `A` or `B`), points and minimum elevation are in Settings -> `Algorithm & scan`; defaults are Chebyshev (30 dB sidelobe attenuation), Z weighting, 100 and 15 degrees. The 1 kHz microphone sensitivity and op-amp gain read from the server array configuration are shown read-only in the same panel. On the first launch the client reads the current algorithm and scan parameters from the server and saves them to `client_config.json`; later launches reuse the saved values. Changes take effect the next time scanning is enabled; if scanning is already enabled when Settings is applied, the client automatically restarts it.
- How quickly the scan hot spot clears after sound stops is governed by the server covariance exponential averaging; reducing `Snapshot window` in Settings -> `Algorithm & scan` makes the scan respond faster and clear the hot spot sooner (smaller is faster, larger is smoother). The client adds no extra temporal smoothing and displays the latest received scan frame.
- Colors are normalized by the server-provided minimum/maximum dB SPL to `uint16`; the client restores dB SPL using `min_power_mdb` and `max_power_mdb`.
- Hovering the mouse shows the cursor `alt`, `az` and interpolated value.
- The map marks the peak SPL point and the current beam pointing.
- Double-clicking the heat map fills that position's `alt` and `az` into the beam control on the left; `redirect` is only sent after clicking `Apply pointing`.
- Scan data is not written to `.ebf` recording files; use the separate `.escn` scan recording instead.

<img src="images/client_heat.png" width="900" alt="Spatial scan heat map example" />

### 6.1 Scan Recording, Playback and CSV

- The display-mode selector above the heat map switches between `SPL` (dB SPL) and `Sound pressure` (Pa). Sound pressure mode converts `p = 20e-6 * 10^(spl_dB/20)` Pa only for display.
- `Start recording` in the `Scan control` group records the scan SPL stream as `task<task ID>_scan<index>.escn`. Only dB SPL is stored, as int32 milli-dB; sound pressure is derived for display. The active beamformer is bound at recording start and written to the header `beamformer` field. While recording, the button becomes a highlighted `Stop recording`; after stopping it shows `Saving...` while the file is finalized on the writer thread, and the saved path is written to the log and status bar.
- `Open...` opens a `.escn`/`.part` file. The spatial scan page then shows a top info bar with the file name, beamformer (or `Unknown` when an older file lacks the field), sample rate and bandwidth (or `-` when missing), plus the scan playback bar with play/pause, frame index, relative time, a frame slider, `Export CSV...` and `Exit playback`. Live scan data continues to be received and recorded but does not replace the playback frame.
- `Export CSV...` in the scan playback bar exports the **currently displayed scan frame** as exactly three columns: `alt,az,spl_db`. This is always dB SPL; the display mode does not change the exported values.

### 6.2 Inference Result Bar Chart

The `Spatial scan` page is split into two columns: scan data on the left and inference data on the right. The inference chart is a horizontal bar chart:

- One row per tensor element; rows are labeled `#0`, `#1`, ... and bars extend from 0 to 100%.
- Each frame is min-max normalized by the current tensor and displayed as `0` to `100%`.
- The row with the maximum value is marked in orange, and the title shows `argmax=#N`.
- Hovering the mouse shows the raw Q31 value, decoded value and percentage of that element. Long tensors scroll vertically.
- Inference data is independent of the spatial scan. Even if the scan is not enabled, inference frames are still received as long as the beamformer is running and inference is available.
- The inference frame rate does not exceed 10 Hz.
- The `Fault ID` status is updated to the argmax index of the most recent inference tensor.

## 7. Output Waveform

### 7.1 Real-Time Waveform Controls

- `Auto-follow`: the view scrolls with the latest data. Enabled by default.
- `Freeze`: freezes the current view; data continues to be received and buffered in the background.
- `Display length`: length of the displayed time window, range `0.5` to `120` seconds. Enter a value and click `Apply`; it does not take effect while typing.
- `Reset view`: restores auto-follow and the default window; during playback, restores the full recording view.
- `Spectrum`: toggles the FFT panel below the waveform; see Section 7.3.

### 7.2 Mouse Operations

Real-time mode:

| Operation | Effect |
| :--- | :--- |
| Mouse wheel | Zooms the time axis anchored at the mouse position |
| `Ctrl + wheel` | Zooms the vertical axis |
| Left-button drag | Pans the view |
| Right- or middle-button drag | Pans the view |
| Double-click waveform | Restores auto-follow and the default view |
| Mouse hover | Shows time, sample index and amplitude |

Mouse operations in playback mode are different; see Section 9.

The upper-left corner of the waveform shows the current sample rate, display window length and buffered sample count. The Y-axis selector provides:

- `Adaptive`: follows the visible data range.
- `Fixed range`: uses a fixed minimum and maximum entered next to the selector.
- `Zero-center fixed`: keeps the zero line centered with a fixed `+/-a` range.
- `Zero-center adaptive`: keeps the zero line centered while following the largest absolute amplitude.

The default for both live display and `.ebf` playback is `Zero-center adaptive`. Y-axis tick labels use scientific notation, and `Ctrl + wheel` switches to a fixed range that is reflected in the controls.

`Fixed range` and `Zero-center fixed` show an `Apply` button: edit the range values and click `Apply`; the Y axis does not change while typing. The two adaptive modes take effect immediately and do not show an Apply button.

### 7.3 Spectrum

The `Spectrum` button after the Y-axis controls shows or hides a spectrum panel below the waveform. When enabled, a background thread computes the FFT of the displayed window, using at least 256 samples, ending at the current display window's end; the panel shows frequency on the horizontal axis and either linear magnitude or power dB on the vertical axis (`Amplitude` selector). If the displayed window is shorter than 256 samples, the spectrum panel stays visible and shows `Not enough data`. Hover or drag over the panel to read the frequency and amplitude of a vertical cursor; hovering snaps to the nearest available FFT bin. During playback, hold the left mouse button and drag on the spectrum plot to select and zoom into a frequency range (the same operation as waveform time-range zoom); drag on the zoomed view to zoom further. In playback, the `Zoom out` button in the spectrum toolbar returns to the previous zoom range (or the full range when there is no history), and `Restore` returns directly to the full frequency range; double-clicking the spectrum or clicking `Reset view` also restores the full frequency range.

The `Cursor` button shows two draggable A/B frequency cursors. The measurement box reports A/B frequencies, Δf, in-band power and RMS between the cursors. Spectrum CSV export writes both `Amplitude` and `Power (dB)` columns.

The STFT `Overlap` selector offers 0%, 25%, 50% and 75%. `Window` is the fixed frame length; the hop is derived as `window x (1 - overlap)` and capped at 16384 samples. The window-length limit adjusts automatically when the sample rate changes, so window length and overlap always apply together. The top row shows the actual window, hop and frequency resolution. Moving the mouse over the time-frequency image shows a crosshair and the current `t / f / A` values. STFT A/B cursors show Δt. `Export CSV...` writes time, frequency, amplitude and dB data; `Export PNG...` writes the image.

The `Expand`/`Collapse` button at the top-right of the spectrum or STFT page hides the waveform above and expands the plot to the full waveform-area height for detailed inspection.

The `Disk` entry in the `System status` tab shows free/total space for the recording folder and estimates BF recording time from the current sample rate and bit depth. Below 1 GB it is shown in red.

The `Received` entry in the `System status` tab shows frames per second and cumulative received bytes.

## 8. Recording

A server connection is required before recording. When not connected, clicking `Start recording` only logs a hint and does not create a file. When recording starts the active beamformer is bound and its name is written to the `.ebf` / `.escn` header; while recording, the beamformer selector and `Apply algorithm` button are disabled, and `Reset`, `Restart server`, changing the sampling rate `fs` or algorithm parameters are disabled in the UI and rejected at the request entry points. Stopping or restarting the beamformer (`Stop`) is not allowed during BF recording; because the server controls scan independently, the beamformer can still be started or stopped during scan recording without interrupting it. If the server beamformer changes, the client stops the active BF/scan recording automatically. Stop recording first before changing the sampling rate or switching the beamformer.

### 8.1 Recording Directory

- The directory is configured in Settings -> `Client` -> `Recording`, not on the main screen.
- Enter the path directly or click `Choose directory...`, then click the `Apply` button to save it to `client_config.json`.
- Subsequent BF/scan recordings and the BF/scan playback file dialogs use this directory. You can change it in Settings at any time.
- Relative paths are resolved against the current user's `Documents` folder.
- The default value in the configuration template is `recordings`, usually resolved to `Documents/recordings`. If the configuration has no recording directory, the client falls back to `Documents/BeamEdge/recordings`.

### 8.2 File Naming

- The client generates a task ID on each startup: the last 4 decimal digits of the Unix seconds timestamp, left-padded with zeros when shorter than 4 digits, e.g. `task0427`.
- The file name format is `task<task ID>_id<index>.ebf`, with the index starting at 1.
- Before starting recording, the client scans the directory for existing files with the same task ID, including `.part` files, and takes the maximum index plus 1. This prevents overwriting existing files after a client restart or when task IDs repeat.
- If the target `.ebf` already exists, recording fails to start and a message is shown.

### 8.3 Starting and Stopping

1. Confirm that the recording directory in Settings is correct.
2. Click `Start recording` under `Apply pointing` in the `Beam control` group. The button becomes a highlighted `Stop recording`.
3. Recording progress and any writer errors are written to the `Log` card in the `System status` tab.
4. After clicking `Stop recording`, the client finalizes the file in the background. The button shows `Saving...`, while the status bar and the `Background saving` row in the `System status` tab show written/pending frames; the live display stays responsive. When finished, the saved path is written to the log and status bar, with no modal dialog.

Recording writes continuously in a separate writer thread. Finalization after `Stop recording` runs in the background as well; the UI polls the writer state on its status timer (about every 500 ms), so receiving and rendering continue while the file is completed and the UI thread never joins the writer during normal saving. The display queue and the recording queue are separate. The display queue drops old frames when the renderer falls behind; the recording queue never drops frames once recording starts, and a dedicated writer thread saves them continuously. This keeps the display responsive without losing recorded frames.

The recording bit depth is configured in Settings -> `Client` -> `Recording` and applies to the next recording. The default is 16 bit: each record is symmetrically quantized to int16, and the record header stores the original minimum, maximum and quantization scale; the footer stores global min/max/scale. Select 32 bit to store the full Q16.16 int32 samples. Playback and CSV export reconstruct the waveform using the stored scale. See [ebf_format.md](ebf_format.md) for the binary fields.

Recording stops automatically when the connection is disconnected. A normal program exit also attempts to stop recording and write the file footer.

### 8.4 Abnormal Exit

If the program crashes or is forcibly terminated, an incomplete `.ebf.part` file remains in the directory. This file has no footer, but its complete records can still be played back or exported to CSV. At startup the client scans the recording directory and logs how many `.part` files it finds. During playback, it logs "file end incomplete" or "missing footer" hints.

Only BF waveforms are recorded in `.ebf`. Spatial scan SPL is stored separately in `.escn` files; inference tensors are not written to either format. The inference fields in the BF record header are reserved; real-time frames write `flags=0` and `inference_identity=-1`. Recording files that contain inference metadata remain readable and exportable.

## 9. Playback

### 9.1 Opening a File

Playback can be opened through the following entry points:

- Top-bar `File` button -> `Open...`, shortcut `Ctrl+O`.
- `Open...` next to `Start recording` in the `Beam control` group.
- Command line `--playback <file>`.

The file dialog starts in the recording directory configured in Settings.

The file dialog supports `.ebf` and `.part`. When loading:

- The client reads the entire file into memory; if the file is larger than 512 MiB, it first asks for confirmation.
- The sample rate is taken from the first BF record; if that frame's sample rate is 0, the `sample_rate_millihz` from the header JSON is used.
- Frames whose sample rate is non-zero and differs from the first frame are skipped, and the skip count is written to the log.
- If the file end is incomplete, only complete frames are loaded.
- There are only BF records and no scan data, so playback only shows the BF waveform.

After loading completes, the client automatically switches to the `Output waveform` tab and shows the playback control bar, but playback stays paused; click `Play` to start. Real-time reception and recording are not affected by playback.

### 9.2 Playback Controls

The top playback info bar shows:

- File name: hovering shows the full path.
- Beamformer: shows `beamformer` from the file header; older files without the field show `Unknown`.
- Sample rate: the actual sample rate of the recording.
- Bandwidth: the recorded passband range `lower–upper Hz`; older files without passband fields show `-`.

The playback control bar contains:

- `Play` / `Pause`: plays or pauses. Playback pauses automatically at the end.
- `Mute`: mutes or unmutes playback audio.
- Volume slider: adjusts playback volume (0%-100%); both mute state and volume are remembered. It only affects this application's playback and does not change the system volume or system mute state.
- `Time range...`: opens the time range selection dialog.
- `-` / `+`: zoom the time axis out or in.
- `<` / `>`: move the waveform view left or right.
- `Export CSV...` at the right side of the top toolbar: exports the current file; located to the left of `Exit playback`.
- Progress slider: drag to seek. The time label shows the current position and total duration.

The `Export CSV...` and highlighted `Exit playback` buttons are right-aligned at the right end of the top control row; `Exit playback` returns to the real-time waveform. During playback, `Auto-follow` is disabled. Changing `Window` clears the selected time range.

### 9.3 Time Range Selection

Two ways:

1. Click `Time range...` and enter the start and end times in seconds with 3 decimal places. The end time must be greater than the start time and must not exceed the total recording duration.
2. Hold the left mouse button and drag in the waveform plot area to select a range. A drag distance of less than 3 pixels does not trigger selection; if the selected range contains fewer than 16 samples, a message indicates that the time range is too short.

After selection:

- Playback in progress is paused.
- The view switches to the selected time range, and the entire segment fills the waveform window.
- Playback only proceeds within that time range and pauses when it reaches the end.
- You can continue drag-selecting on the zoomed view to zoom in further.
- Dragging the progress slider outside the time range clears the range.
- Double-clicking the waveform or clicking `Reset view` restores the full recording view, clears the time range, and restores the full spectrum frequency range.

During playback, holding the right mouse button and dragging pans the view. In this case, the left button is used for drag-selection and no longer for panning. Wheel zoom remains available. During playback the spectrum panel also supports left-drag selection to zoom into a frequency range; double-click the spectrum to restore the full frequency range, and hover to read the frequency and amplitude of each visible FFT bin.

### 9.4 Exporting CSV

Click `Export CSV...` in the top playback toolbar (to the left of `Exit playback`):

- Output defaults to the same directory as the source `.ebf`, with the file name `<source file name>.csv`.
- The output path must not be the same as the `.ebf` source file.
- The entire `.ebf` file is exported, not the currently selected time range.
- The export process shows progress and can be cancelled.
- If the source file end is incomplete or the footer is missing, only complete frames are exported, and a hint is logged.

CSV is UTF-8 and starts with 4 comment lines:

```text
# BeamEdge BF CSV
# source=<absolute path of the source file>
# exported_utc=<export time, ISO 8601 UTC>
# metadata=<.ebf header JSON>
```

This is followed by the header:

```text
frame_index,sequence,timestamp_ns,arrival_ms,sample_rate_hz,sample_index,global_sample,time_s,global_time_s,amplitude,raw_q16_16,inference_identity,inference_valid
```

| Column | Description |
| :--- | :--- |
| `frame_index` | BF record index, starting from 0 |
| `sequence` | Server frame sequence number |
| `timestamp_ns` | Server send timestamp, Unix nanoseconds |
| `arrival_ms` | Client receive time, Unix milliseconds |
| `sample_rate_hz` | Sample rate of the frame, Hz |
| `sample_index` | Sample index within the frame |
| `global_sample` | Cumulative sample index within the exported file |
| `time_s` | Time within the frame, seconds |
| `global_time_s` | Cumulative time at the sample rate, seconds |
| `amplitude` | Q16.16 normalized amplitude, equal to `raw_q16_16 / 65536` |
| `raw_q16_16` | Raw `int32` value |
| `inference_identity` | Inference result ID stored in the recording; `-1` when unavailable |
| `inference_valid` | Inference valid flag stored in the recording; `0` when unavailable |

CSV has one row per sample, so its size is usually much larger than the original `.ebf` file.

Inference tensors are pushed separately and are not written to `.ebf`; the inference columns in CSV are populated when the recording contains inference metadata.

### 9.5 Audio Playback

`.ebf` waveform playback plays audio; adjust it with the `Mute` button or the volume slider. The client converts BF samples (Q16.16, instantaneous ADC-measurement voltage in V) to sound pressure in Pa using the calibration in the file header:

```text
p = V / (op_amp_gain * 10^(sensitivity_at_1khz_db / 20))
```

The pressure waveform is resampled from the recording sample rate to the audio output device format (the source rate is used directly when the device supports it; otherwise it is resampled to a supported rate while preserving pitch and duration). New `.ebf` recordings save the server's `op_amp_gain` and `sensitivity_at_1khz_db`. Older files without calibration fields fall back to the current server calibration, then to defaults of gain 1.0 and sensitivity 0 dB.

Digital full-scale peak (0 dBFS) corresponds to 0.2 Pa peak (about 80 dB SPL peak) so lower-level recordings remain clearly audible without overdriving typical speakers; when playback starts DC offset is removed and the current range peak is scanned, and if it exceeds 90% of full scale the whole segment is scaled down proportionally to avoid clipping. Output uses the device preferred sample rate (typically 48 kHz) with band-limited resampling, avoiding non-standard rates such as 79872 Hz or aliasing noise. Playback also applies a 4th-order low-pass and low-cut filter at the recorded passband (`lower_frequency..upper_frequency`) to remove out-of-band hiss and rumble, and decoding/audio output run on a dedicated worker thread so UI repainting cannot cause stutter or dropouts. The actual audible loudness also depends on system volume and speaker/headphone sensitivity. The playback volume slider and mute button only control this application's audio output and do not change the Windows system volume or system mute state. Audio starts, stops, and repositions together with play/pause, seeking and time-range selection. `.escn` scan recordings contain only an SPL grid and no time-domain waveform, so audio playback is not available for them.

## 10. Software Settings

Open the `Software settings` dialog via the top-bar `Settings` button or the `Ctrl+,` shortcut. The `Apply` button at the bottom saves the settings without closing the dialog and shows `✓` when the server confirms; `Close` discards unapplied edits. The bottom `Apply` button is hidden on the `Software settings` and `Performance & power` tabs; changes there take effect immediately. The dialog has five tabs:

- `Client`: server address and timeouts, waveform, and recording.
- `Algorithm & scan`: algorithm parameters and scan parameters (scan is fixed to CBF).
- `Performance & power`: `Control policy` switch, server performance mode drop-down and `Apply` button, and `Standby mode` switch.
- `Software settings`: interface language, theme and update check at startup; changes apply immediately and the `Apply` button is hidden on this tab.
- `Developer`: local Mock connection for board-less debugging.

| Tab | Group | Field | Default | Range | Takes effect |
| :--- | :--- | :--- | ---: | ---: | :--- |
| Client | Server | Board address | `192.168.50.10` | Valid host/IP | After `Apply`, used by `Connect board` |
| Client | Server | Board port | 8080 | 1 to 65535 | After `Apply`, used by `Connect board` |
| Client | Server | Update port | 8081 | 1 to 65535 | After `Apply`, used by server updates |
| Client | Server | Connection timeout | 3000 ms | 500 to 30000 ms | Next connection |
| Client | Server | Command timeout | 5000 ms | 500 to 30000 ms | Next startup |
| Client | Waveform | History length | 60 s | 5 to 300 s | After `Apply` |
| Client | Waveform | Default window | 10 s | 1 to 120 s, not exceeding the history length | After `Apply` |
| Client | Waveform | Receive queue frames | 256 | 32 to 4096 | Next startup |
| Client | Recording | Recording directory | `recordings` | Non-empty | After `Apply`, used by recordings and playback dialogs |
| Client | Recording | Recording bit depth | 16 bit | 16 or 32 bit | Next recording start |
| Algorithm & scan | Algorithm | Sampling rate fs | 10000 Hz | Server-limited, default 10 to 120000 | On `Apply` |
| Algorithm & scan | Algorithm | Speed of sound | 346 m/s | 1 to 100000 | On `Apply` |
| Algorithm & scan | Algorithm | Passband lower limit | 500 Hz | 0.1 to 60000, less than the upper limit | On `Apply` |
| Algorithm & scan | Algorithm | Passband upper limit | 3000 Hz | 0.1 to 60000, greater than the lower limit | On `Apply` |
| Algorithm & scan | Algorithm | Snapshot window | 200 | 1 to 1000000 | On `Apply` |
| Algorithm & scan | Algorithm | Covariance averaging | 0.8 | 0 to 0.9 | On `Apply` |
| Algorithm & scan | Scan | Scan taper | Chebyshev | Chebyshev or None | Next scan enable, or auto-restart if scan is enabled |
| Algorithm & scan | Scan | Scan points (half) | 100 | 1 to 10000 | Next scan enable, or auto-restart if scan is enabled |
| Algorithm & scan | Scan | Minimum elevation | 15 degrees | Server `min_scan_alt_deg` to 90 (server default 1.0) | Next scan enable, or auto-restart if scan is enabled |
| Performance & power | Control policy | Control policy | Off | On or off | Applies and saves immediately |
| Performance & power | Server performance mode | Running mode | Performance | Performance, Balanced or Low power | Click `Apply` to send `set_power_mode` and save locally; restored automatically on the next connection |
| Performance & power | Standby mode | Standby mode | Off | On or off | Requires the update token and no control connection; asks for confirmation and is disabled during cooldown |
| Software settings | Interface | Language | Chinese | Chinese or English | Applies immediately; saved on close |
| Software settings | Interface | Theme | Dark | Dark or light | Applies immediately; saved on close |
| Software settings | Interface | Check for updates at startup | On | On or off | Saved immediately; takes effect next startup |

When `Performance & power -> Control policy` is enabled, switching the main tabs performs a debounced mutual-exclusion action, with the beamformer and spatial scan treated as independently controlled: switching to `Output waveform` disables spatial scan and restarts the beamformer if it was previously running; switching back to `Spatial scan` stops the beamformer and re-enables spatial scan if it was previously enabled. The action runs only after the new tab stays selected for about 400 ms; rapid back-and-forth switching does not change current settings. Stopping the beamformer is skipped during BF recording, and disabling scan is skipped during scan recording. Hover over the switch for the full description.

`Performance & power -> Server performance mode` switches the server running-mode profile. Select `Performance`, `Balanced` or `Low power` in the drop-down and click `Apply` to send `set_power_mode`; the selection is not sent before `Apply` is clicked. The `Apply` button matches the other Apply buttons: it shows `Applying...` while pending, shows a checkmark icon after success, and the checkmark disappears when the drop-down selection changes. `performance` uses CBUF polling 100 Hz, scan cap 60 Hz and inference cap 10 Hz; `balanced` uses 50 / 30 / 5 Hz; `low_power` uses 20 / 10 / 1 Hz. These profiles only adjust worker polling, scan and inference rates while the FPGA stays powered and running; they are not standby mode. Changes apply immediately and reset to `performance` when the server restarts. The selector requires an authenticated control connection and is temporarily disabled while a change is pending; on failure the block shows the error. A successfully applied mode is saved in the local configuration `performance.power_mode` (default `performance`); on the next launch the client automatically applies the saved mode after connecting, restoring it even if the server has been restarted.

`Performance & power -> Standby mode` controls the FPGA/sampling-board power rail with a 0-1 switch. Turning it on asks for confirmation and then sends `enter_standby`; turning it off asks for confirmation and then sends `exit_standby`. Standby control is served by the standalone updater service and does not need a control connection, but transitions require the update token configured in `Device management -> Server update -> Update settings` to match the board `update-token`. Entering standby stops the server, unloads xdma, removes the PCIe endpoint and cuts FPGA power; exiting standby powers up the FPGA, re-enumerates PCIe and restarts the server. While in standby the client stops trying to connect to the control port (8080) and keeps polling the updater service (8081); after exiting standby, when the state becomes `running`, normal automatic reconnect resumes. Whenever 8081 is reachable the board is shown as online (`Board online (standby)`, `Board online (exiting standby...)`, etc.); even if the server control process crashes and only 8081 survives, the main window shows `Board online (updater service only)` and changes the `Connect board` button to `Disconnect`, which stops auto-reconnect and monitoring. The switch is disabled while a transition is in progress, the block shows transition messages such as `Entering standby...` / `Exiting standby...` or error details, and the switch becomes usable again when the transition completes. If the server reports busy (an update or standby transition is in progress), an invalid update token, or that a server update is active, the corresponding message appears in the block. The minimum interval between standby entries defaults to 60 seconds; the switch stays disabled until the cooldown ends.

All settings are saved to the local `client_config.json` when modified and restored automatically on the next startup; changes on the `Software settings` tab (language, theme and check-for-updates-at-startup) take effect immediately and are also saved when the Settings dialog closes; the bottom `Apply` button is hidden on the `Software settings` and `Performance & power` tabs. On the first launch, algorithm and scan parameters are read from the server and saved locally; later launches prefer the saved local algorithm parameters and automatically restore them to the server with `change_algorithm_parameters` if they differ after connecting. Clicking `Apply` sends them to the server only when the client is connected and the values changed; unchanged values do not restart the beamformer. When scan settings changed and scan is enabled, `Apply` sends a new `enable_scan` with the updated parameters to restart scanning.

Configuration file location:

```text
%LOCALAPPDATA%/BeamEdge/BeamEdge Client/client_config.json
```

On first startup, if this file does not exist, the client creates it from `client_config.json` in the executable directory or from the [client_config.json](client_config.json) template. After that, all reads and writes use the file in AppData.

Configuration file fields:

| Key | Type | Description |
| :--- | :--- | :--- |
| `config_version` | number | Currently 1 |
| `server.host` | string | Board address used by the Connect board button |
| `server.port` | number | Board port used by the Connect board button |
| `server.update_port` | number | Standalone updater port, default 8081, must match the board `update-port` |
| `server.connect_timeout_ms` | number | Connection timeout, milliseconds |
| `server.command_timeout_ms` | number | Command timeout, milliseconds |
| `server.auto_reconnect` | bool | Reconnect automatically after an unexpected disconnect, default `true` |
| `server.heartbeat_interval_ms` | number | Heartbeat interval, default 2000 |
| `server.heartbeat_timeout_ms` | number | Heartbeat timeout, default 8000 |
| `server.data_timeout_ms` | number | BF data-stream watchdog threshold, default 10000 |
| `update.check_on_startup` | bool | Check GitHub releases 3 seconds after startup, default `true` |
| `performance.mutual_exclusion` | bool | Automatically apply mutual exclusion on tab switch (disable scan and restore beamformer / stop beamformer and restore scan); saved immediately when changed, default `false` |
| `performance.power_mode` | string | Last successfully applied server performance mode: `performance` (default), `balanced` or `low_power`; applied automatically after the next launch connects |
| `waveform.history_seconds` | number | Waveform history length, seconds |
| `waveform.default_window_seconds` | number | Default display window, seconds |
| `waveform.queue_frames` | number | BF receive queue capacity |
| `scan.points_half` | number | Fibonacci scan grid half-count, default 100 |
| `scan.alt_min_deg` | number | Scan minimum elevation, default 15 |
| `scan.algorithm` | string | Fixed to `cbf` (BeamEdge Server v1.3.3+ supports CBF-only scanning; legacy `mvdr_dl` is normalized to `cbf` on load) |
| `scan.weighting` | string | Scan SPL frequency weighting: `Z` (default, unweighted), `A` or `B` |
| `recording.directory` | string | Recording directory; relative paths are resolved against the `Documents` folder |
| `recording.bit_depth` | number | `16` (default, symmetric quantization) or `32` |
| `heatmap.resolution` | number | Heat map interpolation resolution, default 256, range 64 to 1024 |
| `algorithm.fs` | number | Algorithm sample rate, Hz, default 10000 |
| `algorithm.wave_velocity` | number | Sound speed, m/s, default 346 |
| `algorithm.lower_frequency` | number | Passband lower limit, Hz, default 500 |
| `algorithm.upper_frequency` | number | Passband upper limit, Hz, default 3000 |
| `algorithm.snapshot_window_size` | number | Covariance exponential averaging snapshot window, default 200 |
| `algorithm.covariance_average_index` | number | Covariance adjacent-frequency averaging coefficient, default 0.8 |
| `ui.language` | string | Interface language: `zh` (default) or `en` |
| `ui.theme` | string | Interface theme: `dark` (default) or `light` |

When loading the configuration, out-of-range values are clamped to the valid range. Deleting `client_config.json` in AppData and restarting regenerates the default configuration.

## 11. System Status and Logs

The `System status` tab contains a runtime status card and a `Log` card.

The runtime status card shows:

- `Running`: whether the main beamformer path is enabled (independent of scan).
- `Inference`: whether inference is ready.
- `Fault ID`: argmax index of the most recent inference tensor; shows `No valid inference` when there is no inference data.
- `Scan`: scan state (independent of the main beamformer).
- `Disk`: free/total space for the recording folder and estimated BF recording time from the current sample rate and bit depth; below 1 GB it is shown in red with a status-bar/log warning, and recording stops automatically below 100 MB.
- `Received`: frames per second and cumulative received bytes.

The `Log` card records:

- Connections, disconnections and protocol errors.
- Sent control commands and received responses, including command names, request IDs, error codes and `info`.
- Recording start/stop, playback loading, and CSV export results.
- Parameter validation failures and file errors.

The status bar temporarily shows the result of the most recent operation. For detailed errors, see the `Log` card.

The same log is also written to:

```text
%LOCALAPPDATA%/BeamEdge/BeamEdge Client/logs/client.log
```

Logs rotate automatically at 5 MB during a session, and the previous `client.log` is archived as `client-YYYYMMDD-HHmmss-zzz.log` at startup. Up to 10 archived logs are kept; older archives are deleted automatically. Use `File/Tools -> Open log folder`. Check this folder first when diagnosing connection problems.

### 11.1 Update check and upgrade

`Tools -> Check for updates...` (`Ctrl+U`) queries the latest GitHub release. If a newer version exists, the version, release notes and an `Open release page` button are shown; otherwise the client reports that it is up to date. `Settings -> Software` contains `Check for updates at startup`, enabled by default; it checks 3 seconds after startup and only writes failures to the log.

To upgrade, download `BeamEdge-Client-<version>-x64-setup.exe` from the release page, close the client and run the installer over the existing installation. User configuration, recordings and logs stay in AppData/Documents and are preserved. The portable build can be extracted over the old folder. The release page also provides SHA256 checksums.

### 11.2 Device management

Device management is embedded as tabs in the left sidebar `Device management` panel; clicking a tab renders that page directly below the tab bar, without opening a separate window, and the arrow button in the panel header collapses or expands the whole panel. Server updates are handled by the standalone updater service and do not depend on the control connection, so a recovery update is possible even when the server is disconnected or unhealthy; model updates, device configuration and microphone health require the control connection (port 8080).

- **Server update**: the panel queries `beamedge-server` GitHub releases and fills the target-version selector. Click `Download` to fetch the selected `BeamEdge-Server-<version>-aarch64.tar.gz` and `SHA256SUMS.txt` with download progress and a local cache, or use `Local package` and click `Select...` to choose a manually downloaded `.tar.gz` package (the client computes its size and SHA-256), then click `Install update` to verify SHA-256, send `update_prepare` to the standalone updater port (default 8081, configurable in Settings -> `Client` -> `Server` -> `Update port`), and upload resumable chunks to that updater port with upload progress. The beamformer keeps running during upload; the apply step stops and restarts both the server and updater services, and the dialog polls `update_status` on the updater port until success or rollback. The update token is edited by expanding the `Update settings` card at the bottom of this page (collapsed by default) and must match `update-token` in the board's `configs/server_config.json` (default `beamedge-update`). Server binary, version metadata, updater program/runtime files and the package `array_config.json` format/info are updated; see [Update Flow](update_flow.md). Check `Force update` to send `update_prepare` with `force`, skipping the `configs/hardware/fpga_config.json` equality check and installing the package hardware config; use it when the hardware config or FPGA bitstream changed (it may reboot the board if PCIe cannot be re-enumerated). The standalone updater and this port protocol require BeamEdge Server v1.3.0 or later.
- **Model update**: select an `.rknn` file and click `Start update`; the client sends `model_update_begin`, streams `MODEL_DATA` frames on the control connection and calls `model_update_end`. The new model takes effect after the server restarts (click `Restart server` in the main window `Connection & restart` panel, or let a server update restart it automatically).
- **Device configuration**: the array configuration (`get_array_config`) is loaded automatically after connecting and confirming the server identity (or click `Read` to load it again). Array information and element parameters are rendered as typed controls according to the JSON values: numeric values become numeric input fields, booleans (such as `mirror`) become 0/1 switches, and `adc-channel` becomes an `A1`-`A8`/`B1`-`B8` drop-down, preventing manual input mistakes. A 2D coordinate plot shows all elements at their real X/Y positions with channel labels; drag an element on the plot to change its X/Y position (the numeric fields update automatically), and editing a numeric field or channel updates the plot in real time. Click `Apply` to save via `set_array_config`; the FIR length (`set_fir_config`, a power of two within the server limits) is also configurable. Changes are persisted on the board and take effect after clicking `Restart server` in the main window `Connection & restart` panel (or power-cycling the board).
- **Microphone health**: after connecting and confirming the server identity, the startup microphone health result is read automatically via `get_mic_health`; click `Read` to refresh. The summary shows `Status` (`Normal`, `Abnormal`, `Check failed` or `Unknown`), `Bad channels` (comma-separated `A1`-`A8`/`B1`-`B8`), `Sampled blocks` and `Error message`. Below it, all 16 channels are listed in order with `Mean (V)`, `Std dev (V)` and `Status` (`Normal` or specific reasons: mean abnormal, std dev too low, std dev too high, std dev is zero); bad channels are highlighted in red. The server runs the check once serially at startup before worker threads start: it samples 5 non-overlapping CBUF blocks and uses 16-channel median/MAD thresholds; results are kept in server memory and written to `./logs/mic_health.json`. This tab requires BeamEdge Server v1.3.4 or later.

### 11.3 Help and licenses

The `Help` menu opens the Chinese user guide, English user guide, developer GitHub, version information, release notes and third-party licenses. The guides link directly to `docs/usage_cn.md` and `docs/usage.md` in the repository. `Version information`/`Third-party licenses` opens the in-app about page with the version, Qt version, build date, config/log paths, and license information and links for Qt (LGPLv3), FFTW (GPLv2+), MinGW-w64 and Inno Setup.

The client sends a `ping` heartbeat every 2 seconds. If no reply arrives for 8 seconds, it closes the connection and reconnects automatically, backing off at 1/2/4/8/15 seconds. A manual disconnect disables reconnection. The client does not try to connect to the control port during standby and resumes normal automatic reconnect after standby exits; while the control port is down it keeps polling the updater port (8081) and considers the board online whenever 8081 is reachable. While the beamformer is running, 10 seconds without BF frames shows `Data stream interrupted` in the system status; after 30 seconds the client forces a reconnect. Recording requires at least 512 MB (BF) or 128 MB (scan) free space, and stops automatically below 100 MB.

## 12. Debugging without a Board

First build and start the mock in the server repository:

```bash
cd ../beamedge-server
cmake -S . -B build -G "MinGW Makefiles" \
  -DCMAKE_PREFIX_PATH="D:/QT6.11/6.11.0/mingw_64" \
  -DCMAKE_MAKE_PROGRAM="D:/QT6.11/Tools/mingw1310_64/bin/mingw32-make.exe" \
  -DCMAKE_C_COMPILER="D:/QT6.11/Tools/mingw1310_64/bin/gcc.exe" \
  -DCMAKE_CXX_COMPILER="D:/QT6.11/Tools/mingw1310_64/bin/g++.exe"
cmake --build build --target beamedge_mock_server -j
./build/beamedge_mock_server --bind 127.0.0.1 --port 18080 --rate 2
```

Then start the client:

1. Open Settings -> `Developer` and click `Local Mock`; the client connects to `127.0.0.1:18080`.
2. Click `Start`.
3. View the pushed waveform on the `Output waveform` tab.
4. After enabling scanning, switch to the `Spatial scan` tab.

You can also connect directly from the command line:

```bash
./build/beamedge_client.exe --connect --host 127.0.0.1 --port 18080
```

## 13. FAQ

### The program fails to start and reports missing Qt libraries

When run by double-clicking, the system needs to find the Qt DLLs. Run:

```bash
D:/QT6.11/6.11.0/mingw_64/bin/windeployqt.exe build/beamedge_client.exe
```

Or add `D:/QT6.11/6.11.0/mingw_64/bin` to the system `PATH`.

### No response after clicking connect, or the connection fails

- Confirm that the board's `beamedge-server.service` or `run_server.sh` is running.
- The Windows Ethernet adapter must use automatic DHCP; use `ipconfig /all` to check whether it obtained `192.168.50.100-200` and whether the DHCP server is `192.168.50.10`.
- Use `Test-NetConnection 192.168.50.10 -Port 8080` to check TCP port 8080.
- Confirm the board address and port in Settings; update them if the board IP or port has changed.
- Confirm that the Windows firewall allows the port.
- Without a board, start `beamedge_mock_server` first, then use Settings -> `Developer` -> `Local Mock`.

### Connected successfully but there is no waveform

- Click `Start` to start the beamformer.
- Check the running and inference states in the `System status` group.
- Check the `Log` card in the `System status` tab for error responses.

### No data on the spatial scan page

- Click the scan toggle (it reads `Enable scan` while scanning is off).
- Confirm that the server supports scanning and has returned scan frames.
- Check the `Log` card for `enable_scan` failure messages.

### No data in the inference bar chart

- Confirm that `Inference` on the left shows available; the server does not push inference frames when the model is not loaded or not ready.
- Click `Start`; inference depends on the beamformer running.
- Check the `Log` card for `inference_tensor_length` and length mismatch hints.
- The inference bar chart is independent of the scan switch; inference data may be received even when scanning is not enabled.

### Unable to start recording

- The server must be connected first.
- Check that the recording directory has write permission.
- Check the disk space.
- If the target file already exists, change the directory or delete the file with the same name.

### Playback cannot be opened

- The file must be a `.ebf` from this client or an incomplete `.ebf.part`.
- Errors are shown when the header is corrupted, the version is unsupported, the metadata is invalid or there is no BF data.
- Very large files require a lot of memory; a confirmation dialog appears before loading.

### The CSV file is too large

- CSV has one row per sample. Long recordings produce very large CSV files. To save space, keep the original `.ebf` file and process only the needed segments separately.

## Appendix: Data Units

- BF samples are `int32` Q16.16: `amplitude = raw / 65536`.
- Inference tensors are `int32` Q31: `value = raw / 2^31`; the bar chart min-max normalizes each frame's tensor to `0..100%`.
- The sample rate field `sample_rate_millihz` is in units of `Hz * 1000`.
- The scan SPL fields `min_power_mdb` and `max_power_mdb` are in units of `dB SPL * 1000`.
- The scan elevation field `alt_min_mdeg` is in units of `deg * 1000`.
- Restore dB SPL from the normalized scan value:

  ```text
  spl_dB = min_power_mdb / 1000 + (raw / 65535.0) * (max_power_mdb - min_power_mdb) / 1000
  p_pa = 20e-6 * 10^(spl_dB / 20)
  ```

- Timestamps: `timestamp_ns` is Unix nanoseconds and `arrival_ms` is Unix milliseconds.

---

_Shixuan Liu 2025_
