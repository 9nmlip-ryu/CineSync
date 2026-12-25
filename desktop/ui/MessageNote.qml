import QtQuick

// A small card for the newest message of a conversation nobody is looking at. On the
// home page it stays until that is read; elsewhere it goes after about six seconds.
Item {
    id:note
    property var news:null           // NewsDesk
    property var keys:["voice"]
    property bool allowed:true
    property bool sticky:false
    property bool pill:false          // no room for more than "新消息"
    property bool motion:true
    property bool live:false
    signal opened(string key,int peer)
    height:pill?34:66
    readonly property var pick:{
        if(!news||!allowed||!sticky&&!live)return null
        let best=null,sum=0
        for(const k of keys){
            const n=news.of(k)
            if(!n.count||!n.last)continue
            sum+=n.count
            if(!best||n.last.order>best.order)best=n.last
        }
        return best?{last:best,more:sum-1}:null
    }
    readonly property bool on:!!pick
    readonly property string rest:pick&&pick.more>0?"还有 "+pick.more+" 条":""
    function start(){live=true;if(!over.hovered)stay.wait(6000)}
    function stop(){stay.stop();live=false}
    Timer {id:stay;function wait(ms){interval=ms;restart()}onTriggered:note.live=false}
    HoverHandler {id:over;enabled:note.on;onHoveredChanged:if(note.live){if(hovered)stay.stop();else stay.wait(1800)}}
    // Two sheets take turns: the new one drops in while the old one leaves.
    property int front:0
    readonly property int order:pick?pick.last.order:0
    onOrderChanged:{
        const old=sheets.itemAt(front)
        if(!order){old?.leave(false);return}
        front=1-front
        sheets.itemAt(front).enter(pick.last)
        if(old?.up)old.leave(true)
    }
    Component.onCompleted:if(order)sheets.itemAt(front).enter(pick.last)
    Rectangle {
        // The edge of the ones below.
        x:10;width:parent.width-20;height:20;radius:12;color:Theme.btn;border.color:Theme.line
        y:note.height-14-(note.rest&&!note.pill&&note.on?0:8);opacity:note.rest&&!note.pill&&note.on?.75:0;visible:opacity>0
        Behavior on y {enabled:note.motion;NumberAnimation {duration:205;easing.type:Easing.OutCubic}}
        Behavior on opacity {enabled:note.motion;NumberAnimation {duration:165}}
    }
    Repeater {
        id:sheets;model:2
        Rectangle {
            id:sheet
            required property int index
            property var said:({})
            property bool up:false
            property real shift:0
            width:note.width;height:note.height;radius:note.pill?17:14;color:tap.containsPress?Theme.btn:Theme.hover;border.color:Theme.edge
            opacity:0;visible:opacity>0;enabled:up;z:up?1:0
            objectName:up?"messageNote":""
            transform:Translate {y:sheet.shift}
            function enter(row){
                said=row;up=true;away.stop()
                if(note.motion&&note.visible){opacity=0;shift=-26;scale=.97;come.restart()}
                else {come.stop();opacity=1;shift=0;scale=1}
            }
            function leave(replaced){
                up=false;come.stop()
                if(!note.motion||!note.visible){opacity=0;return}
                away.far=replaced?8:-10;away.span=replaced?205:165;away.small=replaced?.95:1;away.restart()
            }
            ParallelAnimation {
                id:come
                NumberAnimation {target:sheet;property:"opacity";to:1;duration:160}
                NumberAnimation {target:sheet;property:"shift";to:0;duration:300;easing.type:Easing.BezierSpline;easing.bezierCurve:[.2,1.25,.4,1,1,1]}
                NumberAnimation {target:sheet;property:"scale";to:1;duration:300;easing.type:Easing.BezierSpline;easing.bezierCurve:[.2,1.25,.4,1,1,1]}
            }
            ParallelAnimation {
                id:away
                property real far:-10
                property int span:165
                property real small:1
                NumberAnimation {target:sheet;property:"opacity";to:0;duration:away.span}
                NumberAnimation {target:sheet;property:"shift";to:away.far;duration:away.span}
                NumberAnimation {target:sheet;property:"scale";to:away.small;duration:away.span}
            }
            readonly property bool voiced:said.key==="voice"
            readonly property bool secret:said.key==="private"
            Accessible.role:Accessible.Button;Accessible.name:(secret?"私信，":voiced?"语音，":"影厅，")+(said.who||"")+"："+(said.text||"")+"，打开聊天"
            Accessible.onPressAction:note.opened(said.key,said.peer??-1)
            activeFocusOnTab:up
            Keys.onReturnPressed:note.opened(said.key,said.peer??-1)
            Keys.onSpacePressed:note.opened(said.key,said.peer??-1)
            border.width:activeFocus?2:1
            MouseArea {id:tap;anchors.fill:parent;cursorShape:Qt.PointingHandCursor;onClicked:note.opened(sheet.said.key,sheet.said.peer??-1)}
            Rectangle {
                id:face;x:note.pill?2:11;y:note.pill?2:11;width:30;height:30;radius:15;color:Theme.avatarColor(sheet.said.person,voice.info)
                Txt {anchors.centerIn:parent;color:"white";font.pixelSize:text.length>1?11:13;text:Theme.avatarText(sheet.said.person,voice.info)}
            }
            Txt {
                visible:note.pill;x:38;height:parent.height;width:parent.width-46;font.pixelSize:12;color:sheet.secret?Theme.whisper:Theme.accent
                text:note.rest||(sheet.secret?"新私信":"新消息");elide:Text.ElideRight
            }
            Row {
                id:head;visible:!note.pill;x:51;y:10;height:18;spacing:7
                // The sign of the conversation: a ring for the two shared ones, a word
                // for what only the two of us can read.
                Sign {visible:!sheet.secret;y:.5;size:17;width:17;height:17;film:!sheet.voiced;live:true}
                Rectangle {
                    visible:sheet.secret;width:place.implicitWidth+12;height:18;radius:5;color:Qt.alpha(Theme.whisper,.18)
                    Txt {id:place;anchors.centerIn:parent;font.pixelSize:11;text:"私信";color:Theme.whisper}
                }
                Txt {
                    id:who;height:18;font.pixelSize:13;font.bold:true;text:sheet.said.who||"";elide:Text.ElideRight
                    width:Math.min(implicitWidth,Math.max(0,sheet.width-51-10-x-(more.visible?more.implicitWidth+8:0)-(clock.visible?clock.implicitWidth+7:0)))
                }
                Txt {id:clock;height:18;font.pixelSize:11;color:Theme.dim;text:sheet.said.stamp||"";visible:sheet.width>=210}
            }
            Txt {
                id:more;visible:!note.pill&&!!note.rest&&sheet.up&&sheet.width>=190;anchors.right:parent.right;anchors.rightMargin:12;y:10;height:18
                font.pixelSize:11;color:Theme.accent;text:note.rest
            }
            Txt {
                visible:!note.pill;x:51;y:32;width:parent.width-63;height:20;font.pixelSize:13;text:sheet.said.text||"";textFormat:Text.PlainText
                elide:Text.ElideRight;maximumLineCount:1
            }
        }
    }
}
