import QtQuick
import QtQuick.Controls.Basic
import CineSync.Frames 1.0

// 关于与更新: the & is written, then icon and name open around it. Once when the
// page is shown, and again with a click.
AbstractButton {
    id:about
    property string caption
    readonly property bool live:visible&&Window.visibility!==Window.Minimized&&Window.visibility!==Window.Hidden
    implicitHeight:178;padding:0;hoverEnabled:true
    Accessible.name:"M&C "+caption+"，再播放一次动画"
    function play(){if(!Theme.still)picture.seconds=0}
    onClicked:play()
    onLiveChanged:if(live)play();else picture.seconds=-1
    Component.onCompleted:if(live)play()
    HoverHandler {cursorShape:Qt.PointingHandCursor}
    background:Rectangle {radius:Theme.cornerControl;color:"transparent";border.color:Theme.accent;border.width:about.visualFocus?1:0}
    contentItem:Item {
        LogoPicture {
            id:picture;objectName:"aboutLogo"
            readonly property var paint:Theme.logoColors(Theme.card)
            width:parent.width;height:134
            part:"intro";letters:Math.min(62,(width-20)/5.2)
            green:paint.green;blue:paint.blue;blend:paint.blend;ink:paint.ink
        }
        Txt {y:140;width:parent.width;horizontalAlignment:Text.AlignHCenter;text:about.caption;color:Theme.dim}
    }
    FrameAnimation {
        running:about.live&&picture.seconds>=0
        onTriggered:{const next=picture.seconds+Math.min(frameTime,.1);picture.seconds=next<2.25?next:-1}
    }
}
