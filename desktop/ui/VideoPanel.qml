import QtQuick
import QtQuick.Controls.Basic
Window {
    id:panel;objectName:"moviePanel"
    required property var hud
    required property var handle
    readonly property var cfg:hud.cfg
    property int section:0
    property bool editing:false
    property bool failed:false
    property alias draft:input.text
    // The last messages of a conversation and its field, in place of the marks.
    readonly property bool talking:section===3
    property string topic:""
    property int peer:-1
    readonly property int talkHeight:Math.max(40,Math.min(300,bottom-marginTop-18))
    readonly property var talks:hud.page.shell?.talk??({})
    // Whom it was written to is gone. Later, not at once: it changes what this is bound to.
    readonly property bool lost:!!topic&&(topic==="room"?!hud.page.inRoom:!talks.online||topic==="private"&&!talks.all?.some(p=>p.id===peer))
    onLostChanged:Qt.callLater(()=>{if(lost)hud.closePanel(false)})
    function talk(key,id){
        leave.stop();sent.stop()
        voice.openBeside(id);topic=key;peer=id;section=3
        body.x=0;body.opacity=1
        open();focusText(true)
        Qt.callLater(pane.type)
    }
    function openTalk(key,id){hud.talkTo(key,id)}
    function forget(){
        if(topic==="private")voice.openBeside(-1)
        if(!topic)return
        topic="";peer=-1;hud.page.talkGone?.()
    }
    readonly property int leftBytes:!!draft&&screening.info.mumble?screening.messageBudget(draft,"","",true):1000
    readonly property bool over:draft.length>100||leftBytes<0
    readonly property bool held:editing||draft.length>0||section!==0
    readonly property int marginTop:Math.max(10,hud.area.top?hud.area.top+6:0)
    readonly property int bottom:Math.max(54,Math.min(hud.area.h*.84,hud.area.h-(hud.area.bottom||0)-12)||54)
    readonly property real inset:hud.area.w<520?10:72
    flags:Qt.Tool|Qt.FramelessWindowHint|Qt.WindowDoesNotAcceptFocus|Qt.NoDropShadowWindowHint|Qt.WindowStaysOnTopHint
    transientParent:null;color:"transparent"
    width:Math.max(80,Math.min(384,(hud.area.w||404)-20))
    height:Math.max(40,Math.min((talking?talkHeight:body.implicitHeight)+18,bottom-marginTop))
    Behavior on height {enabled:hud.opened&&panel.visible;NumberAnimation{duration:Theme.layoutMotion;easing.type:Easing.OutCubic}}
    x:(hud.area.x||0)+(handle.right?hud.area.w-width-inset:inset)
    y:(hud.area.y||0)+Math.max(marginTop,Math.min(handle.cy-height/2,bottom-height))
    function open(){
        exit.stop();show();desk.videoInput(panel,false);raise()
        if(!Theme.still)enter.restart()
        else {surface.opacity=1;surface.scale=1}
    }
    function shut(now){
        if(!visible)return
        focusText(false);leave.stop();sent.stop();enter.stop()
        if(now||Theme.still){exit.stop();hide();section=0;forget()}
        else exit.restart()
    }
    function focusText(on){
        if(editing===on||on&&!cfg.danmaku&&!talking)return
        editing=on;desk.videoInput(panel,on)
        if(on&&talking)pane.type()
        else if(on)input.forceActiveFocus()
        else surface.forceActiveFocus()
    }
    function change(i){
        focusText(false);section=i
        if(!Theme.still){body.x=i?18:-18;body.opacity=0;slide.restart()}
        if(i===2&&hud.keyboard)marks.forceActiveFocus()
    }
    function send(){
        if(over||input.inputMethodComposing||!draft.trim()||!hud.opened)return
        if(!screening.sendLine(draft,"","",true)){failed=true;return}
        draft="";failed=false;sent.restart()
    }
    function key(k){
        if(k===27){
            if(section)change(0)
            else if(editing&&draft.length)draft=""
            else hud.closePanel(false)
        }else if(k===13&&!section)focusText(true)
        else if(k>0&&k<=8&&!section&&cfg.emoji)strip.send(k-1)
    }
    onActiveChanged:if(editing&&!active)focusText(false)
    onDraftChanged:{failed=false;if(draft)sent.stop()}
    Timer {id:sent;interval:350;onTriggered:if(panel.talking?!pane.holds:!panel.draft){hud.blockHover=true;hud.closePanel(false)}}
    Timer {id:leave;interval:hud.keyboard?4000:600;onTriggered:if(!panel.held)hud.closePanel(false)}
    function outside(away){if(!away||held)leave.stop();else if(!leave.running)leave.start()}
    ParallelAnimation {
        id:enter
        NumberAnimation {target:surface;property:"opacity";to:1;duration:Theme.motion;easing.type:Easing.OutCubic}
        NumberAnimation {target:surface;property:"scale";to:1;duration:Theme.motion;easing.type:Easing.OutCubic}
    }
    ParallelAnimation {
        id:exit
        NumberAnimation {target:surface;property:"opacity";to:0;duration:110;easing.type:Easing.InCubic}
        NumberAnimation {target:surface;property:"scale";to:.985;duration:110;easing.type:Easing.InCubic}
        onFinished:{panel.hide();panel.section=0;panel.forget();surface.scale=.96}
    }
    SequentialAnimation {
        id:slide;PauseAnimation{duration:45}
        ParallelAnimation {
            NumberAnimation {target:body;property:"opacity";to:1;duration:185;easing.type:Easing.OutCubic}
            NumberAnimation {target:body;property:"x";to:0;duration:185;easing.type:Easing.OutCubic}
        }
    }
    Rectangle {
        id:surface;anchors.fill:parent;color:Theme.card;border.color:Theme.edge;radius:16;opacity:0;scale:.96;clip:true
        transformOrigin:handle.right?Item.Right:Item.Left
        Item {
            objectName:"panelTalk";visible:panel.talking;anchors.fill:parent;anchors.margins:9
            // The window takes the keyboard only for its field.
            PointHandler {onActiveChanged:if(active)panel.focusText(true)}
            Keys.onEscapePressed:hud.closePanel(false)
            TalkName {x:3;width:parent.width-6;talk:panel.talks;key:panel.topic;peer:panel.peer;nameId:"panelTitle"}
            TalkPane {
                id:pane;y:32;width:parent.width;height:parent.height-y
                shell:hud.page.shell??({talk:{},voiceDrafts:null,roomTalk:null});key:panel.topic;sheet:surface;ground:surface.color;feedName:"panelFeed"
                onSubmitted:sent.restart()
            }
        }
        Flickable {
            visible:!panel.talking
            anchors.fill:parent;anchors.margins:9;clip:true;contentHeight:body.implicitHeight
            boundsBehavior:Flickable.StopAtBounds
            Column {
                id:body;width:parent.width;spacing:8
                ReactionStrip {
                    id:strip;page:hud.page;visible:!panel.section&&panel.cfg.emoji;inlineEdit:true
                    keyboard:hud.keyboard;width:parent.width;enabled:hud.page.inRoom
                    onEdit:i=>{marks.slot=i;panel.change(2)}
                }
                Row {
                    visible:!panel.section&&panel.cfg.danmaku;width:parent.width;height:36;spacing:4
                    Rectangle {
                        height:36;width:parent.width-40;color:Theme.field;radius:9;border.color:panel.editing?Theme.accent:Theme.edge
                        TextField {
                            id:input;objectName:"panelInput";anchors.fill:parent;leftPadding:9;rightPadding:panel.failed||panel.over?98:text?34:6
                            font.pixelSize:14;color:Theme.ink;background:null
                            placeholderText:"发弹幕，也会留在影厅聊天";placeholderTextColor:Theme.dim
                            enabled:hud.page.inRoom;selectByMouse:true
                            onPressed:panel.focusText(true)
                            Keys.onPressed:e=>{
                                if(inputMethodComposing)return
                                if(e.key===Qt.Key_Escape){panel.key(27);e.accepted=true}
                                if(e.key===Qt.Key_Return||e.key===Qt.Key_Enter){panel.send();e.accepted=true}
                            }
                        }
                        Btn {anchors.right:parent.right;visible:!!input.text;text:panel.over?(panel.draft.length>100?"限 100 字":"请缩短"):(panel.failed?"没发出去":"➤");ink:panel.failed||panel.over?Theme.dangerInk:Theme.accent;focusPolicy:Qt.NoFocus;onClicked:panel.send()}
                    }
                    Btn {symbol:"chatStyle";size:20;width:36;height:36;focusPolicy:Qt.NoFocus;onClicked:panel.change(1)}
                }
                Row {
                    width:parent.width;visible:panel.section!==0;height:32
                    Btn {text:"‹  返回";ink:Theme.accent;onClicked:panel.change(0)}
                    Txt {height:32;text:panel.section===1?"弹幕样式":"";font.bold:true}
                }
                StylePanel {id:style;width:parent.width;visible:panel.section===1}
                QuickMarks {id:marks;width:parent.width;visible:panel.section===2}
            }
        }
    }
}
