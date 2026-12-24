import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts

ColumnLayout {
    id: picker
    objectName:"interfacePalette"
    spacing:16
    property int openSection:-1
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
    function selectMode(n){
        if(n===Theme.scheme)return
        openSection=-1
        Theme.mode(n)
        openSection=n===2?0:1
    }
    RowLayout {
        Layout.fillWidth:true
        Txt {text:"整体界面";font.pixelSize:16;font.weight:Font.DemiBold;Layout.fillWidth:true}
        Txt {text:"切换模式时保留主题色";font.pixelSize:13;color:Theme.dim}
    }
    RowLayout {
        spacing:width<350?6:14;Layout.fillWidth:true;Layout.topMargin:-3
        Repeater {
            model:["深色模式","浅色模式","自定义"]
            AbstractButton {
                id:opt
                required property int index
                required property string modelData
                Layout.fillWidth:true;Layout.preferredWidth:280;Layout.minimumWidth:85
                implicitHeight:153
                objectName:"colorMode"+index
                hoverEnabled:true
                readonly property bool chosen:index===Theme.scheme
                readonly property color base:index===0?"#0e1014":index===1?"#f3f5f8":Theme.baseSurface
                readonly property bool pale:Theme.luminance(base)>.18
                readonly property color textInk:pale?"#1d2637":"#ffffff"
                readonly property color pane:index===0?"#161920":index===1?"white":Theme.mix(base,"white",pale?.62:.09)
                readonly property color accent:Theme.legible(Theme.colors.base,pane,2)
                Accessible.name:modelData;Accessible.checked:chosen
                onClicked:picker.selectMode(index)
                HoverHandler {cursorShape:Qt.PointingHandCursor}
                background:Rectangle {radius:15;color:opt.chosen?Theme.outline:Theme.card
                    border.width:opt.chosen?2:1;border.color:opt.chosen?Theme.brand:opt.hovered?Theme.accent:Theme.stroke}
                contentItem:Item {
                    Rectangle {
                        id:mini
                        x:12;y:12;width:parent.width-24;height:90;radius:8;color:opt.base;clip:true
                        border.width:1;border.color:Qt.rgba(opt.textInk.r,opt.textInk.g,opt.textInk.b,.13)
                        Rectangle {x:1;y:1;width:parent.width-2;height:16;radius:7;color:Theme.mix(opt.base,opt.textInk,.06)}
                        Rectangle {x:1;y:9;width:parent.width-2;height:8;color:Theme.mix(opt.base,opt.textInk,.06)}
                        Row {x:9;y:7;spacing:3
                            Repeater {model:3;Rectangle {width:4;height:4;radius:2;color:opt.textInk;opacity:.4}}}
                        Rectangle {x:1;y:17;width:Math.round(parent.width*.23);height:parent.height-18;color:Theme.mix(opt.base,opt.textInk,.032)
                            Column {x:6;y:9;spacing:6;width:parent.width-12
                                Rectangle {width:parent.width;height:9;radius:3;color:Theme.mix(opt.base,opt.accent,.39)
                                    Rectangle {x:3;y:3;width:parent.width*.59;height:3;radius:2;color:opt.accent}}
                                Repeater {model:3;Rectangle {required property int index;width:parent.width*[.72,.84,.55][index];height:4;radius:2;color:opt.textInk;opacity:.24}}
                            }
                        }
                        Item {
                            x:Math.round(parent.width*.23)+12;y:25;width:parent.width-x-10;height:56
                            Rectangle {width:parent.width*.4;height:5;radius:3;color:opt.textInk;opacity:.65}
                            Row {
                                y:12;spacing:6;width:parent.width
                                Repeater {
                                    model:2
                                    Rectangle {
                                        required property int index
                                        width:(parent.width-6)*.5;height:44;radius:6
                                        color:index?opt.pane:Theme.mix(opt.pane,opt.accent,.095)
                                        border.color:Theme.mix(color,opt.textInk,.08)
                                        Rectangle {x:7;y:7;width:parent.width*.54;height:4;radius:2;color:opt.textInk;opacity:.55}
                                        Rectangle {x:7;y:16;width:parent.width*.75;height:3;radius:2;color:opt.textInk;opacity:.19}
                                        Rectangle {x:7;y:28;width:parent.width*.42;height:9;radius:3;color:parent.index?Theme.mix(opt.pane,opt.textInk,.15):opt.accent}
                                    }
                                }
                            }
                        }
                    }
                    Txt {x:parent.width<118?7:16;y:109;height:33;text:opt.modelData;font.pixelSize:parent.width<105?12:14;font.weight:opt.chosen?Font.DemiBold:Font.Normal}
                    Rectangle {
                        width:17;height:17;radius:9;y:117;x:parent.width-(parent.width<118?26:34)
                        border.color:opt.chosen?Theme.brand:Theme.dim;border.width:opt.chosen?2:1;color:"transparent"
                        Rectangle {anchors.centerIn:parent;width:9;height:9;radius:5;visible:opt.chosen;color:Theme.brand}
                    }
                }
            }
        }
    }
    component ColourBlock:Card {
        id:block
        required property int which
        readonly property bool base:which===0
        readonly property color chosen:base?Theme.baseSurface:Theme.colors.base
        readonly property bool opened:picker.openSection===which
        property color before:chosen
        onOpenedChanged:if(opened)before=chosen
        Layout.fillWidth:true
        implicitHeight:contents.implicitHeight+36
        ColumnLayout {
            id:contents;x:parent.width<380?10:20;y:18;width:parent.width-2*x;spacing:16
            readonly property bool wrap:width<770
            readonly property bool slim:width<360
            RowLayout {
                Layout.fillWidth:true;spacing:contents.slim?4:12
                ColumnLayout {
                    Layout.preferredWidth:contents.width<570?75:169;Layout.minimumWidth:contents.width<570?70:145;spacing:4
                    Txt {text:block.base?"界面底色":"主题色";font.pixelSize:16;font.weight:Font.DemiBold}
                    Txt {visible:contents.width>=570;text:block.base?"背景、侧栏和卡片":"按钮、选中项和高亮文字";color:Theme.dim;font.pixelSize:13}
                }
                Item {Layout.fillWidth:true}
                Item {
                    id:inlinePresets;visible:!contents.wrap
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
                Rectangle {Layout.preferredWidth:1;Layout.preferredHeight:25;color:Theme.stroke;Layout.leftMargin:5;Layout.rightMargin:5;visible:!contents.wrap}
                Field {
                    id:hex;objectName:block.base?"surfaceCode":"accentCode"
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
                Btn {objectName:block.base?"customSurface":"customAccent";text:block.opened?"收起":"调色";symbol:block.opened?"up":"drops";size:15;kind:"normal";implicitHeight:36;implicitWidth:contents.slim?68:79
                    checked:block.opened;onClicked:picker.openSection=block.opened?-1:block.which}
            }
            Item {id:stackedPresets;visible:contents.wrap;Layout.fillWidth:true;implicitHeight:35}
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
                Rectangle {
                    visible:contents.width>570
                    Layout.fillWidth:true;Layout.preferredWidth:493;Layout.minimumWidth:260;implicitHeight:178
                    radius:12;color:Theme.bg;border.color:Theme.line
                    Row {
                        x:16;y:13;spacing:8
                        Icon {name:"monitor";size:16;tint:Theme.dim}
                        Txt {height:16;text:"实时预览";color:Theme.dim;font.pixelSize:12}
                    }
                    Rectangle {
                        anchors.left:parent.left;anchors.right:parent.right;anchors.margins:14
                        y:41;height:121;radius:10;color:Theme.card;border.color:Theme.stroke
                        Rectangle {
                            x:14;y:15;width:36;height:36;radius:11;color:Theme.selected
                            Icon {anchors.centerIn:parent;name:"film";size:20;tint:Theme.accent}
                        }
                        Column {x:62;y:12;spacing:3
                            Txt {text:"周末放映室";font.pixelSize:15;font.weight:Font.DemiBold}
                            Txt {text:"同步观影  ·  3 人在房间内";font.pixelSize:12;color:Theme.dim}
                        }
                        Rectangle {x:15;y:65;width:parent.width-30;height:4;radius:2;color:Theme.edge
                            Rectangle {width:parent.width*.61;height:4;radius:2;color:Theme.brand}
                        }
                        Row {
                            x:14;y:79;spacing:9
                            Btn {text:"继续观看";kind:"primary";symbol:"play";pixels:13;size:13;implicitHeight:30;rounding:8}
                            Btn {text:"查看详情";kind:"normal";pixels:13;implicitHeight:30;rounding:8}
                        }
                        Txt {visible:parent.width>300;anchors.right:parent.right;anchors.rightMargin:15;y:87;text:"01:06:12";color:Theme.dim;font.pixelSize:12}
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
    ColourBlock {which:0;visible:Theme.personal}
    ColourBlock {which:1}
    LogoColours {Layout.fillWidth:true}
}
