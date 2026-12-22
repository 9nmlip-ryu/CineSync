import QtQuick
import QtQuick.Controls.Basic

// One entry of a vertical rail: icon (or logo, or first letter) with a caption below,
// a soft selected background and a brand bar on the inner edge.
// Used by the left navigation rail and by the room page's right tool strip.
Item {
    id:entry
    property string title
    property string glyph
    property string logo
    property bool selected
    property bool tight:false
    property bool quiet:false
    property bool barRight:false
    property int count:0
    property bool pulse:false
    property bool connected:false
    // A live connection paints the entry green only where nothing else shows it.
    property bool filled:connected
    // While a card shrinks into the entry, that card is the background.
    property bool bare:false
    property real glyphOpacity:1
    readonly property color liveFill:hot.hovered?(Theme.day?"#b5e8cf":"#20543e")
                                               :(Theme.day?"#daf4e6":"#15392d")
    property string tip:title
    property bool showTip:tight||tip!==title||title.length>5
    property color tint:selected?Theme.accent:Theme.dim
    readonly property alias hovered:hot.hovered
    Accessible.role:Accessible.PageTab;Accessible.name:title;Accessible.selected:selected
    // Keyboard: Tab reaches every entry; Enter or Space opens it, through the same
    // press action screen readers use. The ring shows only for keyboard focus.
    activeFocusOnTab:true
    Keys.onPressed:event=>{
        if(event.key===Qt.Key_Return||event.key===Qt.Key_Enter||event.key===Qt.Key_Space){entry.Accessible.pressAction();event.accepted=true}
    }
    Rectangle {
        x:9;width:parent.width-18;height:parent.height;radius:Theme.cornerControl;visible:!entry.bare
        color:entry.selected?Theme.selected:entry.connected&&entry.filled?entry.liveFill:hot.hovered?Theme.hover:"transparent"
        border.width:entry.activeFocus&&entry.focusReason!==Qt.MouseFocusReason?2:0
        border.color:entry.connected?Theme.green:Theme.accent
        Behavior on color {ColorAnimation{duration:Theme.fast}}
        Behavior on border.color {ColorAnimation{duration:Theme.motion}}
    }
    Rectangle {
        visible:entry.selected;x:entry.barRight?parent.width-5:2;width:3;radius:1.5;color:Theme.brand
        height:parent.height-20;anchors.verticalCenter:parent.verticalCenter
    }
    HoverHandler {id:hot;cursorShape:Qt.PointingHandCursor}
    Item {
        id:mark;width:22;height:22;anchors.horizontalCenter:parent.horizontalCenter
        y:entry.tight?(parent.height-height)/2:9
        Image {id:picture;anchors.fill:parent;source:entry.logo;fillMode:Image.PreserveAspectFit;mipmap:true}
        Icon {
            id:glyphIcon
            visible:opacity>0&&picture.status!==Image.Ready&&!!entry.glyph
            anchors.centerIn:parent;size:22;name:entry.glyph;opacity:entry.glyphOpacity
            tint:entry.tint
            SequentialAnimation on scale {
                running:entry.pulse&&glyphIcon.visible&&!Theme.still&&entry.Window.visibility!==Window.Minimized&&entry.Window.visibility!==Window.Hidden;loops:Animation.Infinite
                NumberAnimation {from:1;to:1.08;duration:360;easing.type:Easing.InOutSine}
                NumberAnimation {from:1.08;to:1;duration:360;easing.type:Easing.InOutSine}
                onRunningChanged:if(!running)glyphIcon.scale=1
            }
        }
        Txt {
            anchors.centerIn:parent;visible:picture.status!==Image.Ready&&!entry.glyph
            text:entry.title.slice(0,1).toUpperCase();font.pixelSize:16;font.bold:true
            color:entry.selected?Theme.accent:Theme.dim
        }
        Rectangle {
            // Unread count at the icon's top-right.
            visible:entry.count>0
            width:Math.max(16,number.implicitWidth+8);height:16;radius:8;color:Theme.brand
            x:parent.width-6;y:-7
            Txt {id:number;anchors.centerIn:parent;text:entry.count>99?"99+":entry.count;color:Theme.brandText;font.pixelSize:10}
        }
    }
    Txt {
        visible:!entry.tight;y:mark.y+mark.height+4;x:6;width:parent.width-12
        horizontalAlignment:Text.AlignHCenter;elide:Text.ElideRight
        text:entry.title;font.pixelSize:Theme.textCaption;color:entry.connected||entry.selected?Theme.ink:Theme.dim
    }
    ToolTip.visible:hot.hovered&&!entry.quiet&&entry.showTip
    ToolTip.text:entry.tip;ToolTip.delay:550
}
