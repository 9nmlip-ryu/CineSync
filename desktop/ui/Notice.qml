import QtQuick
Window {
    id:note
    required property string person
    required property string detail
    required property bool joined
    property int slot:0
    property real slide:23
    signal retired()
    transientParent:null
    flags:Qt.Tool|Qt.FramelessWindowHint|Qt.WindowStaysOnTopHint|Qt.WindowTransparentForInput|Qt.WindowDoesNotAcceptFocus
    width:278;height:72;color:"transparent";opacity:0
    x:screen.virtualX+screen.desktopAvailableWidth-width-16+slide
    y:screen.virtualY+screen.desktopAvailableHeight-height-16-slot*80
    Behavior on y {NumberAnimation {duration:Theme.layoutMotion;easing.type:Easing.OutCubic}}
    Rectangle {
        anchors.fill:parent;radius:Theme.cornerCard;color:Theme.card;border.color:Theme.edge
        Rectangle {x:14;y:17;width:4;height:38;radius:2;color:note.joined?Theme.green:Theme.accent}
        Txt {x:31;y:11;width:parent.width-46;font.pixelSize:Theme.textSubtitle;text:note.person}
        Txt {x:31;y:39;width:parent.width-46;font.pixelSize:Theme.textSmall;text:note.detail;color:note.joined?Theme.green:Theme.accent}
    }
    SequentialAnimation {
        running:true
        ParallelAnimation {
            NumberAnimation {target:note;property:"slide";from:23;to:0;duration:Theme.layoutMotion;easing.type:Easing.OutCubic}
            NumberAnimation {target:note;property:"opacity";from:0;to:1;duration:Theme.layoutMotion;easing.type:Easing.OutCubic}
        }
        PauseAnimation {duration:2650}
        ParallelAnimation {
            NumberAnimation {target:note;property:"slide";to:23;duration:Theme.fast;easing.type:Easing.InCubic}
            NumberAnimation {target:note;property:"opacity";to:0;duration:Theme.fast;easing.type:Easing.InCubic}
        }
        ScriptAction {script:note.retired()}
    }
    Component.onCompleted:show()
}
