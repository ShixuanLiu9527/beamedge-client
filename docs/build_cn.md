# 构建与打包流程

本文说明 BeamEdge Client 从源码到 Windows 安装包的完整流程。

## 总流程

```text
CMake 配置
      ↓
编译 / 链接  ->  build/beamedge_client.exe
      ↓
运行测试     ->  beamedge_client_tests
      ↓
windeployqt  ->  build-portable/BeamEdge-Client/
      ↓
Inno Setup   ->  dist/BeamEdge-Client-<版本>-x64-setup.exe
```

## 环境要求

| 依赖 | 说明 |
| :--- | :--- |
| 系统 | Windows 10/11 64 位 |
| Qt | 6.11 MinGW 64 位 (Core, Widgets, Network, Test, Svg) |
| MinGW | 13.1, 随 Qt 安装 |
| CMake | 3.16 或更新版本 |
| Shell | Git Bash 或 MSYS2 Bash 用于构建 |
| PowerShell | Windows PowerShell 5.1 或更新版本用于打包 |
| Inno Setup | 6.5 或更新版本, 仅生成安装包时需要 |

默认工具路径:

```text
QT_ROOT   = D:/QT6.11/6.11.0/mingw_64
MINGW_BIN = D:/QT6.11/Tools/mingw1310_64/bin
```

Qt 或 MinGW 安装在其他位置时, 设置 `QT_ROOT` 和 `MINGW_BIN`.

## 1. 配置与编译

在仓库根目录使用 Git Bash:

```bash
./build.sh
```

`build.sh` 会:

1. 在 `build/` 下运行 CMake 配置.
2. CMake 从 `VERSION` 读取工程版本号.
3. 生成 `app_version.h`.
4. 生成 Windows 资源文件, 写入 exe 图标和版本信息.
5. 编译 `beamedge_client_core`, 静态 FFTW3 和 `beamedge_client`.
6. 编译并运行 `beamedge_client_tests`.

产物:

```text
build/beamedge_client.exe
build/beamedge_client_tests.exe
```

常用参数:

```bash
./build.sh --clean      # 删除 build/ 后重新配置
./build.sh --debug      # Debug 构建
./build.sh --no-tests   # 跳过测试
BUILD_TYPE=Release ./build.sh
```

`app_version.h` 和 Windows `.rc` 文件生成在 build 目录, 不需要手动修改.

## 2. 运行测试

`build.sh` 默认会在末尾运行测试. 也可以单独运行:

```bash
ctest --test-dir build --output-on-failure
```

## 3. 生成绿色版

在 Git Bash 中运行:

```bash
bash scripts/package_windows.sh
```

打包脚本会:

1. 构建 `beamedge_client` (使用 `--skip-build` 时跳过).
2. 复制 exe 到 `build-portable/BeamEdge-Client/`.
3. 用 `windeployqt` 部署 Qt DLL 和所需插件.
4. 补齐 MinGW 运行库.
5. 检查 `beamedge_client.exe`, `Qt6Core.dll` 和 `platforms\qwindows.dll`.
6. 写入绿色版 README.
7. 生成 `build-portable/BeamEdge-Client-portable.zip`.

产物:

```text
build-portable/BeamEdge-Client/              绿色版目录
build-portable/BeamEdge-Client-portable.zip  绿色版压缩包
```

常用参数:

```bash
--skip-build              # 直接打包当前 exe
--build-dir build         # 指定 CMake 构建目录
--out-dir build-portable  # 指定输出目录
--no-zip                  # 不生成 zip
```

## 4. 生成 Windows 安装包

先安装 Inno Setup 6.5 或更新版本:

```bash
winget install JRSoftware.InnoSetup
```

然后运行:

```bash
bash scripts/build_installer.sh
```

脚本会:

1. 从 `VERSION` 读取版本号, 也可用 `--version` 覆盖.
2. 在 `PATH`, `Program Files` 或 `%LOCALAPPDATA%\Programs` 中查找 `ISCC.exe`.
3. 调用 `package_windows.sh` 生成绿色版; 使用 `--skip-portable` 时跳过.
4. 把版本号, 绿色版目录和输出目录传给 `installer/windows/beamedge_client.iss`.
5. 用 Inno Setup 编译安装包.

产物:

```text
dist/BeamEdge-Client-<版本>-x64-setup.exe
```

安装包行为:

