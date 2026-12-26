import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import "qrc:/ui"

ColumnLayout {
    id:settings
    property var service:desk.workspace
    spacing:12
    property int revision:0
    // The page of the second level that is open. A host that shows its name and the way back
    // in its own head says so with `headed`.
    property string deeper:""
    property bool headed:false
    onVisibleChanged:if(!visible)deeper=""
    Connections {target:settings.service;function onUpdated(){settings.revision++}}
    // Supply only static text. A hidden settings page still participates
    // in search, so use each row's capability rather than effective visibility.
    readonly property var searchEntries:{
        const result=[]
        for(let group of settings.children){
            if(!group.rows)continue
            for(let line of group.rows){
                if(!line.label||!line.available)continue
                result.push({title:line.caption||line.label,group:group.place||"常用",
                    keywords:line.label+" "+group.place+" "+(line.caption||"")})
            }
        }
        return result
    }
    function revealSetting(title){
        for(let group of settings.children){
            if(!group.rows)continue
            for(let line of group.rows)
                if(line.label&&line.available&&(line.caption||line.label)===title){settings.deeper=group.place;return line}
        }
        return null
    }
    component Group:Card {
        property string place            // the page of the second level it is on
        visible:settings.deeper===place
        readonly property var rows:fields.children
        default property alias fields:fields.data
        Layout.fillWidth:true;implicitHeight:fields.implicitHeight+30
        ColumnLayout {
            id:fields;x:17;y:14;width:parent.width-34;spacing:10
        }
    }
    component Door:AbstractButton {
        id:door
        property string title
        property string state
        objectName:"libraryDoor-"+title
        Layout.fillWidth:true;implicitHeight:36;hoverEnabled:true
        Accessible.role:Accessible.Button;Accessible.name:title+(state?"，"+state:"")
        onClicked:settings.deeper=title
        HoverHandler {cursorShape:Qt.PointingHandCursor}
        background:Rectangle {
            x:-9;width:parent.width+18;radius:Theme.cornerControl;color:door.hovered||door.down?Theme.hover:"transparent"
            border.color:door.visualFocus?Theme.accent:"transparent"
        }
        contentItem:RowLayout {
            spacing:8
            Txt {text:door.title}
            Txt {Layout.fillWidth:true;text:door.state;color:Theme.dim;font.pixelSize:Theme.textSmall;horizontalAlignment:Text.AlignRight}
            Icon {name:"right";size:15;tint:Theme.dim}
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
    // ---- the first level: what is changed often, then the ways to the rest
    Btn {visible:!!settings.deeper&&!settings.headed;symbol:"left";size:17;text:settings.deeper;onClicked:settings.deeper=""}
    Group {
        Flag {label:"整理与迁移（重启生效）";key:"disabled/organize";inverted:true}
        Flag {label:"资源搜索与下载（重启生效）";key:"disabled/search";inverted:true}
        Flag {label:"在线海报（重启生效）";key:"disabled/art";inverted:true}
        Flag {label:"记住本机播放进度";key:"skipHistory";inverted:true}
        Line {
            label:"后台下载与做种"
            SwitchBar {checked:settings.service.backgroundTransfers;Accessible.name:parent.label;onClicked:settings.service.preference("policy/backgroundTransfers",checked)}
        }
        Line {
            label:"启动时扫描目录"
            SwitchBar {enabled:settings.service.runMode!=="demand";checked:enabled&&settings.service.scanOnStartup;Accessible.name:parent.label;onClicked:settings.service.preference("policy/scanOnStartup",checked)}
        }
        Txt {Layout.fillWidth:true;wrapMode:Text.Wrap;color:Theme.dim;font.pixelSize:12
            text:"关闭后台下载后，离开影视库会保存进度并暂停，回来时继续。"}
    }
    Group {
        Door {title:"目录与整理";state:{settings.revision;const n=settings.service.directoryCount;return n?n+" 个目录":"还没有目录"}}
        Door {title:"搜索与下载"}
        Door {title:"字幕与海报"}
    }
    // ---- the second level
    Group {
        place:"目录与整理"
        Link {label:"只显示别处的影片，不移动文件";caption:"添加媒体目录";onRun:settings.service.action("add",0)}
        Link {available:settings.service.installed("organize");label:"把别处的影片搬进来，先预览去向";caption:"扫描与迁移";onRun:settings.service.action("migrate",0)}
        Link {available:settings.service.installed("organize");label:"自动整理、分类和目录模板";caption:"整理设置";onRun:settings.service.action("organize",0)}
        Link {available:settings.service.installed("organize");label:"文件去了哪里，撤销上次移动";caption:"整理记录";onRun:settings.service.action("filingHistory",0)}
    }
    Group {
        place:"搜索与下载"
        Link {available:settings.service.installed("search");label:"搜索来源，内置的和自己加的网站";caption:"管理网站";onRun:settings.service.editSearchSites()}
        Link {available:settings.service.enabled;label:"目录、队列、连接和限速";caption:"下载设置";onRun:settings.service.action("limits",0)}
        Link {label:"已删除视频留下的缓存和空目录";caption:"扫描残留缓存";onRun:settings.service.action("bt-cache",0)}
    }
    Group {
        place:"字幕与海报"
        Link {label:"字幕来源与语言";caption:"管理字幕";onRun:settings.service.captions.settings()}
        Link {available:settings.service.installed("art");label:"在线海报来源";caption:"海报设置";onRun:settings.service.action("artSettings",0)}
    }
}
