import QtQuick
import QtQuick.Layouts
import QtQuick.Controls.Basic

// The level of the microphone or the headphones, beside the key it belongs to.
Popup {
    id:volume
    required property var shell
    property bool input:false
    // "right": beside the button (navigation rail); "above": above it (side
    // panel only window). On a card it opens where there is room and stays inside.
    property string side:"right"
    // Beside the rail in a window as narrow as the rail itself (cinema mode).
    popupType:!sheet&&side==="right"&&desk.embedding.active?Popup.Window:Popup.Item
    property Item sheet:null
    property bool hovered:false      // the pointer is over the key
    property string hint
    readonly property var talk:shell.talk
    readonly property int level:(input?talk.gain:talk.volume)??100
    property real rise:0
    property point from
    readonly property bool upward:from.y>=height+8||!sheet
    function show(){
        if(levelBar.pressed)return
        if(sheet&&!visible)from=parent.mapToItem(sheet,0,0)
        if(!visible)open()
        dismiss.restart()
    }
    function leave(){dismiss.restart()}
    function turn(up){show();voice.volume(input,level+(up?5:-5))}
    onHoveredChanged:if(!hovered)leave()
    width:sheet?Math.min(202,sheet.width-12):202;height:hint?98:78;padding:12
    x:sheet?Math.max(6,Math.min(sheet.width-width-6,from.x+(parent.width-width)/2))-from.x:
        side==="right"?parent.width+10:Math.min(0,parent.width-width)
    y:sheet?(upward?-height-8:parent.height+8)+rise:side==="right"?Math.min(0,parent.height-height)+rise:-height-8+rise
    enter:Transition {
        NumberAnimation {property:"opacity";from:0;to:1;duration:Theme.motion;easing.type:Easing.OutCubic}
        NumberAnimation {target:volume;property:"rise";from:Theme.still?0:9;to:0;duration:Theme.motion;easing.type:Easing.OutCubic}
    }
    exit:Transition {NumberAnimation {property:"opacity";to:0;duration:Theme.fast}}
    Connections {
        target:volume.shell;ignoreUnknownSignals:true
        function onActiveChanged(){if(!volume.shell.active)volume.close()}
        function onWidthChanged(){volume.close()}
        function onHeightChanged(){volume.close()}
    }
    background:Card{raised:true}
    contentItem:Column {
        spacing:8
        HoverHandler {id:volumeHover}
        RowLayout {
            width:parent.width
            Txt {Layout.fillWidth:true;text:volume.input?"麦克风增益":"耳机音量";font.pixelSize:Theme.textSmall}
            Txt {text:Math.round(levelBar.value)+"%";font.pixelSize:Theme.textSmall;color:Theme.accent}
        }
        RangeBar {
            id:levelBar;objectName:"gainLevel";width:parent.width;from:0;to:200;stepSize:1
            value:volume.level
            onMoved:voice.volume(volume.input,value)
        }
        Txt {visible:!!volume.hint;width:parent.width;height:14;text:volume.hint;font.pixelSize:11;color:Theme.dim}
    }
    Timer {id:dismiss;interval:260;onTriggered:if(volume.visible&&(volumeHover.hovered||levelBar.pressed||volume.hovered))restart();else volume.close()}
}
