import QtQuick
import QtQuick.Controls.Basic

// What can be played: PotPlayer, the browser extension and the library.
// Below the room form, or as a compact row beside its heading.
Item {
    id:chips
    required property var shell
    property bool compact:false
    property bool playerFound:false
    property real room:width
    signal checkPlayer()
    readonly property bool library:!!shell?.hasLibrary
    readonly property var rows:[
        {key:"player",ready:playerFound,text:playerFound?"PotPlayer":"PotPlayer 未找到",brief:"PotPlayer"},
        {key:"web",ready:webPlayer.linked,text:"浏览器扩展 "+(webPlayer.linked?"已连接":"未连接"),brief:"浏览器扩展"},
        {key:"library",ready:library,text:library?"影视库 · "+(desk.workspace?.movies?.length||0)+" 部":"影视库 未启用",brief:"影视库"}]
    readonly property real gap:compact?6:9
    readonly property real head:compact?0:Math.ceil(metrics.advanceWidth("片源"))+9
    FontMetrics {id:metrics;font.pixelSize:chips.compact?Theme.textSmall:Theme.textBody}
    function wide(text){return Math.ceil(metrics.advanceWidth(text))+(compact?32:38)}
    readonly property bool full:!compact||rows.reduce((n,r)=>n+wide(r.text)+6,0)<=room
    // Below the form a low panel gets the compact row too, from the left.
    property bool leading:false
    // Height of the full chips, whichever form is showing.
    readonly property real wrapped:{
        let x=Math.ceil(large.advanceWidth("片源"))+9,y=36
        for(const r of rows){const w=Math.ceil(large.advanceWidth(r.text))+38;if(x+w>room&&x>0){x=0;y+=45}x+=w+9}
        return y
    }
    FontMetrics {id:large;font.pixelSize:Theme.textBody}
    readonly property var places:{
        const list=[]
        if(compact){
            let x=room
            for(let i=rows.length-1;i>=0;i--){const w=wide(full?rows[i].text:rows[i].brief);x-=w;list[i]={x:x,y:0,w:w,fits:x>=0};x-=gap}
            if(leading){const shift=Math.max(0,x+gap);for(const p of list)p.x-=shift}
            return list
        }
        let x=head,y=0
        for(const r of rows){const w=wide(r.text);if(x+w>room&&x>0){x=0;y+=45}list.push({x:x,y:y,w:w,fits:true});x+=w+gap}
        return list
    }
    implicitHeight:compact?28:places[places.length-1].y+36
    function open(key){
        if(key==="player"){desk.action("player");checkPlayer()}
        else if(key==="web")shell.preferences(13)
        else if(library)shell.openPage(0)
        else shell.preferences(11)
    }
    Txt {visible:!chips.compact;height:36;text:"片源";color:Theme.dim}
    Repeater {
        model:3
        delegate:AbstractButton {
            id:chip
            required property int index
            readonly property var row:chips.rows[index]
            readonly property var place:chips.places[index]
            visible:place.fits;x:place.x;y:place.y;width:place.w;height:chips.compact?28:36
            hoverEnabled:true;text:chips.full?row.text:row.brief
            Accessible.name:row.text
            ToolTip.visible:hovered&&!chips.full;ToolTip.delay:650;ToolTip.text:row.text
            HoverHandler {cursorShape:Qt.PointingHandCursor}
            onClicked:chips.open(row.key)
            background:Rectangle {
                radius:chips.compact?9:10;color:chip.hovered?Theme.hover:Theme.card
                border.color:chip.visualFocus?Theme.accent:Theme.stroke
                Behavior on color {ColorAnimation {duration:Theme.fast}}
            }
            contentItem:Item {
                Rectangle {x:chips.compact?9.5:12;width:chips.compact?7:8;height:width;radius:width/2;anchors.verticalCenter:parent.verticalCenter;color:chip.row.ready?Theme.green:"#dca344"}
                Txt {x:chips.compact?23:27;height:parent.height;verticalAlignment:Text.AlignVCenter;text:chip.text;font.pixelSize:chips.compact?Theme.textSmall:Theme.textBody}
            }
        }
    }
}
