import QtQuick

// Microphone or headphones on a card, with all the key of the rail can do: the
// level when the pointer stays, 5 % for a step of the wheel, a right click for
// the settings.
Btn {
    id:key
    required property var talk
    required property var shell
    property bool input:false
    property Item sheet:null         // the card
    property bool words:false        // "已静音" and "听不到" fit
    property bool guarded:false
    readonly property bool off:input?!talk.mic:!!talk.deaf
    readonly property string does:guarded?"请先确认当前频道":input?(off?"打开麦克风":"关闭麦克风"):off?"开启耳机":"关闭耳机"
    readonly property string combo:desk.preferenceText("keys/"+(input?4:5))
    kind:off?"danger":"normal";ink:off?(hovered?"white":Theme.red):Theme.ink
    symbol:input?(off?"mute":"mic"):off?"deaf":"head"
    text:off&&words?(input?"已静音":"听不到"):"";pixels:13
    Accessible.name:does+(combo?"，"+combo:"")
    onHoveredChanged:if(hovered)stay.restart();else stay.stop()
    onPressed:{stay.stop();if(volume.visible)volume.close()}
    Timer {id:stay;interval:300;onTriggered:if(key.hovered&&!key.quiet)volume.show()}
    WheelHandler {
        enabled:!key.quiet
        onWheel:event=>{stay.stop();volume.turn(event.angleDelta.y>0);event.accepted=true}
    }
    TapHandler {acceptedButtons:Qt.RightButton;enabled:!key.quiet;onTapped:if(typeof key.shell.preferences==="function")key.shell.preferences(3)}
    onVisibleChanged:if(!visible)volume.close()
    onQuietChanged:if(quiet)volume.close()
    GainSheet {
        id:volume;objectName:key.input?"cardGainInput":"cardGainOutput"
        shell:key.shell;input:key.input;sheet:key.sheet;hovered:key.hovered
        hint:key.does+(key.combo?"  "+key.combo:"")
    }
}
