import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts

// Colours of the logo in the title bar and in 关于与更新.
Card {
    id:block;objectName:"logoColours"
    readonly property var paint:Theme.logoColors(Theme.side)
    readonly property bool faint:Math.min(Theme.contrast(paint.green,Theme.side),Theme.contrast(paint.blue,Theme.side))<2.4
    function choose(tint,mono){desk.logoStyle(tint,tint===2&&!mono?"#3b87f2":mono)}
    implicitHeight:rows.implicitHeight+36
    ColumnLayout {
        id:rows;x:parent.width<380?10:20;y:18;width:parent.width-2*x;spacing:14
        GridLayout {
            columns:rows.width<520?1:3;columnSpacing:12;rowSpacing:10;Layout.fillWidth:true
            ColumnLayout {
                spacing:4;Layout.fillWidth:true
                Txt {text:"标志颜色";font.pixelSize:16;font.weight:Font.DemiBold}
                Txt {text:"标题栏和关于页里的 M&C";color:Theme.dim;font.pixelSize:13}
            }
            Rectangle {
                Layout.preferredWidth:sample.width+28;Layout.preferredHeight:46;radius:Theme.cornerControl;color:Theme.side;border.color:Theme.line
                Logo {id:sample;anchors.centerIn:parent;surface:Theme.side}
            }
            Row {
                spacing:6
                Repeater {
                    model:["原来的颜色","单色","单色带深浅"]
                    Btn {
                        required property int index
                        required property string modelData
                        objectName:"logoTint"+index;text:modelData;kind:checked?"outline":"normal";pixels:13
                        checked:Theme.logoTint===index;onClicked:block.choose(index,Theme.logoMono)
                    }
                }
            }
        }
        Flow {
            visible:Theme.logoTint>0;Layout.fillWidth:true;spacing:9
            Btn {
                objectName:"logoText";visible:Theme.logoTint===1;text:"跟文字一样";kind:checked?"outline":"normal";pixels:13;height:32
                checked:!Theme.logoMono;onClicked:block.choose(1,"")
            }
            Repeater {
                model:["#ffffff","#14181f","#22b573","#3b87f2","#2f9eb3","#f2b84b","#ef7d6c","#a98bf0"]
                AbstractButton {
                    id:dot
                    required property int index
                    required property string modelData
                    readonly property bool active:Theme.logoMono===modelData
                    objectName:"logoColour"+index;width:32;height:32;hoverEnabled:true
                    Accessible.name:modelData;ToolTip.visible:hovered;ToolTip.text:modelData.toUpperCase();ToolTip.delay:450
                    onClicked:block.choose(Theme.logoTint,modelData)
                    HoverHandler {cursorShape:Qt.PointingHandCursor}
                    background:Rectangle {
                        radius:16;color:"transparent";border.width:2;border.color:dot.active||dot.visualFocus?Theme.accent:dot.hovered?Theme.dim:"transparent"
                        Rectangle {anchors.centerIn:parent;width:24;height:24;radius:12;color:dot.modelData;border.color:Theme.edge}
                    }
                }
            }
            Field {
                id:code;objectName:"logoCode";width:104;height:32
                text:Theme.logoMono.toUpperCase();placeholderText:"#RRGGBB";maximumLength:7
                font.family:"Consolas";font.pixelSize:14
                validator:RegularExpressionValidator {regularExpression:/#?[0-9a-fA-F]{6}/}
                onEditingFinished:{
                    if(acceptableInput)block.choose(Theme.logoTint,"#"+text.replace("#","").toLowerCase())
                    text=Qt.binding(()=>Theme.logoMono.toUpperCase())
                }
            }
        }
        Txt {
            objectName:"logoFaint";visible:block.faint;Layout.fillWidth:true;wrapMode:Text.Wrap;font.pixelSize:13;color:Theme.dim
            text:Theme.logoTint?"这个颜色跟背景太接近，看不清，换一个会更好。":"绿色或蓝色跟背景太接近，看不清，可以改成单色。"
        }
    }
}
