import QtQuick
import QtQuick.Layouts
import "qrc:/ui"

ColumnLayout {
    id:settings
    property var service:desk.workspace
    spacing:12
    property int revision:0
    Connections {target:settings.service;function onUpdated(){settings.revision++}}
    // Supply only static text. A hidden settings page still participates
    // in search, so use each row's capability rather than effective visibility.
    readonly property var searchEntries:{
        const result=[]
        for(let group of settings.children){
            if(!group.rows)continue
            for(let line of group.rows){
                if(!line.label||!line.available)continue
                result.push({title:line.caption||line.label,group:group.title,
                    keywords:line.label+" "+group.title+" "+(line.caption||"")})
            }
        }
        return result
    }
    function revealSetting(title){
        for(let group of settings.children){
            if(!group.rows)continue
            for(let line of group.rows)
                if(line.label&&line.available&&(line.caption||line.label)===title)return line
        }
        return null
    }
    component Group:Card {
        property string title
        readonly property var rows:fields.children
        default property alias fields:fields.data
        Layout.fillWidth:true;implicitHeight:fields.implicitHeight+30
        ColumnLayout {
            id:fields;x:17;y:14;width:parent.width-34;spacing:10
            Txt {text:parent.parent.title;font.pixelSize:15}
        }
    }
    component Line:RowLayout {
        property string label
        property bool available:true
        visible:available
        Layout.fillWidth:true;spacing:10;Layout.minimumHeight:32
        Txt {text:parent.label;Layout.fillWidth:true;wrapMode:Text.Wrap;elide:Text.ElideNone}
    }
    component Flag:Line {
        id:flag
        property bool inverted:false
        property string key
        SwitchBar {
            checked:{settings.revision;return flag.inverted!==settings.service.setting(flag.key)}
            Accessible.name:flag.label
            onClicked:settings.service.preference(flag.key,flag.inverted!==checked)
        }
    }
    component Link:Line {
        id:link
        property string caption
        signal run()
        Btn {kind:"normal";text:link.caption;onClicked:link.run()}
    }
            Group {
                title:"后台任务"
                Line {
                    label:"后台下载与做种"
                    SwitchBar {checked:settings.service.backgroundTransfers;onClicked:settings.service.preference("policy/backgroundTransfers",checked)}
                }
                Line {
                    label:"启动时扫描目录"
                    SwitchBar {enabled:settings.service.runMode!=="demand";checked:enabled&&settings.service.scanOnStartup;onClicked:settings.service.preference("policy/scanOnStartup",checked)}
                }
                Txt {Layout.fillWidth:true;wrapMode:Text.Wrap;color:Theme.dim;font.pixelSize:12
                    text:"关闭后台下载后，离开影视库将保存进度并暂停，返回时继续。手动暂停的任务不会自动恢复。按需模式下，首次打开影视库才会扫描和恢复队列。"}
            }
            Group {
                title:"媒体目录与整理"
                Link {label:"仅显示其他目录的影片，保留原位置";caption:"添加媒体目录";onRun:settings.service.action("add",0)}
                Flag {label:"整理与迁移（重启生效）";key:"disabled/organize";inverted:true}
                Link {available:settings.service.installed("organize");label:"选择外部目录，预览文件去向并确认迁移";caption:"扫描与迁移";onRun:settings.service.action("migrate",0)}
                Link {available:settings.service.installed("organize");label:"自动整理、分类与目录模板";caption:"整理设置";onRun:settings.service.action("organize",0)}
                Link {available:settings.service.installed("organize");label:"查看文件去向、失败原因或撤销上次移动";caption:"整理记录";onRun:settings.service.action("filingHistory",0)}
            }
            Group {
                title:"搜索与下载"
                Flag {label:"资源搜索与下载（重启生效）";key:"disabled/search";inverted:true}
                Link {available:settings.service.installed("search");label:"搜索来源 · 管理内置和自定义网站";caption:"管理网站";onRun:settings.service.editSearchSites()}
                Link {available:settings.service.enabled;label:"目录、队列、连接、磁盘与联机限速";caption:"下载设置";onRun:settings.service.action("limits",0)}
                Link {label:"核对已删除视频的下载缓存与空目录";caption:"扫描残留缓存";onRun:settings.service.action("bt-cache",0)}
            }
            Group {
                title:"播放、字幕与海报"
                Flag {label:"记住本机播放进度";key:"skipHistory";inverted:true}
                Link {label:"字幕来源与语言偏好";caption:"管理字幕";onRun:settings.service.captions.settings()}
                Flag {label:"在线海报（重启生效）";key:"disabled/art";inverted:true}
                Link {available:settings.service.installed("art");label:"在线海报来源";caption:"海报设置";onRun:settings.service.action("artSettings",0)}
            }
}
