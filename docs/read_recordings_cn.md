# 读取 `.ebf` 与 `.escn` 录制文件

[← 返回首页](./README_cn.md)

<b>简体中文</b> &nbsp;|&nbsp; <a href="./read_recordings.md">English</a>

下面的函数用于在客户端之外读取录制文件. Python 函数返回 **list**; MATLAB 函数返回 **矩阵**(并可选返回元数据). 二进制格式见 [ebf_format_cn.md](ebf_format_cn.md) 和 [scan_format_cn.md](scan_format_cn.md).

- `.ebf` 保存 BF 波形. 每条记录可以是 16 bit 对称量化(默认)或 32 bit Q16.16.
- `.escn` 保存空间扫描功率, 数值为 int32 毫 dB; 网格位置由 `points_half` 和 `alt_min_deg` 重建.

## 1. `.ebf` BF 波形

### 1.1 Python(返回 list)

```python
frames = read_ebf("task0427_id1.ebf")
print(len(frames), frames[0]["samples"][:8])
```

```python
import json
import math
import struct


def _round_half_away(value):
    return math.floor(value + 0.5) if value >= 0.0 else math.ceil(value - 0.5)


def read_ebf(filename):
    """读取 .ebf, 返回 BF 帧列表.

    每一帧是一个 dict:
        sequence, timestamp_ns, sample_rate_hz, arrival_ms,
        inference_identity, inference_valid,
        min_sample, max_sample, scale, samples
    samples 为 Q16.16 实数值(raw / 65536)列表.
    """
    frames = []
    with open(filename, "rb") as f:
        prefix = f.read(16)
        if len(prefix) != 16 or prefix[:8] != b"BEAMBF01":
            raise ValueError("不是 BeamEdge .ebf 文件")
        version, _flags, json_size = struct.unpack_from("<HHI", prefix, 8)
        if version != 1:
            raise ValueError("不支持的 .ebf 版本: %d" % version)
        header = json.loads(f.read(json_size).decode("utf-8"))

        bits = int(header.get(
            "bits_per_sample",
            16 if str(header.get("sample_format", "")).startswith("int16") else 32))
        if bits not in (16, 32):
            raise ValueError("不支持的 bits_per_sample: %r" % bits)
        bytes_per_sample = bits // 8

        while True:
            type_byte = f.read(1)
            if not type_byte:
                break
            record_type = type_byte[0]
            if record_type == 0xFF:
                f.read(47)  # 文件尾; 不完整的文件尾直接忽略
                break
            if record_type != 0x01:
                raise ValueError("未知记录类型: %d" % record_type)

            record = type_byte + f.read(63)
            if len(record) != 64:
                break  # 记录头不完整

            sample_count = struct.unpack_from("<I", record, 4)[0]
            payload_bytes = struct.unpack_from("<I", record, 12)[0]
            if payload_bytes != sample_count * bytes_per_sample:
                raise ValueError("payload 长度无效")

            payload = f.read(payload_bytes)
            if len(payload) != payload_bytes:
                break  # 采样数据不完整

            scale = struct.unpack_from("<f", record, 56)[0]
            if bits == 16:
                quantized = struct.unpack_from("<%dh" % sample_count, payload)
                raw = [_round_half_away(q * scale) if scale > 0.0 else 0
                       for q in quantized]
            else:
                raw = list(struct.unpack_from("<%di" % sample_count, payload))

            frames.append({
                "sequence": struct.unpack_from("<Q", record, 16)[0],
                "timestamp_ns": struct.unpack_from("<Q", record, 24)[0],
                "sample_rate_hz": struct.unpack_from("<I", record, 32)[0] / 1000.0,
                "arrival_ms": struct.unpack_from("<Q", record, 40)[0],
                "inference_identity": struct.unpack_from("<i", record, 8)[0],
                "inference_valid": bool(record[1] & 0x01),
                "min_sample": struct.unpack_from("<i", record, 48)[0],
                "max_sample": struct.unpack_from("<i", record, 52)[0],
                "scale": scale,
                "samples": [value / 65536.0 for value in raw],
            })
    return frames
```

### 1.2 MATLAB(返回矩阵)

```matlab
samples = read_ebf('task0427_id1.ebf');
size(samples)
```

