import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Window
import CineSync.Frames
Item {
    id:hud;objectName:"videoChatOverlay"
    required property var page
    readonly property var cfg:desk.interaction
    property var area:({})
    readonly property bool full:!!area.full
    readonly property bool usable:!!area.w&&(page.interactive||page.talksOver===true||unseen>0)
    // Messages that nothing else on the screen can show.
    readonly property int unseen:page.waiting??0
    readonly property alias talkKey:tool.topic
    readonly property alias talkPeer:tool.peer
    // Shows a conversation in the panel, ready to write.
    function talkTo(key,peer){
        if(!area.w)refresh()
        if(!usable||pos.dragging)return false
        keyboard=false;opened=true;tool.talk(key,peer);syncKeys()
        return true
    }
    // Beside a rail that has come over the film, not under it.
    readonly property real handleX:pos.cx+(pos.dragging?0:pos.right?-(page.rightOver??0):page.leftOver??0)
    property bool opened:false
    property bool keyboard:false
    property bool blockHover:false
    property bool danEnabled:true
    property bool markEnabled:true
    property bool stillReactions:Theme.still
    Component.onCompleted:{danEnabled=cfg.danmaku;markEnabled=cfg.emoji}
    property bool exclusive:false
    property bool pressed:false
    property bool reopen:false
    property bool nearEdge:false
    property bool overButton:false
    property bool down:false
    property point previous:Qt.point(-1,-1)
    readonly property bool button:opened||pressed||pos.dragging||snapBack.running||(!cool.running&&(unseen>0||page.interactive&&nearEdge)&&!delay.running&&(awake.running||overButton))
    readonly property bool trace:usable&&page.interactive&&!button&&awake.running
    property var lanes:[]
    property int count:0
    function clear(which){
        const list=Array.from(canvas.children)
        for(const v of list)if(which===undefined||v.isMark===which){v.visible=false;v.destroy()}
        if(which!==true){lanes=[];waiting=[]}
        if(which!==false){departures=[];places={};nextPlace=0;fx.clear()}
    }
    HandlePosition {
        id:pos;w:hud.area.w||0;h:hud.area.h||0;top:hud.area.top||0;bottom:hud.area.bottom||0
        onBegan:{hud.reopen=hud.opened;hud.closePanel(true);desk.videoKeys(2)}
        onFinished:cancelled=>{
            hud.pressed=false;hud.blockHover=true
            if(cancelled)hud.reopen=false
            snapBack.restart()
        }
    }
    Timer {id:discardPaint;interval:1200;onTriggered:if(!paint.visible)desk.releaseMovieSurface(paint)}
    Timer {id:snapBack;interval:Theme.layoutMotion;onTriggered:{if(hud.reopen&&hud.usable)hud.openPanel(false);hud.reopen=false}}
    Timer {id:cool;interval:500}
    Timer {id:awake;interval:1800}
    Timer {id:delay;interval:100}
    Timer {id:arm;interval:200}
    Timer {
        interval:220
        running:hud.button&&hud.overButton&&!hud.unseen&&!hud.blockHover&&!arm.running&&!hud.pressed&&!hud.opened&&!snapBack.running
        onTriggered:hud.openPanel(false)
    }
    onButtonChanged:if(button)arm.restart()
    function openPanel(keys){
        if(!usable||pos.dragging)return
        keyboard=keys;opened=true;tool.open();syncKeys()
    }
    function closePanel(now){
        if(opened&&!now){cool.restart();blockHover=true}
        opened=false;keyboard=false;tool.shut(now);syncKeys()
    }
    function syncKeys(){desk.videoKeys(!usable||tool.editing?-1:pos.dragging?2:opened&&keyboard?1:0)}
    function reset(){
        pressed=false;pos.release(true);reopen=false;snapBack.stop();closePanel(true)
        awake.stop();nearEdge=false;overButton=false;previous=Qt.point(-1,-1);clear()
    }
    Component.onDestruction:desk.videoKeys(-1)
    Connections {
        target:desk
        function onInteractionKey(k){
            if(pos.dragging){if(k===27)pos.release(true);return}
            if(!k){if(hud.opened)hud.closePanel(false);else hud.openPanel(true)}
            else if(hud.opened&&hud.keyboard)tool.key(k)
        }
        function onInteractionChanged(){
            if(!desk.interaction.danmaku){hud.clear(false);tool.focusText(false)}
            if(!desk.interaction.emoji)hud.clear(true)
            if(hud.danEnabled!==desk.interaction.danmaku||hud.markEnabled!==desk.interaction.emoji)hud.closePanel(true)
            hud.danEnabled=desk.interaction.danmaku;hud.markEnabled=desk.interaction.emoji
        }
    }
    Connections {
        target:screening
        function onPlaybackMessage(text,name,emoji,actor,mine){hud.add(text,name,emoji,actor,mine)}
        function onChanged(){if(hud.current!==hud.page.info.mediaPath){hud.reset();hud.current=hud.page.info.mediaPath||""}}
    }
    property string current:""
    function refresh(){
        const a=desk.videoArea()
        if(a.exclusive)exclusive=true
        else if(exclusive&&a.w&&!a.full){exclusive=false;page.exclusiveNotice()}
        if(area.full!==a.full||area.embedded!==a.embedded||!!area.w!==!!a.w)reset()
        if(area.w!==a.w||area.h!==a.h||area.x!==a.x||area.y!==a.y||area.full!==a.full||area.embedded!==a.embedded||area.bottom!==a.bottom||area.top!==a.top)area=a
        syncKeys()
        if(usable)sample(a.mx,a.my,a.down)
    }
    function sample(x,y,click){
        const inside=x>=0&&x<area.w&&y>=0&&y<area.h
        if(!inside)awake.stop()
        else if(previous.x!==x||previous.y!==y)awake.restart()
        previous=Qt.point(x,y)
        const hot=inside&&y>=(area.top||0)&&y<area.h-(area.bottom||0)&&Math.abs(y-pos.cy)<area.h*.24&&
            (pos.right?area.w-x:x)<Math.min(220,Math.max(110,area.w*.16))
        if(hot&&!nearEdge)delay.restart()
        nearEdge=hot
        overButton=inside&&Math.hypot(x-handleX,y-pos.cy)<=20
        if(!overButton&&!pressed&&!snapBack.running)blockHover=false
        const px=x+area.x-tool.x,py=y+area.y-tool.y
        const outside=!overButton&&!(px>=0&&py>=0&&px<tool.width&&py<tool.height)
        if(opened){
            if(inside&&outside&&click&&!down)closePanel(false)
            else tool.outside(outside)
        }
        down=click
    }
    Timer {objectName:"overlayPoll";interval:hud.usable?40:140;running:true;repeat:true;triggeredOnStart:true;onTriggered:hud.refresh()}
    Timer {
        interval:1700;repeat:true;running:hud.opened&&tool.section===1&&hud.count===0
        onTriggered:hud.add("这是一条示例弹幕","我",false)
    }
    property var waiting:[]
    property var departures:[]
    property var places:({})
    property int nextPlace:0
    readonly property real px:Math.min(60,Math.max(12,cfg.size*Math.max(.55,(area.h||0)/1080)))
    readonly property real seconds:[13,11,9,7,5.5][cfg.speed-1]*(.75+.25*Math.min(1.4,(area.w||0)/1100))
    readonly property int tracks:Math.max(1,Math.min(cfg.lanes||999,Math.floor(((area.h||0)*Math.min((cfg.region+1)/4,cfg.subtitles?.78:1)-8)/(px*1.5))))
    TextMetrics {id:measure;font.bold:true;font.pixelSize:hud.px}
    Timer {running:hud.waiting.length>0;interval:260;repeat:true;onTriggered:hud.drain()}
    function add(text,name,isMark,actor,mine){
        if(!usable||!(isMark?cfg.emoji:cfg.danmaku))return
        if(isMark){reaction(text,name,actor,!!mine);return}
        const row={body:text.replace(/\s+/g," "),nick:cfg.names?name:"",mine:!!mine,birth:Date.now()}
        if(waiting.length>=12){
            let oldest=0
            for(let i=1;i<waiting.length;i++)if(waiting[i].birth<waiting[oldest].birth)oldest=i
            waiting.splice(oldest,1)
        }
        waiting=mine?[row].concat(waiting):waiting.concat([row])
        drain()
    }
    function drain(){
        while(waiting.length>0&&usable){
            const row=waiting[0],w=area.w,now=Date.now()
            measure.text=(row.nick?row.nick+"  ":"")+row.body
            const span=measure.advanceWidth+8,velocity=(w+span)/seconds
            let lane=-1
            for(let i=0;i<tracks;i++){
                const prev=lanes[i]
                if(!prev){lane=i;break}
                const tail=prev.origin+prev.width-prev.velocity*(now-prev.birth)/1000
                if(tail+px<=w&&velocity*tail<=prev.velocity*w){lane=i;break}
            }
            if(lane<0&&cfg.avoid)return
            if(lane<0)lane=Math.floor(Math.random()*tracks)
            waiting=waiting.slice(1)
            const item=scrolling.createObject(canvas,{lane:lane,origin:w,y:8+lane*px*1.5,
                pixels:px,body:row.body,nick:row.nick,mine:row.mine,duration:Math.round(seconds*1000)})
            if(item){lanes[lane]=item;count++;item.start()}
        }
    }
    function reaction(mark,name,actor,mine){
        // 🍅, 🍿 and 🎉 happen on the picture. Without the graphics for it they float like the rest.
        if(fx.play(mark,actor,name,mine))return
        const special=mark==="🍅"||mark==="🍿"
        // Snapshot the hall at delivery. Moving to a different seat must not pull
        // a reaction already on screen across the picture. Never match by name.
        const seats=page.info.seats||[]
        const seat=actor?seats.findIndex(s=>s.uid===actor):-1
        const column=seat<0?5:seat%6
        const props={mark:mark,who:name,slot:column,row:seat<0?3:Math.floor(seat/6)}
        if(special){
            // Keep the original software fallback for the two picture effects.
            const columns=Math.max(1,Math.min(4,Math.floor((canvas.width-16)/markWidth)))
            const key="@"+actor
            if(places[key]===undefined)places[key]=nextPlace++
            props.slot=places[key]%columns
        }
        if(!special&&!hud.stillReactions){
            // Mumble can deliver a whole burst at once. Start the flights in
            // quick succession, alternating sides instead of pushing a stack.
            const last=departures[column]
            const now=Date.now()
            props.delay=last?Math.max(0,Math.min(1200,last.time+240-now)):0
            props.side=last?-last.side:(Math.random()<.5?-1:1)
            props.variation=Math.random()
            // Fan out only while flights share a column. A lone mark keeps
            // its wider free-floating arc.
            for(const other of canvas.children){
                if(other.isMark&&!other.special&&other.slot===column&&other.visible&&other.flight<.48){
                    other.crowded=true
                    props.crowded=true
                }
            }
            departures[column]={time:now+props.delay,side:props.side}
        }else{
            let offset=0
            for(let i=canvas.children.length-1;i>=0;--i){
                const other=canvas.children[i]
                if(other.isMark&&other.visible&&other.special===special&&other.slot===props.slot)
                    offset=other.makeRoom(offset)
            }
        }
        const item=face.createObject(canvas,props)
        if(item){count++;item.start()}
    }
    readonly property real markSize:Math.max(28,Math.min(48,canvas.height*.055))
    readonly property real markWidth:Math.max(56,markSize*1.6)
    Component {id:face
        FloatingMark {
            still:hud.stillReactions
            size:hud.markSize;width:hud.markWidth
            safeBottom:Math.max(hud.area.bottom||0,canvas.height*(hud.cfg.subtitles?.22:.10))
            id:flightItem;onEnded:flightItem.destroy()
            Component.onDestruction:if(hud)hud.count=Math.max(0,hud.count-1)
        }
    }
    Component {
        id:scrolling
        Item {
            id:line;readonly property bool isMark:false
            required property int lane
            required property int origin
            required property string body
            required property string nick
            required property bool mine
            required property int duration
            required property real pixels
            property real birth:Date.now()
            readonly property real velocity:(origin+width)*1000/duration
            width:words.implicitWidth+4;height:pixels*1.5;opacity:hud.cfg.opacity/100
            function start(){motion.start()}
            Row {
                id:words;spacing:line.pixels*.35
                Text {
                    visible:!!text;text:line.nick;textFormat:Text.PlainText;opacity:.72;color:"white"
                    font.pixelSize:line.pixels*.8;height:line.height;verticalAlignment:Text.AlignVCenter
                    style:hud.cfg.stroke?Text.Outline:Text.Normal;styleColor:"black"
                }
                Text {
                    text:line.body;textFormat:Text.PlainText;font.bold:true;font.pixelSize:line.pixels
                    color:"white";height:line.height;verticalAlignment:Text.AlignVCenter
                    style:hud.cfg.stroke?Text.Outline:Text.Normal
                    styleColor:hud.cfg.stroke===2?"black":Qt.rgba(0,0,0,.65)
                    layer.enabled:hud.cfg.stroke===2
                }
            }
            Rectangle {visible:line.mine;anchors.bottom:parent.bottom;width:parent.width;height:2;color:Theme.accent}
            XAnimator {id:motion;target:line;from:line.origin;to:-line.width;duration:line.duration;onFinished:line.destroy()}
            Component.onDestruction:{
                if(!hud)return
                if(hud.lanes[lane]===line)hud.lanes[lane]=null
                hud.count=Math.max(0,hud.count-1)
            }
        }
    }
    Window {
        id:paint;objectName:"moviePaint";transientParent:null;color:"transparent"
        flags:Qt.Tool|Qt.FramelessWindowHint|Qt.WindowTransparentForInput|Qt.WindowDoesNotAcceptFocus|Qt.NoDropShadowWindowHint|Qt.WindowStaysOnTopHint
        x:hud.area.x||0;y:hud.area.y||0;width:hud.area.w||1;height:hud.area.h||1
        visible:hud.usable&&(hud.count>0||hud.trace||guides.opacity>0)
        onVisibleChanged:{
            if(visible){discardPaint.stop();desk.videoInput(paint,false);raise();if(knob.visible)knob.raise();if(tool.visible)tool.raise()}
            else discardPaint.restart()
        }
        // Beside the canvas, which loses all its children when cleared, and below the text.
        FxLayer {
            // The window itself has no size before it is first shown.
            id:fx;objectName:"movieEffects";width:hud.area.w||0;height:hud.area.h||0
            still:hud.stillReactions;subtitles:hud.cfg.subtitles;named:hud.cfg.names
            onMissed:(mark,actor,name,mine)=>{if(hud.usable&&hud.cfg.emoji)hud.reaction(mark,name,actor,mine)}
            onBusyChanged:hud.count=Math.max(0,hud.count+(busy?1:-1))
            readonly property real unit:Math.max(.92,height/720)
            FrameAnimation {running:fx.busy;onTriggered:fx.advance(frameTime)}
            component Caption:Txt {
                id:caption
                property string words:""
                property real beat:1
                onWordsChanged:{
                    if(!words)return
                    if(text&&opacity>0&&words.indexOf("×")>0&&!hud.stillReactions)pulse.restart()
                    text=words
                }
                color:"white";style:Text.Outline;styleColor:Qt.rgba(0,0,0,.72)
                opacity:words?1:0;visible:opacity>0;scale:beat
                Behavior on opacity {NumberAnimation{duration:caption.words?120:400}}
                NumberAnimation {id:pulse;target:caption;property:"beat";from:1.16;to:1;duration:160}
            }
            Repeater {
                model:[.5,.39,.61,.28,.72,.17,.83,.06]
                Caption {
                    required property int index
                    required property real modelData
                    words:fx.names[index]||"";font.pixelSize:Math.round(13*fx.unit)
                    x:Math.max(8,Math.min(fx.width-width-8,fx.width*modelData-width/2));y:fx.height-height-7*fx.unit
                }
            }
            Caption {objectName:"movieCrowd";words:fx.crowd;font.pixelSize:Math.round(17*fx.unit);font.bold:true;anchors.horizontalCenter:parent.horizontalCenter;y:fx.height*.075-height/2}
        }
        // A first burst can arrive before the window has a content size.
        Item {id:canvas;width:hud.area.w||0;height:hud.area.h||0;clip:true}
        Rectangle {visible:hud.trace;x:hud.handleX-width/2;y:pos.cy-height/2;width:5;height:44;radius:3;color:"white";opacity:.42;border.color:"black"}
        Item {
            id:guides;anchors.fill:parent;opacity:pos.dragging?1:0
            Behavior on opacity {NumberAnimation{duration:Theme.motion;easing.type:Easing.OutCubic}}
            Repeater {model:2;Rectangle {required property int index;x:(index?pos.w-40:40)-1;y:pos.h*.15;width:2;height:pos.h*.65;color:"white";opacity:pos.right===!!index?.8:.28}}
        }
    }
    Window {
        id:knob;objectName:"movieHandle";transientParent:null;color:"transparent"
        flags:Qt.Tool|Qt.FramelessWindowHint|Qt.WindowDoesNotAcceptFocus|Qt.NoDropShadowWindowHint|Qt.WindowStaysOnTopHint
        width:pos.dragging&&!Theme.still?44:40;height:width
        visible:hud.usable&&hud.button
        property real localX:hud.handleX
        property real localY:pos.cy
        Behavior on localX {enabled:!pos.dragging&&hud.pressed;NumberAnimation{duration:Theme.layoutMotion;easing.type:Easing.OutCubic}}
        Behavior on localY {enabled:!pos.dragging&&hud.pressed;NumberAnimation{duration:Theme.layoutMotion;easing.type:Easing.OutCubic}}
        x:(hud.area.x||0)+localX-width/2;y:(hud.area.y||0)+localY-height/2
        onVisibleChanged:if(visible){desk.videoInput(knob,false);raise();if(tool.visible)tool.raise()}
        Rectangle {
            anchors.centerIn:parent
            readonly property bool active:hud.opened||pos.dragging
            readonly property bool wide:hud.button
            width:wide?knob.width:5;height:wide?knob.height:44;radius:width/2
            color:active?Theme.selected:wide?Theme.card:"white";border.color:Theme.edge;opacity:wide?1:.42
            Behavior on width {enabled:!pos.dragging;NumberAnimation{duration:Theme.motion;easing.type:Easing.OutCubic}}
            Behavior on height {NumberAnimation{duration:Theme.motion;easing.type:Easing.OutCubic}}
            Behavior on opacity {NumberAnimation{duration:Theme.motion}}
            Behavior on color {ColorAnimation{duration:Theme.motion}}
            Icon {anchors.centerIn:parent;name:"chatSmile";size:20;tint:parent.active?Theme.accent:Theme.ink;opacity:Math.max(0,(parent.width-14)/26)}
        }
        Rectangle {
            objectName:"movieUnread";visible:hud.unseen>0&&!hud.opened&&!pos.dragging
            anchors.right:parent.right;width:Math.max(16,unread.implicitWidth+8);height:16;radius:8;color:Theme.brand
            Txt {id:unread;anchors.centerIn:parent;text:hud.unseen>9?"9+":hud.unseen;font.pixelSize:10;font.bold:true;color:"#081421"}
        }
        MouseArea {
            anchors.fill:parent;hoverEnabled:true;cursorShape:pos.dragging?Qt.ClosedHandCursor:Qt.PointingHandCursor
            ToolTip.text:"按住可以拖动位置";ToolTip.visible:containsMouse&&!pressed&&!hud.opened;ToolTip.delay:650
            onPressed:m=>{hud.pressed=true;pos.press(knob.x-hud.area.x+m.x,knob.y-hud.area.y+m.y)}
            onPositionChanged:m=>{if(hud.pressed)pos.move(knob.x-hud.area.x+m.x,knob.y-hud.area.y+m.y)}
            onCanceled:{pos.release(true);hud.pressed=false}
            onReleased:{
                if(!hud.pressed||pos.release(false))return
                hud.pressed=false
                if(hud.opened)hud.closePanel(false);else if(hud.unseen)hud.page.answer();else hud.openPanel(false)
            }
        }
    }
    VideoPanel {id:tool;hud:hud;handle:pos}
}