- 用户级安装, 不需要管理员权限.
- 默认安装到 `%LOCALAPPDATA%\Programs\BeamEdge Client`.
- 中文/英文安装界面.
- 开始菜单快捷方式, 可选桌面快捷方式.
- 可选 `.ebf` / `.escn` 文件关联:
  - `.ebf` 使用 `--playback` 打开;
  - `.escn` 使用 `--scan-playback` 打开.
- 在 Windows“应用和功能”中注册卸载程序.
- 卸载时删除程序和文件关联, 但保留用户配置和录制文件.

常用参数:

```bash
--skip-build                     # 复用当前 exe
--skip-portable                  # 复用 build-portable/BeamEdge-Client
-Version 1.0.0                 # 覆盖版本号
-InnoSetupCompiler <path>      # 指定 ISCC.exe
```

## 产物说明

| 路径 | 说明 |
| :--- | :--- |
| `build/beamedge_client.exe` | Release 可执行文件 |
| `build/app_version.h` | 生成的版本头文件 |
| `build-portable/BeamEdge-Client/` | 绿色版目录 |
| `build-portable/BeamEdge-Client-portable.zip` | 绿色版压缩包 |
| `dist/BeamEdge-Client-<版本>-x64-setup.exe` | 安装包 |

`build*` 和 `dist/` 已被 Git 忽略.

## 版本号

版本号只在仓库根目录的 `VERSION` 文件中定义, 内容为单行 `主版本.次版本.修订号`:

```text
<version>
```

CMake 通过 `VERSION` 获取工程版本号, 发布, 校验, 打包和安装包脚本也读取同一个文件. 它会同时用于:

- `app_version.h` 和 `beamedge_client.exe --version`;
- Windows exe 版本资源;
- 绿色版 README;
- 安装包文件名和“应用和功能”中的版本;
- 发布标签校验.

发布新版本时修改 `VERSION` 并更新 `docs/releases/` 后重新构建即可.

## 干净重建

```bash
./build.sh --clean
```

```bash
bash scripts/build_installer.sh --skip-build
```

如果 `build-portable` 或 `dist` 里还有旧产物, 可以先删除, 或谨慎使用 `--skip-build` / `--skip-portable`.

## 预检查

预检查工作流位于 `.github/workflows/precheckin.yml`, 默认只做构建和测试, 不生成打包产物. 它按需运行, 不会在每个 Pull Request 上自动运行.

在 Git Bash 中触发并等待结果:

```bash
./precheckin.sh
./precheckin.sh --skip-test
./precheckin.sh --package
./precheckin.sh --docs-only --push
```

脚本要求 `gh` 已登录, 且分支已推送到 origin. 工作流会在被测 commit 上发布 `Pre-checkin` commit status, 在 Pull Request 的 Checks 页面可以看到进度和结果; 同时创建 `Pre-checkin (details)` Check Run 链接到同一次运行.

`main` 分支上启用了名为 `Require Pre-checkin` 的 ruleset, 要求 `Pre-checkin` 状态通过后才能合入. 预检查按需运行: 推送新 commit 后, 需要针对该 commit 重新触发预检查. 在状态通过之前, PR 会显示等待检查并阻止合入.

也可以在 Pull Request 中评论:

```text
precheckin
precheckin --skip-test
precheckin --package
precheckin --docs-only
```

`--docs-only` 会检查相对 main 是否只修改了 `docs/` 或根目录 `VERSION`, 并跳过构建; `--skip-test` 仍然构建, 但跳过 `ctest`; `--package` 额外执行 `scripts/package_release.sh` 并上传绿色版和安装包产物.

| 参数 | 构建 | ctest | 打包/artifact |
| :--- | :---: | :---: | :---: |
| 无 | 是 | 是 | 否 |
| `--skip-test` | 是 | 否 | 否 |
| `--package` | 是 | 是 | 是 |
| `--package --skip-test` | 是 | 否 | 是 |
| `--docs-only` | 否 | 否 | 否 |

如需完全在本机执行 release 等价构建:

```bash
bash scripts/package_release.sh
bash scripts/package_release.sh --require-installer
```

`package_release.sh` 调用 `build.sh` (Release 构建 + `ctest`), 生成绿色版 zip, 并在安装了 Inno Setup 时生成安装包. 使用 `--require-installer` 可以将缺少 `ISCC.exe` 作为硬失败.

## 自动发布 GitHub Release

工作流位于 `.github/workflows/windows-release.yml`, 运行在 GitHub 提供的 `windows-latest` 虚拟机上, 不在开发者本地电脑运行.

