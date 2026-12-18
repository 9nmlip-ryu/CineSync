import QtQuick
import QtQuick.Controls.Basic

Item {
    id:bar
    required property var shell
    readonly property var pages:shell.openTabs
    readonly property int gap:shell.shortHeader?5:9
    readonly property int step:(shell.shortHeader?94:120)+gap
    readonly property bool overflow:pages.length*step-gap>width
    property int menuPage:-1
    property int dragTarget:-1
    function limit(x){return Math.max(0,Math.min(x,track.contentWidth-track.width))}
    function reveal(){
        const index=pages.indexOf(shell.mode)
        if(index<0)return
        const left=index*step,right=left+step-gap
        track.contentX=limit(Math.min(left,Math.max(track.contentX,right-track.width)))
    }
    onPagesChanged:Qt.callLater(reveal)
    onStepChanged:Qt.callLater(reveal)
    onWidthChanged:Qt.callLater(reveal)
    onVisibleChanged:if(visible)Qt.callLater(reveal)
    Connections {target:bar.shell;function onModeChanged(){Qt.callLater(bar.reveal)}}
    Flickable {
        id:track;objectName:"tabViewport";clip:true
        anchors {left:parent.left;top:parent.top;bottom:parent.bottom;right:more.left}
        contentWidth:Math.max(0,bar.pages.length*bar.step-bar.gap);contentHeight:height
        boundsBehavior:Flickable.StopAtBounds;interactive:false
        WheelHandler {
            acceptedDevices:PointerDevice.Mouse|PointerDevice.TouchPad
            onWheel:e=>{
                const delta=e.pixelDelta.x||e.pixelDelta.y||(e.angleDelta.x||e.angleDelta.y)*bar.step/120
                track.contentX=bar.limit(track.contentX-delta)
                e.accepted=true
            }
        }
        Repeater {
            model:bar.pages
            Item {
                id:tab
                required property int modelData
                required property int index
                readonly property int page:modelData
                readonly property bool selected:bar.shell.mode===page
                readonly property bool pinned:bar.shell.pinned(page)
                readonly property string title:bar.shell.pageName(page)
                objectName:page===0?"libraryTab":page===2?"movieTab":page===3?"voiceTab":"addonTab-"+bar.shell.pageKey(page)
                x:index*bar.step;width:bar.step-bar.gap;height:50;anchors.bottom:parent.bottom
                Accessible.role:Accessible.PageTab;Accessible.name:title;Accessible.selected:selected
                Accessible.onPressAction:bar.shell.openPage(page)
                Rectangle {
                    anchors.fill:parent;radius:10
                    color:tab.selected?Theme.bubble:hot.hovered?Theme.hover:"transparent"
                    Behavior on color {ColorAnimation{duration:Theme.fast}}
                    Rectangle {visible:tab.selected;color:parent.color;width:parent.width;height:10;anchors.bottom:parent.bottom}
                    Rectangle {visible:tab.selected;anchors.horizontalCenter:parent.horizontalCenter;width:30;height:3;radius:1.5;color:Theme.brand}
                }
                HoverHandler {id:hot;cursorShape:hit.dragging?Qt.ClosedHandCursor:Qt.PointingHandCursor}
                Row {
                    spacing:5;anchors.centerIn:parent
                    width:Math.min(implicitWidth,parent.width-8)
                    Icon {
                        id:glyph
                        visible:!bar.shell.shortHeader&&tab.page<4
                        name:tab.page===0?"library":tab.page===3?"chat":"film"
                        size:17;anchors.verticalCenter:parent.verticalCenter
                        tint:tab.selected?Theme.accent:Theme.dim
                    }
                    Txt {
                        text:tab.title;font.pixelSize:15;color:tab.selected?Theme.ink:Theme.dim
                        width:Math.max(0,Math.min(implicitWidth,tab.width-14-(glyph.visible?22:0)-(dismiss.visible?20:0)))
                        elide:Text.ElideRight
                    }
                    Item {visible:dismiss.visible;width:15;height:1}
                }
                Rectangle {
                    visible:tab.pinned&&!bar.shell.locked(tab.page)
                    width:5;height:5;radius:3;x:width+2;y:6;color:Theme.accent
                }
                MouseArea {
                    id:hit;anchors.fill:parent;acceptedButtons:Qt.LeftButton|Qt.MiddleButton|Qt.RightButton
                    property real origin
                    property bool dragging:false
                    onPressed:e=>{
                        origin=mapToItem(track,e.x,e.y).x
                        dragging=false
                        if(e.button===Qt.RightButton){bar.menuPage=tab.page;actions.popup()}
                    }
                    onPositionChanged:e=>{
                        const x=mapToItem(track,e.x,e.y).x
                        if(!(pressedButtons&Qt.LeftButton)||(!dragging&&Math.abs(x-origin)<7))return
                        dragging=true
                        if(x<16||x>track.width-16)track.contentX=bar.limit(track.contentX+(x<16?-12:12))
                        const to=Math.max(0,Math.min(bar.pages.length-1,Math.floor((track.contentX+x)/bar.step)))
                        bar.dragTarget=bar.shell.pinned(bar.pages[to])===tab.pinned?to:-1
                    }
                    onCanceled:{dragging=false;bar.dragTarget=-1}
                    onReleased:e=>{
                        const to=bar.dragTarget,dragged=dragging
                        dragging=false;bar.dragTarget=-1
                        if(dragged){if(to>=0)bar.shell.reorder(bar.pages,tab.index,to,false);return}
                        if(!containsMouse)return
                        if(e.button===Qt.MiddleButton)bar.shell.closeTab(tab.page)
                        else if(e.button===Qt.LeftButton)bar.shell.openPage(tab.page)
                    }
                    ToolTip.visible:hot.hovered&&!dismiss.hovered&&!dragging&&tab.title.length>6
                    ToolTip.text:tab.title;ToolTip.delay:550
                }
                Btn {
                    id:dismiss;objectName:"closeTab-"+bar.shell.pageKey(tab.page)
                    visible:hot.hovered&&!tab.pinned
                    anchors.right:parent.right;anchors.rightMargin:2;anchors.verticalCenter:parent.verticalCenter
                    width:23;height:24;symbol:"close";size:13;tip:"关闭标签"
                    onClicked:bar.shell.closeTab(tab.page)
                }
                Rectangle {visible:bar.dragTarget===tab.index;anchors.bottom:parent.bottom;height:3;width:parent.width;color:Theme.accent}
            }
        }
    }
    Btn {
        id:more;objectName:"tabListButton";visible:bar.overflow||bar.pages.length>1
        anchors.right:parent.right;anchors.verticalCenter:parent.verticalCenter
        width:visible?32:0;symbol:"down";size:16;tip:"所有已打开的标签"
        onClicked:{picker.open();list.positionViewAtIndex(Math.max(0,bar.pages.indexOf(bar.shell.mode)),ListView.Contain)}
    }
    Popup {
        id:picker;objectName:"openedTabs";y:bar.height;x:Math.max(0,bar.width-width)
        width:218;height:Math.min(340,bar.pages.length*37+12);padding:6;margins:6
        background:Rectangle {radius:10;color:Theme.card;border.color:Theme.edge}
        contentItem:ListView {
            id:list;clip:true;model:bar.pages;boundsBehavior:Flickable.StopAtBounds
            ScrollBar.vertical:ScrollBar {interactive:true}
            delegate:Btn {
                required property int modelData
                width:list.width-9;height:37;alignLeft:true;text:bar.shell.pageName(modelData)
                checked:modelData===bar.shell.mode
                onClicked:{picker.close();bar.shell.openPage(modelData)}
            }
        }
    }
    ActionMenu {
        id:actions
        MenuItem {text:bar.shell.pinned(bar.menuPage)?"取消固定":"固定标签";enabled:!bar.shell.locked(bar.menuPage);onTriggered:bar.shell.togglePin(bar.menuPage)}
        MenuItem {text:"关闭标签";enabled:!bar.shell.pinned(bar.menuPage);onTriggered:bar.shell.closeTab(bar.menuPage)}
        MenuItem {text:"关闭其他标签";onTriggered:bar.shell.closeOthers(bar.menuPage)}
    }
}
