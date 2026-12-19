# 网络代理 1.0.6 界面审查

这份快照对应 [CineSync v1.2.6-beta.1](https://github.com/9nmlip-ryu/CineSync/tree/v1.2.6-beta.1)。与该标签相比，本分支只在 `review/proxy/` 增加界面文件、模拟截图和本说明。桌面端的构建和安装流程不引用这个目录。

![模拟连接后的概览，左侧为导航，右侧为场景和流量](screens/overview.png)

[查看模组管理页](screens/modules.png) · [查看切到影视库并折叠任务区后的状态灯](screens/collapsed.png)

截图使用隔离环境和模拟数据。节点名称、延迟与流量仅供核对显示效果。模组管理页展示了独立加载后的状态。公开桌面安装包不含网络代理。

## 建议先看的交互

1. 在 [Overview.part](Overview.part#L100) 找到 `objectName:"power"`，沿 `power()`、[sessionAction()](Runtime.part#L102) 和 [send()](Panel.qml.in#L102) 检查启动、等待、取消及失败后的文案、焦点与禁用状态。检查延迟与流量定时刷新会不会导致按钮重建或闪烁。
2. 对照 [侧栏菜单](Sidebar.qml)、[闲置占位页](IdlePanel.qml) 和宿主的 [模组任务区](../../desktop/ui/AddonRail.qml)、[主导航](../../desktop/ui/NavRail.qml)。检查闲置、运行、切页和恢复时的图标颜色、状态灯与延迟显示。
3. 对照 [桌面主题](../../desktop/ui/Theme.qml) 检查浅色、深色及自定义强调色的文字对比度。关注窄窗口、高缩放、长节点名、键盘焦点与弹窗遮挡。请标出具体文件、行号和触发条件，区分代码可确认的问题与需要实机复现的现象。

## 面板文件

| 范围 | 文件 |
| --- | --- |
| 主题、导航、公共控件、消息提示与交互入口 | [Panel.qml.in](Panel.qml.in) |
| 概览、常用场景、图表、连接状态及确认框 | [Overview.part](Overview.part) · [Runtime.part](Runtime.part) |
| 节点、模式、场景列表与表单、规则编辑 | [Tables.part](Tables.part) · [Editors.part](Editors.part) · [RuleList.part](RuleList.part) |
| 设置、连接详情、共享界面、下载列表与确认 | [Preferences.part](Preferences.part) · [Extras.part](Extras.part) · [Sharing.part](Sharing.part) · [Downloads.part](Downloads.part) |
| 文案选择、补充译文、图标及背景图 | [Language.part](Language.part) · [labels.json](labels.json) · [proxy.svg](proxy.svg) · [lake.svg](lake.svg) |

`.part` 是 QML 源码片段，和主模板共用同一个 `root`。例如 `/*Overview*/` 对应 `Overview.part`，按模板内的占位符顺序阅读即可。构建时 `/*LOGO*/` 与 `/*ART*/` 分别填入图标和背景图，`/*STRINGS*/` 填入合并后的翻译表。本目录只列出模组自身的补充译文。

面板通过 `bridge.snapshot` 读取状态，以 `send()` 等函数提交界面操作。模板保留了原始事件绑定和无连接时的示例状态。此快照用于静态审查，无法单独安装或建立代理连接。后端、驱动、第三方运行时、个人配置和签名材料均未随附。
