import QtQuick
import QtQuick.Controls.Basic
ComboBox {
    id: combo
    implicitHeight:34;implicitWidth:210
    property int limit:260                     // the tallest list
    property bool tight:false                  // very little room: keep it for the words
    leftPadding:tight?8:12;rightPadding:tight?19:25;hoverEnabled:true
    contentItem:Txt {text:combo.displayText}
    background:Rectangle{color:combo.hovered?Theme.hover:Theme.btn;border.color:combo.visualFocus?Theme.accent:Theme.edge;radius:10}
    indicator: Icon {name:"down";size:14;tint:Theme.dim;x:combo.width-(combo.tight?17:23);anchors.verticalCenter:parent.verticalCenter}
    delegate:ItemDelegate {
        required property int index
        width:combo.width-10;height:33
        contentItem:Txt {text:combo.textAt(index);color:highlighted?Theme.accent:Theme.ink}
        highlighted:combo.highlightedIndex===index
        background:Rectangle {radius:6;color:parent.highlighted?Theme.selected:"transparent"}
    }
    popup:Popup {
        y:combo.height+2;width:combo.width;padding:5
        enter:Transition {NumberAnimation{property:"opacity";from:0;to:1;duration:Theme.motion;easing.type:Easing.OutCubic}}
        exit:Transition {NumberAnimation{property:"opacity";to:0;duration:Theme.fast;easing.type:Easing.InCubic}}
        implicitHeight:Math.min(combo.limit,contentItem.implicitHeight+10)
        contentItem:ListView {
            implicitHeight:contentHeight;clip:true;model:combo.delegateModel;currentIndex:combo.highlightedIndex
            ScrollBar.vertical:Scroll {interactive:true}
        }
        background:Rectangle{color:Theme.card;radius:9;border.color:Theme.edge}
    }
}
