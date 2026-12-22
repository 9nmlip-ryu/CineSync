import QtQuick
import QtQuick.Controls.Basic
Popup {
    id:layer;required property var view
    property real desiredWidth:300
    property real desiredHeight:224
    property real atX:0
    property real atY:0
    parent:view;popupType:Popup.Item;focus:true;modal:false;dim:false
    padding:8;margins:-1
    width:Math.max(1,Math.min(desiredWidth,(view?.width||0)-12))
    height:Math.max(1,Math.min(desiredHeight,(view?.height||0)-12))
    x:Math.max(6,Math.min((view?.width||0)-width-6,atX-width/2))
    y:Math.max(6,Math.min((view?.height||0)-height-6,atY-height>6?atY-height-2:atY+3))
    function present(px,py){
        if(!view||view.height<40)return
        atX=px;atY=py;open()
    }
    background:Rectangle {color:Theme.card;border.color:Theme.edge;radius:12}
    enter:Transition {
        enabled:!Theme.still
        NumberAnimation {property:"opacity";from:0;to:1;duration:Theme.motion;easing.type:Easing.OutCubic}
        NumberAnimation {property:"scale";from:.985;to:1;duration:Theme.motion;easing.type:Easing.OutCubic}
    }
    exit:Transition {enabled:!Theme.still;NumberAnimation {property:"opacity";to:0;duration:110;easing.type:Easing.InCubic}}
    Connections {target:layer.view;function onVisibleChanged(){if(!layer.view?.visible)layer.close()}}
}
