import QtQuick
import QtQuick.Layouts
Item {
    id:editor;implicitHeight:235
    property int slot:0
    readonly property var marks:desk.interaction.marks
    readonly property var all:["🍿","🍅","😂","👏","😮","😭","😱","❤️","🔥","🎉","👍","👎","🤔","😴","🤫","🙈","🤯","🥹","😡","💔","💐","🥚","☕","🍻","👻","💀","🚀","💯"]
    function replace(i,mark){
        let list=Array.from(marks),other=list.indexOf(mark)
        if(other>=0)list[other]=list[i]
        list[i]=mark;desk.configureInteraction("marks",list)
    }
    function shift(n,swap){
        const next=Math.max(0,Math.min(7,slot+n))
        if(swap)replace(next,marks[slot])
        slot=next
    }
    Keys.onPressed:e=>{
        if([Qt.Key_Left,Qt.Key_Right,Qt.Key_Up,Qt.Key_Down].includes(e.key)){
            shift(e.key===Qt.Key_Left||e.key===Qt.Key_Up?-1:1,!!(e.modifiers&Qt.ShiftModifier));e.accepted=true
        }
    }
    RowLayout {
        width:parent.width;height:34
        Txt {text:"快捷表情";font.bold:true;Layout.fillWidth:true}
        Btn {text:"恢复默认";onClicked:desk.configureInteraction("marks",editor.all.slice(0,8))}
    }
    Row {
        y:40;width:parent.width
        Repeater {
            model:8
            Rectangle {
                required property int index
                width:editor.width/8;height:38;radius:8
                color:editor.slot===index?Theme.selected:Theme.field
                border.color:editor.slot===index?Theme.accent:Theme.edge
                z:drag.pressed?2:0
                Txt {id:face;x:(parent.width-width)/2+drag.offset;y:5;text:editor.marks[index];font.pixelSize:Math.min(22,parent.width*.72)}
                MouseArea {
                    id:drag;anchors.fill:parent;property real offset:0;property real start:0
                    onPressed:m=>{editor.slot=index;editor.forceActiveFocus();start=m.x}
                    onPositionChanged:m=>{if(pressed)offset=m.x-start}
                    onCanceled:offset=0
                    onReleased:{editor.shift(Math.round(offset/width),true);offset=0}
                }
            }
        }
    }
    Grid {
        columns:7;y:89
        Repeater {
            model:editor.all
            Btn {
                required property string modelData
                width:editor.width/7;height:36;pixels:Math.min(22,width*.72);text:modelData
                focusPolicy:Qt.NoFocus;onClicked:editor.replace(editor.slot,modelData)
            }
        }
    }
}
