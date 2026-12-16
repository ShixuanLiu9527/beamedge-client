# <img src="./images/logo.svg" alt="BeamEdge logo" width="24" height="24" /> BeamEdge Client

**声学波束形成与识别一体化平台 · 客户端**

<img src="https://img.shields.io/badge/C%2B%2B-17-00599C.svg?style=flat-square" alt="C++17" /> <img src="https://img.shields.io/badge/Qt-6%20Widgets-064F8C.svg?style=flat-square" alt="Qt 6" /> <img src="https://img.shields.io/badge/platform-Windows%2010%2F11-lightgrey.svg?style=flat-square" alt="Platform" />

<a href="../README.md">English</a> &nbsp;|&nbsp; <b>简体中文</b>

BeamEdge 上位机客户端, 基于 Qt 6 Widgets 的 Windows 桌面程序. 通过单条 TCP 连接与板端服务器通信, 实时显示波束形成波形与空间扫描热力图, 支持推理结果展示, `.ebf`/`.escn` 录制与回放以及 CSV 导出. 属于 [BeamEdge](https://github.com/ShixuanLiu9527/beamedge) 项目.

> [!NOTE]
> 客户端使用 BeamEdge TCP 协议 (协议版本 `1`, 帧 magic `"BEAM"`).

> [!TIP]
> 没有板卡也可以进行界面开发: 启动 `beamedge_mock_server` 后连接本地 mock 端点即可.

## 功能

- **单 TCP 连接** - JSON 控制命令, 板卡或本地 mock 实时推送 BF / 扫描 / 推理数据.
- **波束控制** - 波束算法 (DCRCB/MVDR/CBF/No BF) 切换, 参数修改, 指向调整与启动/停止/复位.
- **BF 波形与频谱** - 自动跟随/冻结, 缩放平移, 多种 Y 轴模式; 可选 FFT 频谱, 支持矩形/汉宁/汉明/布莱克曼窗, 去均值与回放重采样.
- **短时傅里叶分析** - 可调窗函数, 去均值与帧间隔的时频图.
- **空间扫描** - 二维热力图与可交互三维半球, 功率(dB)/线性显示与推理柱状图.
- **录制与回放** - `.ebf`/`.escn` 录制, 时间段回放, CSV 导出, 频谱 CSV 与 STFT PNG 导出.
- **服务器管理** - 通过 TCP `8081` 端口升级服务器, 通过 `MODEL_DATA` 上传 RKNN 模型, 以及读取/保存阵列与 FIR 配置.
- **界面** - 中英文切换, 浅色/深色主题与板卡/本地 mock 连接配置.

## 软件界面

<p align="center"><b>浅色主题</b> &nbsp;&nbsp;&nbsp;&nbsp;&middot;&nbsp;&nbsp;&nbsp;&nbsp; <b>深色主题</b></p>

<div align="center">
  <img src="./images/light_bf_spectrum.png" width="49%" alt="浅色主题: BF 波形与频谱分析" />
  <img src="./images/dark_bf_stft.png" width="49%" alt="深色主题: BF 波形与 STFT 时频分析" />
  <br/><br/>
  <img src="./images/light_scan_2d.png" width="49%" alt="浅色主题: 二维空间扫描与推理面板" />
  <img src="./images/dark_scan_3d.png" width="49%" alt="深色主题: 三维空间扫描" />
</div>


## 文档

| 文档 | 内容 |
| :--- | :--- |
| [使用说明](./usage_cn.md) | 连接, 控制, 显示, 录制, 回放, 设置与常见问题 |
| [`.ebf` 格式](./ebf_format_cn.md) | 逐字节文件结构, 数据类型与读取规则 |
| [`.escn` 格式](./scan_format_cn.md) | 扫描功率录制结构与 CSV 列定义 |
| [读取录制文件](./read_recordings_cn.md) | Python(list) 与 MATLAB(矩阵) 读取示例 |
| [网络协议](./protocol_cmd_cn.md) | 控制命令, 错误码与数据帧格式 |
| [构建与打包](./build_cn.md) | Windows 构建, 绿色版打包, 安装包与 GitHub Release 流程 |
| [配置模板](./client_config.json) | 客户端默认配置 |
| [发布说明](./releases/v1.0.0.md) | 最新版本功能与变更说明 |

## 环境依赖

| 依赖 | 说明 |
| :--- | :--- |
| 操作系统 | Windows 10/11 |
| Qt | 6.11 MinGW 64-bit (Core, Widgets, Network, Test) |
| MinGW | 13.1 (随 Qt 安装) |
| CMake | >= 3.16 |
| Shell | Git Bash 或 MSYS2 Bash |

---

_Shixuan Liu 2025_
