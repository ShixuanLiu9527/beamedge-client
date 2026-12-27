# BeamEdge 扫描录制文件 `.escn`

空间扫描 **dB SPL 数据**的自描述二进制录制文件. 所有整数均为 little-endian. 可直接使用的 Python 和 MATLAB 读取示例见 [read_recordings_cn.md](read_recordings_cn.md).

## 文件命名

- 客户端每次启动生成一个任务 ID: Unix 秒时间戳的后 4 位十进制数字, 不足 4 位时补零, 例如 `task0427`.
- 扫描录制文件写入配置的录制目录, 文件名为 `task<任务ID>_scan<序号>.escn`, 序号从 1 开始.
- 开始录制前扫描同一任务 ID 的已有文件 (含 `.part`), 使用最大序号加 1, 避免覆盖.

## 文件头

```text
"BEAMSC01"                 8 bytes
uint16 version = 1
uint16 flags = 0
uint32 header_json_bytes
header_json                UTF-8 JSON
```

`header_json` 通常包含 `format: "BeamEdge-SCAN"`, `sample_format: "int32_millidb"`, `data_mode: "spl_db"`, `scan_weighting`, `task_id`, `recording_index`, `server`, `start_utc`, `points_half`, `alt_min_deg`, `scan_algorithm`; 如服务端提供, 还包含校准值 `sensitivity_at_1khz_db` 和 `op_amp_gain`. 新录制还包含 `beamformer` (录制时绑定的波束形成器名称: `dcrcb`, `mvdr`, `cbf` 或 `no_bf`), `no_bf` 时可选包含 `no_bf_channel`, 以及 `sample_rate_millihz` (实际硬件采样率) 和通带 `lower_frequency` / `upper_frequency` (Hz). 录制期间波束形成器被锁定, 服务端波束形成器变化时会自动停止录制. 旧文件缺少 `beamformer` 时仍兼容, 回放界面显示 `未知`.

## 扫描记录 (可重复)

固定 56 字节记录头, 随后是 `data_points` 个 `int32` 毫 dB SPL 值:

| 偏移 | 大小 | 字段 |
| ---: | ---: | :--- |
| 0 | 1 | `type = 1` |
| 1 | 1 | flags |
| 2 | 2 | reserved |
| 4 | 4 | `points_half` |
| 8 | 4 | `data_points` |
| 12 | 4 | `sample_rate_millihz` |
| 16 | 4 | `alt_min_mdeg` (有符号) |
| 20 | 4 | `min_power_mdb` (有符号, dB SPL) |
| 24 | 4 | `max_power_mdb` (有符号, dB SPL) |
| 28 | 4 | `data_format = 1` (`int32_millidb`) |
| 32 | 8 | `sequence` |
| 40 | 8 | `timestamp_ns` |
| 48 | 8 | `arrival_ms` |
| 56 | N | `int32` SPL 采样, 单位毫 dB SPL |

网格的 `alt`/`az` 位置由 `points_half` 和 `alt_min_deg` 使用与服务端相同的斐波那契网格重建. 文件只保存 dB SPL; 声压显示值按 `p = 20e-6 * 10^(spl_dB/20)` Pa 实时换算, 不写入文件, 也不写入 CSV. 记录头字段名 `min_power_mdb`/`max_power_mdb` 和 `int32_millidb` 采样格式为兼容保留; 通过 `data_mode: "spl_db"` 标识 SPL 单位 (旧录制为 `power_db`).

## 文件尾

```text
uint8  type = 0xFF
uint8[7] reserved
uint64 frame_count
uint64 payload_bytes
uint64 end_timestamp_ns
```

正常停止时先写 `.escn.part`, 完成后重命名为 `.escn`. 异常退出时 `.part` 仍可按完整记录回放.

## CSV 导出

扫描 CSV 导出**当前显示帧**, 固定为三列:

```text
alt,az,spl_db
```

`alt`/`az` 单位为度, `spl_db` 为服务端的带限 dB SPL 值. 声压模式只影响显示; `.escn` 和 CSV 始终保存 dB SPL.

## 回放

- 使用 `空间扫描` 分组中的 `回放...`, 或命令行 `--scan-playback file.escn`.
- 扫描回放顶部信息栏显示文件名、波束形成器 (旧文件显示 `未知`)、采样率 (来自扫描记录头或元数据) 和带宽 (旧文件缺少通带字段时显示 `-`); 回放条显示播放/暂停, 帧序号, 相对时间和帧滑块.
- 扫描回放期间实时扫描仍会接收和录制, 但不会覆盖当前回放画面.
- 可随时在 `SPL` 和 `声压` 显示模式之间切换.
