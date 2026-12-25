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
    property bool called:false       // letting go of the side bar leads here
    property bool tight:false
    property bool quiet:false
    property bool barRight:false
    property int count:0
    property bool pulse:false
    property bool connected:false
    // A live connection paints the entry green only where nothing else shows it.
    property bool filled:false
    readonly property color liveFill:hot.hovered?(Theme.day?"#b5e8cf":"#20543e"):(Theme.day?"#daf4e6":"#15392d")
    // While a card shrinks into the entry, that card is the background.
    property bool bare:false
    property string tip:title
    property bool showTip:tight||tip!==title||title.length>5
    // In the left rail the names may stay away until the pointer comes. The sign is
    // larger meanwhile and stands in the middle; the entry itself keeps its size.
    property bool lift:false
    property int base:20                       // size of the sign beside its name
    property alias art:holder.data             // a sign of its own instead of the glyph
    readonly property bool named:!lift||Theme.railNames||hot.hovered||activeFocus&&focusReason!==Qt.MouseFocusReason
    property real rest:named?0:1
    Behavior on rest {enabled:!Theme.still;NumberAnimation {duration:200;easing.type:Easing.OutCubic}}
    readonly property color plain:lift?Theme.bareOff:Theme.dim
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
        x:entry.lift?8:9;width:parent.width-2*x;height:parent.height;radius:Theme.cornerControl;visible:!entry.bare
        color:entry.selected||entry.called?Theme.selected:entry.connected&&entry.filled?entry.liveFill:hot.hovered?Theme.hover:"transparent"
        border.width:entry.activeFocus&&entry.focusReason!==Qt.MouseFocusReason?2:0
        border.color:entry.connected?Theme.green:Theme.accent
        Behavior on color {ColorAnimation{duration:Theme.fast}}
        Behavior on border.color {ColorAnimation{duration:Theme.motion}}
    }
    Rectangle {
        visible:entry.selected&&!entry.lift;x:entry.barRight?parent.width-5:2;width:3;radius:1.5;color:Theme.brand
        height:parent.height-20;anchors.verticalCenter:parent.verticalCenter
    }
    // In the left rail it grows at the left edge of the plate.
    Rectangle {
        objectName:"railMarker";visible:entry.lift&&!entry.bare&&height>0;x:8;width:3;radius:1.5;color:Theme.brand
        height:entry.selected?24:0;opacity:entry.selected?1:0;anchors.verticalCenter:parent.verticalCenter
        Behavior on height {enabled:!Theme.still;NumberAnimation {duration:Theme.motion;easing.type:Easing.OutCubic}}
        Behavior on opacity {enabled:!Theme.still;NumberAnimation {duration:Theme.fast}}
    }
    HoverHandler {id:hot;cursorShape:Qt.PointingHandCursor}
    Item {
        id:mark;width:entry.lift?entry.base:22;height:width;anchors.horizontalCenter:parent.horizontalCenter
        y:entry.tight?(parent.height-height)/2:entry.lift?(parent.height-height-19)/2+9*entry.rest:9
        // Drawn at the larger size, so that it is sharp there.
        readonly property real most:entry.lift&&!entry.tight?1.24:1
        Item {
            id:holder;anchors.centerIn:parent;width:Math.round(mark.width*mark.most);height:width
            scale:entry.tight||!entry.lift?1:(1+.24*entry.rest)/1.24
        }
        Image {id:picture;anchors.fill:parent;source:entry.logo;fillMode:Image.PreserveAspectFit;mipmap:true}
        Icon {
            id:glyphIcon
            visible:opacity>0&&picture.status!==Image.Ready&&!!entry.glyph
            parent:holder
            anchors.centerIn:parent;size:entry.lift?holder.width:22;name:entry.glyph
            tint:entry.tint
            SequentialAnimation on scale {
                running:entry.pulse&&glyphIcon.visible&&!Theme.still&&entry.Window.visibility!==Window.Minimized&&entry.Window.visibility!==Window.Hidden;loops:Animation.Infinite
                NumberAnimation {from:1;to:1.08;duration:360;easing.type:Easing.InOutSine}
                NumberAnimation {from:1.08;to:1;duration:360;easing.type:Easing.InOutSine}
                onRunningChanged:if(!running)glyphIcon.scale=1
            }
        }
        Txt {
            anchors.centerIn:parent;visible:picture.status!==Image.Ready&&!entry.glyph&&!holder.children.some(c=>c!==glyphIcon&&c.visible)
            text:entry.title.slice(0,1).toUpperCase();font.pixelSize:16;font.bold:true
            color:entry.selected?Theme.accent:Theme.dim
        }
        Rectangle {
            // Unread count at the icon's top-right.
            visible:entry.count>0;parent:entry.lift?entry:mark
            width:Math.max(16,number.implicitWidth+8);height:16;radius:8;color:Theme.brand
            x:entry.lift?entry.width-width-13+2*entry.rest:parent.width-6;y:entry.lift?2+4*entry.rest:-7
            Txt {id:number;anchors.centerIn:parent;text:entry.count>9?"9+":entry.count;color:Theme.brandText;font.pixelSize:10}
        }
    }
    Txt {
        id:caption
        // The name follows the sign a moment later and leaves at once.
        property real shown:entry.named?1:0
        Behavior on shown {
            enabled:entry.lift&&!Theme.still
            SequentialAnimation {
                PauseAnimation {duration:caption.shown<1&&entry.named?70:0}
                NumberAnimation {duration:130;easing.type:Easing.OutCubic}
            }
        }
        visible:!entry.tight&&shown>0;opacity:shown
        y:entry.lift?(parent.height+entry.base-13)/2+7*(1-shown):mark.y+mark.height+4;x:6;width:parent.width-12
        horizontalAlignment:Text.AlignHCenter;elide:Text.ElideRight
        text:entry.title;font.pixelSize:Theme.textCaption;color:entry.lift&&entry.selected?Theme.accent:entry.connected||entry.selected?Theme.ink:entry.lift?Theme.bareDim:Theme.dim
    }
    ToolTip.visible:hot.hovered&&!entry.quiet&&entry.showTip
    ToolTip.text:entry.tip;ToolTip.delay:550
}
