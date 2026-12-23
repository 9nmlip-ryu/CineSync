import QtQuick
import QtQuick.Controls.Basic
Popup {
    id:opts;objectName:"interactionOptions";popupType:Popup.Item;focus:true;padding:10;margins:0
    width:Math.min(360,parent.width);height:Math.min(form.implicitHeight+20,360)
    background:Rectangle {color:Theme.card;radius:12;border.color:Theme.stroke}
    Flickable {
        anchors.fill:parent;clip:true;contentHeight:form.implicitHeight
        StylePanel {id:form;width:parent.width}
    }
}
