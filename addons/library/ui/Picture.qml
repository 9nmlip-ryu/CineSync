import QtQuick
import CineSync.Frames 1.0
import "qrc:/ui" as B

// The poster of a work with round corners. Without one it is cut from the wide picture,
// and without any picture it is a plain cover with the title.
Item {
    id:pic
    property var art:null            // {title, cover, still}
    property real radius:9
    property bool grey:false
    property bool rim:true
    readonly property bool small:width<70
    readonly property bool plain:!front.ready&&!back.ready
    Rectangle {
        anchors.fill:parent;radius:pic.radius;visible:pic.plain
        gradient:Gradient {GradientStop {position:0;color:pic.grey?"#4a4d53":"#3b4a66"}GradientStop {position:1;color:pic.grey?"#2c2e32":"#232c3f"}}
        Rectangle {anchors.centerIn:parent;visible:pic.small;width:Math.round(pic.width*.42);height:Math.round(width*1.3);radius:2;color:"transparent";border.color:"#c8d2e6";border.width:1.6}
    }
    RoundPicture {
        id:back;anchors.fill:parent;radius:pic.radius;grey:pic.grey
        source:front.source!=""&&front.status!==3?"":pic.art?.still||""
    }
    Rectangle {
        anchors.fill:parent;radius:pic.radius;visible:back.ready&&!pic.small
        gradient:Gradient {GradientStop {position:.38;color:"#00070b11"}GradientStop {position:1;color:"#e6070b11"}}
    }
    RoundPicture {
        id:front;anchors.fill:parent;radius:pic.radius;grey:pic.grey;source:pic.art?.cover||""
        opacity:ready?1:0
        Behavior on opacity {enabled:!B.Theme.still;NumberAnimation {duration:B.Theme.motion}}
    }
    B.Txt {
        visible:!pic.small&&!front.ready&&front.status!==2;x:pic.width*.09;width:pic.width-2*x
        y:pic.plain?(pic.height-height)/2:pic.height-height-pic.width*.09
        text:pic.art?.title||"";color:"#e9eef7";font.bold:true;font.pixelSize:Math.max(12,Math.min(28,Math.round(pic.width*.13)))
        horizontalAlignment:pic.plain?Text.AlignHCenter:Text.AlignLeft;wrapMode:Text.Wrap;maximumLineCount:4;lineHeight:1.15
    }
    Rectangle {anchors.fill:parent;visible:pic.rim;radius:pic.radius;color:"transparent";border.color:"#24ffffff"}
}
