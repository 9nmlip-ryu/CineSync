import QtQuick
import CineSync.Frames 1.0

// The logo at rest: the icon without a tile, with the drawn name beside it.
LogoPicture {
    property color surface:Theme.card
    property bool named:true
    readonly property var paint:Theme.logoColors(surface)
    part:named?"both":"icon";icon:30;letters:18;gap:letters*.2
    green:paint.green;blue:paint.blue;blend:paint.blend;ink:paint.ink
    implicitWidth:Math.ceil(icon+(named?gap+letters*3.06:0));implicitHeight:Math.ceil(Math.max(icon,letters*1.06))
    Accessible.role:Accessible.Graphic;Accessible.name:"M&C"
}