### 触发条件

唯一的触发事件是推送以 `v` 开头的 Git 标签:

```yaml
on:
  push:
    tags:
      - "v*"
```

普通分支推送、Pull Request、提交到 `main` 都**不会**触发发布.

发布前必须满足:

- 标签必须是 `v<版本号>`, 且与 `VERSION` 中的版本一致.
- 发布说明文件必须存在: `docs/releases/<标签>.md`.

例如版本 `1.0.0` 需要标签 `v1.0.0` 和文件 `docs/releases/v1.0.0.md`.

CI 固定使用 Qt **6.8.3**, 这是 Qt 在线仓库当前可下载的 6.8 LTS 最新补丁版本. Qt 6.8.5 尚未发布到该仓库, 因此 GitHub runner 无法安装. 项目使用的 Qt 模块和 API 均应在 6.8.3 中可用, 最终以 CI 编译结果为准.

### 开发者操作流程

```bash
# 1. 合入发布 PR 并更新 main
git checkout main
git pull --rebase

# 2. 触发预检查构建和测试 (打包请加 --package)
./precheckin.sh

# 3. 打标签并推送发布
./release.sh v1.0.0
```

`release.sh` 会校验标签和发布说明, 创建附注标签并只推送该标签. 只有重建已发布版本时才使用 `./release.sh v1.0.0 --force`. 普通 `git push` 不会自动推送标签.

### GitHub Actions 执行流程

```text
git push origin v1.0.0
        ↓
GitHub 收到标签事件
        ↓
GitHub 启动 windows-latest 虚拟机
        ↓
检出标签对应的提交
        ↓
校验标签 == v<VERSION>
        ↓
校验 docs/releases/v1.0.0.md 存在
        ↓
安装 Qt 6.8.3 MinGW 64 位和 MinGW 工具链
        ↓
安装 Inno Setup
        ↓
运行 bash scripts/package_release.sh --require-installer
(构建 + 测试 + 绿色版 + 安装包 + SHA256)
        ↓
上传安装包, 绿色版 zip 和校验文件
        ↓
创建/更新 v1.0.0 的 GitHub Release
```

工作流拥有 `contents: write` 权限, 使用临时的 `GITHUB_TOKEN` 创建 Release 和上传文件, 不需要 Personal Access Token.

Release 附件:

- `BeamEdge-Client-<版本>-x64-setup.exe`
- `BeamEdge-Client-portable.zip`
- `SHA256SUMS.txt`
- `docs/releases/<标签>.md` 中的发布说明

同样的文件还会作为 GitHub Actions 工作流产物保存一份.

### 查看和重试

- 打开仓库的 **Actions** 页面查看运行日志.
- 打开 **Releases** 页面查看发布结果和附件.
- 如果是临时失败, 可在 Actions 运行页面点击 **Re-run jobs**, 不需要重新创建标签.
- 已经发布的标签不要移动. 如果代码需要修改, 发布新版本和新标签.
- 当前工作流没有 `workflow_dispatch` 手动触发入口, 只能通过推送 `v*` 标签启动.

### 代码签名

当前工作流不会对 exe 或安装包签名. 如需代码签名, 需要增加证书和 `signtool` 步骤.

## 常见问题

- **找不到 Qt**: 设置 `QT_ROOT` 为 Qt 的 `mingw_64` 目录.
- **找不到 MinGW**: 设置 `MINGW_BIN` 为 Qt 的 `Tools/mingw1310_64/bin` 目录.
- **链接时报 `cannot open output file beamedge_client.exe`**: 先关闭正在运行的 `beamedge_client.exe`.
- **找不到 `ISCC.exe`**: 安装 Inno Setup 6.5+ 或用 `--iscc` 指定路径.
- **安装包触发 SmartScreen**: 当前安装包未签名; 代码签名需要证书和 `signtool`.
- **升级安装时文件被占用**: 先关闭旧版本程序.

## 发布检查清单

1. 修改 `VERSION` 并更新发布说明.
2. 运行 `./precheckin.sh`; 它会触发预检查构建和测试, 加 `--package` 可同时打包.
3. 合入 main 后运行 `./release.sh v<版本>`.
4. 在干净的 Windows 10/11 x64 虚拟机上以普通用户安装.
5. 验证快捷方式, 中英文安装界面, `.ebf` / `.escn` 关联, 回放和卸载.
6. 可选: 对 exe 和安装包进行代码签名.