```matlab
function [samples, meta, header] = read_ebf(filename)
% READ_EBF 读取 BeamEdge .ebf 录制文件.
% samples: N x maxSampleCount 矩阵, 存放 Q16.16 实数值, 不足处用 NaN 填充.
% meta:    1 x N struct 数组, 保存每帧元数据.
% header:  解析后的文件头 JSON.
fid = fopen(filename, 'r', 'ieee-le');
if fid < 0
    error('无法打开 %s', filename);
end
cleanup = onCleanup(@() fclose(fid));

magic = fread(fid, 8, 'uint8=>char')';
if ~strcmp(magic, 'BEAMBF01')
    error('不是 BeamEdge .ebf 文件');
end
version = fread(fid, 1, 'uint16', 0, 'ieee-le');
flags = fread(fid, 1, 'uint16', 0, 'ieee-le');
json_size = fread(fid, 1, 'uint32', 0, 'ieee-le');
header = jsondecode(fread(fid, json_size, 'uint8=>char')');
if version ~= 1
    error('不支持的 .ebf 版本: %d', version);
end

if isfield(header, 'bits_per_sample')
    bits = double(header.bits_per_sample);
elseif isfield(header, 'sample_format') && startsWith(char(header.sample_format), 'int16')
    bits = 16;
else
    bits = 32;
end
bytes_per_sample = bits / 8;

samples_cell = {};
meta = [];
while true
    type = fread(fid, 1, 'uint8');
    if isempty(type)
        break;
    end
    if type == 255
        fread(fid, 47, 'uint8'); % 文件尾
        break;
    end
    if type ~= 1
        error('未知记录类型: %d', type);
    end

    record_flags = fread(fid, 1, 'uint8');
    reserved16 = fread(fid, 1, 'uint16', 0, 'ieee-le');
    sample_count = double(fread(fid, 1, 'uint32', 0, 'ieee-le'));
    inference_identity = fread(fid, 1, 'int32', 0, 'ieee-le');
    payload_bytes = double(fread(fid, 1, 'uint32', 0, 'ieee-le'));
    sequence = fread(fid, 1, 'uint64=>uint64', 0, 'ieee-le');
    timestamp_ns = fread(fid, 1, 'uint64=>uint64', 0, 'ieee-le');
    sample_rate_millihz = fread(fid, 1, 'uint32', 0, 'ieee-le');
    reserved32 = fread(fid, 1, 'uint32', 0, 'ieee-le');
    arrival_ms = fread(fid, 1, 'uint64=>uint64', 0, 'ieee-le');
    min_sample = fread(fid, 1, 'int32', 0, 'ieee-le');
    max_sample = fread(fid, 1, 'int32', 0, 'ieee-le');
    scale = fread(fid, 1, 'float32', 0, 'ieee-le');
    reserved32b = fread(fid, 1, 'uint32', 0, 'ieee-le');

    if payload_bytes ~= sample_count * bytes_per_sample
        error('payload 长度无效');
    end
    if bits == 16
        q = fread(fid, sample_count, 'int16', 0, 'ieee-le');
        raw = round(double(q) * double(scale));
    else
        raw = fread(fid, sample_count, 'int32', 0, 'ieee-le');
    end

    samples_cell{end + 1} = double(raw) / 65536.0;
    meta(end + 1) = struct( ...
        'sequence', sequence, ...
        'timestamp_ns', timestamp_ns, ...
        'sample_rate_hz', double(sample_rate_millihz) / 1000.0, ...
        'arrival_ms', arrival_ms, ...
        'inference_identity', inference_identity, ...
        'inference_valid', bitand(record_flags, 1) ~= 0, ...
        'min_sample', min_sample, ...
        'max_sample', max_sample, ...
        'scale', double(scale));
end

n = numel(samples_cell);
max_len = 0;
for k = 1:n
    max_len = max(max_len, numel(samples_cell{k}));
end
samples = NaN(n, max_len);
for k = 1:n
    samples(k, 1:numel(samples_cell{k})) = samples_cell{k}(:).';
end
end
```

## 2. `.escn` 扫描功率

