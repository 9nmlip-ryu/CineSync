# CineSync 原生模组接口 2

开发新模组请先阅读[模组开发说明与规则](../docs/addon-development.md)。v1.2.2 的 ABI 2 仅供已登记的 `library` 工作区使用。多个独立面板可通过 [ABI 1](../docs/desktop-addons.md) 并行加载。

适用 Windows x64、Qt 6.8.3、MinGW 13.1。接口使用同版本 Qt 的对象、值类型和元对象系统。宿主与模组共用 Qt 运行库。下载引擎单独运行，工具链可不同。

## 可选首页卡片

Windows v1.4.1 支持工作区对象提供 `Q_PROPERTY(QUrl homeCard READ homeCard CONSTANT)`。影视库将卡片 QML 与资源编入自己的 `provider.dll`，随 `library.csaddon` 独立更新。卡片通过 `provider` 使用工作区对象，即使影视库主页面尚未创建也应能显示。将卡片从首页移除只改变可见性，工作区继续运行。此属性独立于 `page` 和 `settingsPage`，旧包无需补齐。参见[首页卡片示例及生命周期](../docs/desktop-addons.md#首页卡片)。

## 前台列表与后台刷新

[`StableRows.qml`](StableRows.qml) 可作为构建资源随模组打包。传入 `entries` 和唯一的 `keyField`（默认 `id`），委托通过 `required property string rowKey` 和 `模型.byKey[rowKey]` 读取最新数据。键转为字符串后必须唯一且稳定。列表有移除动画或延迟销毁时，委托应处理记录已移除的情况。下拉框可开启 `labels`，用 `label` 和 `rowKey` 作为显示及取值角色。

后台轮询与用户操作应分别维护状态。对单次只能处理一个请求的服务，确保轮询期间点击的操作只处理一次。延迟执行前重新核对选中对象及窗口状态，编辑已取消或目标改变时放弃操作。验收时在列表中段收到增量数据、展开菜单后刷新状态、轮询时点击按钮，检查滚动位置、菜单目标和执行次数。

## 包和身份

`CSA1` 开头，后接四字节大端无符号清单长度、原始清单及按清单顺序拼接的未压缩文件。清单不超过 64 KiB，最多 128 个文件，总大小不超过 1 GiB。清单 JSON 只有 `body` 和 `sig`，都是 Base64。签名为对原始 body 字节的 Ed25519 签名。订阅地址要求 HTTPS 的 `*.json`，同目录放同名 `*.csaddon`。包头清单必须与订阅内容逐字节一致。

body 必须带 `format=cine-addon/1`、`platform=win-x64`、`qt=6.8.3`、`abi=qt-mingw64-v2`、`api=2`、`slot=workspace`、id、label、version、正整数 serial 和 files。首文件是 provider.dll，其他文件位于 addon/。每个文件都有 name、bytes、sha256。除显式切换已安装的上一签名版本外，不接受降级，不接受相同序号的不同包。宿主在 desktop/addon_keys.h 按 id 固定工作区公钥。ABI 1 的面板模组保留单独的原有验证路径。当前同时支持一个工作区和多个 ABI 1 面板。

## 生命周期

v1.2.2 开发版支持可选的运行模式和视图恢复协议。服务绑定与界面创建分开。未加载页面时也要正确处理事件。工作区提供 `runMode`、`setRunMode(QString)`、`setForeground(bool)`，可恢复的根页面提供 `saveView()`、`restoreView(state)` 和 `canReleaseView`，具体约定见[开发规则第 4 节](../docs/addon-development.md)。兼容不提供这些扩展的已签名工作区。

1. 宿主取得用户目录的 desktop.lock，在加载主窗口前检查预装包及已选版本。每次启动逐文件核验，使用只读文件句柄锁定已核验的内容，拒绝额外文件和重解析点。宿主只从应用目录和系统目录解析 provider 的 DLL 依赖。下载器的独立运行库由子进程从自身目录加载。
2. 按 [native_provider.h](native_provider.h) 导出 C 入口 `cineCreateV2`。data 是用户专属的可写目录，package 指向本次挂载的只读目录。参数中的字符串指针仅限调用期间使用。模组先准备数据，成功时返回由宿主负责销毁的 QObject，失败时返回空指针。禁止跨边界抛出异常。
3. 返回对象提供只读属性 `label`、`version`、`diagnostics`、`page` 和 `settingsPage`。后两者是模组资源中的 qrc URL。宿主预检两个组件，绑定 desk.workspace，调用 `activate(bool offline)`。窗口创建后可选调用 `cineAttachV1` 传递窗口和托盘，用于通知、窗口操作及由窗口管理的快捷键。测试模式不用个人配置，不连接真实服务。
4. QML 页面通过 desk.workspace 调用自身对象。共享控件导入 `"qrc:/ui"`。主题由 Theme 单例提供。现有导航约定使用 switchPage(1) 打开内容页、switchPage(2) 打开任务页，resetListWidth() 恢复布局。宿主接收 toast(QString,bool)、showRoom()、openDownloads() 信号。
5. 更新先验证新包并解压至临时目录。更新、停用、卸载和回滚调用 `bool quiesce()`，模组必须停止接受新任务、保存状态并等待子进程退出。返回 false 会阻止切换。成功后重启客户端生效。运行期间保留 DLL，避免 Qt 缓存指向已卸载代码。按清单摘要切换目录，卸载在重启后仅清除已验证的程序树。数据保留。
6. 启动失败或校验失败时尝试上一签名版本。没有可用版本则隔离并在模组管理中提示。启动标记在进入事件循环后清除。原生代码在宿主进程内运行，进程级崩溃可能中断当次会话，签名和回退无法替代进程隔离。

## 服务

在 GUI 线程通过 `QMetaObject::invokeMethod` 调用 services 上的 `QVariant invokeService(QString op,QVariantMap args)`。未知操作返回空值。工作线程先排队回主线程。模组不链接 Desktop、Room 或 Voice。

| 操作 | 参数和返回 |
| --- | --- |
| state | 返回 online、leading、busy、voice、sync、path、window、opening |
| player.state / room.state | 当前播放器时间线、房间状态 |
| room.show | 显示同步观影，由用户决定建房或加入 |
| media.catalogue | rows 和 automatic 提供片源匹配数据。每行以及 media.play 的 record 可提供 matchIds（已验证的来源编号列表）和 matchNames（按优先级排列、已规范化的别名列表）。宿主只比较编号和名称，发送时只传受限编号与名称摘要，不传路径或别名原文。编号和片名只能用于候选排序。 |
| media.generation / media.play | 先取房间代次，播放时提交 generation、record、announce、automatic，避免过期请求 |
| media.subtitle | 提交 path、window、file，宿主校验目标后只对本机播放器生效 |
| player.configure / history.policy | 打开播放器设置，或通过 skip 控制公共播放记录 |
| ui.theme / ui.notify | 获取主题色，或提交 text 和 ok 发出通知 |
| browser.status | 浏览器扩展部署状态。收藏协议和追集由工作区自行提供 |
| event | 通过宿主 serviceEvent 信号发布带 addon. 前缀的 topic 和数据 |

工作区提供 `eventFromHost(QString,QVariantMap)`，接收 media.open、media.manual、media.opening、media.opened、media.position、media.closed、media.failed、session.changed、history.clear、link.receive。房间分享时可提供 `QByteArray sanitizeShare(QString)`。模组只使用宿主传入的目录。配置导入是唯一需要访问旧数据布局的步骤。
