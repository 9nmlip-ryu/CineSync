import QtQuick
import QtQuick.Controls.Basic
Slider {
    id: bar
    padding:0;implicitHeight:19;implicitWidth:160;hoverEnabled:true
    opacity:enabled?1:.55
    background: Rectangle {
        height:5;radius:2.5;y:(parent.height-height)/2;width:bar.width
        color:Theme.day?"#ced6e0":"#41454d"
        Rectangle {height:5;radius:2.5;width:bar.visualPosition*parent.width;color:Theme.brand}
    }
    handle: Rectangle {
        x:bar.visualPosition*(bar.width-width);y:(bar.height-height)/2;width:13;height:13;radius:7
        color:bar.hovered||bar.visualFocus?Theme.bright:"#eef5ff"
        border.color:Theme.day?Theme.edge:"transparent"
    }
}
