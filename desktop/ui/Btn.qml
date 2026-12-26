import QtQuick
import QtQuick.Controls.Basic
AbstractButton {
    id: b
    scale:down&&!Theme.still?.97:1
    Behavior on scale {enabled:!Theme.still;SpringAnimation {spring:Theme.springSnappy;damping:Theme.dampSnappy;epsilon:.001}}
    layer.enabled:scale!==1;layer.smooth:true
    property string symbol
    property string tip
    property string kind: "flat"
    property int size: 18
    property int pixels: 14
    property bool alignLeft: false
    // Opens a menu: a small chevron after the text, the one dropdown mark used everywhere.
    property bool menu: false
    property color ink: kind==="primary"?Theme.brandText:kind==="danger"?Theme.red:checked||kind==="outline"?Theme.accent:Theme.ink
    property color iconColor:ink
    readonly property color word: alarmed?"white":ink
    property color fill: kind==="primary"?Theme.brand:kind==="danger"?(Theme.day?"#fae4e2":"#301e23"):checked?Theme.selected:kind==="normal"?Theme.btn:kind==="outline"?Theme.outline:"transparent"
    property int rounding: Theme.cornerControl
    // Leaves or closes something: plain at rest, wholly red under the pointer.
    property bool alarm: false
    property color lit: alarm?Theme.exitRed:kind==="primary"?Theme.bright:kind==="danger"?"#993e38":checked||kind==="outline"?Theme.selected:Theme.hover
    property color pressed_: alarm?Theme.exitRedDown:kind==="primary"?Theme.colors.pressed:Theme.edge
    readonly property bool alarmed: alarm&&(hovered||down)
    implicitWidth: (text ? label.implicitWidth+(symbol?size+7:0)+22 : Math.max(32,size+10))+(menu?18:0)
    implicitHeight: Theme.controlRegular
    padding: 0
    // Only takes no clicks, without looking switched off.
    property bool quiet: false
    // How much of the text is there, for a button that grows or shrinks.
    property real words: 1
    opacity: enabled||quiet?1:.46
    hoverEnabled: true
    Accessible.name: text||tip
    ToolTip.visible: hovered&&!!tip
    ToolTip.delay: 650
    ToolTip.text: tip
    HoverHandler {cursorShape:Qt.PointingHandCursor}
    background: Rectangle {
        radius:b.rounding
        Behavior on color {ColorAnimation{duration:Theme.fast;easing.type:Easing.OutCubic}}
        color:b.down?b.pressed_:b.hovered?b.lit:b.fill
        border.width: b.kind==="normal"||b.kind==="outline"||b.kind==="danger"||b.visualFocus?1:0
        border.color:b.alarmed?b.pressed_:b.visualFocus||b.kind==="outline"?Theme.accent:b.kind==="danger"?"#744542":Theme.edge
    }
    contentItem: Item {
        Row {
            spacing:((b.text&&b.symbol)||b.menu?6:0)*(b.menu?1:b.words)
            anchors.verticalCenter:parent.verticalCenter
            x:b.alignLeft?10:Math.round((parent.width-width)/2)
            // Most buttons have a symbol or a text, and few open a menu: the parts
            // a button does not use are not created.
            Loader {
                visible:active;active:!!b.symbol;anchors.verticalCenter:parent.verticalCenter
                sourceComponent:Icon {name:b.symbol;size:b.size;tint:b.alarmed?b.word:b.iconColor}
            }
            Txt {
                id:label;visible:!!b.text;text:b.text;font.pixelSize:b.pixels;color:b.word
                anchors.verticalCenter:parent.verticalCenter
                width:Math.max(0,Math.min(implicitWidth,b.width-(b.symbol?b.size+7:0)-(b.menu?18:0)-(b.alignLeft?18:4))*b.words)
                opacity:b.words;clip:b.words<1;elide:b.words<1?Text.ElideNone:Text.ElideRight
            }
            Loader {
                visible:active;active:b.menu;opacity:.8;anchors.verticalCenter:parent.verticalCenter
                sourceComponent:Icon {name:"down";size:12;tint:b.ink}
            }
        }
    }
}
