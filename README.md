# CineSync

和朋友一起看电影、追番或听同一场演出。每个人用自己的片源、字幕和音量，CineSync 负责让大家在同一时刻看到同一幕。可以只同步播放，也可以边看边聊。

**v1.0.0** · [Windows x64 安装包](https://github.com/9nmlip-ryu/CineSync/releases/download/v1.0.0/CineSync-v1.0.0-Setup.exe) · [便携版](https://github.com/9nmlip-ryu/CineSync/releases/download/v1.0.0/CineSync-v1.0.0-win64.zip) · [发行页和校验文件](https://github.com/9nmlip-ryu/CineSync/releases/tag/v1.0.0) · [Windows 使用说明](desktop/README.md) · [构建指南](BUILD.md)

**macOS 15+** · [Apple 芯片版](https://github.com/9nmlip-ryu/CineSync/releases/download/v1.0.0/CineSync-v1.0.0-macOS-arm64.dmg) · [Intel 版](https://github.com/9nmlip-ryu/CineSync/releases/download/v1.0.0/CineSync-v1.0.0-macOS-x86_64.dmg) · [安装与平台差异](desktop/mac/README.md)

Mac 版使用临时签名，尚未通过 Apple 公证。下载后核对校验值，将应用拖入「应用程序」。

![同步观影房间、座位与播放控制](docs/room.png)

## 第一次一起看

1. 安装对应系统的客户端。Windows 10 或 11 用户也可以完整解压便携包后打开 `CineSync.exe`。Windows 包暂未签署 Authenticode，请用发行页的 SHA-256 清单核对文件。首次启动为精简侧栏，点顶部布局按钮展开。
2. 打开「同步观影」创建房间，私下发送邀请。可信局域网或 Tailscale 可以直连，也可以使用网页房间服务。已在同一 Mumble 频道的朋友可选「Mumble 频道」创建或加入，支持仅连接同步。
3. 各自选择本地文件，或绑定浏览器视频。Windows 通过 PotPlayer 播放，Mac 使用内置播放器。同步播放、暂停和跳转。片头长度不同可以做音频对齐或手动微调。房间不会把本地视频传给其他人。
4. 想一起聊天时连接 Mumble，首次连接请核对服务器证书指纹。可按键说话、单独调整成员音量，或在影厅里选座，开启空间音效。

## 影视库

- **本地资源**按作品、季和集归组，双击集号播放。也能把网页收藏为观看入口，下次从同一部作品回到保存的网址。
- **搜索资源**先选作品，再按字幕组、集数、版本或画质挑选。在「设置 → 功能模块 → 影视库 → 管理网站」中管理来源。
- **下载管理**支持种子和磁力链接。自动整理可指定目标目录，默认保留下载源。请只获取和分享已获授权的资源。

![按作品归类的本地影视库](docs/library.png)

## 浏览器扩展

只看本地文件可以跳过此步骤。使用 Chrome 或 Edge 时，先打开 CineSync 的「设置 → 网络与扩展 → 浏览器扩展」，打开扩展目录。在浏览器扩展管理页开启开发者模式，选择「加载已解压的扩展程序」，选取该目录，然后刷新视频页。

已从旧安装包加载扩展的用户需要停用旧副本，重新加载上述固定目录一次。之后客户端启动时会将内置扩展更新到这个位置，浏览器扩展空闲时自行重载。播放中的页面可能需要刷新。浏览器权限变更或管理策略仍可能需要手动确认。

## 设置和数据

点击齿轮图标打开设置。主题默认使用蓝色，也可以自定义。语音、同步、影视库和下载等模块可分别管理。系统自检可帮助定位连接和组件问题。

设置、观看进度和媒体索引保存在本机。语音不录音。系统声音回环默认关闭，开启后可能处理其他应用的播放声音。缺少海报时默认按片名向在线服务检索，可在「功能模块 → 海报设置」关闭。搜索和下载会访问对应第三方服务。邀请链接含入房密钥，请勿公开。

客户端采用 C++20、Qt 6 和 QML，下载进程使用 libtorrent。第三方组件及授权说明见[构建指南](BUILD.md)。
