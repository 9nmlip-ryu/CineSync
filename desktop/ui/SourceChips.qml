import QtQuick
import QtQuick.Controls.Basic

// What can be played: PotPlayer, the browser extension and the library, as quiet
// words beside the heading of the room form. In a side panel they stand below it.
Item {
    id:chips
    required property var shell
    property bool playerFound:false
    property bool leading:false                // from the left, for the side panel
    property real room:width
    signal checkPlayer()
    readonly property bool library:!!shell?.hasLibrary
    readonly property var rows:[
        {key:"player",ready:playerFound,text:playerFound?"PotPlayer":"PotPlayer 未找到",brief:"PotPlayer"},
        {key:"web",ready:webPlayer.linked,text:"浏览器扩展 "+(webPlayer.linked?"已连接":"未连接"),brief:"浏览器扩展"},
        {key:"library",ready:library,text:library?"影视库 "+(desk.workspace?.movies?.length||0)+" 部":"影视库 未启用",brief:"影视库"}]
    FontMetrics {id:metrics;font.pixelSize:Theme.textSmall}
    function wide(text){return Math.ceil(metrics.advanceWidth(text))+31}
    function sum(key){return rows.reduce((n,r)=>n+wide(r[key])+2,-2)}
    // The states go first, then all of them. The colour still tells what is ready.
    readonly property bool full:sum("text")<=room
    readonly property bool fits:full||sum("brief")<=room
    readonly property var places:{
        const key=full?"text":"brief",list=[];let x=leading?0:room-sum(key)
        for(const r of rows){const w=wide(r[key]);list.push({x:x,w:w});x+=w+2}
        return list
    }
    implicitHeight:fits?28:0
    function open(key){
        if(key==="player"){desk.action("player");checkPlayer()}
        else if(key==="web")shell.preferences(13)
        else if(library)shell.openPage(0)
        else shell.preferences(11)
    }
    Repeater {
        model:3
        delegate:AbstractButton {
            id:chip
            required property int index
            readonly property var row:chips.rows[index]
            readonly property var place:chips.places[index]
            visible:chips.fits;x:place.x;width:place.w;height:28
            hoverEnabled:true;text:chips.full?row.text:row.brief
            Accessible.name:row.text
            ToolTip.visible:hovered&&!chips.full;ToolTip.delay:650;ToolTip.text:row.text
            HoverHandler {cursorShape:Qt.PointingHandCursor}
            onClicked:chips.open(row.key)
            background:Rectangle {
                radius:9;color:chip.hovered?Theme.hover:"transparent"
                border.width:chip.visualFocus?1:0;border.color:Theme.accent
                Behavior on color {ColorAnimation {duration:Theme.fast}}
            }
            contentItem:Item {
                Rectangle {x:8;width:7;height:7;radius:3.5;anchors.verticalCenter:parent.verticalCenter;color:chip.row.ready?Theme.green:"#dca344"}
                Txt {x:22;height:parent.height;text:chip.text;font.pixelSize:Theme.textSmall;color:chip.hovered?Theme.ink:Theme.dim}
            }
        }
    }
}
