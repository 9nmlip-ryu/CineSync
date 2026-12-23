# 影视库原生模组

CineSync v1.5.1，Windows x64，模组版本 1.3.4。界面和规则随 provider.dll 的 Qt 资源系统交付，CineSyncTransfer.exe 及其 UCRT64 运行库位于同一签名包的 addon/worker 目录。安装和更新使用一个 library.csaddon。下载引擎基于 [1.0.2 版本](RELEASE-1.0.2.md)，增加预留空间不足时的只校验模式。

1.1.2 改进附加内容和跨年份归组，并通过宿主的 media.catalogue 与 media.play 传递作品编号及规范化别名。开启自动图片和 Wikidata 查询后，模组按作品编号或已解析的中文片名查找元数据，向外部服务发送的查询不含文件路径。IMDb 编号使用 [P345](https://www.wikidata.org/wiki/Property:P345)，TMDB 电影和剧集分别使用 [P4947](https://www.wikidata.org/wiki/Property:P4947) 和 [P4983](https://www.wikidata.org/wiki/Property:P4983)。本地 titles.ini 缓存命中 90 天，无唯一结果 3 天。网络失败不写识别结果，已手动修正的文件优先。

1.1.1 保留分批搜索、作品和剧集刷新时的浏览位置。构建时将 SDK 的 `StableRows.qml` 编入 provider.dll，运行时无需升级宿主来提供该文件。

1.1.0 提供分季追更、缺集补全、按本地版本推荐和目录增量扫描。详见 [版本说明](RELEASE-1.1.0.md)。

1.0.6 支持跨资料库编号归类、手动合并与拆分、重复下载提醒和增量索引。见 [版本说明](RELEASE-1.0.6.md)。

[1.0.5](RELEASE-1.0.5.md) 支持多语言电影检索、同名电影分组、双语片名和附加视频识别。

1.0.4 向侧栏报告下载、做种、元数据、校验、扫描、整理、搜索和字幕等实际任务。折叠后每个模组只显示一个图标。右键可打开下载管理、暂停或恢复队列、重新扫描、调整下载设置。清除异常提示仅清除本次会话的灯号，失败任务仍留在下载管理中。无活动的暂停队列、后台监听和页面缓存不点灯。

1.0.3 支持任务驱动、按需加载、后台常驻。任务驱动为默认值。按需模式在第一次打开前延迟目录扫描、收藏监听和队列调度。服务对象仍在启动时绑定，供宿主接收指令和管理设置。关闭后台传输会单独挂起队列，不能覆盖手动暂停标记。界面在非驻留模式下闲置 60 秒后由宿主回收，搜索进行时延后。搜索条件、选中项和子页只保存在本次会话中。接口见 [模组开发说明与规则](../../docs/addon-development.md)。

## 代码边界

| 目录 | 维护范围 |
| --- | --- |
| src/library.*、provider.cpp | 服务入口、播放、历史、设置、宿主事件、进程停机 |
| src/profile.cpp | v1.2.0 备份、校验与首次迁移 |
| src/catalog.cpp、titles.*、extras.*、classification.cpp、organize.*、filing.cpp、migration.cpp | 扫描、索引、识别、分类、整理和目录迁移 |
| src/art*、pictures.cpp、online_art.cpp、stills.cpp | 封面、背景图、缓存和元数据 |
| src/bookmarks.cpp、caption*、resources.cpp、movie_search.*、search_sites.cpp | 追集和收藏、字幕、资源搜索及来源管理 |
| src/transfer.cpp、download_cleanup.cpp、download_source.h | 任务、限速、暂停、续传、做种、清理 |
| transfer/ | 下载引擎、元数据发现及 DHT 缓存，自带 CMake 工程 |
| ui/ | Panel.qml、LibrarySettings.qml、影视库页面及 JS 和 JSON 规则 |
| tools/、tests/ | 独立构建、签名、回归和跨版本验收 |

下载器开发只在本工程内进行。src/library.h 和 src/transfer.cpp 维护队列、限速、任务状态和设置。transfer/policy.h 定义默认值与边界。引擎更换时同时维护 transfer/、tools/build-transfer.ps1、tools/pack.mjs 和运行库许可。禁止从宿主加载旧的脚本包。

在“影视库 → 下载管理 → 下载设置 → 任务队列与连接”调整并发、连接、读写和端口映射。点任务可调序、暂停或移除。活动名额由下载、获取元数据、校验和做种共用。下调上限时等待已有任务释放名额。队列暂停会保存断点，单独暂停的任务不会随队列恢复。联机暂停期间不启动等待中的任务。

宿主维护 desktop/，SDK 维护 [公共接口](../../sdk/README.md)。宿主不引用影视库业务头文件，跨工程测试目标除外。桌面版和模组均可调用宿主的公共 Qt、SQLite 和 FFmpeg 服务。浏览器的标签页能力和扩展部署属于公共客户端，网页收藏协议、入库与追集属于模组。

## 独立开发

Windows PowerShell 7、Python 3、Node.js 22、Qt 6.8.3、MinGW 13.1、CMake、Ninja。常规目录为同级的 CineSync-v1、Dev 和 dist。宿主安装包无需源码就能加载编译完成的模组。以下以源码根目录为工作目录。

```powershell
python -m pip install --target ../Dev/toolchain cmake==4.5.1 ninja==1.13.2
./tools/prepare-qt.ps1 -Fetch
python ./addons/library/tools/prepare-transfer.py --fetch
./addons/library/tools/build.ps1
```

已有 SDK 时仅需一次 `python ./addons/library/tools/prepare-transfer.py --source-only --fetch`。构建在独立的 deps 子目录中使用 UCRT64 和 Boost 1.93.0 编译 libtorrent 2.1.3 动态库并复用增量结果。首次编译时间较长。源码归档 SHA-256 取自 [MSYS2 构建配方](https://github.com/msys2/MINGW-packages/blob/master/mingw-w64-libtorrent-rasterbar/PKGBUILD)，准备和构建时均校验。也可将已核验的 libtorrent-rasterbar-2.1.3.tar.gz 直接放到所选构建根目录下的 deps 中。请勿用 SDK 预编译 DLL 覆盖构建结果。

默认产物在 ../Dev/library-build/lib 和 ../Dev/library-build/transfer。build.ps1 接受 -DevDir、-BuildRoot、-SdkDir、-Controls、-Jobs 和 -CheckCache。将此工程复制到其他目录时，指定公共 sdk 头文件目录和只读的 desktop/ui 控件目录。控件目录只用于测试，生产 DLL 在运行时使用宿主的资源。单独配置 CMake 时设置 CINESYNC_SDK 和 CINESYNC_UI。仅编译 DLL 可关闭 BUILD_TESTING。

## 打包与更新

发布版本在本目录 CMakeLists.txt 的 project 中维护。版本三段各为 0 至 999，serial 必须严格递增。自 1.2.0 起，三段版本按千进制合并后乘 100，再加构建修订号 CINESYNC_LIBRARY_REVISION（默认 0，范围 0 至 99）。同一版本重签不同内容时必须递增修订号。1.0.1 用于架构迁移验收，1.0.2 用于下载器更新。1.0.3 用于运行模式与界面回收。1.0.4 用于侧栏任务状态和快捷操作。1.0.5 用于电影搜索、同名版本与附加视频。1.0.6 用于作品识别、手动归类及下载提醒。1.1.0 用于季集识别和追更。1.1.1 用于列表刷新修复。1.2.0 加入追番日历、观看状态和共同观看记录。1.2.1 修复字幕窗口关闭或切换时可能发生的崩溃。1.3.0 加入网页分集和本地版本偏好。1.3.1 支持独立首页卡片、观看补记和下载队列调度。该版正式包修订号为 7。1.3.2 支持分别记住下载确认选择。签名前同步填写 notes/版本号.txt，使用不超过 500 个字符的纯文本。

以下示例供下一次发布使用。先将 CMakeLists.txt 更新到未签过的新版本，再使用现有发布者的本地 DPAPI 密钥，输出选空目录。环境变量只传文件路径。不要将私钥文件放在源码、模组包、安装目录或发布目录。

```powershell
$dev=(Resolve-Path ../Dev).Path
$out="$dev/releases/library-1.3.4"
./addons/library/tools/build.ps1 -DevDir $dev -OutputDirectory $out -KeyFile $env:CINESYNC_LIBRARY_KEYFILE
node tools/check-bundle.mjs "$out/library.csaddon"
```

只在独立开发环境初始化新的发行身份时才使用 tools/new-key.ps1 -KeyFile，新的公钥必须经过宿主信任配置。日常更新使用原密钥。pack.mjs 仅打包指定 DLL、引擎 EXE、六个运行库和许可文本。library.json 即包内原始签名清单，另附 SHA256SUMS.txt 和可选差异更新文件 library.provider。后者是包中 provider.dll 的逐字节副本，只能在其余文件与旧版完全一致时复用。

本地安装在「设置 → 功能与扩展 → 模组管理 → 加载本地模组」选择 library.csaddon，确认并完全退出后重启。远程更新时在同一 HTTPS 目录先放 library.csaddon 和 library.provider，再放 library.json，使用「订阅模组」添加清单地址。清单和包逐字节绑定。已有订阅可点「检查更新」。Windows x64 [影视库订阅清单](https://raw.githubusercontent.com/9nmlip-ryu/CineSync/modules/win-x64/native/library.json)和[原生模组包](https://raw.githubusercontent.com/9nmlip-ryu/CineSync/modules/win-x64/native/library.csaddon)放在 modules 分支。

仅首次分发时可用 `./tools/build-desktop.ps1 -Deploy -Bundle "$out/library.csaddon"` 预装签名种子包。省去 -Bundle 即为无影视库宿主。v1.2.3 启动时可升级较旧的官方预装版本，不覆盖较新版本、已卸载状态、手动回滚、取消订阅或自定义来源。

## 测试

独立构建运行十五项 CTest，另测本地任务、回环磁力元数据和队列。用 -CheckCache 加测硬链接与副本保护，临时目录必须允许创建硬链接。测试使用模拟媒体、临时资料和回环服务。不要在真实资料目录运行测试。下面的 $baseline 指向已通过签名和清单校验的 1.0.0 引擎，旁边应有对应的六个运行库。

```powershell
$dev=(Resolve-Path ../Dev).Path
$build="$dev/library-build"
& "$build/lib/LibraryTests.exe" --cache "$build/transfer"
& "$build/lib/LibraryTests.exe" --queue "$build/transfer"
python -I -B addons/library/tests/transfer_loopback.py $baseline "$build/transfer/CineSyncTransfer.exe" --cycles 120
python -I -B addons/library/tests/transfer_loopback.py $baseline "$build/transfer/CineSyncTransfer.exe" --mib 64 --rounds 4
```

宿主集成套件只供宿主维护者配置一次。先按 [BUILD.md](../../BUILD.md) 准备宿主构建目录。使用同一 Qt 工具链和开发环境，以下命令启用可选测试目标。

```powershell
$hostBuild="$dev/desktop-v1"
$cm="$dev/toolchain/cmake/data/bin"
$env:Path="$dev/qt-sdk/Tools/mingw1310_64/bin;$dev/qt-sdk/bin;$hostBuild;$env:Path"
$env:QT_QPA_PLATFORM="offscreen"
$env:QT_QUICK_BACKEND="software"
& "$cm/cmake.exe" -S desktop -B $hostBuild "-DCINESYNC_TEST_WORKSPACE=$((Resolve-Path addons/library).Path)"
& "$cm/cmake.exe" --build $hostBuild --parallel 5
& "$cm/ctest.exe" --test-dir $hostBuild --output-on-failure
```

跨版本验收使用预先构建的 WorkspaceUpgrade.exe，通过生产模组管理器在临时资料中加载签名包。$installedPath 指向含旧版影视库的正式 ZIP 全新解压副本，$out 指向新版签名包目录。$expectedManifest 指向可信的原版文件清单，每行依次为 SHA-256、两个空格和相对安装根目录的 Windows 路径。accept.ps1 校验清单和包内文件，运行 19 个步骤并复核安装文件。测试仅使用隔离副本。

```powershell
./addons/library/tools/accept.ps1 -Install $installedPath -HostBuild $hostBuild -DevDir $dev -Scratch "$dev/accept-$([guid]::NewGuid())" -PackageDir $out -ExpectedManifest $expectedManifest
```

## 数据与恢复

用户根目录为 Windows 本地应用数据下的 CineSync/CineSync Native。addon-host.ini 保存安装、停用与版本选择。addon-host/摘要 存放解包后的只读程序。external/library 保存配置、索引、字幕、海报和 tasks。程序版本回滚不回退用户数据。实际媒体和下载目标保留原位置。

首次迁移只接受 v1.2.0。旧资料没有独立版本戳时，在扩展刷新前读取原有版本提示。无法识别且检测到旧模组目录时会请求用户确认。未安装或停用时把迁移延后至启用。先复制白名单数据至 external/backup-1.2.0-*，校验每个文件、复核 SQLite 后再将暂存目录原子改名。旧目录保留，原生模组不执行其中的 QML。检查 profile-v2.json 可定位对应备份。

失败时先完全退出，保留旧数据并解决磁盘空间、权限或数据库错误。重新加载签名包再启动。需要手动恢复时先将现有 external/library 改名保留，核对备份 hashes.json，将备份的配置、索引和任务复制到新的临时目录，沿用对应 profile-v2.json 后再改名为 library。不要把备份中的筛选配置覆盖到宿主 native.ini。恢复后先核对媒体路径和任务再继续做种。
