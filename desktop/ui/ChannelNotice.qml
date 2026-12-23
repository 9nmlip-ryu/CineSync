import QtQuick
import QtQuick.Controls.Basic
Item {
    id:notice;objectName:"channelNotice"
    required property var entry
    required property var view
    property bool compact:false
    readonly property var events:entry.events||[entry]
    readonly property bool grouped:events.length>1
    readonly property var parts:format.sections(events)
    readonly property bool active:grouped&&(hover.hovered||detail.hovered||details.visible||activeFocus)
    implicitHeight:31;activeFocusOnTab:grouped
    Accessible.role:Accessible.StaticText
    Accessible.name:parts.map(s=>s.full).join(" · ")+" "+(entry.stamp||"")
    ActivityGroup {id:format;entries:[]}
    function ink(icon){
        return icon==="enter"?Theme.green:icon==="leave"?Theme.dim:icon==="mute"||icon==="speakerOff"?Theme.dangerInk:Theme.accent
    }
    readonly property real stampWidth:width>=210?clock.implicitWidth:0
    function measure(key){
        let n=stampWidth+6
        for(let p of parts)n+=metric.advanceWidth(p[key])+30
        return n
    }
    FontMetrics {id:metric;font.pixelSize:12}
    readonly property int level:measure("full")<=width?0:measure("small")<=width?1:2
    onEventsChanged:{
        if(visible&&!Theme.still)update.restart()
        if(details.visible)Qt.callLater(history.positionViewAtEnd)
    }
    NumberAnimation {id:update;target:summary;property:"opacity";from:.35;to:1;duration:Theme.motion}
    Rectangle {
        y:3;width:parent.width;height:25;radius:8;color:notice.active?Qt.alpha(Theme.ink,.07):"transparent"
        HoverHandler {id:hover}
        TapHandler {onTapped:if(notice.grouped)notice.show()}
    }
    Item {
        width:parent.width;height:25;y:3;clip:true
        Row {
            id:summary;anchors.centerIn:parent;spacing:4;height:25
            Repeater {
                model:notice.level===2&&notice.grouped?notice.parts.slice(0,Math.max(1,Math.floor((notice.width-102)/28))):notice.parts
                Row {
                    required property var modelData
                    required property int index
                    spacing:4;height:25
                    Txt {visible:index>0;height:25;text:"·";color:Theme.dim}
                    Icon {anchors.verticalCenter:parent.verticalCenter;size:13;name:modelData.icon;tint:notice.ink(name)}
                    Txt {
                        height:25;color:Theme.dim;font.pixelSize:12
                        visible:!notice.grouped||notice.level!==2;text:notice.level===1?modelData.small:modelData.full
                        width:Math.max(0,Math.min(implicitWidth,notice.width-notice.stampWidth-28))
                    }
                }
            }
            Txt {visible:notice.grouped&&notice.level===2;height:25;text:notice.events.length+" 条频道动态";color:Theme.dim;font.pixelSize:12}
            Txt {id:clock;visible:notice.width>=210;height:25;leftPadding:3;text:notice.entry.stamp||"";color:Theme.dim;opacity:.8;font.pixelSize:11}
        }
    }
    function show(){
        if(!grouped||!visible||view.moving)return
        const y=mapToItem(view,0,0).y
        details.above=y>view.height-y-height||y>=details.height+6
        details.anchor=y
        details.open=true
        Qt.callLater(history.positionViewAtEnd)
    }
    onActiveFocusChanged:if(activeFocus)show()
    Timer {interval:150;running:hover.hovered&&notice.grouped&&!details.visible;onTriggered:notice.show()}
    Timer {interval:160;running:details.open&&!detail.hovered&&!hover.hovered&&!notice.activeFocus;onTriggered:details.open=false}
    Connections {target:notice.view;function onMovementStarted(){details.open=false}}
    Shortcut {sequence:"Escape";enabled:details.open;onActivated:{details.open=false;notice.focus=false}}
    Rectangle {
        id:details;parent:notice.view;z:38;objectName:"activityDetails"
        property bool open:false
        property bool above:false
        property real anchor:0
        x:(parent.width-width)/2
        y:Math.max(6,Math.min(parent.height-height-6,above?anchor-height-2:anchor+notice.height+2))
        width:Math.max(0,Math.min(352,parent.width-12))
        height:Math.max(0,Math.min(226,notice.events.length*25+12,parent.height-12))
        color:Theme.card;border.color:Theme.edge;radius:10
        opacity:open&&notice.visible?1:0;visible:opacity>0
        Behavior on opacity {NumberAnimation{duration:Theme.still?0:details.open?165:110;easing.type:details.open?Easing.OutCubic:Easing.InCubic}}
        transform:Translate {y:Theme.still?0:4*(1-details.opacity)}
        HoverHandler {id:detail}
        ListView {
            id:history;anchors.fill:parent;anchors.margins:6;clip:true;model:details.visible?notice.events:[]
            onCountChanged:if(count)Qt.callLater(()=>{history.forceLayout();history.positionViewAtEnd()})
            boundsBehavior:Flickable.StopAtBounds
            delegate:Row {
                required property var modelData;width:history.width;height:25;spacing:5
                Icon {size:13;anchors.verticalCenter:parent.verticalCenter;name:modelData.icon||"";tint:notice.ink(name)}
                Txt {width:Math.max(0,parent.width-82);height:25;text:(modelData.who||"")+"  "+(modelData.action||"");color:Theme.dim;font.pixelSize:12}
                Txt {text:Qt.formatTime(new Date(Number(modelData.sentAt||0)),"hh:mm:ss");height:25;color:Theme.dim;font.pixelSize:11}
            }
            ScrollBar.vertical:Scroll {}
        }
    }
}
