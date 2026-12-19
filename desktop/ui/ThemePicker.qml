import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts

Card {
    id: picker
    objectName:"themePicker"
    implicitHeight:rows.implicitHeight+28
    property bool editing:false
    readonly property var presets:[
        ["蓝色","#5aa7ff"],["青色","#32bfd0"],["薄荷绿","#45c994"],
        ["紫色","#a38aff"],["玫红","#f279a5"],["暖橙","#ff903f"]
    ]
    property real saturation:0
    property real brightness:1
    readonly property color sample:Qt.hsva(hue.value,saturation,brightness,1)
    function select(hex,custom) {
        if(desk.setThemeColor(hex,custom))editing=false
    }
    function loadColor(hex) {
        const c=Qt.color(hex)
        if(c.hsvHue>=0)hue.value=c.hsvHue
        saturation=c.hsvSaturation
        brightness=c.hsvValue
    }
    function start() {
        const hex=Theme.colors.custom||Theme.colors.base
        loadColor(hex)
        code.text=hex.toUpperCase()
        editing=true
    }
    function updateHex() {code.text=sample.toString().toUpperCase()}
    function apply() {
        if(code.acceptableInput)select("#"+code.text.replace("#",""),true)
    }
    ColumnLayout {
        id:rows;x:17;y:14;width:parent.width-34;spacing:9
        RowLayout {
            Layout.fillWidth:true
            Txt {text:"主题色";font.pixelSize:15}
            Txt {text:Theme.colors.base.toUpperCase();font.pixelSize:12;color:Theme.dim;Layout.fillWidth:true}
            Btn {text:"恢复默认";ink:Theme.accent;implicitHeight:26;pixels:13
                objectName:"resetAccent";onClicked:picker.select(picker.presets[0][1],false)}
        }
        RowLayout {
            Layout.fillWidth:true;spacing:width<430?5:10
            Repeater {
                model:Theme.colors.custom?picker.presets.concat([["上次自定义",Theme.colors.custom]]):picker.presets
                AbstractButton {
                    id:choice
                    required property var modelData
                    required property int index
                    objectName:"preset"+index
                    readonly property bool chosen:Theme.colors.base===modelData[1]
                    implicitWidth:34;implicitHeight:34;hoverEnabled:true
                    Accessible.name:modelData[0];Accessible.checked:chosen
                    ToolTip.visible:hovered;ToolTip.delay:300;ToolTip.text:modelData[0]
                    HoverHandler {cursorShape:Qt.PointingHandCursor}
                    onClicked:picker.select(modelData[1],false)
                    background:Rectangle {
                        radius:width/2;color:"transparent"
                        border.width:2;border.color:choice.visualFocus?Theme.ink:choice.chosen?Theme.accent:"transparent"
                        Behavior on border.color {ColorAnimation{duration:Theme.fast}}
                        Rectangle {
                            anchors.centerIn:parent;width:choice.hovered&&!choice.chosen?30:24;height:width
                            radius:width/2;color:choice.modelData[1];border.color:Theme.edge
                            Behavior on width {NumberAnimation{duration:Theme.fast}}
                        }
                    }
                }
            }
            Item {Layout.fillWidth:true}
            Btn {objectName:"customAccent";text:"自定义";symbol:picker.editing?"down":"right";size:14
                kind:"normal";checked:picker.editing
                onClicked:if(picker.editing)picker.editing=false;else picker.start()}
        }
        RowLayout {
            id:editor
            visible:picker.editing;Layout.fillWidth:true;Layout.topMargin:3;spacing:14
            onVisibleChanged:if(visible)fade.restart()
            NumberAnimation {id:fade;target:editor;property:"opacity";from:0;to:1;duration:Theme.motion}
            ColumnLayout {
                Layout.fillWidth:true;Layout.minimumWidth:140;Layout.preferredWidth:300;spacing:6
                Rectangle {
                    id:plane;objectName:"accentPlane"
                    Layout.fillWidth:true;implicitHeight:108;radius:6
                    activeFocusOnTab:true
                    Accessible.name:"饱和度和亮度";Accessible.role:Accessible.Slider
                    gradient:Gradient {
                        orientation:Gradient.Horizontal
                        GradientStop {position:0;color:"white"}
                        GradientStop {position:1;color:Qt.hsva(hue.value,1,1,1)}
                    }
                    Rectangle {
                        anchors.fill:parent;radius:parent.radius
                        gradient:Gradient {
                            GradientStop {position:0;color:"#00000000"}
                            GradientStop {position:1;color:"black"}
                        }
                        border.color:plane.activeFocus?Theme.accent:"transparent"
                    }
                    Rectangle {
                        x:picker.saturation*plane.width-6;y:(1-picker.brightness)*plane.height-6
                        width:12;height:12;radius:6;color:"transparent";border.color:"white";border.width:2
                        Rectangle {anchors.fill:parent;anchors.margins:-1;radius:6;color:"transparent";border.color:"#7f000000"}
                    }
                    function movePoint(s,v) {
                        picker.saturation=Math.max(0,Math.min(1,s))
                        picker.brightness=Math.max(0,Math.min(1,v))
                        picker.updateHex()
                    }
                    Keys.onLeftPressed:movePoint(picker.saturation-.01,picker.brightness)
                    Keys.onRightPressed:movePoint(picker.saturation+.01,picker.brightness)
                    Keys.onUpPressed:movePoint(picker.saturation,picker.brightness+.01)
                    Keys.onDownPressed:movePoint(picker.saturation,picker.brightness-.01)
                    MouseArea {
                        anchors.fill:parent;cursorShape:Qt.CrossCursor;preventStealing:true
                        onPressed:m=>{plane.forceActiveFocus();plane.movePoint(m.x/width,1-m.y/height)}
                        onPositionChanged:m=>{if(pressed)plane.movePoint(m.x/width,1-m.y/height)}
                    }
                }
                Slider {
                    id:hue;objectName:"accentHue";Layout.fillWidth:true;implicitHeight:22;padding:0
                    Accessible.name:"色相"
                    onMoved:picker.updateHex()
                    background:Rectangle {
                        width:parent.width;height:10;y:6;radius:5
                        gradient:Gradient {
                            orientation:Gradient.Horizontal
                            GradientStop {position:0;color:"#ff0000"}
                            GradientStop {position:1/6;color:"#ffff00"}
                            GradientStop {position:2/6;color:"#00ff00"}
                            GradientStop {position:3/6;color:"#00ffff"}
                            GradientStop {position:4/6;color:"#0000ff"}
                            GradientStop {position:5/6;color:"#ff00ff"}
                            GradientStop {position:1;color:"#ff0000"}
                        }
                    }
                    handle:Rectangle {
                        x:hue.visualPosition*(hue.width-width);y:3;width:16;height:16;radius:8
                        color:Qt.hsva(hue.value,1,1,1);border.color:"white";border.width:2
                    }
                }
            }
            ColumnLayout {
                Layout.minimumWidth:146;Layout.maximumWidth:146;spacing:8
                Rectangle {Layout.fillWidth:true;implicitHeight:48;radius:6;color:picker.sample;border.color:Theme.edge}
                Field {
                    id:code;objectName:"accentCode";Layout.fillWidth:true;implicitWidth:145
                    Accessible.name:"十六进制颜色";maximumLength:7;placeholderText:"#RRGGBB"
                    validator:RegularExpressionValidator {regularExpression:/#?[0-9a-fA-F]{6}/}
                    onTextEdited:if(acceptableInput)picker.loadColor("#"+text.replace("#",""))
                    onAccepted:picker.apply()
                }
                RowLayout {
                    Layout.fillWidth:true;spacing:6
                    Btn {text:"取消";kind:"normal";Layout.fillWidth:true;onClicked:picker.editing=false}
                    Btn {objectName:"applyAccent";text:"应用";kind:"primary";enabled:code.acceptableInput
                        Layout.fillWidth:true;onClicked:picker.apply()}
                }
            }
        }
    }
}