> 注意: 扫描记录值以毫 dB 存储. 服务端 v1.2.2 及之后版本的录制包含 dB SPL (`header_json.data_mode == "spl_db"`); 旧录制为相对功率 dB (`"power_db"`). 读取函数按文件中的数值原样返回.

### 2.1 Python(返回 list)

```python
frames = read_escn("task0427_scan1.escn")
print(len(frames), frames[0]["alt"][:8], frames[0]["power_db"][:8])
```

```python
import json
import math
import struct


def fibonacci_grid(points_half, alt_min_deg):
    """重建扫描网格的 alt/az 顺序."""
    phi = (math.sqrt(5.0) - 1.0) / 2.0
    n_total = 2 * points_half + 1
    start_n = (n_total + 1) // 2
    alt = []
    az = []
    for n in range(start_n, n_total + 1):
        z = 2.0 * n / n_total - 1.0
        radius = math.sqrt(max(0.0, 1.0 - z * z))
        x = radius * math.cos(2.0 * math.pi * n * phi)
        y = radius * math.sin(2.0 * math.pi * n * phi)
        a = math.degrees(math.asin(max(-1.0, min(1.0, z))))
        if a < alt_min_deg:
            continue
        alt.append(a)
        az.append(math.degrees(math.atan2(x, y)))
    return alt, az


def read_escn(filename):
    """读取 .escn, 返回扫描帧列表.

    每一帧是一个 dict:
        sequence, timestamp_ns, arrival_ms, sample_rate_hz,
        points_half, alt_min_deg, min_power_db, max_power_db,
        alt, az, power_db
    power_db 单位为 dB, alt/az 与它一一对应.
    """
    frames = []
    with open(filename, "rb") as f:
        prefix = f.read(16)
        if len(prefix) != 16 or prefix[:8] != b"BEAMSC01":
            raise ValueError("不是 BeamEdge .escn 文件")
        version, _flags, json_size = struct.unpack_from("<HHI", prefix, 8)
        if version != 1:
            raise ValueError("不支持的 .escn 版本: %d" % version)
        json.loads(f.read(json_size).decode("utf-8"))  # 文件元数据

        while True:
            type_byte = f.read(1)
            if not type_byte:
                break
            record_type = type_byte[0]
            if record_type == 0xFF:
                f.read(31)  # 文件尾
                break
            if record_type != 0x01:
                raise ValueError("未知记录类型: %d" % record_type)

            record = type_byte + f.read(55)
            if len(record) != 56:
                break  # 记录头不完整

            points_half = struct.unpack_from("<I", record, 4)[0]
            data_points = struct.unpack_from("<I", record, 8)[0]
            sample_rate_hz = struct.unpack_from("<I", record, 12)[0] / 1000.0
            alt_min_deg = struct.unpack_from("<i", record, 16)[0] / 1000.0
            min_power_db = struct.unpack_from("<i", record, 20)[0] / 1000.0
            max_power_db = struct.unpack_from("<i", record, 24)[0] / 1000.0
            data_format = struct.unpack_from("<I", record, 28)[0]
            if data_format != 1:
                raise ValueError("不支持的扫描数据格式: %d" % data_format)

            payload = f.read(data_points * 4)
            if len(payload) != data_points * 4:
                break  # 采样数据不完整

            power_mdb = struct.unpack_from("<%di" % data_points, payload)
            alt, az = fibonacci_grid(points_half, alt_min_deg)
            frames.append({
                "sequence": struct.unpack_from("<Q", record, 32)[0],
                "timestamp_ns": struct.unpack_from("<Q", record, 40)[0],
                "arrival_ms": struct.unpack_from("<Q", record, 48)[0],
                "sample_rate_hz": sample_rate_hz,
                "points_half": points_half,
                "alt_min_deg": alt_min_deg,
                "min_power_db": min_power_db,
                "max_power_db": max_power_db,
                "alt": alt,
                "az": az,
                "power_db": [value / 1000.0 for value in power_mdb],
            })
    return frames
```

### 2.2 MATLAB(返回矩阵)

```matlab
power_db = read_escn('task0427_scan1.escn');
size(power_db)
```

