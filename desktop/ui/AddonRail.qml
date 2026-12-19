import QtQuick
import QtQuick.Controls.Basic

Item {
    id:rail
    required property var shell
    required property real maxHeight
    readonly property bool resizing:divider.pressed
    readonly property var pages:shell.entryPages
    readonly property int rowSize:43
    readonly property int bodyHeight:Math.min(maxHeight-32,
        Math.max(rowSize,shell.entryHeight||Math.min(pages.length*rowSize,Math.floor(parent.height*.36))))
    visible:pages.length>0
    height:!visible?0:shell.entryFold?(live.length?40:30):bodyHeight+32
    // Only a change of membership or order rebuilds the delegates. Speed and
    // latency are bindings on the existing items, never a reason to load a DLL.
    readonly property var live:shell.entryFold?rows.children.filter(r=>r.lit&&r.position>=0)
        .sort((a,b)=>a.position-b.position):[]
    readonly property int capacity:Math.max(1,Math.floor((width-74)/36))
    readonly property int shown:live.length<=capacity?live.length:Math.max(0,capacity-1)
    readonly property int extra:live.length-shown
    readonly property int barHeight:shell.entryFold?height:28
    onExtraChanged:if(!extra)overflow.close()
    function launch(row){
        overflow.close()
        if(row&&row.position>=0)shell.openPage(row.page)
    }
    function quick(row){
        overflow.close()
        if(!row||row.position<0)return
        if(typeof row.service?.popupMenu==="function")row.service.popupMenu()
        else if(typeof row.plugin?.panel?.trayMenu==="function")row.plugin.panel.trayMenu()
        else {actions.row=row;actions.open()}
    }
    component Lamp:Rectangle {
        required property var entryRow
        visible:!!entryRow?.lit
        width:8;height:8;radius:4
        color:entryRow?.stage==="error"?Theme.red:entryRow?.stage==="busy"?(Theme.day?"#2271d2":"#67b1ff"):Theme.green
        Behavior on color {ColorAnimation {duration:Theme.fast}}
    }
    component ShortcutButton:Btn {
        id:shortcut
        required property var modelData
        property bool full:false
        readonly property var row:modelData
        readonly property string title:row?.title||""
        readonly property string logo:row?.logo||""
        objectName:(full?"overflow-":"mini-")+(row?.key||"")
        width:32;height:full?39:32
        checked:rail.shell.mode===row?.page
        tip:row?.hint||title
        Accessible.name:tip
        onClicked:rail.launch(row)
        TapHandler {acceptedButtons:Qt.RightButton;onTapped:rail.quick(shortcut.row)}
        Item {
            x:shortcut.full?9:6;anchors.verticalCenter:parent.verticalCenter;width:20;height:20
            Image {
                id:mark;anchors.fill:parent;source:shortcut.logo
                fillMode:Image.PreserveAspectFit;mipmap:true
            }
            Icon {
                visible:mark.status!==Image.Ready&&!!name
                anchors.centerIn:parent;size:20;name:shortcut.row?.glyph||"";tint:shortcut.ink
            }
            Txt {
                anchors.centerIn:parent;visible:mark.status!==Image.Ready&&!shortcut.row?.glyph
                text:shortcut.title.slice(0,1).toUpperCase();font.pixelSize:Theme.textSubtitle;font.bold:true;color:shortcut.ink
            }
            Rectangle {
                x:13;y:13;width:11;height:11;radius:6;color:Theme.card
                Lamp {entryRow:shortcut.row;anchors.centerIn:parent}
            }
        }
        Txt {visible:shortcut.full;x:40;y:2;width:parent.width-46;text:shortcut.title;font.pixelSize:Theme.textSmall;color:shortcut.ink}
        Txt {visible:shortcut.full;x:40;y:20;width:parent.width-46;text:shortcut.row?.detail||"";font.pixelSize:Theme.textCaption;color:Theme.dim}
        Rectangle {
            visible:shortcut.checked&&!shortcut.full;anchors.bottom:parent.bottom;anchors.horizontalCenter:parent.horizontalCenter
            width:13;height:2;radius:1;color:Theme.accent
        }
    }
    Row {
        id:strip;objectName:"activeModules";height:rail.barHeight;spacing:4
        visible:rail.shell.entryFold
        Repeater {
            model:rail.live.slice(0,rail.shown)
            ShortcutButton {anchors.verticalCenter:parent.verticalCenter}
        }
        Btn {
            id:more;objectName:"moreModules";anchors.verticalCenter:parent.verticalCenter
            visible:rail.extra>0;width:32;height:32;pixels:Theme.textCaption
            text:"+"+rail.extra;tip:"其他运行中的模组";checked:overflow.opened
            onClicked:overflow.opened?overflow.close():overflow.open()
        }
        Txt {
            visible:!rail.live.length;anchors.verticalCenter:parent.verticalCenter
            width:44;horizontalAlignment:Text.AlignHCenter;color:Theme.dim;font.pixelSize:Theme.textSmall;text:"模组"
        }
    }
    Popup {
        id:overflow;objectName:"moduleOverflow";padding:5;margins:6
        x:Math.max(0,strip.width-width);y:-height-3
        width:Math.min(250,rail.width);height:Math.min(292,rail.extra*39+10)
        background:Rectangle {radius:Theme.cornerControl;color:Theme.card;border.color:Theme.edge}
        contentItem:ListView {
            clip:true;boundsBehavior:Flickable.StopAtBounds
            model:overflow.visible?rail.live.slice(rail.shown):[]
            ScrollBar.vertical:Scroll {interactive:true}
            delegate:ShortcutButton {full:true;width:ListView.view.width-9}
        }
    }
    Popup {
        id:actions;property var row:null;padding:5;margins:6;y:-height-3;width:Math.min(195,rail.width)
        background:Rectangle {radius:Theme.cornerControl;color:Theme.card;border.color:Theme.edge}
        contentItem:Column {
            Btn {width:parent.width;alignLeft:true;text:"打开 "+(actions.row?.title||"");onClicked:{actions.close();rail.launch(actions.row)}}
            Btn {width:parent.width;alignLeft:true;text:"模组管理";onClicked:{actions.close();rail.shell.preferences(11)}}
        }
    }
    property int targetIndex:-1
    Split {
        id:divider;objectName:"moduleDivider"
        x:rail.shell.entryFold?strip.width+4:0
        width:Math.max(0,parent.width-x);height:rail.barHeight
        onMoved:delta=>{
            if(rail.shell.entryFold&&delta<0)rail.shell.entryFold=false
            rail.shell.entryHeight=Math.round(Math.max(rail.rowSize,Math.min(rail.maxHeight-32,rail.bodyHeight-delta)))
        }
        onFinished:{
            desk.navigation("entryHeight",String(rail.shell.entryHeight))
            desk.navigation("entryFold",rail.shell.entryFold?"1":"0")
        }
        onReset:{rail.shell.entryHeight=0;desk.navigation("entryHeight","")}
        // One handle, like the channel column's edge: drag to resize, click to fold or unfold.
        onTapped:{
            rail.shell.entryFold=!rail.shell.entryFold
            desk.navigation("entryFold",rail.shell.entryFold?"1":"0")
        }
        ToolTip.visible:containsMouse&&!pressed;ToolTip.delay:600
        ToolTip.text:rail.shell.entryFold?"点击或向上拖动展开模组":"拖动调整高度，点击折叠"
    }

    Flickable {
        id:scroll;objectName:"moduleEntries";visible:!rail.shell.entryFold
        y:30;width:parent.width;height:rail.bodyHeight
        contentHeight:rail.pages.length*rail.rowSize;clip:true
        boundsBehavior:Flickable.StopAtBounds
        ScrollBar.vertical:Scroll {interactive:true;policy:ScrollBar.AsNeeded}
        function reveal(){
            const index=rail.pages.indexOf(rail.shell.mode)
            if(index>=0)contentY=Math.max(0,Math.min(index*rail.rowSize,Math.max(contentY,(index+1)*rail.rowSize-height)))
        }
        onHeightChanged:Qt.callLater(reveal)
        onVisibleChanged:if(visible)Qt.callLater(reveal)
        Connections {target:rail.shell;function onModeChanged(){Qt.callLater(scroll.reveal)}}
        Item {
            id:rows;width:scroll.width-(scroll.contentHeight>scroll.height?12:0);height:scroll.contentHeight
            Component.onCompleted:rail.shell.appendProviders(rows,factory)
            Connections {target:rail.shell;function onProvidersChanged(){rail.shell.appendProviders(rows,factory)}}
            component Entry:Item {
                id:row
                readonly property string key:dataRow.id
                readonly property string subscriptionId:page===0?"library":key
                readonly property string title:rail.shell.pageName(page)
                readonly property var service:page===0?desk.workspace:plugin
                readonly property var activity:position<0||!service?null:service.railActivity
                readonly property string stage:activity?.state||""
                readonly property bool lit:stage==="running"||stage==="busy"||stage==="error"
                readonly property string detail:activity?.detail||(stage==="error"?"运行异常":stage==="busy"?"处理中":stage==="running"?"运行中":"")
                readonly property string hint:detail?title+" · "+detail:title
                readonly property string glyph:page===0?"library":Theme.bundledGlyph(dataRow.glyph)
                readonly property string logo:glyph?"":String(service?.railIcon||plugin?.panel?.moduleIcon||"")
                readonly property real buttonWidth:width-(grip.visible?21:0)-(lit?18:0)
                Lamp {
                    entryRow:row;objectName:"activity-"+row.key
                    x:row.buttonWidth+4;y:15
                }
                Rectangle {
                    objectName:"offer-"+row.key;visible:!!rail.shell.signedAddons?.updateIds?.includes(row.subscriptionId)
                    x:3;y:3;z:3;width:7;height:7;radius:4;color:"#479fff"
                }
                HoverHandler {id:over}
                ToolTip.visible:over.hovered&&row.lit&&!grip.containsMouse
                ToolTip.delay:500;ToolTip.text:row.hint
                required property var dataRow
                readonly property int page:dataRow.page
                readonly property int position:rail.pages.indexOf(page)
                visible:position>=0;width:rows.width;height:rail.rowSize
                y:Math.max(0,position)*rail.rowSize
                Behavior on y {NumberAnimation {duration:Theme.fast;easing.type:Easing.OutCubic}}
                readonly property var plugin:dataRow.plugin||null
                Btn {
                    objectName:parent.page===0?"libraryEntry":"wake-"+parent.dataRow.id
                    visible:parent.page===0||!!parent.dataRow.dormant
                    width:row.buttonWidth;height:37
                    TapHandler {acceptedButtons:Qt.RightButton;onTapped:if(!row.dataRow.dormant)rail.quick(row)}
                    symbol:row.glyph;text:rail.shell.pageName(parent.page);pixels:Theme.textSubtitle
                    alignLeft:true;checked:rail.shell.mode===parent.page
                    onClicked:rail.shell.openPage(parent.page)
                }
                Loader {
                    id:entry
                    objectName:parent.page===0?"workspaceProvider":parent.page===5?"addonEntry":"addonEntry-"+parent.dataRow.id
                    width:row.buttonWidth;height:37
                    active:!!parent.plugin?.panel
                    onLoaded:if(typeof item.hostShowsActivity==="boolean")item.hostShowsActivity=Qt.binding(()=>row.lit)
                    property var boundPlugin:parent.plugin
                    function configure(){
                        if(boundPlugin)setSource(boundPlugin.sidebar,{
                            panel:Qt.binding(()=>boundPlugin?.panel||null),
                            selected:Qt.binding(()=>rail.shell.mode===entry.parent.page)
                        })
                    }
                    onBoundPluginChanged:configure()
                    Component.onCompleted:if(!source.toString())configure()
                    Connections {target:entry.item;function onRequested(){rail.shell.openPage(entry.parent.page)}}
                }
                MouseArea {
                    id:grip;anchors.right:parent.right;width:21;height:37
                    visible:rail.pages.length>1;hoverEnabled:true;preventStealing:true
                    cursorShape:pressed?Qt.ClosedHandCursor:Qt.OpenHandCursor
                    onPositionChanged:e=>{
                        if(!pressed)return
                        const y=mapToItem(scroll,e.x,e.y).y
                        if(y<10||y>scroll.height-10)scroll.contentY=Math.max(0,Math.min(scroll.contentHeight-scroll.height,scroll.contentY+(y<10?-10:10)))
                        rail.targetIndex=Math.max(0,Math.min(rail.pages.length-1,Math.floor((scroll.contentY+y)/rail.rowSize)))
                    }
                    onCanceled:rail.targetIndex=-1
                    onReleased:{
                        rail.shell.reorder(rail.pages,parent.position,rail.targetIndex,true)
                        rail.targetIndex=-1
                    }
                    Grid {
                        anchors.centerIn:parent;columns:2;spacing:3
                        Repeater {model:6;Rectangle {width:2.5;height:2.5;radius:2;color:grip.containsMouse?Theme.accent:Theme.dim;opacity:grip.containsMouse?1:.55}}
                    }
                    ToolTip.visible:containsMouse&&!pressed;ToolTip.delay:500;ToolTip.text:"拖动排序"
                }
                Rectangle {visible:parent.position===rail.targetIndex;height:2;width:parent.width;color:Theme.accent}
            }
            Entry {dataRow:({id:"@0",page:0})}
            Component {id:factory;Entry {}}
        }
    }
}
