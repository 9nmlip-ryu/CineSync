import QtQuick

// Microphone, headphones and the way out, set from the right edge of a card.
Item {
    id:keys
    required property var talk
    required property var shell
    property bool audio:true
    property bool quiet:false        // takes no clicks while the card travels
    property int side:38
    property int gap:8
    property int parting:25          // the space before the exit
    property bool words:true         // "已静音" and "听不到" fit
    property string exitLabel:""
    property string exitTip:exitLabel
    property bool exitMenu:false
    property string exitName:""
    readonly property alias exitButton:exit
    signal leave()
    implicitWidth:(audio?mic.width+gap+head.width+parting:0)+exit.width
    implicitHeight:38
    property Item sheet:null         // the card
    component Key:SoundKey {
        talk:keys.talk;shell:keys.shell;sheet:keys.sheet;words:keys.words
        quiet:keys.quiet;size:18
        width:text?Math.ceil(implicitWidth):keys.side;height:keys.side
        anchors.verticalCenter:parent.verticalCenter
    }
    Key {
        id:mic;objectName:"cardMic";visible:keys.audio;x:head.x-keys.gap-width
        input:true;guarded:!!keys.talk.guard
        onClicked:if(guarded)keys.shell.openPage(3);else voice.setMic(!keys.talk.mic)
    }
    Key {
        id:head;objectName:"cardHeadphones";visible:keys.audio;x:exit.x-keys.parting-width
        onClicked:voice.setDeaf(!keys.talk.deaf)
    }
    Rectangle {
        visible:keys.audio&&keys.parting>12;x:exit.x-Math.round(keys.parting/2)
        width:1;height:20;color:Theme.edge;anchors.verticalCenter:parent.verticalCenter
    }
    Btn {
        id:exit;objectName:keys.exitName
        quiet:keys.quiet;kind:hovered||down?"danger":"normal";ink:hovered?"white":Theme.red
        symbol:"leave";size:17;menu:keys.exitMenu;text:keys.exitLabel;tip:text?"":keys.exitTip
        Accessible.name:keys.exitTip
        width:text?Math.ceil(implicitWidth):menu?58:38;height:38;x:parent.width-width
        onClicked:keys.leave()
    }
}
