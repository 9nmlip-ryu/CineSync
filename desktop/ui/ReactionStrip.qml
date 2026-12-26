import QtQuick
import QtQuick.Controls.Basic
Row {
    id:strip;required property var page
    property bool keyboard:false
    property bool inlineEdit:false
    signal edit(int slot)
    readonly property var marks:desk.interaction.marks
    height:36;spacing:4
    function modify(i){
        if(inlineEdit)edit(i)
        else {const e=editor.need();e.marks.slot=i;e.open();e.marks.forceActiveFocus()}
    }
    function send(i){
        if(!enabled||!visible||!screening.interact(marks[i]))return
        choices.itemAt(i)?.bounce()
    }
    Repeater {
        id:choices;model:8
        Rectangle {
            required property int index
            width:(strip.width-32)/9;height:36;radius:8;color:touch.containsMouse?Theme.hover:Theme.btn
            function bounce(){if(!Theme.still)pulse.restart()}
            Txt {
                id:emoji;anchors.centerIn:parent;text:strip.marks[index];font.pixelSize:Math.min(22,parent.width*.82)
                SequentialAnimation on scale {
                    id:pulse;running:false
                    NumberAnimation {to:.82;duration:50}
                    NumberAnimation {to:1.1;duration:95;easing.type:Easing.OutCubic}
                    NumberAnimation {to:1;duration:85}
                }
            }
            Txt {anchors.right:parent.right;anchors.bottom:parent.bottom;text:index+1;visible:strip.keyboard;font.pixelSize:10;color:Theme.accent}
            MouseArea {id:touch;anchors.fill:parent;hoverEnabled:true;acceptedButtons:Qt.LeftButton|Qt.RightButton
                onClicked:m=>{if(m.button===Qt.RightButton)strip.modify(index);else strip.send(index)}}
        }
    }
    Btn {width:(strip.width-32)/9;height:36;text:"✎";pixels:20;focusPolicy:Qt.NoFocus;onClicked:strip.modify(0)}
    Later {
        id:editor;owner:strip
        Popup {
            readonly property alias marks:chooser
            popupType:Popup.Item;padding:8;margins:0
            width:Math.min(strip.width+12,370);height:Math.min(251,Overlay.overlay?.height||251)
            background:Rectangle{color:Theme.card;radius:10;border.color:Theme.line}
            QuickMarks {id:chooser;anchors.fill:parent}
        }
    }
}
