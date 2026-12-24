# 桌面端构建指南

v1.5.1 面向 Windows x64。macOS 暂停维护，历史构建请使用 [Mac v1.0.0 对应的源码](https://github.com/9nmlip-ryu/CineSync/tree/be0e40c2df5cd96645a83f22766b487f4a9a772f)。下方的 macOS 步骤供维护历史版本参考。

## 历史构建参考 · macOS 15 及以上版本

在相应架构的 Mac 上准备 Xcode 命令行工具、Homebrew、CMake、Ninja、pkg-config、Python 3 与 OpenSSL 3。Apple 芯片使用 Homebrew 的下载依赖；Intel 机器上 `mac-intel.sh` 将经 SHA-256 核验的依赖编译到当前用户目录。自动构建配置见 [macOS 工作流](.github/workflows/mac.yml)。

```bash
export MACOSX_DEPLOYMENT_TARGET=15.0
bash tools/mac-deps.sh
if [[ $(uname -m) == x86_64 ]]; then
  GITHUB_ENV=/dev/null bash tools/mac-intel.sh
  export CMAKE_PREFIX_PATH="$HOME/cine-intel"
  export PKG_CONFIG_PATH="$HOME/cine-intel/lib/pkgconfig:$(brew --prefix openssl@3)/lib/pkgconfig"
fi
cmake -S desktop -B build -G Ninja -DCMAKE_BUILD_TYPE=Release \
  -DCMAKE_PREFIX_PATH="$HOME/Qt/6.8.3/macos" -DOPENSSL_ROOT_DIR="$(brew --prefix openssl@3)"
cmake --build build --parallel 3
cp "$HOME/cine-tools/ffmpeg" build/
ctest --test-dir build --output-on-failure
bash tools/mac-package.sh
```

请使用干净的构建目录。依赖脚本在项目目录准备 Python 虚拟环境，安装 Qt 6.8.3 到 `~/Qt`，并在 `~/cine-tools` 中使用仓库内的源码编译精简音频工具。打包脚本部署 Qt 和动态库，用临时签名生成 DMG，挂载并从映像运行界面、离线下载、媒体播放及语音编解码测试。DMG 未做 Apple 公证。

## Windows x64

在 Windows 10/11 x64 上使用 PowerShell 7、Node.js 22 或更高版本、支持 pip 的 Python 3 和系统 tar。源码旁边的 Dev 目录用于 SDK、工具链和构建缓存，dist 目录用于发行包。请选择空的工作父目录。生成安装器还需 .NET Framework 4.x 的 64 位 C# 编译器。Python 只用于准备构建工具。

## 还原构建环境

```powershell
git clone https://github.com/9nmlip-ryu/CineSync.git
Set-Location CineSync
python -m pip install --target ../Dev/toolchain cmake==4.5.1 ninja==1.13.2
./tools/prepare-qt.ps1 -Fetch
python ./tools/prepare-crypto.py --fetch
```

Qt 和 UCRT64 归档按脚本内的 SHA-256 验证。使用已缓存的归档时可以省去下载参数。已有完整 SDK 时跳过准备步骤。准备阶段需要能访问 Qt 和 MSYS2 的上游镜像。Qt 工具链版本为 Qt 6.8.3 与 MinGW 13.1。本流程无需 libtorrent。影视库及下载器构建见 [独立工程说明](addons/library/README.md)。

## 构建、测试和生成发行包

```powershell
./tools/build-desktop.ps1 -Deploy
```

Qt 6.8.3 的 TLS 插件使用 OpenSSL 3。升级旧构建环境时也要重新执行 `python ./tools/prepare-crypto.py --fetch`，安装到独立的 `Dev/qt-openssl`。请保留随包 app 目录内的 `tls/qopensslbackend.dll`、`libssl-3-x64.dll` 和 `libcrypto-3-x64.dll`。下载进程和身份文件处理仍使用 OpenSSL 4。

默认构建正式版。使用 `./tools/build-desktop.ps1 -Deploy -Beta` 另行部署含单人演示和试听功能的测试版。两个版本使用同一构建缓存，请依次运行，并保留各自的独立部署目录。

默认只构建宿主，执行宿主 CTest 并隔离开发环境进行启动测试。要预装模组，传入 -Bundle 参数指定已签名的 library.csaddon，打包时会验证专用公钥及所有文件哈希。最后一行输出部署目录。只构建桌面程序并运行测试时省去 `-Deploy`。SDK 不在源码旁的 Dev 目录时（例如 CI），传入 `-DevDir <目录>`；直接调用 CMake 时对应 `-DCINESYNC_DEV_ROOT=<目录>`。

安装目录的 `CineSync.exe` 使用 Windows 原生启动器，客户端和运行库位于 `app`。图标资源已经随源码提供。`assets/icon.ico` 带底板，用于程序文件、桌面和任务栏；`assets/brand/tray-*.ico` 没有底板，用于系统托盘；软件里的图标、名字和动画由 `desktop/brand.cpp` 按 `desktop/brand_shapes.h` 的轮廓绘制。更换图标时直接替换这些文件，然后重新构建。

```powershell
$deployment = Get-ChildItem ../dist -Directory -Filter 'CineSync-Stable-*' |
    Sort-Object LastWriteTime -Descending | Select-Object -First 1
./tools/build-package.ps1 -Deployment $deployment.FullName
```

打包脚本将生成安装程序、便携 ZIP 和校验清单，自动解压并逐个比较文件的哈希。生成前如有同名发行包请先另行保存。脚本会拒绝覆盖现有成品。

改动安装、应用内更新或卸载时，执行 `./tools/test-install.ps1`。它用替身程序在临时目录中检查安装清单、回退、误删防护、100% 到 200% 缩放下的窗口文字和完整卸载流程，会短暂打开安装和卸载窗口，不读取已安装的 CineSync 及个人数据。

## 可选的本机联调

以下命令从仓库根目录执行，要求 Node.js 22 或更高版本。首次安装本机房间测试服务需要访问 npm。

```powershell
npm ci --prefix server --ignore-scripts
$dev = (Resolve-Path ../Dev).Path
$env:Path = "$dev/qt-sdk/Tools/mingw1310_64/bin;$dev/qt-sdk/bin;$env:Path"
$env:QT_QPA_PLATFORM = "offscreen"
$env:QT_QUICK_BACKEND = "software"
./tools/test-voice.ps1 -TestExe "$dev/desktop-v1/CineSyncDesktopTests.exe"
node tests/native-cloud.mjs "$dev/desktop-v1/CineSyncRoomTests.exe"
node tests/native-upgrade.mjs $deployment.FullName "$dev/desktop-v1/CineSyncDesktopTests.exe"
```

本机语音测试生成临时证书并发送合成音频。TLS 模拟端仅监听 127.0.0.1。CTest 中的 voice-quality 使用临时设置与合成音频，覆盖持续通话、乱序、丢包、重复帧、监听、会话隔离和权限数据展示。

语音编解码使用 C 和 C++ 工具链。Windows 与 macOS 均从 native 目录校验并解压 Opus 1.6.1 与 SpeexDSP 1.2.1 源码，分别静态链接 Opus 和 SpeexDSP 抖动缓冲组件。校验值及编译选项见 [voice_deps.cmake](desktop/voice_deps.cmake)。运行时无需另装 Opus 动态库。

### Mumble 插件数据同步（可在 macOS/Linux 上运行）

`tests/mumble-sync` 是不含 PotPlayer 与 WASAPI 的可移植构建，使用模拟播放器。`CineSyncMumbleTests` 用进程内的模拟 murmur 测试编解码、限速、主控选举、新成员快照和主控掉线接管。`CineSyncMumbleProbe` 以多个独立 Mumble 会话连接真实服务器，端到端验证播放、暂停、跳转、快照、接管与移交。

```sh
cmake -S tests/mumble-sync -B build-mumble -G Ninja -DCMAKE_PREFIX_PATH=<Qt 6.8 前缀>
cmake --build build-mumble && ctest --test-dir build-mumble --output-on-failure
MUMBLE_TEST_PASSWORD=<服务器密码> build-mumble/CineSyncMumbleProbe <主机> <端口> [频道名]
MUMBLE_TEST_PASSWORD=<服务器密码> build-mumble/CineSyncMumbleProbe <主机> <端口> --limits
```

`--limits` 故意超出服务器限制，用来确认 murmur 的 `pluginmessagelimit`/`pluginmessageburst` 与单条大小上限。请只对测试服务器使用。签名升级测试使用一次性测试密钥。请勿将个人设置、证书私钥、发布私钥、房间邀请或下载记录加入仓库。

## 原生升级包

发布者用 Node.js 和 PowerShell 7 执行 `node tools/build-feed.mjs 正式版部署目录 空输出目录 版本号 测试版部署目录`，从标准输入传入 Ed25519 发布密钥。只使用已通过打包校验的干净部署目录。不要将密钥放入部署目录、仓库、命令行参数或日志。

v1.1.0 起使用新的更新验签公钥。已用 Windows DPAPI 在当前账户下保护发布密钥的维护者，可以使用 `pwsh -File tools/sign-feed.ps1 -KeyFile <受保护的密钥文件> -Stable <正式版目录> -Beta <测试版目录> -OutputDirectory <空目录> -Version 1.4.0`。受保护的文件仍需与代码和分发包分开存放。公开仓库只包含验签用的公钥。

将生成的 win-x64 目录发布到 updates 分支，保留历史组件目录。每个版本包含正式应用、测试应用和共用运行库三个 ZIP。stable.json 和 beta.json 内嵌签名。正式发行页仅上传安装器、便携包和校验文件。发布前用 `CineSyncDesktopTests.exe --test-release 更新目录/win-x64 旧版目录` 验证复用旧文件的升级，再将最后一个参数替换为 `-` 验证全量下载。测试使用临时目录。

## 浏览器扩展测试

修改扩展后请递增 `extension/manifest.json` 中的版本号。执行 `node tests/extension-update.mjs` 检查版本比较和重载时机。使用 `node tests/extension-browser.mjs "浏览器可执行文件路径"` 在独立临时配置中验证实际重载。请使用支持从命令行加载本地扩展的 Chromium 浏览器。

执行 `node tests/extension-panel.mjs "浏览器可执行文件路径"` 检查桌面端与独立房间切换。执行 `node tests/episodes.mjs` 检查片名、集数、地址参数过滤。安装 server 依赖后，执行 `node tests/episode-browser.mjs "浏览器可执行文件路径"`。该测试在独立临时配置下播放合成视频，验证跨域嵌入、开放式 Shadow DOM、页面内切集、模拟影视库更新以及本机网页房间。执行 `node --test server/test/server.test.js` 检查普通网页同步和房间权限。

## 组成与第三方组件

- `desktop/` 包含 C++ 和 QML 客户端及测试。`core/` 包含片源匹配逻辑。`addons/library/` 包含影视库和下载进程。`sdk/` 是原生模组公共头文件。`server/` 是可选网页房间服务。`extension/` 是 Chromium 浏览器扩展。
- `native/` 包含部署所需的 x64 运行组件、第三方许可与精简版 FFmpeg 8.1.4 的对应源码归档。FFmpeg 用于音频对齐、探测媒体轨道和导出字幕，见 [构建配置](native/FFmpeg-BUILD.txt)。Opus、RNNoise、LiveKit、Mumble 的说明分别随组件或资源提供。水平面耳机响应来自 MIT Media Laboratory 的 [KEMAR](assets/KEMAR.txt)。仓库保留 44.1 kHz 原数据，客户端使用 48 kHz 均衡版，可通过 Python 和 NumPy 运行 `python tools/kemar.py` 重新生成。
- 客户端动态链接 Qt。Qt、编译器运行库、OpenSSL、libtorrent、Boost 等组件各自适用其随附许可。请保留发行包中及源码树中的第三方声明。仓库公开并不改变各组件的原有授权。
