import QtQuick
import QtQuick.Controls.Basic as Controls
import CineSync.Frames 1.0
import "qrc:/ui" as B

// What the page of a work and the page of a search result have in common: the wide
// picture and how much it is dimmed, the name, the way back and the scrolling. What
// stands below the name comes from the page itself.
Item {
    id:frame
    property string tag              // objectName of the parts: detailTitle, resultTitle, …
    property string banner
    property string title
    property string backTo           // 返回主页
    property bool low:false
    property int pad:28
    property int titleH:46
    property int gap:20
    property real reach:width        // how far running text goes to the right
    readonly property int upper:pad+titleH+gap
    property alias view:scroll
    property alias tall:scroll.contentHeight
    default property alias content:sheet.data
    signal leave()
    signal pictured()                // right click on the bare picture
    readonly property color ground:B.Theme.day?"#ffffff":"#0c1016"
    RoundPicture {
        objectName:frame.tag+"Banner";anchors.fill:parent;radius:18;melt:true;keep:.4;source:frame.banner;opacity:ready?1:0
        Behavior on opacity {enabled:!B.Theme.still;NumberAnimation {duration:420;easing.type:Easing.OutQuad}}
        // Strong enough for the brightest picture: small text keeps a contrast of 4.5 to 1.
        Rectangle {
            anchors.fill:parent;radius:18
            gradient:Gradient {
                GradientStop {position:0;color:Qt.alpha(frame.ground,B.Theme.day?.78:.65)}GradientStop {position:.3;color:Qt.alpha(frame.ground,B.Theme.day?.63:.45)}
                GradientStop {position:.6;color:Qt.alpha(frame.ground,B.Theme.day?.9:.82)}GradientStop {position:1;color:Qt.alpha(frame.ground,.96)}
            }
        }
        // Behind the text there is more of it. Beside the text the picture stays as it is,
        // until something is scrolled over it.
        Rectangle {
            id:shade;anchors.fill:parent;radius:18
            readonly property real edge:Math.min(.98,frame.reach/Math.max(1,frame.width))
            readonly property real beside:.6*Math.min(1,scroll.contentY/90)
            gradient:Gradient {
                orientation:Gradient.Horizontal
                GradientStop {position:0;color:Qt.alpha(frame.ground,.6)}GradientStop {position:shade.edge;color:Qt.alpha(frame.ground,.6)}
                GradientStop {position:Math.min(1,shade.edge+.3);color:Qt.alpha(frame.ground,shade.beside)}
            }
        }
    }
    Flickable {
        id:scroll;objectName:frame.tag+"Scroll";anchors.fill:parent;boundsBehavior:Flickable.StopAtBounds
        clip:contentHeight>height;interactive:contentHeight>height;pressDelay:0
        Controls.ScrollBar.vertical:B.Scroll {}
        // Inside of what scrolls, or the scrolling would keep every press to itself.
        MouseArea {
            objectName:frame.tag+"Bare";width:scroll.width;height:Math.max(scroll.height,scroll.contentHeight)
            acceptedButtons:Qt.LeftButton|Qt.RightButton;cursorShape:Qt.PointingHandCursor
            onClicked:m=>{if(m.button===Qt.RightButton)frame.pictured();else frame.leave()}
        }
        B.Marquee {
            objectName:frame.tag+"Title";x:frame.pad;y:frame.pad;height:frame.titleH
            width:Math.min(implicitWidth,scroll.width-2*frame.pad-back.width-12)
            text:frame.title;font.pixelSize:frame.low?27:34;font.bold:true;font.letterSpacing:.5
        }
        Item {id:sheet;width:scroll.width;height:scroll.contentHeight}
    }
    B.Btn {
        id:back;objectName:frame.tag+"Back"
        anchors {right:parent.right;top:parent.top;margins:frame.pad}
        height:34;rounding:10;symbol:"left";size:15;pixels:13;text:"返回"+frame.backTo;ink:"white"
        fill:hovered?"#f2262d3a":scroll.contentY>0?"#f20c1016":"#b80c1016"   // something may stand below it
        onClicked:frame.leave()
    }
}
