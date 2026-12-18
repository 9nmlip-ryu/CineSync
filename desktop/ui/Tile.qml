import QtQuick
Card {
    id:tile
    required property var board
    required property int slot
    required property bool collapsed
    property real natural:400
    property string sizeKey:board.prefix+"-size-"+slot
    property int custom:Number(desk.preferenceText("layout/"+sizeKey))||0
    readonly property int lower:slot===1?300:natural
    function restore(){custom=0;desk.layoutValue(sizeKey,0)}
    parent:board.lane(slot)
    width:Math.max(280,parent?parent.width:0)
    visible:!board.excluded[slot-1]
    clip:true
    y:board.extent(board.orderOf(slot),slot)
    height:collapsed?52:custom?Math.max(lower,custom):slot!==1?natural:Math.max(315,board.height-(board.orderOf(slot).length>1?board.orderOf(slot).filter(i=>i!==1).reduce((h,i)=>h+(board.tiles[i-1]?board.tiles[i-1].height+10:0),0):0))
    opacity:board.dragging===slot?.42:1
    border.color:board.editing?Theme.accent:Theme.stroke
    Behavior on y {enabled:!board.dragging&&!board.resizing&&!board.single;NumberAnimation{duration:Theme.layoutMotion;easing.type:Easing.OutCubic}}
    Behavior on height {enabled:!board.editing&&!board.resizing&&visible;NumberAnimation{duration:Theme.layoutMotion;easing.type:Easing.OutCubic}}
    Behavior on opacity {NumberAnimation{duration:Theme.motion;easing.type:Easing.OutCubic}}
    MouseArea {
        id:headerDrag;objectName:"moveCard"+tile.slot
        width:parent.width;height:42;z:42
        visible:tile.board.editing&&!tile.board.single
        preventStealing:true;cursorShape:Qt.SizeAllCursor
        Rectangle {
            anchors.centerIn:parent;width:34;height:27;color:Theme.selected;radius:6
            Icon {name:"drag";anchors.centerIn:parent;tint:Theme.accent}
        }
        onPressed:m=>{
            tile.board.ghost=mapToItem(tile.board,m.x,m.y)
            tile.board.dragging=tile.slot
            const ticket=++tile.board.token
            const ratio=Math.min(.85,285/tile.width,300/tile.height)
            tile.grabToImage(result=>{
                if(tile.board.dragging===tile.slot&&ticket===tile.board.token)tile.board.snapshot=result
            },Qt.size(Math.ceil(tile.width*ratio),Math.ceil(tile.height*ratio)))
        }
        onPositionChanged:m=>{if(pressed)tile.board.ghost=mapToItem(tile.board,m.x,m.y)}
        onReleased:tile.board.drop()
        onCanceled:tile.board.dragging=0
    }
    Split {
        objectName:"sizeCard"+tile.slot
        visible:tile.board.editing&&!tile.collapsed
        width:parent.width-22;x:11;anchors.bottom:parent.bottom;height:12;z:42;line:false
        onMoved:delta=>tile.custom=Math.max(tile.lower,Math.min(tile.height+delta,1600))
        onFinished:desk.layoutValue(tile.sizeKey,tile.custom)
        onReset:tile.restore()
    }
}
