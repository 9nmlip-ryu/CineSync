import QtQuick
Item {
    id:tile
    property bool mine:false
    property bool hovered:false
    property bool talking:false
    // Arc hall: the seat turns toward the screen by this many degrees.
    property real tilt:0
    property string nickname
    property string person:nickname
    property var voiceMember:null
    property bool occupied:!!nickname
    readonly property bool round:Theme.shape===2
    readonly property color base:mine?Theme.brand:occupied?"#72dfb7":Theme.seat
    readonly property var palette:["#2f6f9f","#7a4f9a","#2f7d6d","#9a5a3a","#8a3f5c","#4f6a9a","#6b7d2f","#3f7f8f"]
    function hue(name){let h=0;for(let i=0;i<name.length;++i)h=(h*31+name.charCodeAt(i))>>>0;return palette[h%palette.length]}
    // Simple and realistic halls draw chairs with the name inside.
    Rectangle {
        id:chair
        visible:!Theme.arcHall
        anchors.centerIn:parent
        width:tile.round?Math.min(tile.width,tile.height):tile.width
        height:tile.round?width:tile.height
        radius:tile.round?width/2:Theme.shape===1?height*Theme.radius/100:2
        color:tile.occupied?tile.base:tile.hovered?Theme.selected:Theme.realistic?Qt.darker(tile.base,1.55):"transparent"
        border.color:tile.hovered?Theme.accent:tile.base
        Rectangle {visible:Theme.realistic;anchors.fill:parent;anchors.margins:2;radius:Math.max(1,parent.radius-1)
            gradient:Gradient {
                GradientStop {position:0;color:"#45ffffff"}
                GradientStop {position:0.33;color:"#07ffffff"}
                GradientStop {position:0.79;color:"#30000000"}
                GradientStop {position:0.83;color:"#0fffffff"}
                GradientStop {position:1;color:"#33000000"}
            }
        }
        Repeater {
            model:Theme.realistic&&!tile.round?2:0
            Rectangle {
                required property int index
                x:index?chair.width-4:-1;y:chair.height*.38;width:5;height:chair.height*.55
                radius:2;color:tile.base;border.color:Qt.darker(tile.base,1.15)
            }
        }
        Txt {anchors.centerIn:parent;width:parent.width-3;font.pixelSize:12;font.bold:true;color:tile.mine?Theme.brandText:"#07192e"
            horizontalAlignment:Text.AlignHCenter;text:tile.nickname}
    }
    // Arc hall: empty seats are faint chair outlines turned to the screen,
    // taken seats are avatars, and a speaker gets a green ring.
    Item {
        visible:Theme.arcHall&&!tile.occupied
        anchors.centerIn:parent;width:tile.width*.66;height:Math.min(tile.height*.62,width*.78)
        rotation:tile.tilt
        Rectangle {
            anchors.fill:parent;radius:Math.min(width,height)*.32
            color:tile.hovered?Theme.selected:"transparent"
            border.width:1.5;border.color:tile.hovered?Theme.accent:Qt.rgba(Theme.seat.r,Theme.seat.g,Theme.seat.b,.55)
        }
        Rectangle {
            x:2;width:parent.width-4;height:Math.max(3,parent.height*.16);y:parent.height-height;radius:height/2
            color:tile.hovered?Theme.accent:Qt.rgba(Theme.seat.r,Theme.seat.g,Theme.seat.b,.55)
        }
    }
    Rectangle {
        id:avatar
        visible:Theme.arcHall&&tile.occupied
        readonly property real size:Math.min(tile.width*.8,tile.height*1.05)
        anchors.centerIn:parent;width:size;height:size;radius:size/2
        color:tile.voiceMember?.uid||tile.voiceMember?.id!==undefined?Theme.avatarColor(tile.voiceMember,voice.info):tile.hue(tile.person)
        border.width:tile.talking?3:2
        border.color:tile.talking?Theme.green:tile.mine?Theme.brand:Qt.rgba(1,1,1,.18)
        Rectangle {
            visible:tile.talking;anchors.centerIn:parent;width:parent.width+10;height:width;radius:width/2
            color:"transparent";border.width:2;border.color:Theme.green;opacity:.35
        }
        Txt {anchors.centerIn:parent;text:tile.voiceMember?.uid||tile.voiceMember?.id!==undefined?Theme.avatarText(tile.voiceMember,voice.info):Theme.avatarText({name:tile.person},null);color:"#eef2f6";font.bold:true;font.pixelSize:Math.max(11,avatar.size*(text.length>1?.32:.4))}
    }
}
