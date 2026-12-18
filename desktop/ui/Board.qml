import QtQuick
import QtQuick.Controls.Basic
Item {
    id:board
    required property var tiles
    required property var excluded
    property bool editing:false
    property bool reverse:false
    // Default arrangement: tile 1 alone on the left, the rest on the right ("9" splits the lanes).
    property string prefix:"hall-v4"
    property var labels:["","聊天","影厅与成员","定时与对齐"]
    property int narrowest:340
    readonly property string all:tiles.map((t,i)=>String(i+1)).join("")
    readonly property string fallback:"19"+all.slice(1)
    property real desired:Number(desk.preferenceText("layout/"+prefix+"-width"))||narrowest
    property string stored:desk.preferenceText("layout/"+prefix+"-order")
    readonly property string order:stored.length===all.length+1&&stored.split("").sort().join("")===(all+"9").split("").sort().join("")?stored:fallback
    readonly property bool single:width<720
    readonly property var leftItems:arrange(0)
    readonly property var rightItems:arrange(1)
    readonly property bool doubleLane:!single&&(editing||(leftItems.length&&rightItems.length))
    readonly property bool resizing:resizePause.running
    onWidthChanged:resizePause.restart()
    onHeightChanged:resizePause.restart()
    Timer {id:resizePause;interval:180}
    readonly property int laneWidth:doubleLane?Math.min(width-317,Math.max(narrowest,desired)):width
    property int dragging:0
    property point ghost
    property var snapshot:null
    property int token:0
    onDraggingChanged:if(!dragging)snapshot=null
    readonly property bool inBounds:dragging>0&&ghost.x>=0&&ghost.y>=0&&ghost.x<width&&ghost.y<height&&!single
    readonly property var targetLane:ghost.x>first.width?second:first
    readonly property real insertAt:{
        if(!inBounds)return 0
        let y=-targetLane.contentY
        for(let id of targetLane.ids){
            let tile=tiles[id-1]
            if(id===dragging)continue
            if(tile.y+tile.height*.5>ghost.y+targetLane.contentY)return Math.max(0,tile.y-targetLane.contentY-5)
            y=tile.y+tile.height-targetLane.contentY+5
        }
        return Math.min(height-4,Math.max(0,y))
    }
    function arrange(col){
        let keys=single?(col?"":all):order.split("9")[reverse?1-col:col]
        return keys.split("").map(v=>Number(v)).filter(n=>!excluded[n-1])
    }
    function lane(id){return leftItems.includes(id)?first.contentItem:second.contentItem}
    function orderOf(id){return leftItems.includes(id)?leftItems:rightItems}
    function extent(ids,stop){
        let y=0
        for(let id of ids){
            if(id===stop)break
            let item=tiles[id-1]
            if(item)y+=item.height+10
        }
        return y
    }
    function drop(){
        let code=dragging
        dragging=0
        if(single||!code||ghost.y<0||ghost.y>height||ghost.x<0||ghost.x>width)return
        let col=ghost.x>first.width?1:0,lane=col?second:first
        let parts=order.replace(String(code),"").split("9")
        let index=reverse?1-col:col
        let keys=parts[index].split("")
        let next=keys.findIndex(k=>{
            let item=tiles[Number(k)-1]
            return !excluded[Number(k)-1]&&item.y+item.height*.5>ghost.y+lane.contentY
        })
        keys.splice(next<0?keys.length:next,0,String(code))
        parts[index]=keys.join("")
        stored=parts.join("9")
        desk.layoutValue(prefix+"-order",Number(stored))
    }
    function reset(){
        editing=false;desired=narrowest;stored=fallback
        desk.layoutValue(prefix+"-order",Number(fallback))
        desk.layoutValue(prefix+"-width",narrowest)
        for(let item of tiles)item.restore()
        first.contentY=0;second.contentY=0
    }
    component Lane:Flickable {
        id:lane
        required property var ids
        height:board.height;contentWidth:width
        contentHeight:Math.max(height,board.extent(ids,-1)-10)
        clip:true;boundsBehavior:Flickable.StopAtBounds
        ScrollBar.vertical:Scroll {interactive:true;width:7}
        Txt {visible:!lane.ids.length&&board.editing;anchors.centerIn:parent;text:"拖动卡片到此处";color:Theme.dim}
    }
    Lane {
        id:first;objectName:"leftHallLane";ids:board.leftItems
        width:board.doubleLane?board.width-board.laneWidth-12:board.leftItems.length?board.width:0
    }
    Lane {
        id:second;ids:board.rightItems;x:board.doubleLane?first.width+12:0
        width:board.doubleLane?board.laneWidth:first.width?0:board.width
    }
    Split {
        horizontal:true;line:false;visible:board.doubleLane
        x:first.width;width:12;height:parent.height
        objectName:"theaterDivider"
        opacity:pressed||containsMouse||board.editing?1:0
        onMoved:delta=>board.desired=Math.min(board.width-317,Math.max(board.narrowest,board.laneWidth-delta))
        onFinished:desk.layoutValue(board.prefix+"-width",board.desired)
        onReset:{board.desired=board.narrowest;desk.layoutValue(board.prefix+"-width",board.narrowest)}
    }
    Rectangle {
        visible:board.inBounds;z:98;radius:2;color:Theme.accent
        width:board.targetLane.width-16;x:board.targetLane.x+8;height:3;y:board.insertAt
        Behavior on y {NumberAnimation {duration:Theme.fast;easing.type:Easing.OutCubic}}
    }
    Rectangle {
        visible:!!board.dragging;z:99;radius:10;opacity:.94
        width:board.snapshot?image.implicitWidth+2:133;height:board.snapshot?image.implicitHeight+2:44
        x:Math.max(0,Math.min(board.width-width,board.ghost.x-width/2));y:board.ghost.y-22
        color:Theme.selected;border.color:Theme.accent
        Image {id:image;x:1;y:1;source:board.snapshot?board.snapshot.url:"";cache:false}
        Txt {visible:!board.snapshot;anchors.centerIn:parent;color:Theme.accent;text:board.labels[board.dragging]||""}
    }
}
