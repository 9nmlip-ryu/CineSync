# Windows 模组接口 v1

新面板开发请先阅读[模组开发说明与规则](addon-development.md)。本文描述 ABI 1 的加载方式与适配器契约。影视库对应的单工作区接口见 [ABI 2 文档](../sdk/README.md)。

「设置 → 模组管理」使用同一份列表。语音聊天与同步观影始终随客户端安装，只提供启用和停用。旧版本中已卸载的两项功能会恢复为已安装、已停用。影视库统一包含本地资源、搜索和下载，支持独立更新、卸载和重装。首次合并会重置以前单独停用搜索和下载的状态，保留影视库本身的启用状态。之后仍可在「设置 → 影视库」关闭资源搜索与下载。

Windows 用户还可选择以下任一方式添加模组。

- 点击「加载本地模组」，选中发布者提供的 .csaddon 文件。查看名称和版本序号后确认加载。再次加载同一模组的新版包可更新该模组。
- 点击「订阅模组」，填入 HTTPS .json 清单地址。地址不能携带凭据、查询参数或片段。客户端用同路径同名的 .csaddon 下载完整包。确认订阅后可暂缓下载，稍后从列表安装。每个模组独立保存一个订阅，可同时订阅多个模组。
- 已订阅的模组启动时仅检查新版，点「检查更新」依次检查所有订阅。确认下载及安装后，重启客户端加载新版。客户端自身通过「关于与更新」升级。

### Windows 预装影视库

