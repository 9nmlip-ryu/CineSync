import QtQuick
import QtQuick.Layouts
import QtQuick.Controls.Basic

// Microphone or headphone toggle with a hover gain popup. Click toggles,
// wheel changes the level, right click opens the voice settings.
Btn {
    id:gain
    required property var shell
    property bool input:false
    // "right": popup opens beside the button (navigation rail);
    // "above": popup opens above it (side panel only window).
    property string popupSide:"right"
    readonly property var talk:shell.talk
    readonly property int level:input?talk.gain:talk.volume
    symbol:input?(talk.mic?"mic":"mute"):(talk.deaf?"deaf":"head")
    ink:input?(!talk.mic&&talk.online?Theme.red:Theme.dim):(talk.deaf?Theme.red:Theme.dim)
    Accessible.name:input?"麦克风":"耳机"
    onClicked:{
        if(!talk.online)shell.openPage(3)
        else if(input)voice.setMic(!talk.mic)
        else voice.setDeaf(!talk.deaf)
    }
    onHoveredChanged:if(hovered)showGain();else dismiss.restart()
    function showGain(){
        if(levelBar.pressed)return
        if(!volume.visible)volume.open()
        dismiss.restart()
    }
    WheelHandler {
        onWheel:event=>{gain.showGain();voice.volume(gain.input,gain.level+(event.angleDelta.y>0?5:-5));event.accepted=true}
    }
    TapHandler {acceptedButtons:Qt.RightButton;onTapped:gain.shell.preferences(3)}
    Popup {
        id:volume
        property real rise:0
        width:202;height:78;padding:12
        x:gain.popupSide==="right"?gain.width+10:Math.min(0,gain.width-width)
        y:gain.popupSide==="right"?Math.min(0,gain.height-height)+rise:-height-8+rise
        enter:Transition {
            NumberAnimation {property:"opacity";from:0;to:1;duration:Theme.motion;easing.type:Easing.OutCubic}
            NumberAnimation {target:volume;property:"rise";from:9;to:0;duration:Theme.motion;easing.type:Easing.OutCubic}
        }
        exit:Transition {NumberAnimation {property:"opacity";to:0;duration:Theme.fast}}
        Connections {
            target:gain.shell
            function onActiveChanged(){if(!gain.shell.active)volume.close()}
            function onWidthChanged(){volume.close()}
            function onHeightChanged(){volume.close()}
        }
        background:Card{}
        contentItem:Column {
            spacing:8
            HoverHandler {id:volumeHover}
            RowLayout {
                width:parent.width
                Txt {Layout.fillWidth:true;text:gain.input?"麦克风增益":"耳机音量";font.pixelSize:Theme.textSmall}
                Txt {text:Math.round(levelBar.value)+"%";font.pixelSize:Theme.textSmall;color:Theme.accent}
            }
            RangeBar {
                id:levelBar;width:parent.width;from:0;to:200;stepSize:1
                value:gain.level
                onMoved:voice.volume(gain.input,value)
            }
        }
    }
    Timer {id:dismiss;interval:260;onTriggered:if(volume.visible&&(volumeHover.hovered||levelBar.pressed||gain.hovered))restart();else volume.close()}
}
