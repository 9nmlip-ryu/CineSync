import QtQuick
QtObject {
    id:pos
    required property real w
    required property real h
    property real top:0
    property real bottom:0
    property bool dragging:false
    property point start
    property point at
    property point grab
    readonly property bool right:dragging?at.x>w/2:desk.interaction.right
    readonly property real level:desk.interaction.level
    readonly property real cx:dragging?at.x:right?w-40:40
    readonly property real cy:dragging?at.y:Math.min(h-bottom-30,Math.max(top?top+24:30,h*level))
    readonly property string caption:(right?"右侧":"左侧")+" · "+(level<.38?"靠上":level>.60?"靠下":"中间")
    signal began()
    signal finished(bool cancelled)
    function save(side,value){
        desk.configureInteraction("right",side)
        desk.configureInteraction("level",Math.max(.15,Math.min(.8,value)))
    }
    function press(x,y){
        start=Qt.point(x,y);grab=Qt.point(x-cx,y-cy)
    }
    function move(x,y){
        if(!dragging&&Math.hypot(x-start.x,y-start.y)<6)return
        at=Qt.point(Math.max(20,Math.min(w-20,x-grab.x)),Math.max(20,Math.min(h-20,y-grab.y)))
        if(!dragging){dragging=true;began()}
    }
    function release(cancelled){
        if(!dragging)return false
        if(!cancelled){
            let v=at.y/h
            for(const snap of [.26,.50,.70])if(Math.abs(v-snap)*h<9){v=snap;break}
            save(right,v)
        }
        dragging=false;finished(cancelled);return true
    }
}