已发布的 v1.2.2 只登记了预装包。该版本用户可在「设置 → 模组管理 → 订阅模组」中手动填入一次 [影视库订阅清单地址](https://raw.githubusercontent.com/9nmlip-ryu/CineSync/modules/win-x64/native/library.json)。之后直接检查更新即可。

v1.2.3 默认在启动约 10 秒后检查订阅，此后每 6 小时检查一次。只有预装且使用宿主核准地址的原生工作区会自动下载。设置中的「后台下载预装模组的官方更新」可以关闭自动下载。自定义地址保持手动确认。

签名清单可包含纯文本 notes 和布尔字段 providerPart。除 provider.dll 之外的每个文件与本地已签名版本一致时，可使用同一 HTTPS 目录下同名 .provider 传输新版 DLL，再用本地文件重建完整包并验证。差异文件不可用或哈希不符时改取 .csaddon。已暂存的更新在宿主正常退出、工作区保存成功后切换。回滚后不再后台应用同一个版本。

包含预装订阅修复的宿主在启动时为已安装且缺少订阅的预装影视库补上官方地址。手动订阅的地址优先。点击影视库旁的「已订阅」可取消订阅并保留安装状态，重启后不会重新订阅。点击「恢复订阅」会恢复官方地址并立即检查更新。停用的影视库仍可检查更新，更新不会启用它。卸载后停止检查，重装时沿用原来的订阅选择。

首次加载需要用户确认。签名确认来源，原生模组具有当前用户的程序权限。模组使用独立 id、版本序号和 external/<id> 数据目录。不同模组可同时启用，各有独立的侧栏入口、标签页和面板。停用只关闭对应面板，卸载保留个人数据，卸载后可在「更多」移除加载记录。原生组件升级在重启后生效，若新版加载失败则尝试恢复该模组上次运行的签名包。

## 包格式

* .csaddon 文件依次包含 ASCII 的 CSA1、四字节大端无符号签名信封长度、信封，以及清单顺序排列的未压缩文件。信封最多 64 KiB，文件总计最多 1 GiB。
* 信封是 JSON 对象，body 为 UTF-8 清单字节的 Base64，sig 为该字节序列的 Ed25519 签名 Base64。HTTPS 订阅的同名 .json 文件就是这份信封。下载时校验两个信封完全一致，不跟随重定向。
* body 包含 format 为 cine-addon/1，platform 为 win-x64，qt 为与当前 Qt 一致的完整版本，abi 为 qt-mingw64-v1。id 使用小写字母开头和小写字母、数字、下划线、连字符，总长不超过 48。label 为界面名称，serial 为递增正整数。files 中每项包含 name、bytes 和小写十六进制 sha256。第一项固定为 provider.dll，其他文件放在 addon/ 内。
* 应用按签名信封的摘要隔离目录，安装时验证所有文件，每次加载前锁定并核验适配器。模组须在使用任何外部程序或可执行资源前自行复核其签名和摘要。系统目录和个人数据不得放入模组包。

## 原生适配器

面板可在签名 body 中声明 `"startup":"demand"`，使宿主延迟加载至首次打开。可选的 `runMode`、`setRunMode(QString)` 和 `setForeground(bool)` 协议、侧栏与标签行为详见[开发规则第 4 节](addon-development.md)。已停用的旧面板仍可能需要加载适配器以读取安装状态。设置页、快捷键和后台任务必须以实际启用状态为准。

使用与宿主相同的 Qt 和 MinGW x64 工具链。下列符号需要通过 C 链接导出。

```cpp
QObject *cineCreateV1(const QString *profile, const QString *packageRoot,
                      QQmlApplicationEngine *engine, bool test);
void cineAttachV1(QObject *provider, QWindow *main, QSystemTrayIcon *tray);
int cineCheckV1(QObject *provider, QApplication *app);
```

工厂需要复制路径参数。返回对象由宿主管理，销毁时停止后台任务并清理本次会话。测试模式使用隔离目录与模拟服务。宿主传入共享托盘，每个模组在 cineAttachV1 调用期间查找 objectName 为 addonContainer 的独立容器并保存指针，返回后宿主将其改名为 addonContainer-<id>。模组须使用互不冲突的资源前缀和托盘动作，通过 openRequested 请求打开本模组，避免硬编码页码。sidebar 指向模组注册的资源 URL，其组件接收 panel 和 selected 属性，通过 requested 信号打开标签。

对象向 QML 暴露带变更通知的 label、version、installed、panel、sidebar、deploying、runtimePresent、runtimeStatus、failed、status、notice、updateReady 和 canRollback 属性，提供 openRequested 信号以及 palette、setEnabled、setInstalled、deployRuntime、checkOnline、applyRelease、openRelease、configureUpdates、rollback 方法。运行时不需要单独部署的模组将 runtimePresent 设为 true。宿主负责包的验签、订阅和加载，模组负责面板内业务及状态持久化。

已启用的面板可选实现无参数的 `panel.openSettings()`。宿主会在「模组管理」的对应行显示「设置」按钮，点击时打开该模组并调用此方法。旧面板可通过 `panel.names` 中的「设置」标签和 `panel.navigate(index)` 跳转。停用、卸载或没有设置页时隐藏此按钮，安装与订阅操作仍在模组管理中。

普通脚本、未签名 DLL 和不同 ABI 的模组无法直接加载。Windows 的 module-coexistence 测试会现场生成临时密钥和两个签名包，通过内存模拟服务验证订阅、面板切换、停用、重装、订阅身份校验、更新失败回退和重试。测试密钥和测试提供程序不进入安装器。

## 首页卡片

Windows v1.4.1 起，每个已加载的 ABI 1 面板或 ABI 2 工作区可提供一张首页卡片。将下列成员放入工厂返回的 QObject 类中，保留原来的 `Q_OBJECT` 和其他接口。使用模组自己的资源前缀，将示例中的 `example` 换成实际 ID。

```cpp
Q_PROPERTY(QUrl homeCard READ homeCard CONSTANT)
public:
    QUrl homeCard() const {
        return QUrl(QStringLiteral("qrc:/addons/example/HomeCard.qml"));
    }
```

如果模组的 Qt 目标名为 `provider`，在创建目标后将卡片编入 DLL。

```cmake
qt_add_resources(provider example_home
    PREFIX "/addons/example" BASE "ui" FILES ui/HomeCard.qml)
```

资源路径须位于 `qrc:/addons/<模组 ID>/` 下，文件名以 `.qml` 结尾。宿主决定尺寸并提供外框、排序和缩放控件。下面的示例可保存为 `ui/HomeCard.qml`。

```qml
import QtQuick
import "qrc:/ui" as B

Item {
    id: card
    required property var provider
    required property bool simple
    required property bool awake
    signal open()

    Column {
        anchors.centerIn: parent
        spacing: 12
        B.Txt {
            text: card.provider.label
            color: B.Theme.ink
            width: Math.max(0, card.width - 40)
            elide: Text.ElideRight
            horizontalAlignment: Text.AlignHCenter
        }
        B.Btn {
            anchors.horizontalCenter: parent.horizontalCenter
            text: "打开"
            onClicked: card.open()
        }
    }
}
```

- `provider` 是本模组适配器或工作区对象。通过其公开接口读取状态、调用操作。发出 `open()` 可请求宿主打开本模组，无需知道页码。
- `simple` 跟随首页全局简约模式。仅在 `awake && !simple` 时运行装饰动画与相关计时器。卡片移出视口、最小化或隐藏时停止绘制，业务任务由模组管理。卡片可能销毁并重建，持久状态保存在模组中。
- 用「首页偏好」移除或加回卡片，不改变左侧导航和模组启用状态。宿主不会为了展示卡片唤醒按需加载的模组。休眠、未声明卡片或组件加载失败时保留可打开模组的入口。旧版网络代理继续使用宿主兼容卡片。
- 旧宿主忽略 `homeCard`，保留原有入口。新宿主只需加载更新后的签名包即可使用包内新卡片。沿用原 ABI、包格式和验签流程，原生模组升级仍需重启。
