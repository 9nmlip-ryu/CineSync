import QtQuick
import QtQuick.Controls.Basic as Controls
import CineSync.Frames 1.0
import "qrc:/ui" as B

// One episode, in the line and in the unfolded season. A click plays, a right click only
// chooses, for its versions, subtitles and files.
Item {
    id:card
    required property Item host      // Episodes.qml
    readonly property var page:host.page
    property int index:0
    property int wide:host.cardW
    readonly property int tall:Math.round(wide*host.cardH/host.cardW)
    property var entry:({files:[],label:""})
    readonly property bool marked:host.activeFocus&&host.currentIndex===index
    readonly property var part:entry.part||null
    readonly property bool now:card.host.current(entry)
    readonly property var file:entry.files?.find(f=>f.ident===card.page.selectedId)||entry.files?.[0]||null
    readonly property bool seen:part?!!part.watched:!!entry.seen
    readonly property real share:part||seen?0:Math.max((entry.files||[]).reduce((m,f)=>Math.max(m,card.page.progress[f.ident]||0),0),file?.position>0&&file?.duration>0?Math.min(1,file.position/file.duration):0)
    readonly property var caption:part?({count:0}):card.page.subtitleStatus(entry)
    objectName:"episode"+index;width:wide;height:tall+25
    Accessible.role:Accessible.Button;Accessible.name:(card.file?.absent?"搜索资源 ":"播放")+word.text
    function choose(){if(part)card.page.webSelection=part.url;else card.page.fileId=entry.files[0].ident;host.currentIndex=index}
    function run(){choose();card.page.play()}
    // A picture out of this very film, as soon as there is one. It is asked for only while
    // the card is on the screen.
    readonly property var desk:card.page.provider?.frames??null
    readonly property int film:part?0:entry.files?.[0]?.ident??0
    property bool sighted:true
    property string frame
    property int asked:0
    function ask(){
        const want=!!desk&&film>0&&sighted&&!frame?film:0
        if(want===asked)return
        if(asked)desk?.drop(asked)
        asked=want;if(want)desk.want(want)
    }
    function renew(){frame=desk&&film>0?desk.look(film):"";ask()}
    onFilmChanged:renew()
    onSightedChanged:ask()
    Component.onCompleted:renew()
    Component.onDestruction:if(asked)desk?.drop(asked)
    Connections {target:card.frame?null:card.desk;function onReady(ident,url){if(ident===card.film){card.asked=0;card.frame=url}}}
    component Plate:Rectangle {
        property alias text:mark.text
        width:mark.implicitWidth+12;height:18;radius:6;color:"#a0000000"
        property alias ink:mark.color
        B.Txt {id:mark;x:6;height:parent.height;font.pixelSize:10;font.bold:true;color:"#e9eef7"}
    }
    Rectangle {
        width:parent.width;height:card.tall;radius:9;color:B.Theme.btn
        RoundPicture {anchors.fill:parent;radius:9;source:card.frame||card.host.art;zoom:card.frame?1:[1.5,2.1,1.8,2.4,1.7,2,2.25,1.6][Math.max(0,card.index)%8];keep:card.frame?.5:[.6,.3,.8,1,.45,.7,.1,.9][Math.max(0,card.index)%8];opacity:card.seen&&!card.now?.55:1}
        Rectangle {anchors.fill:parent;radius:9;color:"#77000000";opacity:over.hovered?1:0;Behavior on opacity {NumberAnimation {duration:B.Theme.fast}}
            B.Icon {anchors.centerIn:parent;name:card.file?.absent?"chatFind":"play";size:22;tint:"white"}}
        Rectangle {
            visible:card.seen;anchors.right:parent.right;anchors.top:parent.top;anchors.margins:7;width:20;height:20;radius:10;color:"#b0000000"
            B.Icon {anchors.centerIn:parent;name:"check";size:13;tint:"#5fd69a"}
        }
        Plate {visible:card.caption.count>0;x:7;y:7;text:"CC";ink:card.caption.chinese?"#8ec5ff":"#d8dee6"}
        Plate {visible:(card.entry.files?.length||0)>1;anchors {right:parent.right;bottom:parent.bottom;margins:7;bottomMargin:card.share>0?15:7}text:(card.entry.files?.length||0)+" 个版本"}
        Rectangle {
            visible:card.share>0;x:7;y:parent.height-11;width:parent.width-14;height:4;radius:2;color:"#b0000000"
            Rectangle {objectName:"episodeProgress"+card.index;readonly property real ratio:card.share;height:4;radius:2;width:Math.max(4,parent.width*ratio);color:"#4f9cff"}
        }
        Rectangle {anchors.fill:parent;radius:9;color:"transparent";border.width:card.now||card.marked?2.5:1;border.color:card.now?B.Theme.accent:card.marked?B.Theme.ink:"#24ffffff"}
    }
    B.Marquee {
        id:word;y:card.tall+5;width:parent.width;height:19;font.pixelSize:13;color:card.now?B.Theme.accent:B.Theme.ink
        text:card.part?(card.part.episode||(card.part.extra?"附加":card.part.candidate?"第 "+card.part.candidate+" 集候选":"待核对"))+" · P"+card.part.part:
            (card.entry.num>0&&!card.entry.kind?String(card.entry.num):card.entry.label||"")+(card.file?.episodeTitle?"  "+card.file.episodeTitle:"")
    }
    HoverHandler {id:over}
    MouseArea {
        anchors.fill:parent;cursorShape:Qt.PointingHandCursor;acceptedButtons:Qt.LeftButton|Qt.RightButton
        onClicked:m=>{if(m.button===Qt.LeftButton)card.run();else{card.choose();card.host.menu()}}
    }
    Controls.ToolTip.visible:over.hovered&&!!card.caption.tip;Controls.ToolTip.delay:650;Controls.ToolTip.text:card.caption.tip||""
}
