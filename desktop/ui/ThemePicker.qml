import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts

ColumnLayout {
    id: picker
    objectName:"interfacePalette"
    spacing:12
    property int openSection:-1
    // For the search of the settings.
    readonly property bool indexed:true
    readonly property string title:"颜色"
    readonly property var contentRows:[surface,accent,logo]
    property var bases:["#18283b","#102923","#2c1b33","#30231f","#faf1e2","#e4f2ef","#efeaf8","#fbe7ef"]
    property var accents:["#5aa7ff","#5de0cb","#45c994","#f4c376","#b74e35","#ff9ebd","#a38aff","#7553c7"]
    function sample(n,c,drag=false){
        const surface=n===0?c:Theme.baseSurface.toString()
        const accent=n===1?c:Theme.colors.base
        if(drag)Theme.draft=desk.previewColors(Theme.scheme,surface,accent)
        else {
            desk.setInterface(Theme.scheme,surface,accent)
            Theme.draft=null
        }
    }
    function commit(){
        const p=Theme.draft
        if(p)desk.setInterface(p.scheme,p.baseSurface,p.base)
        Theme.draft=null
    }
    // An own ground colour is the third mode. Without it the colours are those of 深色 or
    // 浅色, whichever comes closest to the one that was chosen.
    function own(on){
        openSection=on?0:-1
        Theme.mode(on?2:Theme.luminance(Theme.baseSurface)>.18?1:0)
    }
    component ColourBlock:Card {
        id:block
        required property int which
        readonly property string label:base?"界面底色":"主题色"
        readonly property bool on:!base||Theme.personal
        readonly property bool base:which===0
        readonly property color chosen:base?Theme.baseSurface:Theme.colors.base
        readonly property bool opened:picker.openSection===which
        property color before:chosen
        onOpenedChanged:if(opened)before=chosen
        Layout.fillWidth:true
        implicitHeight:contents.implicitHeight+32
        ColumnLayout {
            id:contents;x:parent.width<380?10:17;y:16;width:parent.width-2*x;spacing:16
            readonly property bool wrap:width<770
            readonly property bool slim:width<360
            RowLayout {
                Layout.fillWidth:true;spacing:contents.slim?4:12
                ColumnLayout {
                    Layout.preferredWidth:contents.width<570?75:169;Layout.minimumWidth:contents.width<570?70:145;spacing:4
                    Txt {text:block.label;font.pixelSize:Theme.textSubtitle}
                    Txt {visible:contents.width>=570||block.base;text:block.base?block.on?"背景、侧栏和卡片":"跟随深色或浅色":"按钮、选中项和高亮文字";color:Theme.dim;font.pixelSize:13}
                }
                Item {Layout.fillWidth:true}
                Item {
                    id:inlinePresets;visible:!contents.wrap&&block.on
                    implicitWidth:presets.implicitWidth;implicitHeight:35
                }
                Row {
                    id:presets
                    parent:contents.wrap?stackedPresets:inlinePresets
                    anchors.centerIn:parent
                    spacing:contents.wrap?Math.min(21,Math.max(1,(contents.width-8*(contents.slim?31:35))/7)):Math.min(21,Math.max(4,(contents.width-741)/7))
                    Repeater {
                        model:block.base?picker.bases:picker.accents
                        delegate:AbstractButton {
                            id:sw
                            required property int index
                            required property string modelData
                            hoverEnabled:true
                            objectName:(block.base?"surfacePreset":"preset")+index
                            width:contents.slim?31:35;height:width
                            readonly property bool active:modelData===block.chosen.toString()
                            HoverHandler {cursorShape:Qt.PointingHandCursor}
                            ToolTip.visible:hovered;ToolTip.text:modelData.toUpperCase();ToolTip.delay:450
                            Accessible.name:modelData
                            onClicked:picker.sample(block.which,modelData)
                            background:Rectangle {
                                radius:block.base?11:18;color:"transparent"
                                border.color:sw.active?Theme.accent:sw.hovered?Theme.dim:"transparent";border.width:2
                                Rectangle {
                                    anchors.centerIn:parent;width:sw.active?25:29;height:width;radius:block.base?7:15
                                    color:sw.modelData;border.color:Qt.rgba(Theme.ink.r,Theme.ink.g,Theme.ink.b,.2)
                                    Icon {anchors.centerIn:parent;name:"check";visible:sw.active;tint:Theme.luminance(parent.color)>.18?"#11161f":"white";size:15}
                                }
                            }
                        }
                    }
                }
                Rectangle {Layout.preferredWidth:1;Layout.preferredHeight:25;color:Theme.stroke;Layout.leftMargin:5;Layout.rightMargin:5;visible:!contents.wrap&&block.on}
                Field {
                    id:hex;objectName:block.base?"surfaceCode":"accentCode";visible:block.on
                    implicitWidth:contents.slim?105:121;implicitHeight:36;leftPadding:contents.slim?31:36;rightPadding:5
                    text:block.chosen.toString().toUpperCase()
                    font.family:"Consolas";font.pixelSize:14
                    validator:RegularExpressionValidator {regularExpression:/#?[0-9a-fA-F]{6}/}
                    maximumLength:7;placeholderText:"#RRGGBB"
                    function finish(){
                        if(acceptableInput)picker.sample(block.which,"#"+text.replace("#",""))
                        text=Qt.binding(()=>block.chosen.toString().toUpperCase())
                    }
                    onAccepted:finish()
                    onActiveFocusChanged:if(!activeFocus)finish()
                    Keys.onEscapePressed:{text=Qt.binding(()=>block.chosen.toString().toUpperCase());focus=false}
                    Rectangle {x:10;anchors.verticalCenter:parent.verticalCenter;width:17;height:17;radius:5;color:block.chosen;border.color:Theme.edge}
                }
                Btn {visible:block.on;objectName:block.base?"customSurface":"customAccent";text:block.opened?"收起":"调色";symbol:block.opened?"up":"drops";size:15;kind:"normal";implicitHeight:36;implicitWidth:contents.slim?68:79
                    checked:block.opened;onClicked:picker.openSection=block.opened?-1:block.which}
                SwitchBar {
                    objectName:"ownSurface";visible:block.base;checked:Theme.personal
                    Accessible.name:"使用自己的界面底色";onClicked:picker.own(checked)
                }
            }
            Item {id:stackedPresets;visible:contents.wrap&&block.on;Layout.fillWidth:true;implicitHeight:35}
            Rectangle {visible:block.opened;Layout.fillWidth:true;implicitHeight:1;color:Theme.line}
            RowLayout {
                Layout.fillWidth:true;visible:block.opened;spacing:24
                ColumnLayout {
                    id:tune
                    Layout.fillWidth:true;Layout.preferredWidth:420;Layout.minimumWidth:180;spacing:13
                    property real lastHue:0
                    readonly property real hue:block.chosen.hsvHue<0?lastHue:block.chosen.hsvHue
                    readonly property real h:colorSlider.pressed?colorSlider.value:hue
                    function adjust(h,s,v){
                        lastHue=h
                        picker.sample(block.which,Qt.hsva(h,Math.max(0,Math.min(1,s)),Math.max(0,Math.min(1,v)),1).toString(),true)
                    }
                    Rectangle {
                        id:plane;objectName:block.base?"surfacePlane":"accentPlane"
                        Layout.fillWidth:true;implicitHeight:145;radius:9
                        gradient:Gradient {
                            orientation:Gradient.Horizontal
                            GradientStop {position:0;color:"white"}
                            GradientStop {position:1;color:Qt.hsva(tune.h,1,1,1)}
                        }
                        Rectangle {anchors.fill:parent;radius:parent.radius
                            gradient:Gradient {GradientStop{position:0;color:"#00000000"}GradientStop{position:1;color:"black"}}}
                        Rectangle {
                            x:Math.max(1,Math.min(plane.width-width-1,block.chosen.hsvSaturation*plane.width-width/2))
                            y:Math.max(1,Math.min(plane.height-height-1,(1-block.chosen.hsvValue)*plane.height-height/2))
                            radius:9;width:17;height:17;color:block.chosen;border.color:"white";border.width:2
                            Rectangle {anchors.fill:parent;anchors.margins:-1;radius:9;color:"transparent";border.color:"#60000000"}
                        }
                        MouseArea {
                            anchors.fill:parent;cursorShape:Qt.CrossCursor;preventStealing:true
                            onReleased:picker.commit()
                            onCanceled:Theme.draft=null
                            onPressed:m=>tune.adjust(tune.h,m.x/width,1-m.y/height)
                            onPositionChanged:m=>{if(pressed)tune.adjust(tune.h,m.x/width,1-m.y/height)}
                        }
                    }
                    Slider {
                        id:colorSlider;Layout.fillWidth:true;implicitHeight:20;padding:0
                        objectName:block.base?"surfaceHue":"accentHue"
                        value:tune.hue
                        onPressedChanged:if(!pressed)picker.commit()
                        onMoved:{
                            tune.adjust(value,block.chosen.hsvSaturation,block.chosen.hsvValue)
                            if(!pressed)picker.commit()
                        }
                        background:Rectangle {
                            width:parent.width;height:11;y:4;radius:6
                            gradient:Gradient {
                                orientation:Gradient.Horizontal
                                GradientStop {position:0;color:"#ff4040"}
                                GradientStop {position:1/6;color:"#ffff31"}
                                GradientStop {position:2/6;color:"#30f83f"}
                                GradientStop {position:3/6;color:"#25fcff"}
                                GradientStop {position:4/6;color:"#2d42ff"}
                                GradientStop {position:5/6;color:"#ff32f0"}
                                GradientStop {position:1;color:"#ff4040"}
                            }
                        }
                        handle:Rectangle {
                            x:colorSlider.visualPosition*(colorSlider.width-width);y:0;width:19;height:19;radius:10
                            color:Qt.hsva(colorSlider.value,1,1,1);border.color:"white";border.width:2
                            Rectangle {anchors.fill:parent;anchors.margins:-1;radius:11;color:"transparent";border.color:"#55000000"}
                        }
                    }
                }
            }
            RowLayout {
                visible:block.opened;Layout.fillWidth:true;spacing:9
                Repeater {
                    model:block.base?["背景","侧栏","卡片","文字"]:["按钮","选中项","高亮文字"]
                    Row {
                        required property int index
                        required property string modelData
                        visible:contents.width>455;spacing:6;Layout.rightMargin:8
                        Rectangle {width:15;height:15;radius:4;anchors.verticalCenter:parent.verticalCenter;border.color:Theme.edge
                            color:block.base?[Theme.bg,Theme.side,Theme.card,Theme.ink][parent.index]:[Theme.brand,Theme.selected,Theme.accent][parent.index]}
                        Txt {text:parent.modelData;font.pixelSize:12;color:Theme.dim}
                    }
                }
                Item {Layout.fillWidth:true}
                Btn {objectName:block.base?"cancelSurface":"cancelAccent";text:"取消";kind:"normal";implicitWidth:72;implicitHeight:32;pixels:13;onClicked:{picker.sample(block.which,block.before.toString());picker.openSection=-1}}
                Btn {objectName:block.base?"applySurface":"applyAccent";text:"完成";kind:"primary";implicitWidth:72;implicitHeight:32;pixels:13;onClicked:{if(hex.activeFocus)hex.finish();picker.openSection=-1}}
            }
        }
    }
    ColourBlock {id:surface;which:0}
    ColourBlock {id:accent;which:1}
    LogoColours {id:logo;readonly property string label:"标志颜色";Layout.fillWidth:true}
}
