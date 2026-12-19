import QtQuick
import QtQuick.Layouts
import QtQuick.Controls.Basic
ColumnLayout {
    id:panel
    spacing:12
    property bool playing:true
    Card {
        Layout.fillWidth:true;implicitHeight:206
        ScreenLight {id:preview;x:60;width:parent.width-120;height:60;y:7;playing:panel.playing}
        Grid {
            y:72;columns:6;spacing:6;anchors.horizontalCenter:parent.horizontalCenter
            Repeater {
                model:18
                Seat {
                    required property int index
                    width:38;height:23;mine:index===14;nickname:mine?"我":index===15?"友":""
                }
            }
        }
        Row {
            anchors.bottom:parent.bottom;anchors.bottomMargin:8;anchors.horizontalCenter:parent.horizontalCenter
            Btn {text:panel.playing?"预览暂停":"预览播放";kind:"normal";onClicked:panel.playing=!panel.playing}
            Btn {text:"恢复默认";onClicked:{
                for(let pair of [["shape",1],["style",2],["radius",19],["curve",31],["glow",78],["seat",0x87909e],["screen",-1]])desk.uiValue("hall/"+pair[0],pair[1])
            }}
        }
    }
    component Tone:RowLayout {
        id:tone
        property string key
        property string label
        property color current
        property var list
        Layout.fillWidth:true;spacing:6
        Txt {text:tone.label;Layout.fillWidth:true}
        Repeater {
            model:tone.list
            delegate:Rectangle {
                required property int index
                required property string modelData
                implicitHeight:22;implicitWidth:22;radius:11;color:modelData
                border.width:tone.current.toString()===modelData?2:0;border.color:Theme.accent
                MouseArea {anchors.fill:parent;cursorShape:Qt.PointingHandCursor;onClicked:desk.uiValue("hall/"+tone.key,tone.key==="screen"&&parent.index===0?-1:parseInt(parent.modelData.substring(1),16))}
            }
        }
        Field {implicitWidth:100;text:tone.current.toString().toUpperCase();maximumLength:7
            validator:RegularExpressionValidator {regularExpression:/#[a-fA-F0-9]{6}/}
            onEditingFinished:{
                if(acceptableInput)desk.uiValue("hall/"+tone.key,parseInt(text.substring(1),16))
                text=Qt.binding(()=>tone.current.toString().toUpperCase())
            }}
    }
    component Knob:RowLayout {
        id:knob
        property string label
        property string key
        property int amount
        property int upper:100
        Layout.fillWidth:true
        Txt {text:knob.label;Layout.fillWidth:true}
        RangeBar {Layout.preferredWidth:Math.min(217,panel.width*.48);to:knob.upper;value:knob.amount;stepSize:1;onMoved:{desk.uiValue("hall/"+knob.key,value);value=Qt.binding(()=>knob.amount)}}
        Txt {text:knob.amount+"%";color:Theme.dim;Layout.preferredWidth:40}
    }
    Card {
        Layout.fillWidth:true;implicitHeight:items.implicitHeight+30
        ColumnLayout {
            id:items;x:17;y:15;width:parent.width-34;spacing:10
            Txt {text:"座椅与银幕";font.pixelSize:15}
            RowLayout {
                Layout.fillWidth:true
                Txt {text:"影厅风格";Layout.fillWidth:true}
                Combo {model:["简约","写实","弧形"];currentIndex:Theme.hallStyle;onActivated:{desk.uiValue("hall/style",currentIndex);currentIndex=Qt.binding(()=>Theme.hallStyle)}}
            }
            RowLayout {
                Layout.fillWidth:true
                Txt {text:"座椅形状";Layout.fillWidth:true}
                Combo {model:["切角","圆角","圆形"];currentIndex:Theme.shape;onActivated:{desk.uiValue("hall/shape",currentIndex);currentIndex=Qt.binding(()=>Theme.shape)}}
            }
            Knob {label:"圆角半径";key:"radius";upper:50;amount:Theme.radius;visible:Theme.shape===1}
            Tone {label:"座椅颜色";key:"seat";current:Theme.seat;list:["#87909e","#4a5361","#8d3545","#ad6933","#27665e","#36598b","#71538e","#9096a2"]}
            Tone {label:"银幕颜色";key:"screen";current:Theme.screenColor;list:[Theme.colors.screen,"#fff2df","#ff7c89","#ffe095","#67e3ba","#70bdff","#bd9aff","#f5f7ff"]}
            Knob {label:"银幕弧度";key:"curve";amount:Theme.curve}
            Knob {label:"播放时光晕";key:"glow";amount:Theme.glow}
        }
    }
}