```matlab
function [power_db, meta, header] = read_escn(filename)
% READ_ESCN 读取 BeamEdge .escn 扫描录制.
% power_db: N x maxDataPoints 矩阵, 单位 dB, 不足处用 NaN 填充.
% meta:     1 x N struct 数组, 保存帧元数据和 alt/az.
% header:   解析后的文件头 JSON.
fid = fopen(filename, 'r', 'ieee-le');
if fid < 0
    error('无法打开 %s', filename);
end
cleanup = onCleanup(@() fclose(fid));

magic = fread(fid, 8, 'uint8=>char')';
if ~strcmp(magic, 'BEAMSC01')
    error('不是 BeamEdge .escn 文件');
end
version = fread(fid, 1, 'uint16', 0, 'ieee-le');
flags = fread(fid, 1, 'uint16', 0, 'ieee-le');
json_size = fread(fid, 1, 'uint32', 0, 'ieee-le');
header = jsondecode(fread(fid, json_size, 'uint8=>char')');
if version ~= 1
    error('不支持的 .escn 版本: %d', version);
end

power_cell = {};
meta = [];
while true
    type = fread(fid, 1, 'uint8');
    if isempty(type)
        break;
    end
    if type == 255
        fread(fid, 31, 'uint8'); % 文件尾
        break;
    end
    if type ~= 1
        error('未知记录类型: %d', type);
    end

    record_flags = fread(fid, 1, 'uint8');
    reserved16 = fread(fid, 1, 'uint16', 0, 'ieee-le');
    points_half = fread(fid, 1, 'uint32', 0, 'ieee-le');
    data_points = double(fread(fid, 1, 'uint32', 0, 'ieee-le'));
    sample_rate_millihz = fread(fid, 1, 'uint32', 0, 'ieee-le');
    alt_min_mdeg = fread(fid, 1, 'int32', 0, 'ieee-le');
    min_power_mdb = fread(fid, 1, 'int32', 0, 'ieee-le');
    max_power_mdb = fread(fid, 1, 'int32', 0, 'ieee-le');
    data_format = fread(fid, 1, 'uint32', 0, 'ieee-le');
    sequence = fread(fid, 1, 'uint64=>uint64', 0, 'ieee-le');
    timestamp_ns = fread(fid, 1, 'uint64=>uint64', 0, 'ieee-le');
    arrival_ms = fread(fid, 1, 'uint64=>uint64', 0, 'ieee-le');

    if data_format ~= 1
        error('不支持的扫描数据格式: %d', data_format);
    end
    values = fread(fid, data_points, 'int32', 0, 'ieee-le');

    [alt, az] = fibonacci_grid(double(points_half), double(alt_min_mdeg) / 1000.0);
    power_cell{end + 1} = double(values) / 1000.0;
    meta(end + 1) = struct( ...
        'sequence', sequence, ...
        'timestamp_ns', timestamp_ns, ...
        'arrival_ms', arrival_ms, ...
        'sample_rate_hz', double(sample_rate_millihz) / 1000.0, ...
        'points_half', points_half, ...
        'alt_min_deg', double(alt_min_mdeg) / 1000.0, ...
        'min_power_db', double(min_power_mdb) / 1000.0, ...
        'max_power_db', double(max_power_mdb) / 1000.0, ...
        'alt', alt, ...
        'az', az);
end

n = numel(power_cell);
max_len = 0;
for k = 1:n
    max_len = max(max_len, numel(power_cell{k}));
end
power_db = NaN(n, max_len);
for k = 1:n
    power_db(k, 1:numel(power_cell{k})) = power_cell{k}(:).';
end
end

function [alt, az] = fibonacci_grid(points_half, alt_min_deg)
phi = (sqrt(5.0) - 1.0) / 2.0;
n_total = 2 * points_half + 1;
start_n = floor((n_total + 1) / 2);
alt = [];
az = [];
for n = start_n:n_total
    z = 2.0 * n / n_total - 1.0;
    radius = sqrt(max(0.0, 1.0 - z * z));
    x = radius * cos(2.0 * pi * n * phi);
    y = radius * sin(2.0 * pi * n * phi);
    a = asin(max(-1.0, min(1.0, z))) * 180.0 / pi;
    if a < alt_min_deg
        continue;
    end
    alt(end + 1, 1) = a;
    az(end + 1, 1) = atan2(x, y) * 180.0 / pi;
end
alt = alt.';
az = az.';
end
```
