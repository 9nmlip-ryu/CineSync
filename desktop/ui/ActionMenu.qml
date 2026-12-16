import QtQuick
import QtQuick.Controls.Basic

Menu {
    padding:5
    background:Rectangle {radius:9;color:Theme.card;border.color:Theme.edge}
    enter:Transition {
        NumberAnimation {property:"opacity";from:0;to:1;duration:Theme.motion;easing.type:Easing.OutCubic}
        NumberAnimation {property:"scale";from:.985;to:1;duration:Theme.motion;easing.type:Easing.OutCubic}
    }
    exit:Transition {NumberAnimation {property:"opacity";to:0;duration:Theme.fast;easing.type:Easing.InCubic}}
}
